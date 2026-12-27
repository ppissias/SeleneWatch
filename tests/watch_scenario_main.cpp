#include "collab/collab_client.h"
#include "collab/collab_process.h"
#include "tests/bad_line.h"
#include "tests/watch_scenario_checks.h"
#include "tests/watch_scenario_recording.h"
#include "tests/watch_scenario_sky.h"
#include "tests/watch_scenario_station.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QTimer>

#include <cstdio>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <vector>

// Feature-97: plays a short group watch with several stations, each the real
// program in a process of its own, against the real server.
//
//   SeleneWatchScenario three OUTPUT    the watch with three stations
//   SeleneWatchScenario seven OUTPUT    a normal night with seven stations
//   SeleneWatchScenario wrong OUTPUT    a night on which much goes wrong
//   SeleneWatchScenario real OUTPUT     two telescopes with recordings of the
//                                       real Moon, when they are on this PC
//   SeleneWatchScenario camera OUTPUT   measures from which brightness a
//                                       flash is detected, or found when told
//   SeleneWatchScenario check RUN       examines the files of a run again
//
// The result: 0 passed, 1 failed, 2 not valid (this PC was too busy, or a
// station was not ready in time), 3 wrong use, 4 the recordings are not here.

namespace {

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QString iso(qint64 utcMs) { return QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::UTC).toString("yyyy-MM-ddTHH:mm:ss.zzzZ"); }

void print(const QString& text)
{
    std::fputs((QTime::currentTime().toString("HH:mm:ss ") + text + '\n').toUtf8().constData(), stdout);
    std::fflush(stdout);
}

