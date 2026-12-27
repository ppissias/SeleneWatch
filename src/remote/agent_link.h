#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

class QLocalServer;
class QLocalSocket;

// Feature-119: how the observer's own agent reaches the open window. The command
// line program SeleneWatchCli asks, the window answers.
//
// It is a local pipe that only programs of the same Windows user can open; nothing
// listens on the network. The pipe's name and the right to use it both come from a
// random code, which is part of the prompt that the observer copies. The code is
// new each time the way in is opened. One connection carries one question and one
// answer, each a line of JSON: {"code": ..., "args": [...]} and the answer.
class AgentLinkServer final : public QObject
{
    Q_OBJECT
public:
    using Reply = std::function<void(const QJsonObject&)>;
    // Runs on this object's thread. The reply may be called later, once.
    using Handler = std::function<void(const QStringList& args, Reply reply)>;

    explicit AgentLinkServer(Handler handler, QObject* parent = nullptr);
    ~AgentLinkServer() override;

    // Opens the way in with a new code. False with the reason.
    bool open(QString& error);
    // The code is worthless afterwards. Answers still under way are not sent.
    void close();
    [[nodiscard]] bool isOpen() const;
    // Empty while closed.
    [[nodiscard]] QString code() const { return code_; }

private:
    void onConnection();
    void onData(QLocalSocket* socket);

    Handler handler_;
    QLocalServer* server_{nullptr};
    QString code_;
};

// The other side: asks the window that gave out this code, and waits for the answer.
// An empty object with the reason in error when no window answers.
[[nodiscard]] QJsonObject askWindow(const QString& code, const QStringList& args, int timeoutMs, QString& error);
