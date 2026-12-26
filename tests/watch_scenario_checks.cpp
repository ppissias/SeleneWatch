#include "tests/watch_scenario_checks.h"

#include "collab/collab_station_activity.h"
#include "recording/ser_reader.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kFrameMs = 1000.0 / ScenarioCamera::kFps;
// A time in a file may be one frame beside the drawn one.
constexpr double kTimeToleranceMs = 100;
// In a recording a flash comes at a certain frame, and when that frame is played
// is known only from the moment when the window was told to start.
constexpr double kPlaybackToleranceMs = 700;
constexpr double kSameFlashMs = 1500;

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

double utcMs(const QJsonValue& value)
{
    return static_cast<double>(QDateTime::fromString(value.toString(), Qt::ISODateWithMs).toMSecsSinceEpoch());
}

QStringList files(const QString& folder, const QStringList& names)
{
    QStringList found;
    for (QDirIterator it(folder, names, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) found.append(it.next());
    found.sort();
    return found;
}

// The rows of a CSV file, by the names in its first line.
QList<QHash<QString, QString>> csvRows(const QString& path)
{
    QList<QStringList> lines;
    for (const QByteArray& line : readFile(path).split('\n'))
    {
        if (line.trimmed().isEmpty()) continue;
        QStringList cells{QString{}};
        bool quoted = false;
        for (const QChar c : QString::fromUtf8(line).trimmed())
        {
            if (c == '"') quoted = !quoted;
            else if (c == ',' && !quoted) cells.append(QString{});
            else cells.last().append(c);
        }
        lines.append(cells);
    }
    QList<QHash<QString, QString>> rows;
    for (qsizetype i = 1; i < lines.size(); ++i)
    {
        QHash<QString, QString> row;
        for (qsizetype c = 0; c < std::min(lines[0].size(), lines[i].size()); ++c) row[lines[0][c]] = lines[i][c];
        rows.append(row);
    }
    return rows;
}

struct CameraFrame
{
    double utc;
    double lateMs; // Behind the plan, because this PC could not draw it in time.
    QByteArray checksum;
    QString flash;
};

double timeTolerance(const ScenarioTelescope& telescope)
{
    return telescope.recording.isEmpty() ? kTimeToleranceMs : kPlaybackToleranceMs;
}

std::vector<CameraFrame> cameraFrames(const QString& stationFolder)
{
    std::vector<CameraFrame> frames;
    for (const auto& row : csvRows(stationFolder + "/camera_frames.csv"))
        frames.push_back({row["utc_ms"].toDouble(), row["late_ms"].toDouble(), QByteArray::fromHex(row["sha1"].toLatin1()), row["flash"]});
    return frames;
}

// The words of my_evidence.csv.
QString contribution(Answer answer)
{
    switch (answer)
    {
    case Answer::Reports:
    case Answer::ReportsWithoutClip: return "reported";
    case Answer::FindsWhenTold: return "supporting_signal";
    case Answer::DoesNotSee: return "checked_negative";
    case Answer::OutsideField: return "unable_to_check";
    default: return "none";
    }
}

QString inWords(Answer answer)
{
    switch (answer)
    {
    case Answer::Reports: return "Detects and reports it";
    case Answer::FindsWhenTold: return "Finds it when told";
    case Answer::DoesNotSee: return "Does not see it, even when told";
    case Answer::OutsideField: return "Says that the place is outside its field";
    case Answer::Silent: return "Says nothing";
    case Answer::CancelsNotice: return "Sends a notice and cancels it";
    case Answer::ReportsTooLate: return "Keeps it, too late for the group";
    case Answer::ReportsWithoutClip: return "Reports it, and is killed before the clip is complete";
    case Answer::KeepsAlone: return "Keeps it, no longer in the group";
    case Answer::FaintSearchOnly: return "Only its faint search finds it, and nobody hears of it";
    }
    return {};
}

bool keepsClip(Answer answer)
{
    return answer == Answer::Reports || answer == Answer::FindsWhenTold || answer == Answer::CancelsNotice
        || answer == Answer::ReportsTooLate || answer == Answer::KeepsAlone;
}

// The time of a clip's first trigger, which names its folder.
QDateTime clipTime(const QString& clip)
{
    QDateTime time = QDateTime::fromString(QFileInfo(clip).absoluteDir().dirName().left(19), "yyyyMMdd-HHmmss-zzz");
    time.setTimeZone(QTimeZone::UTC);
    return time;
}

// Only the faint search asked for this clip.
bool onlyFaintSearch(const QString& clip)
{
    return readFile(QFileInfo(clip).absolutePath() + "/event.txt").contains("\ngroup: faint ");
}

// The drawn flashes are 3 px wide. The faint search expects 5.5 px and takes
// most of them for sensor hits, but not all: that depends on the noise.
bool faintSearchMayFind(const PlannedFlash& planned, const ScenarioTelescope& telescope)
{
    return visibility(planned.flash, telescope) == FlashVisibility::FoundWhenTold;
}

class Checker
{
public:
    Checker(const ScenarioPlan& plan, const QString& folder, const QStringList& secrets)
        : plan_(plan), folder_(folder), secrets_(secrets) {}

    ScenarioResult run()
    {
        const auto exported = QJsonDocument::fromJson(readFile(folder_ + "/group_export.json")).object();
        keptUp();
        group(exported);
        for (const auto& telescope : plan_.telescopes) station(telescope);
        privateData();
        return result_;
    }

private:
    void fact(bool ok, const QString& station, const QString& flash, const QString& what, const QString& found = {})
    {
        result_.facts.append({ok, station, flash, what, ok ? QString{} : found});
    }

    void keptUp()
    {
        for (const auto& telescope : plan_.telescopes)
        {
            const auto frames = cameraFrames(folder_ + '/' + telescope.name);
            double longest = 0, latest = 0;
            for (const auto& frame : frames)
                if (!frame.flash.isEmpty()) latest = std::max(latest, frame.lateMs);
            for (const auto& planned : plan_.flashes)
                for (size_t i = 1; i < frames.size(); ++i)
                    if (std::abs(frames[i].utc - planned.flash.utcMs) < 10000 && !wasEnded(telescope, frames[i].utc))
                        longest = std::max(longest, frames[i].utc - frames[i - 1].utc);
            if (frames.empty()) result_.notValid.append(telescope.name + ": no list of its camera's frames");
            else if (longest > 4 * kFrameMs)
                result_.notValid.append(QString("%1: %2 ms between two frames near a flash").arg(telescope.name).arg(longest));
            else if (latest > kTimeToleranceMs)
                result_.notValid.append(QString("%1: its camera drew a flash %2 ms too late").arg(telescope.name).arg(latest));
        }
    }

    // The frames begin again after a station was killed.
    [[nodiscard]] bool wasEnded(const ScenarioTelescope& telescope, double utc) const
    {
        const auto* killed = plan_.trouble(PlannedTrouble::Kind::Killed, telescope.name);
        return killed && utc > killed->fromUtcMs - 1000 && utc < killed->toUtcMs;
    }

    void group(const QJsonObject& all)
    {
        QHash<QString, QString> names;
        for (const auto& value : all["roster"].toArray())
        {
            const auto member = value.toObject();
            names[member["station_id"].toString()] = member["nickname"].toString();
        }
        const auto timeline = all["timeline"].toArray();
        const auto events = all["events"].toArray();
        const auto expectedEvents = std::count_if(plan_.flashes.begin(), plan_.flashes.end(), [](const auto& f) { return !f.tier.isEmpty(); });
        fact(events.size() == expectedEvents, {}, {}, QString("%1 events and no other").arg(expectedEvents),
            QString("%1 events").arg(events.size()));

        for (const auto& planned : plan_.flashes)
        {
            const ScenarioFlash& flash = planned.flash;
            QJsonObject event;
            int matching = 0;
            for (const auto& value : events)
            {
                const auto candidate = value.toObject();
                const auto first = candidate["reports"].toArray().at(0).toObject();
                if (std::abs(utcMs(first["capture_utc"]) - flash.utcMs) >= kSameFlashMs) continue;
                event = candidate;
                ++matching;
            }
            const bool wanted = !planned.tier.isEmpty();
            fact(matching == (wanted ? 1 : 0), {}, flash.id, wanted ? "One event" : "No event", QString("%1 events").arg(matching));
            const QString id = event["event_id"].toString();
            eventIds_[flash.id] = id;
            QString tier;
            for (const auto& value : timeline)
                if (const auto entry = value.toObject(); entry["kind"].toString() == "event_tier_changed" && entry["event_id"].toString() == id)
                    tier = entry["payload"].toObject()["tier"].toString();
            if (wanted) fact(tier == planned.tier, {}, flash.id, "Its result is " + planned.tier, tier);
            for (const auto& telescope : plan_.telescopes) messages(planned, telescope, id, timeline, names);
        }
        // Whatever else was sent. Reports and checks belong to events, which are counted above.
        int notices = 0, planned = 0;
        QStringList strangers;
        for (const auto& value : timeline)
        {
            const auto entry = value.toObject();
            const QString kind = entry["kind"].toString(), name = names.value(entry["station_id"].toString());
            notices += kind.startsWith("notice");
            if ((kind.startsWith("notice") || kind == "report_received" || kind == "check_received")
                && std::none_of(plan_.telescopes.begin(), plan_.telescopes.end(), [&](const auto& t) { return t.name == name; }))
                strangers.append(name);
        }
        for (const auto& telescope : plan_.telescopes)
            for (const auto& flash : plan_.flashes)
                if (!telescope.locksCoordinates && keepsClip(answer(flash, telescope)))
                    planned += answer(flash, telescope) == Answer::CancelsNotice ? 2 : 1;
        fact(notices == planned, {}, {}, "No other notice, and none cancelled or refused without a reason",
            QString("%1 messages about notices, %2 expected").arg(notices).arg(planned));
        fact(strangers.isEmpty(), {}, {}, "Who only follows sends nothing", strangers.join(", "));
    }

    // What one station sent about one flash, from the server's own record.
    void messages(const PlannedFlash& planned, const ScenarioTelescope& telescope, const QString& eventId,
        const QJsonArray& timeline, const QHash<QString, QString>& names)
    {
        const ScenarioFlash& flash = planned.flash;
        const Answer wanted = answer(planned, telescope);
        QList<QJsonObject> notices, cancelled, reports, checks;
        double noticeAt = 0, reportAt = 0, checkAt = 0, firstReportAt = 0;
        for (const auto& value : timeline)
        {
            const auto entry = value.toObject();
            const auto payload = entry["payload"].toObject();
            const QString kind = entry["kind"].toString();
            const double at = utcMs(entry["server_utc"]);
            const bool sameEvent = !eventId.isEmpty() && entry["event_id"].toString() == eventId;
            if (kind == "report_received" && sameEvent && firstReportAt == 0) firstReportAt = at;
            if (names.value(entry["station_id"].toString()) != telescope.name) continue;
            if (kind == "notice_received" && std::abs(utcMs(payload["capture_utc"]) - flash.utcMs) < kSameFlashMs)
            {
                notices.append(payload);
                noticeAt = at;
            }
            if (kind == "notice_cancelled" && !notices.isEmpty() && payload["observation_id"] == notices[0]["observation_id"])
                cancelled.append(payload);
            if (kind == "report_received" && sameEvent) { reports.append(payload); reportAt = at; }
            if (kind == "check_received" && sameEvent) { checks.append(payload); checkAt = at; }
        }
        const auto say = [&](bool ok, const QString& what, const QString& found) { fact(ok, telescope.name, flash.id, what, found); };
        const bool detects = wanted == Answer::Reports || wanted == Answer::ReportsWithoutClip;
        const bool looks = wanted == Answer::FindsWhenTold || wanted == Answer::DoesNotSee || wanted == Answer::OutsideField;
        say(reports.size() == (detects ? 1 : 0), detects ? "One report" : "No report", QString("%1 reports").arg(reports.size()));
        say(checks.size() == (looks ? 1 : 0), looks ? "One check" : "No check", QString("%1 checks").arg(checks.size()));
        const bool noticed = keepsClip(wanted) && !telescope.locksCoordinates;
        say(notices.size() == (noticed ? 1 : 0), noticed ? "One early notice" : "No notice", QString("%1 notices").arg(notices.size()));
        const bool cancels = wanted == Answer::CancelsNotice;
        say(cancelled.size() == (cancels ? 1 : 0), cancels ? "It cancels the notice" : "No notice is cancelled",
            QString("%1 cancelled").arg(cancelled.size()));

        if (noticed && !notices.isEmpty() && !reports.isEmpty())
        {
            say(noticeAt - flash.utcMs < 2000 && noticeAt < reportAt, "The notice comes within 2 s and before the report",
                QString("%1 ms after the flash").arg(noticeAt - flash.utcMs));
            say(notices[0]["observation_id"] == reports[0]["observation_id"], "The report answers the notice", "another observation");
            if (telescope.postSeconds > 10)
                say(reportAt - flash.utcMs > 10000, "The position comes more than 10 s after the flash, as planned",
                    QString("%1 ms").arg(reportAt - flash.utcMs));
        }
        if (detects && !reports.isEmpty())
        {
            const auto& r = reports[0];
            const double dt = utcMs(r["capture_utc"]) - flash.utcMs;
            say(std::abs(dt) <= timeTolerance(telescope), "The time is right", QString("%1 ms off").arg(dt));
            const double km = lunarDistanceKm(r["longitude_deg"].toDouble(), r["latitude_deg"].toDouble(), flash.lonDeg, flash.latDeg);
            if (!flash.real) say(km <= r["position_error_km"].toDouble() + telescope.knownWithinKm, "The place is right within its stated error",
                QString("%1 km off, stated %2 km").arg(km, 0, 'f', 1).arg(r["position_error_km"].toDouble(), 0, 'f', 1));
            if (!flash.real) say(r["frame_count"].toInt() == flash.frames, "The number of frames with the flash is right",
                QString("%1 frames, %2 ms; drawn on %3 frames").arg(r["frame_count"].toInt()).arg(r["duration_ms"].toDouble()).arg(flash.frames));
        }
        if (looks && !checks.isEmpty())
        {
            const auto& c = checks[0];
            const QString result = c["result"].toString();
            say(result == contribution(wanted), "The answer is " + contribution(wanted), result + ' ' + c["reason"].toString());
            say(checkAt - firstReportAt < 10000, "The answer comes within 10 s of the position",
                QString("%1 ms").arg(checkAt - firstReportAt));
            if (wanted == Answer::OutsideField)
                say(c["reason"].toString() == "outside_fov", "The reason is the field", c["reason"].toString());
            else
                say(utcMs(c["checked_start_utc"]) <= flash.utcMs && utcMs(c["checked_end_utc"]) >= flash.utcMs + flash.frames * kFrameMs,
                    "The frames searched cover the flash", c["checked_start_utc"].toString() + " to " + c["checked_end_utc"].toString());
            if (wanted == Answer::FindsWhenTold)
                say(utcMs(c["peak_utc"]) - flash.utcMs >= -timeTolerance(telescope)
                    && utcMs(c["peak_utc"]) - flash.utcMs <= flash.frames * kFrameMs + timeTolerance(telescope),
                    "What it found is the flash", c["peak_utc"].toString());
        }
    }

    void station(const ScenarioTelescope& telescope)
    {
        const QString home = folder_ + '/' + telescope.name;
        const auto say = [&](bool ok, const QString& what, const QString& found) { fact(ok, telescope.name, {}, what, found); };
        const auto frames = cameraFrames(home);
        QHash<QByteArray, size_t> byChecksum;
        for (size_t i = 0; i < frames.size(); ++i) byChecksum[frames[i].checksum] = i;
        // The frames of a real clip come again and again, each time with another time.
        const auto place = [&](const QByteArray& checksum, double utc) -> std::optional<size_t> {
            if (telescope.recording.isEmpty())
            {
                const auto found = byChecksum.constFind(checksum);
                return found == byChecksum.constEnd() ? std::nullopt : std::optional(*found);
            }
            const auto next = std::lower_bound(frames.begin(), frames.end(), utc - 0.5 * 1000 / telescope.fps,
                [](const CameraFrame& f, double t) { return f.utc < t; });
            if (next == frames.end() || next->checksum != checksum) return std::nullopt;
            return static_cast<size_t>(next - frames.begin());
        };

        // The clips, each with the camera's own frames.
        QHash<QString, QStringList> clipsOf;
        int testClips = 0;
        // The small recordings of the faint search are only a part of the picture.
        QStringList clips = files(home + "/output", {"*.ser"}), small;
        for (const QString& clip : clips) if (clip.contains("/faint/")) small.append(clip);
        clips.removeIf([&](const QString& clip) { return small.contains(clip); });
        for (const QString& clip : clips)
        {
            SerReader reader;
            std::string error;
            const QString name = QDir(home + "/output").relativeFilePath(clip);
            if (!reader.open(clip.toStdWString(), ScenarioCamera::kFps, error))
            {
                say(false, "Every clip can be opened", name + ": " + QString::fromStdString(error));
                continue;
            }
            Frame frame;
            frame.data.resize(reader.frameBytes());
            int unknown = 0, outOfOrder = 0, wrongTime = 0;
            size_t before = 0;
            QHash<QString, int> flashFrames;
            for (int i = 0; i < reader.frameCount(); ++i)
            {
                if (!reader.readFrame(i, frame, error)) { ++unknown; continue; }
                const QByteArray checksum = QCryptographicHash::hash(
                    QByteArrayView(reinterpret_cast<const char*>(frame.data.data()), static_cast<qsizetype>(frame.data.size())),
                    QCryptographicHash::Sha1);
                const double stored = static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    reader.frameTime(i).time_since_epoch()).count());
                const auto found = place(checksum, stored);
                if (!found) { ++unknown; continue; }
                if (i > 0 && *found != before + 1) ++outOfOrder;
                before = *found;
                wrongTime += std::abs(stored - frames[*found].utc) > kTimeToleranceMs;
                if (!frames[*found].flash.isEmpty()) ++flashFrames[frames[*found].flash];
            }
            if (reader.isTestData())
            {
                // SeleneWatch drew the test flash into some of its frames.
                ++testClips;
                say(unknown > 0 && unknown < 30 && flashFrames.isEmpty(), "The test flash is alone in its clip",
                    QString("%1: %2 frames changed, %3 drawn flashes").arg(name).arg(unknown).arg(flashFrames.size()));
                continue;
            }
            say(reader.frameCount() > 0 && unknown == 0, "Every frame in a clip is a frame that the camera delivered",
                QString("%1: %2 of %3 frames are not").arg(name).arg(unknown).arg(reader.frameCount()));
            say(outOfOrder == 0, "The frames of a clip are complete and in order", QString("%1: %2 breaks").arg(name).arg(outOfOrder));
            say(wrongTime == 0, "The frames keep their times", QString("%1: %2 frames").arg(name).arg(wrongTime));
            say(!flashFrames.isEmpty(), "Every clip shows a drawn flash", name);
            // A clip that the faint search began for one flash can also show the one just before it.
            const bool forOne = onlyFaintSearch(clip);
            const qint64 begun = clipTime(clip).toMSecsSinceEpoch();
            for (const auto& planned : plan_.flashes)
                if (flashFrames.contains(planned.flash.id) && (!forOne || std::abs(planned.flash.utcMs - begun) < 1000))
                    clipsOf[planned.flash.id].append(clip);
            for (const auto& planned : plan_.flashes)
                if (flashFrames.contains(planned.flash.id))
                    fact(flashFrames[planned.flash.id] == planned.flash.frames, telescope.name, planned.flash.id,
                        "The clip has the whole flash", QString("%1 frames").arg(flashFrames[planned.flash.id]));
        }

        // Feature-112: a flash is recorded once. A find where an earlier one was
        // gets no clip of its own, so its small recording is there already when
        // a partner's check saves a clip of the same flash after that.
        small.removeIf([](const QString& file) {
            const QFileInfo info(file);
            return readFile(info.absolutePath() + "/faint.txt").contains((" ser=" + info.fileName() + " reason=same_place").toUtf8());
        });
        say(small.isEmpty(), "No small recording beside the clips", QString("%1 found").arg(small.size()));

        const int wantedTestClips = plan_.blipStation == telescope.name ? 1 : 0;
        say(testClips == wantedTestClips, wantedTestClips ? "The test flash has a clip" : "No clip of a test flash",
            QString("%1 clips").arg(testClips));

        // Its own report of the watch.
        const QStringList tables = files(home + "/output/collab/client", {"my_evidence.csv"});
        say(tables.size() == 1, "One report of the watch", QString("%1 found").arg(tables.size()));
        const auto rows = tables.isEmpty() ? QList<QHash<QString, QString>>{} : csvRows(tables[0]);
        const auto wantedRows = std::count_if(plan_.flashes.begin(), plan_.flashes.end(),
                [&](const auto& f) { return !f.tier.isEmpty() && inItsWatch(f, telescope); })
            + std::count_if(plan_.flashes.begin(), plan_.flashes.end(),
                [&](const auto& f) { return answer(f, telescope) == Answer::ReportsTooLate; });
        say(rows.size() == wantedRows, "Its list has every event of the group once, and what came too late",
            QString("%1 rows, %2 expected").arg(rows.size()).arg(wantedRows));
        for (const auto& planned : plan_.flashes)
        {
            const Answer wanted = answer(planned, telescope);
            const auto about = [&](bool ok, const QString& what, const QString& found) {
                fact(ok, telescope.name, planned.flash.id, what, found);
            };
            const bool keeps = keepsClip(wanted) || wanted == Answer::FaintSearchOnly;
            const QStringList saved = clipsOf.value(planned.flash.id);
            const bool byChance = !keeps && faintSearchMayFind(planned, telescope) && saved.size() == 1 && onlyFaintSearch(saved[0]);
            about(saved.size() == (keeps ? 1 : 0) || byChance, keeps ? "One clip" : "No clip, or only one of its faint search",
                QString("%1 clips").arg(saved.size()));
            if (wanted == Answer::FaintSearchOnly && !saved.isEmpty())
            {
                const QString note = QString::fromUtf8(readFile(QFileInfo(saved[0]).absolutePath() + "/event.txt"));
                about(note.contains(" kind=faint "), "The clip names the faint search", "no such trigger");
            }
            if (wanted == Answer::ReportsTooLate)
            {
                QHash<QString, QString> late;
                for (const auto& candidate : rows) if (candidate["bucket"] == "not_received_by_group") late = candidate;
                about(!saved.isEmpty() && !late["ser_path"].isEmpty() && QFileInfo(late["ser_path"]) == QFileInfo(saved[0]),
                    "Its list says that the group did not receive it, and leads to the clip", late["ser_path"]);
            }
            if (planned.tier.isEmpty() || !inItsWatch(planned, telescope)) continue;
            // A station that was killed and joined again is a new one.
            const bool before = beforeItsStart(planned, telescope);
            QHash<QString, QString> row;
            for (const auto& candidate : rows) if (candidate["event_id"] == eventIds_.value(planned.flash.id)) row = candidate;
            about(row["tier"] == planned.tier, "Its list gives the group's result", row["tier"]);
            about(row["my_contribution"] == (before ? "none" : contribution(wanted)), "Its list says what it did", row["my_contribution"]);
            QHash<QString, int> partners;
            for (const auto& other : plan_.telescopes)
                if (other.name != telescope.name || before) ++partners[contribution(answer(planned, other))];
            const QString counted = QStringList{row["other_reports"], row["supporting_checks"], row["negative_checks"],
                row["inconclusive_checks"], row["unable_checks"]}.join('/');
            const QString right = QString("%1/%2/%3/0/%4").arg(partners["reported"]).arg(partners["supporting_signal"])
                .arg(partners["checked_negative"]).arg(partners["unable_to_check"]);
            about(counted == right, "Its list counts the partners' answers (" + right + ')', counted);
            if (wanted == Answer::ReportsTooLate) continue;
            if (before)
            {
                about(row["ser_path"].isEmpty(), "Its list names no clip", row["ser_path"]);
                continue;
            }
            about(keeps == !row["ser_path"].isEmpty()
                    && (!keeps || (!saved.isEmpty() && QFileInfo(row["ser_path"]) == QFileInfo(saved[0]))),
                keeps ? "Its list leads to the clip" : "Its list names no clip", row["ser_path"]);
            about(!keeps || QFileInfo::exists(row["worksheet_path"]), "Its list leads to the flash's page", row["worksheet_path"]);
        }

        const QStringList pages = files(home + "/output", {"client_report.html", "group_report.html", "report.html"});
        const int nights = plan_.trouble(PlannedTrouble::Kind::Paused, telescope.name) ? 2 : 1;
        say(pages.size() == 1 + nights + (plan_.hostStation == telescope.name ? 1 : 0), "The watch's page, and a page for each time of Monitoring", QString("%1 pages").arg(pages.size()));
        for (const QString& page : pages)
        {
            static const QRegularExpression link("(?:href|src)=\"([^\"#]+)\"");
            const QString html = QString::fromUtf8(readFile(page));
            QStringList broken;
            for (auto it = link.globalMatch(html); it.hasNext();)
            {
                const QString text = it.next().captured(1).replace("&#39;", "'").replace("&amp;", "&");
                if (text.startsWith("http") || text.startsWith("data:") || text.startsWith("mailto:")) continue;
                const QUrl url = QUrl::fromLocalFile(QFileInfo(page).absolutePath() + '/').resolved(QUrl(text));
                if (!QFileInfo::exists(url.toLocalFile())) broken.append(text);
            }
            say(html.contains("<section id='collab'>") || !page.endsWith("/report.html"), "The night's page tells of the group watch", page);
            if (page.endsWith("/client_report.html") && !telescope.recording.isEmpty())
                say(html.contains("TEST / PLAYBACK SESSION"), "The watch's page says that a recording was played", page);
            say(broken.isEmpty(), "Every link of " + QFileInfo(page).fileName() + " opens a file", broken.join(", "));
        }
        const auto earlier = std::count_if(plan_.flashes.begin(), plan_.flashes.end(),
            [&](const auto& f) { return beforeItsStart(f, telescope) && keepsClip(answer(f, telescope)); });
        const auto afterRemoval = std::count_if(plan_.flashes.begin(), plan_.flashes.end(),
            [&](const auto& f) { return answer(f, telescope) == Answer::KeepsAlone; });
        // The group's window does not hear of a clip that only the faint search
        // asked for, unless the group asked about that flash (Feature-113).
        QByteArray records;
        for (const QString& record : files(home + "/output", {"session.txt"})) records += readFile(record);
        const auto unheard = std::count_if(clips.begin(), clips.end(), [&](const QString& clip) {
            return onlyFaintSearch(clip) && !records.contains(" saved_in_clip_of_faint_search="
                + clipTime(clip).toString("yyyy-MM-ddTHH:mm:ss.zzzZ").toLatin1());
        });
        const auto alone = std::count_if(plan_.flashes.begin(), plan_.flashes.end(), [&](const auto& f) {
            return answer(f, telescope) == Answer::FaintSearchOnly && std::none_of(plan_.flashes.begin(), plan_.flashes.end(), [&](const auto& other) {
                return answer(other, telescope) == Answer::Reports && std::abs(other.flash.utcMs - f.flash.utcMs) < 4000;
            });
        });
        const auto byChance = std::count_if(plan_.flashes.begin(), plan_.flashes.end(),
            [&](const auto& f) { return answer(f, telescope) == Answer::Silent && faintSearchMayFind(f, telescope); });
        say(unheard >= alone && unheard <= alone + byChance, QString("%1 clips that only the faint search asked for, and at most %2 more")
            .arg(alone).arg(byChance), QString("%1 clips").arg(unheard));
        myStation(telescope, static_cast<int>(clips.size() - unheard - earlier - afterRemoval));
        // Also what a killed program wrote.
        QStringList unreadable;
        for (const QString& path : files(home + "/output", {"*.jsonl"}))
            for (const QByteArray& line : readFile(path).split('\n'))
                if (!line.trimmed().isEmpty() && !QJsonDocument::fromJson(line).isObject()) unreadable.append(path);
        say(unreadable.isEmpty(), "Every line of its logs can be read", unreadable.join(", "));
        const QStringList copies = files(home + "/output/collab_cache", {"*"});
        say(copies.isEmpty(), "No temporary copy is left", QString("%1 files").arg(copies.size()));
    }

    // Feature-98: what My Station showed must agree with the drawn flashes, and
    // with the station's own log.
    void myStation(const ScenarioTelescope& telescope, int clips)
    {
        const QString home = folder_ + '/' + telescope.name;
        const auto tab = QJsonDocument::fromJson(readFile(home + "/my_station.json")).object();
        QList<StationHistoryLine> history;
        for (const auto& value : tab["history"].toArray())
        {
            const auto line = value.toObject();
            history.append({0, static_cast<StationHistoryFilter>(line["category"].toInt()), line["problem"].toBool(), {},
                line["what"].toString(), line["result"].toString(), line["event_id"].toString()});
        }
        // The results of one category that begin with these words, for one event or for all.
        const auto lines = [&](StationHistoryFilter category, const QString& begin, const QString& event = {}) {
            return static_cast<int>(std::count_if(history.begin(), history.end(), [&](const StationHistoryLine& line) {
                return line.category == category && line.result.startsWith(begin) && (event.isEmpty() || line.eventId == event);
            }));
        };
        const auto say = [&](bool ok, const QString& what, const QString& found) { fact(ok, telescope.name, {}, "My Station: " + what, found); };
        int highlights = 0, cancelled = 0, late = 0;
        for (const auto& planned : plan_.flashes)
        {
            const auto about = [&](bool ok, const QString& what, const QString& found) {
                fact(ok, telescope.name, planned.flash.id, "My Station: " + what, found);
            };
            if (!inItsWatch(planned, telescope)) continue;
            const Answer wanted = beforeItsStart(planned, telescope) ? Answer::Silent : answer(planned, telescope);
            cancelled += wanted == Answer::CancelsNotice;
            late += wanted == Answer::ReportsTooLate;
            if (planned.tier.isEmpty()) continue;
            const QString event = eventIds_.value(planned.flash.id);
            const int reported = lines(StationHistoryFilter::OwnFlashes, "Reported as", event);
            about(reported == (wanted == Answer::Reports ? 1 : 0), wanted == Answer::Reports ? "one report" : "no report",
                QString("%1 lines").arg(reported));
            if (wanted == Answer::FindsWhenTold || wanted == Answer::DoesNotSee || wanted == Answer::OutsideField)
            {
                const QString words = collabResultText(contribution(wanted));
                about(lines(StationHistoryFilter::Checks, words, event) == 1, "the check says " + words,
                    QString("%1 lines").arg(lines(StationHistoryFilter::Checks, words, event)));
            }

            const bool confirmed = planned.tier == "confirmed_multi_site";
            const bool found = std::any_of(plan_.telescopes.begin(), plan_.telescopes.end(),
                [&](const auto& t) { return answer(planned, t) == Answer::FindsWhenTold; });
            QString text;
            for (const auto& value : tab["highlights"].toArray())
                if (const auto highlight = value.toObject(); highlight["event_id"].toString() == event) text = highlight["text"].toString();
            if (!confirmed && !found)
            {
                about(text.isEmpty(), "no highlight", text);
                continue;
            }
            ++highlights;
            const QString headline = confirmed ? "confirmed by" : wanted == Answer::FindsWhenTold ? "you found the faint flash of"
                : wanted == Answer::Reports ? "found your flash" : "found the flash of";
            about(text.contains(headline), "the highlight says \"" + headline + '"', text);
            if (confirmed) about(text.contains("you reported it") == (wanted == Answer::Reports), "the highlight says who reported it", text);
        }
        const auto shown = tab["highlights"].toArray().size();
        say(shown == highlights, QString("%1 highlights and no other").arg(highlights), QString("%1 highlights").arg(shown));
        say(lines(StationHistoryFilter::OwnFlashes, "Notice cancelled") == cancelled, "every cancelled notice", "another number");
        say(lines(StationHistoryFilter::OwnFlashes, "Not sent") == late, "every report that came too late", "another number");
        say(lines(StationHistoryFilter::Clips, "Saved") == clips, "every clip", QString("%1 of %2 clips")
            .arg(lines(StationHistoryFilter::Clips, "Saved")).arg(clips));
        QStringList problems;
        int lost = 0, removed = 0;
        for (const auto& line : history)
        {
            if (!line.problem) continue;
            if (line.what == "Connection to the group lost") ++lost;
            else if (line.what == "Removed from the group by the host") ++removed;
            else problems.append(line.what + ": " + line.result);
        }
        say(problems.size() == late, "no other problem", problems.join("; "));
        using enum PlannedTrouble::Kind;
        // Whether a silent line is noticed depends on when the last question was asked.
        const int cut = plan_.trouble(CutLine, telescope.name) ? 1 : 0;
        const int silent = plan_.trouble(SilentLine, telescope.name) ? 1 : 0;
        say(lost >= cut && lost <= cut + silent, "every lost connection", QString("%1 lost").arg(lost));
        say(removed == (plan_.trouble(Removed, telescope.name) ? 1 : 0), "whether the host removed it", QString("%1 lines").arg(removed));

        const QStringList logs = files(home + "/output/collab/client", {"client_session.jsonl"});
        const QByteArray log = logs.isEmpty() ? QByteArray{} : readFile(logs.last());
        const auto agrees = [&](int inTab, const char* record, const QString& what) {
            say(inTab == log.count(record), what + " as in the log", QString("%1, %2 in the log").arg(inTab).arg(log.count(record)));
        };
        agrees(lines(StationHistoryFilter::OwnFlashes, "Notice sent"), "local_notice_accepted", "the notices");
        agrees(lines(StationHistoryFilter::OwnFlashes, "Not sent"), "local_message_not_sent", "what was not sent");
        int checks = 0;
        for (const char* result : {"supporting_signal", "checked_negative", "inconclusive", "unable_to_check"})
            checks += lines(StationHistoryFilter::Checks, collabResultText(QString(result)));
        agrees(checks, "local_check_sent", "the checks");
    }

    void privateData()
    {
        if (secrets_.isEmpty()) return;
        QStringList leaks;
        for (const QString& path : files(folder_, {"*.txt", "*.html", "*.csv", "*.json", "*.jsonl", "*.log", "*.ini"}))
        {
            const QByteArray text = readFile(path);
            for (const QString& secret : secrets_)
                if (text.contains(secret.toUtf8())) leaks.append(QDir(folder_).relativeFilePath(path));
        }
        fact(leaks.isEmpty(), {}, {}, "No invite code is in any file", leaks.join(", "));
    }

    // Not after the host removed the station.
    [[nodiscard]] bool inItsWatch(const PlannedFlash& planned, const ScenarioTelescope& telescope) const
    {
        const auto* removed = plan_.trouble(PlannedTrouble::Kind::Removed, telescope.name);
        return !removed || planned.flash.utcMs < removed->fromUtcMs;
    }
    // Before the station was killed and started again.
    [[nodiscard]] bool beforeItsStart(const PlannedFlash& planned, const ScenarioTelescope& telescope) const
    {
        const auto* killed = plan_.trouble(PlannedTrouble::Kind::Killed, telescope.name);
        return killed && planned.flash.utcMs < killed->toUtcMs;
    }
    // The plan was refused if this depended on chance.
    [[nodiscard]] Answer answer(const PlannedFlash& planned, const ScenarioTelescope& telescope) const
    {
        return plan_.answer(planned, telescope).value_or(Answer::Silent);
    }

    const ScenarioPlan& plan_;
    const QString folder_;
    const QStringList secrets_;
    ScenarioResult result_;
    QHash<QString, QString> eventIds_;
};

} // namespace

