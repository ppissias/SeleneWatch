#include "collab/collab_process.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>

#include <algorithm>

namespace {

QString findSiblingExe(const QString& baseName)
{
#ifdef Q_OS_WIN
    const QString exeName = baseName + QStringLiteral(".exe");
#else
    const QString exeName = baseName;
#endif
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty())
    {
        const QString direct = QDir(appDir).filePath(exeName);
        if (QFileInfo::exists(direct)) return direct;
    }
    const QString cwd = QDir::current().filePath(exeName);
    if (QFileInfo::exists(cwd)) return cwd;
    return {};
}

void shutdownProcessCleanly(QProcess* proc)
{
    if (!proc) return;
    if (proc->state() == QProcess::NotRunning) return;
    proc->closeWriteChannel();
    if (!proc->waitForFinished(1500))
    {
        proc->terminate();
        if (!proc->waitForFinished(800))
        {
            proc->kill();
            proc->waitForFinished(1000);
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// CollabServerProcess
// ---------------------------------------------------------------------------

CollabServerProcess::CollabServerProcess(QObject* parent)
    : QObject(parent)
{}

CollabServerProcess::~CollabServerProcess()
{
    stopQuickTunnel();
    stop(false);
}

QString CollabServerProcess::findServerExecutable()
{
    return findSiblingExe(QStringLiteral("SeleneWatchServer"));
}

QString CollabServerProcess::findCloudflaredExecutable()
{
    return QStandardPaths::findExecutable(QStringLiteral("cloudflared"));
}

bool CollabServerProcess::isRunning() const
{
    return proc_ && proc_->state() != QProcess::NotRunning;
}

bool CollabServerProcess::isTunnelRunning() const
{
    return tunnelProc_ && tunnelProc_->state() != QProcess::NotRunning;
}

bool CollabServerProcess::start(const QString& listenAddr, const QString& dbPath, int pollTimeoutSec,
    const QString& auditLogPath)
{
    stop();
    const QString exe = exeOverride_.isEmpty() ? findServerExecutable() : exeOverride_;
    if (exe.isEmpty() || !QFileInfo::exists(exe))
    {
        emit failed(QStringLiteral("SeleneWatchServer executable not found beside SeleneWatch."));
        return false;
    }

    proc_ = std::make_unique<QProcess>(this);
    stdoutBuf_.clear();
    readyEmitted_ = false;
    localUrl_.clear();
    version_.clear();

    QStringList args{
        QStringLiteral("-listen"), listenAddr.trimmed().isEmpty() ? QStringLiteral("127.0.0.1:8787") : listenAddr.trimmed(),
        QStringLiteral("-db"), dbPath.trimmed().isEmpty() ? QStringLiteral(":memory:") : dbPath.trimmed(),
        QStringLiteral("-poll-timeout"), QStringLiteral("%1s").arg(std::clamp(pollTimeoutSec, 2, 60)),
        QStringLiteral("-shutdown-on-stdin-eof"),
    };
    if (!auditLogPath.trimmed().isEmpty())
    {
        args << QStringLiteral("-audit-log") << auditLogPath.trimmed();
    }

    connect(proc_.get(), &QProcess::readyReadStandardOutput, this, &CollabServerProcess::onServerStdout);
    connect(proc_.get(), &QProcess::readyReadStandardError, this, &CollabServerProcess::onServerStderr);
    connect(proc_.get(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!readyEmitted_ && proc_)
            emit failed(QStringLiteral("Failed to start SeleneWatchServer: ") + proc_->errorString());
    });
    connect(proc_.get(), qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int exitCode, QProcess::ExitStatus) {
            const bool wasReady = readyEmitted_;
            readyEmitted_ = false;
            localUrl_.clear();
            stopQuickTunnel();
            if (!wasReady)
                emit failed(QStringLiteral("SeleneWatchServer exited before becoming ready (code %1)").arg(exitCode));
            emit stopped(exitCode);
        });

    proc_->start(exe, args);
    if (!proc_->waitForStarted(3000))
    {
        const QString err = proc_->errorString();
        proc_.reset();
        emit failed(QStringLiteral("Could not launch SeleneWatchServer: ") + err);
        return false;
    }
    return true;
}

void CollabServerProcess::stop(bool emitStopped)
{
    stopQuickTunnel();
    if (!proc_) return;
    proc_->disconnect(this);
    shutdownProcessCleanly(proc_.get());
    proc_.reset();
    readyEmitted_ = false;
    localUrl_.clear();
    version_.clear();
    if (emitStopped) emit stopped(0);
}

void CollabServerProcess::onServerStdout()
{
    if (!proc_) return;
    stdoutBuf_.append(proc_->readAllStandardOutput());
    while (true)
    {
        const int nl = stdoutBuf_.indexOf('\n');
        if (nl < 0) break;
        const QByteArray line = stdoutBuf_.left(nl).trimmed();
        stdoutBuf_.remove(0, nl + 1);
        if (line.isEmpty()) continue;

        emit logLine(QString::fromUtf8(line));
        if (!readyEmitted_)
        {
            const QJsonDocument doc = QJsonDocument::fromJson(line);
            if (doc.isObject() && doc.object().value(QStringLiteral("ready")).toBool())
            {
                readyEmitted_ = true;
                localUrl_ = doc.object().value(QStringLiteral("url")).toString();
                version_ = doc.object().value(QStringLiteral("version")).toString();
                emit started(localUrl_, version_);
            }
        }
    }
}

void CollabServerProcess::onServerStderr()
{
    if (!proc_) return;
    const QString text = QString::fromUtf8(proc_->readAllStandardError()).trimmed();
    if (!text.isEmpty()) emit logLine(text);
}

bool CollabServerProcess::startQuickTunnel(const QString& cloudflaredPath)
{
    stopQuickTunnel();
    if (localUrl_.isEmpty())
    {
        emit tunnelStopped(QStringLiteral("Start the local collaboration server before starting a tunnel."));
        return false;
    }
    const QString exe = cloudflaredPath.trimmed().isEmpty() ? findCloudflaredExecutable() : cloudflaredPath.trimmed();
    if (exe.isEmpty() || !QFileInfo::exists(exe))
    {
        emit tunnelStopped(QStringLiteral("cloudflared was not found on PATH."));
        return false;
    }

    tunnelProc_ = std::make_unique<QProcess>(this);
    tunnelProc_->setProcessChannelMode(QProcess::MergedChannels);
    tunnelUrl_.clear();
    connect(tunnelProc_.get(), &QProcess::readyReadStandardOutput, this, &CollabServerProcess::onTunnelOutput);
    connect(tunnelProc_.get(), qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus) {
            tunnelUrl_.clear();
            emit tunnelStopped(QStringLiteral("Quick tunnel stopped (code %1)").arg(code));
        });

    tunnelProc_->start(exe, {QStringLiteral("tunnel"), QStringLiteral("--url"), localUrl_, QStringLiteral("--no-autoupdate")});
    if (!tunnelProc_->waitForStarted(3000))
    {
        const QString err = tunnelProc_->errorString();
        tunnelProc_.reset();
        emit tunnelStopped(QStringLiteral("Could not start cloudflared: ") + err);
        return false;
    }
    return true;
}

