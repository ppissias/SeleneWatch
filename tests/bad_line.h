#pragma once

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QUrl>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

#include <utility>

// The line between one station and the server, which can fail.
class BadLine : public QObject
{
public:
    enum class State { Good, Silent, Cut };

    bool open(const QString& serverUrl)
    {
        serverPort_ = static_cast<quint16>(QUrl(serverUrl).port());
        connect(&entrance_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* station = entrance_.nextPendingConnection())
            {
                auto* server = new QTcpSocket(this);
                station->setParent(this);
                calls_.append(Call{station, server});
                for (QTcpSocket* end : {station, server})
                {
                    connect(end, &QTcpSocket::readyRead, this, &BadLine::pass);
                    connect(end, &QTcpSocket::connected, this, &BadLine::pass);
                    connect(end, &QTcpSocket::disconnected, this, &BadLine::pass);
                }
                server->connectToHost(QHostAddress::LocalHost, serverPort_);
            }
        });
        if (!entrance_.listen(QHostAddress::LocalHost)) return false;
        port_ = entrance_.serverPort();
        return true;
    }
    [[nodiscard]] QString url() const { return QString("http://127.0.0.1:%1").arg(port_); }
    bool setState(State state)
    {
        state_ = state;
        if (state == State::Cut)
        {
            entrance_.close();
            for (const Call& call : std::exchange(calls_, {}))
                for (QTcpSocket* end : {call.station, call.server})
                {
                    end->disconnect(this);
                    end->abort();
                    end->deleteLater();
                }
            return true;
        }
        if (!entrance_.isListening() && !entrance_.listen(QHostAddress::LocalHost, port_)) return false;
        pass(); // What waited while the line was silent.
        return true;
    }

private:
    struct Call { QTcpSocket* station; QTcpSocket* server; };

    void pass()
    {
        if (state_ != State::Good) return;
        QList<Call> ended;
        for (const Call& call : std::as_const(calls_))
        {
            if (call.server->state() == QAbstractSocket::ConnectingState) continue;
            for (const auto& [from, to] : {std::pair(call.station, call.server), std::pair(call.server, call.station)})
                if (to->state() == QAbstractSocket::ConnectedState && from->bytesAvailable() > 0) to->write(from->readAll());
            if (call.station->state() == QAbstractSocket::UnconnectedState || call.server->state() == QAbstractSocket::UnconnectedState)
                ended.append(call);
        }
        for (const Call& call : ended)
        {
            calls_.removeIf([&](const Call& other) { return other.station == call.station; });
            for (QTcpSocket* end : {call.station, call.server})
            {
                end->disconnect(this);
                connect(end, &QTcpSocket::disconnected, end, &QObject::deleteLater);
                if (end->state() == QAbstractSocket::UnconnectedState) end->deleteLater();
                else end->disconnectFromHost(); // After what is still to be written.
            }
        }
    }

    QTcpServer entrance_;
    quint16 serverPort_{0};
    quint16 port_{0};
    State state_{State::Good};
    QList<Call> calls_;
};
