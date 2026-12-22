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
    // Locates optional user-installed cloudflared binary on PATH.
    [[nodiscard]] static QString findCloudflaredExecutable();

    void setExecutableOverride(const QString& path) { exeOverride_ = path; }
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] QString localUrl() const { return localUrl_; }
    [[nodiscard]] QString serverVersion() const { return version_; }
    [[nodiscard]] bool isTunnelRunning() const;
    [[nodiscard]] QString publicTunnelUrl() const { return tunnelUrl_; }

    // Starts SeleneWatchServer with -listen, -db, optional -audit-log, and -shutdown-on-stdin-eof.
    bool start(const QString& listenAddr = QStringLiteral("127.0.0.1:8787"),
        const QString& dbPath = QStringLiteral(":memory:"),
        int pollTimeoutSec = 25,
        const QString& auditLogPath = {});
    void stop(bool emitStopped = true);

    // Optional external cloudflared quick tunnel forwarding the running local URL.
    bool startQuickTunnel(const QString& cloudflaredPath = {});
    void stopQuickTunnel();

signals:
    void started(const QString& url, const QString& version);
    void stopped(int exitCode);
    void failed(const QString& error);
    void logLine(const QString& line);
    void tunnelUrlReady(const QString& publicUrl);
    void tunnelStopped(const QString& note);

private:
    void onServerStdout();
    void onServerStderr();
    void onTunnelOutput();

    QString exeOverride_;
    std::unique_ptr<QProcess> proc_;
    QByteArray stdoutBuf_;
    bool readyEmitted_{false};
    QString localUrl_;
    QString version_;

    std::unique_ptr<QProcess> tunnelProc_;
    QString tunnelUrl_;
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