void CollabServerProcess::stopQuickTunnel()
{
    if (!tunnelProc_) return;
    tunnelProc_->disconnect(this);
    shutdownProcessCleanly(tunnelProc_.get());
    tunnelProc_.reset();
    tunnelUrl_.clear();
}

void CollabServerProcess::onTunnelOutput()
{
    if (!tunnelProc_) return;
    const QString text = QString::fromUtf8(tunnelProc_->readAllStandardOutput());
    static const QRegularExpression kTryCloudflare(QStringLiteral(R"(https://[A-Za-z0-9\-]+\.trycloudflare\.com)"));
    const QRegularExpressionMatch m = kTryCloudflare.match(text);
    if (m.hasMatch() && tunnelUrl_.isEmpty())
    {
        tunnelUrl_ = m.captured(0);
        emit tunnelUrlReady(tunnelUrl_);
    }
}

// ---------------------------------------------------------------------------
// CollabTestFleet
// ---------------------------------------------------------------------------

CollabTestFleet::CollabTestFleet(QObject* parent)
    : QObject(parent)
{}

CollabTestFleet::~CollabTestFleet()
{
    stopAll(false);
}

QString CollabTestFleet::findTestNodeExecutable()
{
    return findSiblingExe(QStringLiteral("SeleneWatchTestNode"));
}