std::optional<Answer> ScenarioPlan::answer(const PlannedFlash& planned, const ScenarioTelescope& telescope) const
{
    const FlashVisibility seen = visibility(planned.flash, telescope);
    const bool closing = closeUtcMs > 0 && planned.flash.utcMs + 15000 > closeUtcMs;
    const bool detected = seen == FlashVisibility::Detected;
    if (seen == FlashVisibility::Uncertain) return std::nullopt;
    for (const PlannedTrouble& t : troubles)
    {
        if (t.station != telescope.name) continue;
        const qint64 after = planned.flash.utcMs - t.fromUtcMs, left = t.toUtcMs - planned.flash.utcMs;
        switch (t.kind)
        {
        case PlannedTrouble::Kind::SilentLine:
            // A report waits 10 s for its answer, and passes when the line is back.
            if (after > -5000 && left > -5000 && !(detected && after > 1000 && left > 2000 && left < 9000)) return std::nullopt;
            break;
        case PlannedTrouble::Kind::CutLine:
            // The report is kept, and sent when the connection is back.
            if (detected && after > 1000 && left > 2000) return Answer::Reports;
            // Missed while the line was cut, and still in memory when it is back.
            // The program notices the cut only after about 4 s.
            if (seen == FlashVisibility::FoundWhenTold && after > 8000 && left > 800 && left < 1500) break;
            // It tries again after 1, 2, 4 and then every 8 s.
            if (after > -5000 && left > -10000) return std::nullopt;
            break;
        case PlannedTrouble::Kind::Killed:
            // The report comes within half a second, the clip after postSeconds.
            if (detected && telescope.locksCoordinates && after < -1200 && after > -1000 * telescope.postSeconds + 500) return Answer::ReportsWithoutClip;
            if (after > 0 && after < 1500) return Answer::Silent; // Its new start takes longer.
            if (after > -15000 && left > 0) return std::nullopt;
            break;
        case PlannedTrouble::Kind::Paused:
            // Before it, only a check that is still waiting for its frames.
            if (after > -15000 && left > 0 && !(seen == FlashVisibility::FoundWhenTold && after > -2000 && after < -1000)) return std::nullopt;
            break;
        case PlannedTrouble::Kind::Removed:
            if (after > 0) return detected ? Answer::KeepsAlone : Answer::Silent;
            if (after > -15000) return std::nullopt;
            break;
        }
    }
    if (detected)
    {
        if (planned.flash.besideRadii > 1)
            return telescope.locksCoordinates ? std::nullopt : std::optional(Answer::CancelsNotice);
        return closing && !telescope.locksCoordinates ? Answer::ReportsTooLate : Answer::Reports;
    }
    // The faint search takes what is much narrower than its 5.5 px for a sensor hit.
    if (planned.tier.isEmpty() && seen == FlashVisibility::FoundWhenTold && planned.flash.widthIn(telescope) > 4) return Answer::FaintSearchOnly;
    if (planned.tier.isEmpty() || !telescope.locksCoordinates || telescope.role == "compare") return Answer::Silent;
    if (closing) return std::nullopt; // Its check may or may not be in time.
    switch (seen)
    {
    case FlashVisibility::FoundWhenTold: return Answer::FindsWhenTold;
    case FlashVisibility::NotVisible: return Answer::DoesNotSee;
    default: return Answer::OutsideField;
    }
}

