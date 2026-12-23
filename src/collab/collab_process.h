#pragma once

// Process lifecycle managers for the local Go collaboration server
// (SeleneWatchServer.exe), optional external cloudflared quick tunnel, and
// local test-node simulator fleet (SeleneWatchTestNode.exe). Plain Qt Core
// code with no Qt Widgets dependency.

#include "collab/collab_types.h"

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>

#include <memory>

// Launches and supervises a local SeleneWatchServer child process (and
// optional user-installed cloudflared quick tunnel), guaranteeing clean
// shutdown of only the processes it started.
class CollabServerProcess : public QObject
{
    Q_OBJECT
public:
    explicit CollabServerProcess(QObject* parent = nullptr);
    ~CollabServerProcess() override;

    // Locates SeleneWatchServer.exe beside the application binary (or explicit override).
    [[nodiscard]] static QString findServerExecutable();
    // Why the server cannot use this address and port of the PC, in words for
    // the host. Empty when it can.
    [[nodiscard]] static QString whyNotAvailable(const QString& address, quint16 port);

    void setExecutableOverride(const QString& path) { exeOverride_ = path; }
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] QString localUrl() const { return localUrl_; }
    [[nodiscard]] QString serverVersion() const { return version_; }

    // Starts SeleneWatchServer with -listen, -db, optional -audit-log, and -shutdown-on-stdin-eof.
    bool start(const QString& listenAddr = QStringLiteral("127.0.0.1:8787"),
        const QString& dbPath = QStringLiteral(":memory:"),
        int pollTimeoutSec = 25,
        const QString& auditLogPath = {});
    void stop(bool emitStopped = true);

signals:
    void started(const QString& url, const QString& version);
    void stopped(int exitCode);
    void failed(const QString& error);
    void logLine(const QString& line);

private:
    void onServerStdout();
    void onServerStderr();

    QString exeOverride_;
    std::unique_ptr<QProcess> proc_;
    QByteArray stdoutBuf_;
    bool readyEmitted_{false};
    QString localUrl_;
    QString version_;
    QString lastError_; // What the server wrote last to its error output.
};

// Launches, tracks, and commands a local fleet of SeleneWatchTestNode.exe
// processes speaking real HTTP /v1 against a collaboration server for UI and
// protocol testing.
class CollabTestFleet : public QObject
{
    Q_OBJECT
public:
    explicit CollabTestFleet(QObject* parent = nullptr);
    ~CollabTestFleet() override;

    // Locates SeleneWatchTestNode.exe beside the application binary.
    [[nodiscard]] static QString findTestNodeExecutable();
    void setExecutableOverride(const QString& path) { exeOverride_ = path; }

    // Spawns one local test node and returns its unique nodeId (empty on failure).
    QString spawnNode(const CollabTestNodeConfig& config);
    // Stops one node cleanly via stdin EOF + bounded wait.
    void stopNode(const QString& nodeId);
    // Stops all managed test nodes cleanly.
    void stopAll(bool emitChanged = true);

    // Coordinated test commands written as JSON lines to test-node stdin.
    void triggerSkyFlash(double latDeg, double lonDeg, double fluxSigma,
        const QString& siteFilter = {}, bool immediate = false, bool failSolve = false);
    void setNodeNetworkPaused(const QString& nodeId, bool paused);
    void setAllRandomEnabled(bool enabled);

    [[nodiscard]] QList<CollabTestNodeStatus> nodes() const;
    [[nodiscard]] int runningCount() const;

signals:
    void nodesChanged();
    void nodeEvent(const QString& nickname, const QString& eventType, const QString& note);
    void errorOccurred(const QString& error);

private:
    struct Entry
    {
        CollabTestNodeStatus status;
        std::unique_ptr<QProcess> proc;
        QByteArray stdoutBuf;
    };

    void sendJsonCommandToAll(const QJsonObject& cmd);
    void sendJsonCommand(Entry& entry, const QJsonObject& cmd);
    void handleNodeStdout(const QString& nodeId);
    Entry* findEntry(const QString& nodeId);

    QString exeOverride_;
    int nextId_{1};
    std::vector<std::unique_ptr<Entry>> entries_;
};
