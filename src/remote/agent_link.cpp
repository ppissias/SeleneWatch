#include "remote/agent_link.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QPointer>
#include <QtCore/QRandomGenerator>
#include <QtNetwork/QLocalServer>
#include <QtNetwork/QLocalSocket>

namespace {

constexpr qint64 kLongestQuestion = 64 * 1024;

// The name does not give the code away to a program that lists the pipes.
QString pipeName(const QString& code)
{
    return "SeleneWatch-agent-" + QString::fromLatin1(QCryptographicHash::hash(code.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
}

QString newCode()
{
    static constexpr char letters[] = "abcdefghjkmnpqrstuvwxyz23456789";
    QString code;
    for (int i = 0; i < 24; ++i) code += QLatin1Char(letters[QRandomGenerator::system()->bounded(static_cast<int>(sizeof letters) - 1)]);
    return code;
}

} // namespace

AgentLinkServer::AgentLinkServer(Handler handler, QObject* parent)
    : QObject(parent)
    , handler_(std::move(handler))
{
}

AgentLinkServer::~AgentLinkServer() { close(); }

bool AgentLinkServer::open(QString& error)
{
    close();
    const QString code = newCode();
    auto* server = new QLocalServer(this);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!server->listen(pipeName(code)))
    {
        error = server->errorString();
        delete server;
        return false;
    }
    connect(server, &QLocalServer::newConnection, this, &AgentLinkServer::onConnection);
    server_ = server;
    code_ = code;
    return true;
}

void AgentLinkServer::close()
{
    code_.clear();
    if (QLocalServer* server = std::exchange(server_, nullptr))
    {
        server->close();
        // It may be called from an answer that one of its own sockets waits for.
        server->deleteLater();
    }
}

bool AgentLinkServer::isOpen() const { return server_ != nullptr; }

void AgentLinkServer::onConnection()
{
    while (server_ && server_->hasPendingConnections())
    {
        QLocalSocket* socket = server_->nextPendingConnection();
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { onData(socket); });
        onData(socket);
    }
}

void AgentLinkServer::onData(QLocalSocket* socket)
{
    if (socket->property("asked").toBool()) return;
    if (!socket->canReadLine())
    {
        if (socket->bytesAvailable() > kLongestQuestion) socket->abort();
        return;
    }
    socket->setProperty("asked", true);
    const QJsonObject question = QJsonDocument::fromJson(socket->readLine(kLongestQuestion)).object();
    if (code_.isEmpty() || question["code"].toString() != code_)
    {
        socket->abort();
        return;
    }
    QStringList args;
    for (const QJsonValue& arg : question["args"].toArray()) args << arg.toString();
    handler_(args, [guard = QPointer(socket)](const QJsonObject& answer) {
        if (!guard) return;
        guard->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
        guard->flush();
        guard->disconnectFromServer();
    });
}

QJsonObject askWindow(const QString& code, const QStringList& args, int timeoutMs, QString& error)
{
    QElapsedTimer passed;
    passed.start();
    const auto left = [&] { return static_cast<int>(std::max<qint64>(0, timeoutMs - passed.elapsed())); };
    QLocalSocket socket;
    socket.connectToServer(pipeName(code));
    if (!socket.waitForConnected(std::min(5000, timeoutMs)))
    {
        error = "No SeleneWatch window answers to this code. The observer may have closed the program or pressed \"Stop agent\". "
                "Ask them to press \"Ask my agent\" again and to give you the new prompt.";
        return {};
    }
    socket.write(QJsonDocument(QJsonObject{{"code", code}, {"args", QJsonArray::fromStringList(args)}}).toJson(QJsonDocument::Compact) + '\n');
    socket.flush();
    while (!socket.canReadLine())
    {
        if (left() == 0)
        {
            error = "The window did not answer in time.";
            return {};
        }
        if (!socket.waitForReadyRead(left()) && socket.state() != QLocalSocket::ConnectedState && !socket.canReadLine())
        {
            error = "The window ended the connection. The observer may have pressed \"Stop agent\" or closed the program.";
            return {};
        }
    }
    return QJsonDocument::fromJson(socket.readLine()).object();
}