const PlannedTrouble* ScenarioPlan::trouble(PlannedTrouble::Kind kind, const QString& station) const
{
    const auto it = std::find_if(troubles.begin(), troubles.end(),
        [&](const PlannedTrouble& t) { return t.kind == kind && t.station == station; });
    return it == troubles.end() ? nullptr : &*it;
}

QString ScenarioPlan::problem() const
{
    for (const auto& planned : flashes)
        for (const auto& telescope : telescopes)
            if (!answer(planned, telescope))
                return QString("What %1 does with flash %2 would depend on chance.").arg(telescope.name, planned.flash.id);
    return {};
}

bool ScenarioPlan::save(const QString& folder) const
{
    QJsonArray t, f, wrong;
    for (const auto& trouble : troubles)
        wrong.append(QJsonObject{{"kind", static_cast<int>(trouble.kind)}, {"station", trouble.station},
            {"from_utc_ms", static_cast<double>(trouble.fromUtcMs)}, {"to_utc_ms", static_cast<double>(trouble.toUtcMs)}});
    for (const auto& telescope : telescopes) t.append(telescope.toJson());
    for (const auto& planned : flashes)
    {
        QJsonObject flash = planned.flash.toJson();
        flash.insert("tier", planned.tier);
        f.append(flash);
    }
    QFile file(folder + "/scenario.json");
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(QJsonObject{{"telescopes", t}, {"flashes", f},
        {"close_utc_ms", static_cast<double>(closeUtcMs)}, {"blip_station", blipStation}, {"blip_utc_ms", static_cast<double>(blipUtcMs)},
        {"host_station", hostStation}, {"troubles", wrong}}).toJson()) > 0;
}