QString CollabTestFleet::spawnNode(const CollabTestNodeConfig& config)
{
    const QString exe = exeOverride_.isEmpty() ? findTestNodeExecutable() : exeOverride_;
    if (exe.isEmpty() || !QFileInfo::exists(exe))
    {
        emit errorOccurred(QStringLiteral("SeleneWatchTestNode executable not found beside SeleneWatch."));
        return {};
    }

    auto entry = std::make_unique<Entry>();
    const QString nodeId = QStringLiteral("tn-%1").arg(nextId_++);
    entry->status.nodeId = nodeId;
    entry->status.nickname = config.nickname.trimmed().isEmpty() ? nodeId : config.nickname.trimmed();
    entry->status.siteGroup = config.siteGroup.trimmed().isEmpty() ? QStringLiteral("sim-site") : config.siteGroup.trimmed();
    entry->status.role = config.role;
    entry->status.apertureMm = std::max(50, config.apertureMm);
    entry->status.randomEnabled = config.randomRateSec > 0.0;
    entry->status.running = true;
    entry->status.connState = QStringLiteral("STARTING");
    entry->status.obsState = (config.role == CollabRole::Follow)
        ? QStringLiteral("FOLLOWING") : QStringLiteral("IDLE_MONITORING");

    QStringList args{
        QStringLiteral("-server"), config.serverUrl,
        QStringLiteral("-name"), entry->status.nickname,
        QStringLiteral("-site"), entry->status.siteGroup,
        QStringLiteral("-role"), collabRoleToString(config.role),
        QStringLiteral("-aperture"), QString::number(entry->status.apertureMm),
        QStringLiteral("-exposure-ms"), QString::number(config.exposureMs, 'f', 1),
        QStringLiteral("-time-basis"), config.timeBasis,
        QStringLiteral("-latency-ms"), QString::number(config.latencyMs),
        QStringLiteral("-solve-min-ms"), QString::number(config.solveMinMs),
        QStringLiteral("-solve-max-ms"), QString::number(config.solveMaxMs),
        QStringLiteral("-random-sec"), QString::number(config.randomRateSec, 'f', 1),
    };
    if (!config.inviteCode.isEmpty())
        args << QStringLiteral("-invite") << config.inviteCode;
    if (!config.stationToken.isEmpty())
        args << QStringLiteral("-token") << config.stationToken;
    if (!config.stationId.isEmpty())
        args << QStringLiteral("-station-id") << config.stationId;
    if (config.seed != 0)
        args << QStringLiteral("-seed") << QString::number(config.seed);

    entry->proc = std::make_unique<QProcess>(this);
    QProcess* rawProc = entry->proc.get();
    connect(rawProc, &QProcess::readyReadStandardOutput, this, [this, nodeId] { handleNodeStdout(nodeId); });
    connect(rawProc, &QProcess::readyReadStandardError, this, [this, nodeId] {
        Entry* e = findEntry(nodeId);
        if (!e || !e->proc) return;
        const QString err = QString::fromUtf8(e->proc->readAllStandardError()).trimmed();
        if (!err.isEmpty())
        {
            e->status.lastNote = err;
            emit nodesChanged();
        }
    });
    connect(rawProc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, nodeId](int code, QProcess::ExitStatus) {
            Entry* e = findEntry(nodeId);
            if (!e) return;
            e->status.running = false;
            if (e->status.connState != QStringLiteral("REVOKED"))
                e->status.connState = QStringLiteral("STOPPED (%1)").arg(code);
            emit nodesChanged();
        });

    rawProc->start(exe, args);
    if (!rawProc->waitForStarted(3000))
    {
        emit errorOccurred(QStringLiteral("Could not launch test node %1: %2")
            .arg(entry->status.nickname, rawProc->errorString()));
        return {};
    }

    entries_.push_back(std::move(entry));
    emit nodesChanged();
    return nodeId;
}

void CollabTestFleet::stopNode(const QString& nodeId)
{
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
    {
        if ((*it)->status.nodeId == nodeId)
        {
            if ((*it)->proc)
            {
                (*it)->proc->disconnect(this);
                shutdownProcessCleanly((*it)->proc.get());
            }
            entries_.erase(it);
            emit nodesChanged();
            return;
        }
    }
}

void CollabTestFleet::stopAll(bool emitChanged)
{
    for (auto& e : entries_)
    {
        if (e->proc)
        {
            e->proc->disconnect(this);
            if (e->proc->state() != QProcess::NotRunning)
                e->proc->closeWriteChannel();
        }
    }
    for (auto& e : entries_)
    {
        if (e->proc) shutdownProcessCleanly(e->proc.get());
    }
    entries_.clear();
    if (emitChanged) emit nodesChanged();
}