bool waitFor(const std::function<bool()>& done, int limitMs)
{
    QElapsedTimer clock;
    clock.start();
    while (!done())
    {
        if (clock.elapsed() > limitMs) return false;
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

// The runner's side of one station process.
struct StationProcess
{
    ScenarioTelescope telescope;
    QString folder;
    std::unique_ptr<QProcess> process{std::make_unique<QProcess>()};
    QMap<QString, bool> states;
    QMap<QString, QString> texts; // The last one of each event.
    QStringList problems;
    QString reportPath;
    bool finished{false};

    bool start(const ScenarioTelescope& t, const QString& parent)
    {
        telescope = t;
        folder = parent + '/' + t.name;
        if (!QDir().mkpath(folder)) return false;
        QFile file(folder + "/station.json");
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write(QJsonDocument(t.toJson()).toJson());
        file.close();
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        environment.insert("SELENEWATCH_SETTINGS_NAME", "WatchScenario");
        process->setProcessEnvironment(environment);
        process->setStandardErrorFile(folder + "/station.log", QIODevice::Append);
        QObject::connect(process.get(), &QProcess::readyReadStandardOutput, process.get(), [this] { read(); });
        process->start(QCoreApplication::applicationFilePath(), {"--station", folder});
        return process->waitForStarted(10000);
    }
    // As a crash or a power cut ends it.
    void kill()
    {
        process->kill();
        process->waitForFinished(5000);
    }
    bool startAgain()
    {
        process = std::make_unique<QProcess>();
        states.clear();
        texts.clear();
        return start(telescope, QFileInfo(folder).absolutePath());
    }
    void send(const QJsonObject& command) { process->write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n'); }
    ~StationProcess()
    {
        if (process->state() == QProcess::NotRunning) return;
        process->closeWriteChannel(); // Ends it.
        if (!process->waitForFinished(3000)) process->kill();
        process->waitForFinished(3000);
    }

private:
    void read()
    {
        while (process->canReadLine())
        {
            const auto line = QJsonDocument::fromJson(process->readLine()).object();
            const QString event = line["event"].toString(), text = line["text"].toString();
            if (event.isEmpty()) continue;
            if (line.contains("on")) states[event] = line["on"].toBool();
            else states[event] = true;
            texts[event] = text;
            if (event == "problem") problems.append(text);
            if (event == "report") reportPath = text;
            print(telescope.name + ": " + event + (line.contains("on") && !line["on"].toBool() ? " no longer" : "")
                + (text.isEmpty() || event == "invite" ? QString{} : " — " + text));
        }
    }
};

struct Group
{
    CollabServerProcess server;
    CollabClient host;
    QStringList invites;

    bool open(const QString& folder)
    {
        server.setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
        if (!server.start("127.0.0.1:0", ":memory:", 25, folder + "/server_audit.jsonl")) return false;
        if (!waitFor([this] { return !server.localUrl().isEmpty(); }, 10000)) return false;
        host.createGroup(server.localUrl(), "TEST scenario", iso(nowMs() + 3600'000));
        return waitFor([this] { return host.isLive(); }, 10000);
    }
    QString invite(const QString& name)
    {
        QString code;
        bool answered = false;
        host.createInvite(30, name, [&](bool ok, const CollabInviteResult& result, const QString&) {
            answered = true;
            if (ok) code = result.inviteCode;
        });
        waitFor([&] { return answered; }, 12000);
        if (!code.isEmpty()) invites.append(code);
        return code;
    }
    bool approveUntil(const std::function<bool()>& done, int limitMs)
    {
        QTimer ask;
        QObject::connect(&ask, &QTimer::timeout, &host, [this] { host.refreshPendingJoins(); });
        const auto approve = QObject::connect(&host, &CollabClient::pendingJoinsUpdated, &host, [this](const auto& joins) {
            for (const auto& join : joins) host.approveJoin(join.joinId, true);
        });
        ask.start(500);
        const bool ok = waitFor(done, limitMs);
        QObject::disconnect(approve);
        return ok;
    }
    QJsonObject exportAll()
    {
        QJsonObject result;
        bool answered = false;
        host.fetchHostExport([&](bool, const QJsonObject& json, const QString&) { result = json; answered = true; });
        waitFor([&] { return answered; }, 15000);
        return result;
    }
    ~Group()
    {
        host.disconnectSession();
        server.stop();
    }
};

struct Run
{
    explicit Run(QString where) : folder(std::move(where)) {}
    const QString folder;
    Group group;
    std::vector<std::unique_ptr<StationProcess>> stations;
    StationProcess* host{nullptr}; // Hosts with its window instead of the group above.
    std::map<QString, BadLine> lines; // Of the stations whose connection fails.
    qint64 startedMs{0}; // When the stations were last told to start their cameras or recordings.
    QProcess visitor; // The small test node of the server, which only follows.

    [[nodiscard]] bool all(const std::function<bool(StationProcess&)>& test)
    {
        return std::all_of(stations.begin(), stations.end(), [&](const auto& s) { return test(*s); });
    }

    [[nodiscard]] StationProcess* station(const QString& name)
    {
        for (auto& s : stations) if (s->telescope.name == name) return s.get();
        return nullptr;
    }
    [[nodiscard]] QString serverUrl() const { return host ? host->texts["hosting"] : group.server.localUrl(); }
    QString invite(const QString& name)
    {
        if (!host) return group.invite(name);
        host->texts.remove("invite");
        host->send({{"cmd", "invite"}, {"name", name}});
        waitFor([&] { return host->texts.contains("invite"); }, 12000);
        const QString code = host->texts.value("invite");
        if (!code.isEmpty()) group.invites.append(code);
        return code;
    }

    bool inviteVisitor()
    {
        visitor.setStandardErrorFile(folder + "/visitor.log");
        visitor.setStandardOutputFile(folder + "/visitor.jsonl");
        visitor.start(QStringLiteral(SELENEWATCH_TESTNODE_EXE), {"-server", group.server.localUrl(), "-invite", group.invite("Visitor"),
            "-name", "Visitor", "-site", "rhodes", "-role", "follow"});
        return group.approveUntil([&] {
            const auto& roster = group.host.snapshot().roster;
            return std::any_of(roster.begin(), roster.end(), [](const auto& m) { return m.nickname == "Visitor"; });
        }, 15000);
    }

    // They join, monitor and, if they should, lock their coordinates.
    bool bringIn(const QList<StationProcess*>& some)
    {
        const auto each = [&](const std::function<bool(StationProcess&)>& test, int limitMs) {
            return waitFor([&] { return std::all_of(some.begin(), some.end(), [&](auto* s) { return test(*s); }); }, limitMs);
        };
        for (auto* s : some)
        {
            const auto line = lines.find(s->telescope.name);
            s->send({{"cmd", "join"}, {"url", line != lines.end() ? line->second.url() : serverUrl()}, {"invite", invite(s->telescope.name)}});
        }
        const auto joined = [&] { return each([](auto& s) { return s.states["joined"]; }, 30000); };
        // A window that hosts approves by itself.
        if (host ? !joined() : !group.approveUntil([&] { return std::all_of(some.begin(), some.end(), [](auto* s) { return s->states["joined"]; }); }, 30000))
            return false;
        startedMs = nowMs();
        for (auto* s : some) s->send({{"cmd", "monitor"}});
        if (!each([](auto& s) { return s.states["monitoring"]; }, 20000)) return false;
        for (auto* s : some) if (s->telescope.locksCoordinates) s->send({{"cmd", "lock"}});
        return each([](auto& s) { return !s.telescope.locksCoordinates || s.states["locked"]; }, 90000);
    }

    // hostStation: whose window hosts; empty: this runner does.
    bool prepare(const QList<ScenarioTelescope>& telescopes, const QString& hostStation = {})
    {
        if (hostStation.isEmpty() && !group.open(folder)) { print("The server did not start."); return false; }
        for (const auto& telescope : telescopes)
        {
            stations.push_back(std::make_unique<StationProcess>());
            if (!stations.back()->start(telescope, folder)) { print("A station did not start."); return false; }
        }
        if (!waitFor([&] { return all([](auto& s) { return s.states["ready"]; }); }, 40000)) return false;
        if (!hostStation.isEmpty())
        {
            host = station(hostStation);
            host->send({{"cmd", "host"}});
            if (!waitFor([&] { return host->texts.contains("hosting"); }, 20000)) { print("The window did not host."); return false; }
        }
        for (auto& [name, line] : lines)
            if (!line.open(serverUrl())) { print("The line that fails could not be opened."); return false; }
        QList<StationProcess*> everyone;
        for (auto& s : stations) everyone.append(s.get());
        return bringIn(everyone);
    }
    void show(const QList<ScenarioFlash>& flashes)
    {
        QJsonArray list;
        for (const auto& flash : flashes) list.append(flash.toJson());
        sky = {{"cmd", "flashes"}, {"flashes", list}};
        for (auto& s : stations) s->send(sky);
    }
    // A window that hosts uses Stop Server, without Close Group before it.
    void closeGroup()
    {
        if (host) host->send({{"cmd", "stop_server"}});
        else group.host.closeGroup([](bool, const QString&) {});
    }

    // What the program left when it was killed must be gone when it runs again.
    void restart(StationProcess& station, qint64 readyByMs, QList<CheckedFact>& facts)
    {
        station.kill();
        const QString name = station.telescope.name;
        const auto copies = [&] {
            const QDir cache(station.folder + "/output/collab_cache");
            return cache.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        };
        const QStringList left = copies();
        print(QString("%1 is killed. It leaves %2 temporary copies.").arg(name).arg(left.size()));
        if (!station.startAgain() || !waitFor([&] { return station.states["ready"]; }, 40000)) { print(name + " did not start again."); return; }
        facts.append({waitFor([&] { return copies().isEmpty(); }, 5000), name, {},
            "The copies left by the killed program are deleted at the next start", copies().join(", ")});
        station.send(sky);
        if (!bringIn({&station}) || nowMs() > readyByMs) late.append(name + " was not ready again in time");
    }

    void plan(const ScenarioPlan& plan, QList<CheckedFact>& facts)
    {
        using enum PlannedTrouble::Kind;
        const auto at = [this](qint64 utcMs, std::function<void()> action) {
            QTimer::singleShot(static_cast<int>(utcMs - nowMs()), &visitor, std::move(action));
        };
        const auto lineBecomes = [this](const QString& name, BadLine::State state, const char* text) {
            print(name + ": " + text);
            if (!lines[name].setState(state)) late.append("The line could not be opened again");
        };
        for (const PlannedTrouble& t : plan.troubles)
        {
            StationProcess* s = station(t.station);
            switch (t.kind)
            {
            case SilentLine: at(t.fromUtcMs, [=] { lineBecomes(t.station, BadLine::State::Silent, "its line is silent"); }); break;
            case CutLine: at(t.fromUtcMs, [=] { lineBecomes(t.station, BadLine::State::Cut, "its line is cut"); }); break;
            case Killed: at(t.fromUtcMs, [this, s, t, &facts] { restart(*s, t.toUtcMs, facts); }); break;
            case Paused:
                at(t.fromUtcMs, [s] { s->send({{"cmd", "pause"}}); });
                at(t.fromUtcMs + 15000, [s] { s->send({{"cmd", "resume"}}); });
                at(t.toUtcMs, [this, s] { if (!s->states["locked"]) late.append(s->telescope.name + " was not locked again in time"); });
                break;
            case Removed: at(t.fromUtcMs, [this, s] { host->send({{"cmd", "remove"}, {"name", s->telescope.name}}); }); break;
            }
            if (t.kind == SilentLine || t.kind == CutLine) at(t.toUtcMs, [=] { lineBecomes(t.station, BadLine::State::Good, "its line works again"); });
        }
    }

    QJsonObject sky;
    QStringList late; // Reasons why the run is not valid.
    // Ends the watch as a host does, and then every station.
    bool end()
    {
        closeGroup();
        const bool reports = waitFor([&] { return all([](auto& s) { return !s.reportPath.isEmpty(); }); }, 75000);
        QFile file(folder + "/group_export.json");
        QJsonObject exported;
        if (!host) exported = group.exportAll();
        else
        {
            // The server has stopped. The window has written what it asked before.
            waitFor([&] { return host->texts.contains("host_report"); }, 20000);
            QFile summary(QFileInfo(host->texts.value("host_report")).absolutePath() + "/group_summary.json");
            if (summary.open(QIODevice::ReadOnly)) exported = QJsonDocument::fromJson(summary.readAll()).object()["server_export"].toObject();
        }
        if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(exported).toJson());
        if (visitor.state() != QProcess::NotRunning)
        {
            visitor.write("{\"cmd\":\"quit\"}\n");
            visitor.waitForFinished(5000);
        }
        for (auto& s : stations) s->send({{"cmd", "finish"}});
        const bool finished = waitFor([&] { return all([](auto& s) { return s.states["finished"] && s.process->state() == QProcess::NotRunning; }); }, 60000);
        return reports && finished;
    }
};

// Step 1. Does the drawn Moon lock to the right place, and from which
// brightness is a flash detected, or found when a partner reports it? The
// partner is the runner, who knows where the flashes are.
int measureCamera(const QString& folder)
{
    const QList<ScenarioTelescope> telescopes{
        {.name = "A", .site = "a", .moonRadiusPx = 420, .rotationDeg = 8, .centreX = 360, .centreY = 230, .faintSearch = false, .seed = 11},
        {.name = "B", .site = "b", .moonRadiusPx = 370, .rotationDeg = -20, .centreX = 330, .centreY = 260, .faintSearch = false, .seed = 12},
        {.name = "C", .site = "c", .moonRadiusPx = 300, .rotationDeg = 0, .centreX = 310, .centreY = 240, .faintSearch = false, .seed = 13},
    };
    Run run(folder);
    if (!run.prepare(telescopes)) { print("NOT VALID: the stations were not ready."); return 2; }

    // The partner sees every flash.
    CollabClient partner;
    partner.requestJoin(run.group.server.localUrl(), run.group.invite("partner"), "Partner", "p", CollabRole::Compare, 200);
    if (!run.group.approveUntil([&] { return partner.isLive(); }, 15000)) return 2;

    const double strengths[] = {1, 2, 3, 5, 7, 8, 9, 11, 13, 15, 2, 7, 8, 9, 13, 18, 2, 7, 9};
    const std::pair<double, double> places[] = {{-20, 10}, {15, -12}, {-5, 25}, {25, 15}};
    QList<ScenarioFlash> flashes;
    const qint64 first = nowMs() + 18000;
    for (const double strength : strengths)
    {
        const auto [lon, lat] = places[flashes.size() % std::size(places)];
        flashes.append({QString("%1-s%2").arg(flashes.size() + 1).arg(strength), first + flashes.size() * 6500, lon, lat, strength, 3});
    }
    run.show(flashes);
    for (const auto& flash : flashes)
        QTimer::singleShot(static_cast<int>(flash.utcMs + 1500 - nowMs()), &partner, [&partner, flash] {
            CollabReport report;
            report.observationId = flash.id;
            report.captureUtc = iso(flash.utcMs);
            report.exposureMs = 33;
            report.durationMs = 99;
            report.frameCount = 3;
            report.latitudeDeg = flash.latDeg;
            report.longitudeDeg = flash.lonDeg;
            report.positionErrorKm = 15;
            report.peakSigma = 10;
            partner.postReport(report);
        });
    waitFor([&] { return nowMs() > flashes.last().utcMs + 12000; }, 200000);
    partner.disconnectSession();
    if (!run.end()) print("The stations did not end properly.");
    return 0;
}

// The runs are large. Only the last three are kept.
void removeOldRuns(const QString& parent)
{
    static const QRegularExpression ours("^\\d{8}-\\d{6}$");
    QStringList runs = QDir(parent).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name).filter(ours);
    while (runs.size() > 3)
        if (const QString old = parent + '/' + runs.takeFirst(); QFileInfo::exists(old + "/group_export.json"))
            QDir(old).removeRecursively();
}

int judge(const ScenarioPlan& plan, const QString& folder, const QStringList& secrets, const QList<CheckedFact>& more = {},
    const QStringList& notValid = {})
{
    ScenarioResult result = checkScenario(plan, folder, secrets);
    result.facts += more;
    result.notValid += notValid;
    if (!result.savePage(plan, folder)) print("The result page could not be written.");
    for (const auto& f : result.facts)
        if (!f.ok) print(QString("FAILED  %1 · %2 · %3 — found: %4").arg(f.station.isEmpty() ? "group" : f.station,
            f.flash.isEmpty() ? "whole watch" : "flash " + f.flash, f.what, f.found));
    for (const QString& reason : result.notValid) print("NOT VALID  " + reason);
    print(QString("%1 of %2 checks failed. %3/result.html").arg(result.failed()).arg(result.facts.size()).arg(folder));
    return !result.notValid.isEmpty() ? 2 : result.failed() ? 1 : 0;
}

// The stations are ready. Everything from the first flash to the result.
int playPlan(Run& run, const ScenarioPlan& plan)
{
    QList<ScenarioFlash> flashes;
    for (const auto& planned : plan.flashes) flashes.append(planned.flash);
    run.show(flashes);
    if (!plan.save(run.folder)) { print("The plan could not be saved."); return 3; }
    for (auto& s : run.stations)
        if (s->telescope.name == plan.blipStation)
            QTimer::singleShot(static_cast<int>(plan.blipUtcMs - nowMs()), s->process.get(), [station = s.get()] { station->send({{"cmd", "blip"}}); });
    QList<CheckedFact> more;
    run.plan(plan, more);
    // Without a planned end: the last clip, its solve and the partners' answers.
    const qint64 closeMs = plan.closeUtcMs > 0 ? plan.closeUtcMs : flashes.last().utcMs + 25000;
    waitFor([&] { return nowMs() >= closeMs; }, 1000'000);

    more.append({run.end(), {}, {}, "Every station ends its watch with a report, and its process ends", "one did not"});
    for (const auto& s : run.stations)
    {
        more.append({s->problems.isEmpty(), s->telescope.name, {}, "No window asked a question", s->problems.join("; ")});
        more.append({s->process->exitStatus() == QProcess::NormalExit && s->process->exitCode() == 0, s->telescope.name, {},
            "The program ended normally", QString("exit code %1").arg(s->process->exitCode())});
    }
    return judge(plan, run.folder, run.group.invites, more, run.late);
}

// night makes the plan for a first flash at that time.
int play(const std::function<ScenarioPlan(qint64 first)>& night, bool withVisitor, const QString& folder)
{
    ScenarioPlan plan = night(nowMs());
    if (const QString problem = plan.problem(); !problem.isEmpty()) { print(problem); return 3; }
    Run run(folder);
    for (const auto& trouble : plan.troubles)
        if (trouble.kind == PlannedTrouble::Kind::SilentLine || trouble.kind == PlannedTrouble::Kind::CutLine) run.lines[trouble.station];
    if (!run.prepare(plan.telescopes, plan.hostStation) || (withVisitor && !run.inviteVisitor()))
    {
        print("NOT VALID: the stations were not ready.");
        return 2;
    }

    // The detectors need some seconds to learn the picture.
    return playPlan(run, night(nowMs() + 20000));
}

// Step 2. A bright flash that all three stations detect, and a faint one that
// Crete finds only when told; the position from Volos comes more than ten
// seconds later. Two more are too faint for every detection, and only the faint
// search finds them (Feature-126). The first is at Volos alone, and its clip is
// open when the bright flash comes. The second is at Volos and Patras, which
// confirm each other.
int watchWithThreeStations(const QString& folder)
{
    const QList<ScenarioTelescope> telescopes{
        // Wider than the 1280 px to which frames are reduced for the lunar solve.
        // An ASI120 needs width x height to be a multiple of 1024.
        {.name = "Patras-250", .site = "patras", .apertureMm = 250, .width = 1920, .height = 1088, .moonRadiusPx = 960,
            .rotationDeg = 8, .centreX = 1400, .centreY = 525, .noise = 1.3, .threshold = 22, .seed = 21},
        {.name = "Volos-200", .site = "volos", .apertureMm = 200, .moonRadiusPx = 380, .rotationDeg = -20,
            .centreX = 300, .centreY = 250, .noise = 1.5, .locksCoordinates = false, .threshold = 14, .postSeconds = 12,
            .seed = 22},
        {.name = "Crete-100", .site = "crete", .apertureMm = 100, .moonRadiusPx = 300, .rotationDeg = 0,
            .centreX = 310, .centreY = 240, .noise = 1.5, .threshold = 10, .faintSearch = false, .seed = 23},
    };
    return play([&](qint64 first) -> ScenarioPlan {
        // Places are counted from the middle of the visible side, so that the
        // same telescopes have them in the field at every libration.
        const LunarView middle = telescopes[0].trueView(first);
        const auto at = [&](double lon, double lat) { return std::pair(middle.lon0Deg + lon, middle.lat0Deg + lat); };
        const auto [lonA, latA] = at(-18, 15);
        const auto [lonB, latB] = at(42, -3);
        const auto faint = [&](const char* id, qint64 utcMs, double lon, double lat, const QStringList& hiddenAt, const char* tier) {
            ScenarioFlash flash{QLatin1String(id), utcMs, middle.lon0Deg + lon, middle.lat0Deg + lat, 0, 3, hiddenAt};
            flash.fwhmPx = 5.5;
            // Nine times the noise at Volos, 14 times at Patras. A spot this wide
            // passes K on many pixels at once, so their K is well above that.
            flash.strength = 9 * 5.5 * 5.5 / 9;
            return PlannedFlash{flash, QLatin1String(tier)};
        };
        return {telescopes, {faint("1 faint", first - 2500, 10, -20, {"Patras-250", "Crete-100"}, "checked_negative"),
            {{"2", first, lonA, latA, 100, 3}, "confirmed_multi_site"},
            faint("3 faint", first + 15000, 20, 10, {"Crete-100"}, "confirmed_multi_site"),
            {{"4", first + 36000, lonB, latB, 36, 3}, "faint_recovery"}}};
    }, false, folder);
}

// Step 3. A normal night with seven stations. The numbers of the flashes are
// those of features.md, Feature-97, scenario 1.
int watchWithSevenStations(const QString& folder)
{
    const QList<ScenarioTelescope> telescopes{
        {.name = "Athens-200", .site = "athens", .apertureMm = 200, .moonRadiusPx = 400, .rotationDeg = -5,
            .centreX = 450, .centreY = 240, .noise = 1.5, .seed = 31},
        {.name = "Patras-250", .site = "patras", .apertureMm = 250, .moonRadiusPx = 420, .rotationDeg = 8,
            .centreX = 450, .centreY = 230, .noise = 1.3, .testingTools = true, .seed = 32},
        {.name = "Volos-200", .site = "volos", .apertureMm = 200, .moonRadiusPx = 320, .rotationDeg = -20,
            .centreX = 300, .centreY = 250, .noise = 1.5, .locksCoordinates = false, .postSeconds = 12, .seed = 33},
        {.name = "Crete-100", .site = "crete", .apertureMm = 100, .moonRadiusPx = 300, .rotationDeg = 0,
            .centreX = 310, .centreY = 240, .noise = 1.5, .threshold = 10, .faintSearch = false, .seed = 34},
        // Even with a partner's notice it must not find the faint flashes.
        {.name = "Corfu-30", .site = "corfu", .apertureMm = 30, .moonRadiusPx = 260, .rotationDeg = 3,
            .centreX = 320, .centreY = 240, .noise = 1.5, .seed = 35},
        // The same site, written as another observer might write it.
        {.name = "Athens-B", .site = "Athens ", .apertureMm = 200, .moonRadiusPx = 370, .rotationDeg = 12,
            .centreX = 480, .centreY = 250, .noise = 1.5, .role = "compare", .seed = 36},
    };
    return play([&](qint64 first) {
        const LunarView middle = telescopes[0].trueView(first);
        const auto flash = [&](const char* id, double second, double lon, double lat, double strength, const QStringList& hiddenAt = {}) {
            return ScenarioFlash{QLatin1String(id), first + static_cast<qint64>(second * 1000), middle.lon0Deg + lon, middle.lat0Deg + lat,
                strength, 3, hiddenAt};
        };
        const auto allBut = [&](const QString& name) {
            QStringList others;
            for (const auto& t : telescopes) if (!t.name.startsWith(name)) others.append(t.name);
            return others;
        };
        ScenarioFlash beside = flash("5", 60, 0, 0, 60, allBut("Volos"));
        beside.besideRadii = 1.09;
        beside.besideDeg = -35;
        ScenarioPlan plan{telescopes, {
            {flash("2", 0, -18, 15, 700), "confirmed_multi_site"},
            {flash("3", 20, -30, -10, 36), "confirmed_multi_site"},
            {flash("4", 40, 42, -3, 36), "faint_recovery"},
            // At Volos the false one and the real one after it are in one clip.
            {beside, {}},
            {flash("5b", 62.5, 6, -20, 36), "confirmed_multi_site"},
            {flash("6", 80, -10, -20, 60, allBut("Athens")), "co_located"},
            // Both are in one clip of Volos, which tells the group about each.
            {flash("7a", 100, -25, 20, 36), "confirmed_multi_site"},
            {flash("7b", 102.5, 10, -25, 36), "confirmed_multi_site"},
            {flash("9", 135, -5, 5, 700), "confirmed_multi_site"}}};
        plan.blipStation = "Patras-250";
        plan.blipUtcMs = first + 120000;
        plan.closeUtcMs = first + 137000;
        return plan;
    }, true, folder);
}

// Step 4. Lines fail, a program is killed, Monitoring is stopped for a while,
// a station is removed, and the server stops without Close Group. A window hosts.
int watchWhereMuchGoesWrong(const QString& folder)
{
    const QList<ScenarioTelescope> telescopes{
        {.name = "Athens-200", .site = "athens", .apertureMm = 200, .moonRadiusPx = 400, .rotationDeg = -5,
            .centreX = 450, .centreY = 240, .noise = 1.5, .seed = 41},
        {.name = "Patras-250", .site = "patras", .apertureMm = 250, .moonRadiusPx = 420, .rotationDeg = 8,
            .centreX = 450, .centreY = 230, .noise = 1.3, .seed = 42},
        {.name = "Volos-200", .site = "volos", .apertureMm = 200, .moonRadiusPx = 320, .rotationDeg = -20,
            .centreX = 300, .centreY = 250, .noise = 1.5, .locksCoordinates = false, .seed = 43},
        {.name = "Crete-100", .site = "crete", .apertureMm = 100, .moonRadiusPx = 300, .rotationDeg = 0,
            .centreX = 310, .centreY = 240, .noise = 1.5, .threshold = 10, .seed = 44},
        {.name = "Corfu-45", .site = "corfu", .apertureMm = 45, .moonRadiusPx = 260, .rotationDeg = 3,
            .centreX = 320, .centreY = 240, .noise = 1.5, .threshold = 18, .faintSearch = false, .seed = 45},
        {.name = "Athens-B", .site = "Athens ", .apertureMm = 200, .moonRadiusPx = 370, .rotationDeg = 12,
            .centreX = 480, .centreY = 250, .noise = 1.5, .role = "compare", .seed = 46},
    };
    return play([&](qint64 first) {
        using enum PlannedTrouble::Kind;
        const LunarView middle = telescopes[0].trueView(first);
        const auto at = [&](double second) { return first + static_cast<qint64>(second * 1000); };
        const auto flash = [&](const char* id, double second, double lon, double lat) {
            return PlannedFlash{{QLatin1String(id), at(second), middle.lon0Deg + lon, middle.lat0Deg + lat, 300, 3}, "confirmed_multi_site"};
        };
        ScenarioPlan plan{telescopes, {flash("1", 0, -18, 15), flash("2", 30, -30, -10), flash("3", 55, -5, 5), flash("3b", 57.8, -18, 15),
            flash("4", 90, -25, 20), flash("5", 135, 10, -25), flash("6", 156, -10, -20)}};
        plan.hostStation = "Athens-200";
        plan.troubles = {{SilentLine, "Patras-250", at(-7), at(8)}, {CutLine, "Patras-250", at(23), at(38)},
            {Killed, "Crete-100", at(56.8), at(85)}, {Paused, "Corfu-45", at(91.5), at(130)}, {Removed, "Athens-B", at(151), at(1000)},
            // Back in time to find flash 6 in the frames that are still in memory.
            {CutLine, "Corfu-45", at(147), at(157)}};
        return plan;
    }, false, folder);
}

// Step 5. The real Moon in two telescopes. The recordings belong to the
// maintainer, name the observer and are not distributed.
QString realClipFolder() { return QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/group-watch"); }
const QString kClip80mm = "80mm-20261213-163640-244.ser", kClip8Inch = "8inch-20261216-165338-152.ser";
bool realClipsAreHere()
{
    const QDir folder(realClipFolder());
    return folder.exists(kClip80mm) && folder.exists(kClip8Inch);
}

int watchRealRecordings(const QString& folder)
{
    constexpr double seconds = 92;
    // Where the Moon is in the pictures was measured once with the solver, on
    // the first 120 frames of each clip; in the 8-inch the crater Crüger is
    // 3 km from where this puts it. The detection settings are those of the two
    // sessions, and the 8-inch has the lock box that was drawn on its night:
    // without one the stabilization did not hold on this earthshine before Feature-115.
    // In the 80 mm the glare of the crescent's tip flickers at the top and the
    // right border and triggers now and then, so its observer masks these two places. In the 8-inch the satellite's track is
    // masked as far as the 80 mm sees it too: the strongest spot decides which
    // place is reported, and they are nearly equal.
    QList<ScenarioTelescope> telescopes{
        {.name = "Real-80mm", .site = "athens", .apertureMm = 80, .width = 1280, .height = 960, .moonRadiusPx = 695.7, .rotationDeg = -129.92,
            .centreX = 620.4, .centreY = 433, .noise = 2.4, .threshold = 12.9, .minPixels = 2, .enhancedFlashes = true, .faintSearch = false, .fps = 29.914, .flashFwhmPx = 3,
            .arcsecPerPixel = 1.26, .lon0Deg = -4.03, .lat0Deg = 1.21,
            .mask = "60,0,80,12;1264,690,16,60"},
        {.name = "Real-8inch", .site = "patras", .apertureMm = 200, .width = 1280, .height = 960, .moonRadiusPx = 1692.1, .rotationDeg = 78.41,
            .centreX = 698.4, .centreY = -817, .noise = 3.5, .threshold = 12.9, .minPixels = 2, .enhancedFlashes = true, .fps = 29.914, .flashFwhmPx = 4.5,
            .arcsecPerPixel = 0.545, .lon0Deg = -7.31, .lat0Deg = -2.92, .knownWithinKm = 3,
            .lockBox = {77, 442, 1170, 481}, .mask = "470,0,170,450"},
    };
    for (auto& t : telescopes) t.recording = folder + '/' + t.name + "/recording.ser";
    const auto night = [&](qint64 start) {
        const auto flash = [&](const char* id, double second, double lon, double lat, double strength) {
            return ScenarioFlash{QLatin1String(id), start + static_cast<qint64>(second * 1000), lon, lat, strength, 3};
        };
        // What is really in one recording, at the place of its strongest spot.
        const auto real = [&](const char* id, double second, const ScenarioTelescope& in, double x, double y, const ScenarioTelescope& other) {
            const auto place = in.trueView(start).unproject(x, y).value_or(SelenographicCoord{});
            ScenarioFlash f = flash(id, second, place.lonDeg, place.latDeg, 1000);
            f.frames = 1;
            f.hiddenAt = {other.name};
            f.real = true;
            return f;
        };
        ScenarioPlan plan{telescopes, {
            {flash("1", 36, -50, 5, 200), "confirmed_multi_site"},
            {flash("2", 46, -45, 10, 71), "faint_recovery"},
            // Two bright points on one frame, probably from cosmic rays.
            {real("3 real", 55, telescopes[0], 1062, 48, telescopes[1]), "checked_negative"},
            {real("4 satellite", 64, telescopes[1], 417, 628, telescopes[0]), "single_site"}}};
        plan.closeUtcMs = start + 80000;
        return plan;
    };
    if (const QString problem = night(nowMs()).problem(); !problem.isEmpty()) { print(problem); return 3; }

    print("Preparing the recordings.");
    QList<ScenarioFlash> flashes;
    for (const auto& planned : night(0).flashes) flashes.append(planned.flash);
    const RealClip clips[] = {{realClipFolder() + '/' + kClip80mm, 149, 160, 200}, {realClipFolder() + '/' + kClip8Inch, 149, 168, 190}};
    std::vector<std::future<QString>> work;
    for (int i = 0; i < 2; ++i)
    {
        const ScenarioTelescope& t = telescopes[i];
        if (!QDir().mkpath(folder + '/' + t.name)) return 3;
        work.push_back(std::async(std::launch::async, [&t, &flashes, clip = clips[i], list = folder + '/' + t.name + "/camera_frames.csv"] {
            return makeRecording(clip, t, flashes, seconds, t.recording, list);
        }));
    }
    QStringList problems;
    for (auto& made : work) if (const QString problem = made.get(); !problem.isEmpty()) problems.append(problem);
    // Several gigabytes, and they can be made again.
    const auto removeRecordings = qScopeGuard([&] { for (const auto& t : telescopes) QFile::remove(t.recording); });
    if (!problems.isEmpty()) { print("NOT VALID: " + problems.join("; ")); return 2; }

    Run run(folder);
    if (!run.prepare(telescopes))
    {
        print("NOT VALID: the stations were not ready.");
        return 2;
    }
    const ScenarioPlan plan = night(run.startedMs);
    if (nowMs() > plan.flashes.first().flash.utcMs - 3000) run.late.append("The coordinates were not locked before the first flash");
    return playPlan(run, plan);
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc == 3 && QByteArrayView(argv[1]) == "--station") return runScenarioStation(argc, argv, QString::fromLocal8Bit(argv[2]));
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    static const QStringList commands{"three", "seven", "wrong", "real", "camera", "check"};
    if (args.size() != 3 || !commands.contains(args[1]))
    {
        print("Usage: SeleneWatchScenario three|seven|wrong|real|camera OUTPUT, or check RUN");
        return 3;
    }
    if (args[1] == "check")
    {
        const auto plan = ScenarioPlan::load(args[2]);
        if (!plan) { print("No run there."); return 3; }
        return judge(*plan, QDir(args[2]).absolutePath(), {});
    }
    if (args[1] == "real" && !realClipsAreHere())
    {
        print("NOT PLAYED: the recordings are not in " + realClipFolder());
        return 4;
    }
    const QString folder = QDir(args[2]).absoluteFilePath(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss"));
    if (!QDir().mkpath(folder)) return 3;
    print("Files: " + folder);
    removeOldRuns(QDir(args[2]).absolutePath());
    if (args[1] == "camera") return measureCamera(folder);
    if (args[1] == "real") return watchRealRecordings(folder);
    if (args[1] == "wrong") return watchWhereMuchGoesWrong(folder);
    return args[1] == "seven" ? watchWithSevenStations(folder) : watchWithThreeStations(folder);
}