std::optional<ScenarioPlan> ScenarioPlan::load(const QString& folder)
{
    const auto json = QJsonDocument::fromJson(readFile(folder + "/scenario.json")).object();
    ScenarioPlan plan;
    for (const auto& telescope : json["telescopes"].toArray()) plan.telescopes.append(ScenarioTelescope::fromJson(telescope.toObject()));
    for (const auto& flash : json["flashes"].toArray()) plan.flashes.append({ScenarioFlash::fromJson(flash.toObject()), flash.toObject()["tier"].toString()});
    plan.closeUtcMs = static_cast<qint64>(json["close_utc_ms"].toDouble());
    plan.hostStation = json["host_station"].toString();
    for (const auto& value : json["troubles"].toArray())
    {
        const auto trouble = value.toObject();
        plan.troubles.append({static_cast<PlannedTrouble::Kind>(trouble["kind"].toInt()), trouble["station"].toString(),
            static_cast<qint64>(trouble["from_utc_ms"].toDouble()), static_cast<qint64>(trouble["to_utc_ms"].toDouble())});
    }
    plan.blipStation = json["blip_station"].toString();
    plan.blipUtcMs = static_cast<qint64>(json["blip_utc_ms"].toDouble());
    if (plan.telescopes.isEmpty() || plan.flashes.isEmpty()) return std::nullopt;
    return plan;
}