void CollabTestFleet::triggerSkyFlash(double latDeg, double lonDeg, double fluxSigma,
    const QString& siteFilter, bool immediate, bool failSolve)
{
    QJsonObject cmd{
        {QStringLiteral("cmd"), QStringLiteral("sky_flash")},
        {QStringLiteral("lat_deg"), latDeg},
        {QStringLiteral("lon_deg"), lonDeg},
        {QStringLiteral("flux_sigma"), fluxSigma},
        {QStringLiteral("immediate"), immediate},
        {QStringLiteral("fail_solve"), failSolve},
    };
    if (!siteFilter.trimmed().isEmpty())
        cmd.insert(QStringLiteral("site_filter"), siteFilter.trimmed());
    sendJsonCommandToAll(cmd);
}

void CollabTestFleet::setNodeNetworkPaused(const QString& nodeId, bool paused)
{
    Entry* e = findEntry(nodeId);
    if (!e) return;
    e->status.netPaused = paused;
    sendJsonCommand(*e, QJsonObject{{QStringLiteral("cmd"),
        paused ? QStringLiteral("pause_network") : QStringLiteral("resume_network")}});
    emit nodesChanged();
}

void CollabTestFleet::setAllRandomEnabled(bool enabled)
{
    for (auto& e : entries_)
    {
        e->status.randomEnabled = enabled;
        sendJsonCommand(*e, QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("random_mode")},
            {QStringLiteral("random_enable"), enabled},
        });
    }
    emit nodesChanged();
}

QList<CollabTestNodeStatus> CollabTestFleet::nodes() const
{
    QList<CollabTestNodeStatus> out;
    out.reserve(static_cast<int>(entries_.size()));
    for (const auto& e : entries_) out.append(e->status);
    return out;
}

int CollabTestFleet::runningCount() const
{
    int n = 0;
    for (const auto& e : entries_)
        if (e->status.running) ++n;
    return n;
}

void CollabTestFleet::sendJsonCommandToAll(const QJsonObject& cmd)
{
    for (auto& e : entries_)
    {
        if (e->status.running) sendJsonCommand(*e, cmd);
    }
}

void CollabTestFleet::sendJsonCommand(Entry& entry, const QJsonObject& cmd)
{
    if (!entry.proc || entry.proc->state() != QProcess::Running) return;
    QByteArray line = QJsonDocument(cmd).toJson(QJsonDocument::Compact);
    line.append('\n');
    entry.proc->write(line);
}

void CollabTestFleet::handleNodeStdout(const QString& nodeId)
{
    Entry* e = findEntry(nodeId);
    if (!e || !e->proc) return;
    e->stdoutBuf.append(e->proc->readAllStandardOutput());
    bool changed = false;
    while (true)
    {
        const int nl = e->stdoutBuf.indexOf('\n');
        if (nl < 0) break;
        const QByteArray line = e->stdoutBuf.left(nl).trimmed();
        e->stdoutBuf.remove(0, nl + 1);
        if (line.isEmpty()) continue;

        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) continue;
        const QJsonObject o = doc.object();
        e->status.stationId = o.value(QStringLiteral("station_id")).toString(e->status.stationId);
        e->status.connState = o.value(QStringLiteral("conn_state")).toString(e->status.connState);
        e->status.obsState = o.value(QStringLiteral("obs_state")).toString(e->status.obsState);
        e->status.netPaused = o.value(QStringLiteral("net_paused")).toBool(e->status.netPaused);
        e->status.cursor = static_cast<qint64>(o.value(QStringLiteral("cursor")).toDouble(e->status.cursor));
        e->status.holds = o.value(QStringLiteral("holds")).toInt(e->status.holds);
        e->status.reportsSent = o.value(QStringLiteral("reports_sent")).toInt(e->status.reportsSent);
        e->status.checksSent = o.value(QStringLiteral("checks_sent")).toInt(e->status.checksSent);
        e->status.noticesSent = o.value(QStringLiteral("notices_sent")).toInt(e->status.noticesSent);
        e->status.pendingSolve = o.value(QStringLiteral("pending_solve")).toInt(e->status.pendingSolve);
        e->status.lastNote = o.value(QStringLiteral("note")).toString(e->status.lastNote);
        changed = true;

        const QString ev = o.value(QStringLiteral("event")).toString();
        if (!ev.isEmpty())
            emit nodeEvent(e->status.nickname, ev, e->status.lastNote);
    }
    if (changed) emit nodesChanged();
}

CollabTestFleet::Entry* CollabTestFleet::findEntry(const QString& nodeId)
{
    for (auto& e : entries_)
        if (e->status.nodeId == nodeId) return e.get();
    return nullptr;
}