ScenarioResult checkScenario(const ScenarioPlan& plan, const QString& folder, const QStringList& secrets)
{
    return Checker(plan, folder, secrets).run();
}

int ScenarioResult::failed() const
{
    return static_cast<int>(std::count_if(facts.begin(), facts.end(), [](const CheckedFact& f) { return !f.ok; }));
}

bool ScenarioResult::savePage(const ScenarioPlan& plan, const QString& folder) const
{
    const auto list = [&](const QString& station, const QString& flash) {
        QString html;
        int good = 0;
        for (const auto& f : facts)
        {
            if (f.station != station || f.flash != flash) continue;
            if (f.ok) ++good;
            else html += "<li class='bad'>" + f.what.toHtmlEscaped() + " — found: " + f.found.toHtmlEscaped() + "</li>";
        }
        return QString("<span class='%1'>%2 right</span>").arg(html.isEmpty() ? "good" : "bad").arg(good)
            + (html.isEmpty() ? QString{} : "<ul>" + html + "</ul>");
    };
    const auto links = [&](const QString& station) {
        QString html;
        for (const QString& page : files(folder + '/' + station + "/output", {"client_report.html", "report.html"}))
            html += QString(" <a href=\"%1\">%2</a>").arg(QString::fromUtf8(QUrl::toPercentEncoding(QDir(folder).relativeFilePath(page), "/")),
                page.endsWith("client_report.html") ? "watch" : "night");
        return html;
    };
    QString html = "<!DOCTYPE html><meta charset='utf-8'><title>Watch together scenario (TEST)</title><style>"
        "body{font:15px sans-serif;margin:24px;max-width:1400px}table{border-collapse:collapse}"
        "td,th{border:1px solid #aaa;padding:8px;text-align:left;vertical-align:top}.good{color:#176b2c}.bad{color:#b00020}"
        "ul{margin:4px 0;padding-left:18px}</style><h1>Watch together scenario (TEST, simulated sky)</h1>";
    if (!notValid.isEmpty()) html += "<p class='bad'><b>Not valid:</b> " + notValid.join("; ").toHtmlEscaped() + "</p>";
    html += QString("<p><b>%1 of %2 checks failed.</b></p><table><tr><th>Flash</th><th>Group</th>").arg(failed()).arg(facts.size());
    for (const auto& t : plan.telescopes) html += "<th>" + t.name.toHtmlEscaped() + links(t.name) + "</th>";
    html += "</tr>";
    for (const auto& planned : plan.flashes)
    {
        html += QString("<tr><th>%1<br>%2</th><td>%3<br>%4</td>").arg(planned.flash.id.toHtmlEscaped(),
            QDateTime::fromMSecsSinceEpoch(planned.flash.utcMs, QTimeZone::UTC).toString("HH:mm:ss.zzz 'UTC'"),
            planned.tier.isEmpty() ? QString("no event") : planned.tier, list({}, planned.flash.id));
        for (const auto& t : plan.telescopes)
            html += "<td>" + inWords(plan.answer(planned, t).value_or(Answer::Silent)) + "<br>" + list(t.name, planned.flash.id) + "</td>";
        html += "</tr>";
    }
    html += "<tr><th>Whole watch</th><td>" + list({}, {}) + "</td>";
    for (const auto& t : plan.telescopes) html += "<td>" + list(t.name, {}) + "</td>";
    html += "</tr></table>";
    QFile file(folder + "/result.html");
    return file.open(QIODevice::WriteOnly) && file.write(html.toUtf8()) > 0;
}
