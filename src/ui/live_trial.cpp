#include "ui/live_trial.h"

#include "recording/event_metadata.h"
#include "timelapse/fits_io.h"
#include "timelapse/stack_processor.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QTextStream>
#include <QtGui/QImage>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kMostTriggers = 60;
// Triggers this close are at the same place.
constexpr double kSamePlace = 6;
// One flash triggers the standard detection on its first frame, and the faint
// search names its brightest one.
constexpr uint64_t kSameMoment = 15;
// A test flash is found where a trigger or a find lies this near to its centre.
constexpr double kAtFlash = 8;

struct Found
{
    QPoint place;
    uint64_t frame{0};
    QString check;
    bool test{false};
};

struct Place
{
    QPoint at;
    std::vector<uint64_t> moments; // The first frame of each.
};

double apart(QPoint a, QPoint b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

QPoint pointIn(const QString& text)
{
    const QStringList parts = QString(text).remove('(').remove(')').split(',');
    return parts.size() == 2 ? QPoint(parts[0].toInt(), parts[1].toInt()) : QPoint(-1, -1);
}

double shortened(const QString& number) { return std::round(number.toDouble() * 10) / 10; }

} // namespace

QJsonObject readTrial(const QString& folder, const std::vector<TrialFlash>& flashes)
{
    const QDir root(folder);
    std::vector<Found> found;
    QJsonArray triggers;
    int clips = 0;
    // A line of a clip's event.txt or of the journal. False for one that is not listed here.
    const auto addTrigger = [&](const QString& line, const QString& time, bool test) {
        const QString kind = EventMetadata::field(line, "kind");
        // The faint search's own list below has these with their measurements.
        if (kind == "faint") return false;
        const QPoint place = pointIn(EventMetadata::field(line, "peak"));
        const QString method = EventMetadata::field(line, "flash_method");
        const bool streak = kind == "streak";
        const QString check = streak ? QString("search for faint meteors") : method.isEmpty() ? QString("standard") : method;
        const bool atFlash = test && std::any_of(flashes.begin(), flashes.end(),
            [&](const TrialFlash& f) { return apart(f.place, place) <= kAtFlash; });
        found.push_back({place, EventMetadata::field(line, "trigger_frame_index").toULongLong(), check, atFlash});
        if (triggers.size() >= kMostTriggers) return false;
        QJsonObject row{{"time", time}, {"x", place.x()}, {"y", place.y()},
            {"timesNoise", shortened(EventMetadata::field(line, streak ? "streak_sigma" : "peak_sigma"))}, {"check", check},
            {"kind", kind == "automatic" ? QString("rise") : streak ? QString("moving light") : kind}, {"testFlash", atFlash}};
        if (!streak) row["pixels"] = EventMetadata::field(line, "bright_pixel_count").toInt();
        if (const QString label = EventMetadata::field(line, "spot_label"); !label.isEmpty()) row["label"] = label;
        if (const QString facts = EventMetadata::field(line, "spot_facts"); !facts.isEmpty()) row["measured"] = facts;
        triggers << row;
        return true;
    };
    const auto addToLast = [&](const QJsonObject& more) {
        QJsonObject row = triggers.last().toObject();
        for (auto it = more.begin(); it != more.end(); ++it) row[it.key()] = it.value();
        triggers.replace(triggers.size() - 1, row);
    };
    for (const QString& name : QDir(root.filePath("clips")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
        const QString path = "clips/" + name;
        const EventMetadata::Clip clip = EventMetadata::inspect(root, path, "event.txt");
        const bool test = clip.info.value("contains_test_signal") == "yes";
        ++clips;
        for (const QString& trigger : clip.triggers)
        {
            const QString line = " " + trigger;
            if (addTrigger(line, EventMetadata::field(line, "trigger_time"), test))
                addToLast({{"clip", root.filePath(path)}, {"picture", root.filePath(path + "/00_overview.png")}});
        }
    }
    // A trigger whose clip could not be written was seen all the same. Only the journal has it.
    int notSaved = 0;
    if (QFile file(root.filePath("candidates.txt")); file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&file);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            const QString why = line.section(" not_saved=", 1);
            if (why.isEmpty()) continue;
            ++notSaved;
            if (addTrigger(line, line.section(' ', 0, 0), line.contains(" contains_test_signal=yes")))
                addToLast({{"clipNotSaved", why}});
        }
    }

    QJsonArray faint;
    if (QFile file(root.filePath("faint/faint.txt")); file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&file);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            if (line.section(' ', 1, 1) != "possible") continue;
            const QPoint place(EventMetadata::field(line, "x").toInt(), EventMetadata::field(line, "y").toInt());
            const bool atFlash = line.contains("contains_test_signal=yes") && std::any_of(flashes.begin(), flashes.end(),
                [&](const TrialFlash& f) { return apart(f.place, place) <= kAtFlash; });
            found.push_back({place, EventMetadata::field(line, "frame").toULongLong(), "faint search", atFlash});
            if (faint.size() >= kMostTriggers) continue;
            QJsonObject row{{"time", line.section(' ', 0, 0)}, {"x", place.x()}, {"y", place.y()},
                {"score", shortened(EventMetadata::field(line, "score"))}, {"widthPixels", shortened(EventMetadata::field(line, "width_px"))}};
            row["testFlash"] = atFlash;
            faint << row;
        }
    }

    // Places that fired at more than one moment. A flash that two checks see is one.
    // The test flashes each have a place of their own.
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.frame < b.frame; });
    std::vector<Place> places;
    int real = 0;
    for (const Found& one : found)
    {
        if (one.test) continue;
        if (one.check != "faint search") ++real;
        const auto same = std::find_if(places.begin(), places.end(), [&](const Place& p) { return apart(p.at, one.place) <= kSamePlace; });
        if (same == places.end()) places.push_back({one.place, {one.frame}});
        else if (one.frame - same->moments.back() > kSameMoment) same->moments.push_back(one.frame);
    }
    QJsonArray repeated;
    for (const Place& place : places)
        if (place.moments.size() > 1)
            repeated << QJsonObject{{"x", place.at.x()}, {"y", place.at.y()}, {"times", static_cast<int>(place.moments.size())}};

    QJsonObject result{{"folder", folder}, {"clips", clips}, {"triggers", triggers}, {"triggersNotFromTestFlashes", real},
        {"placesWithMoreThanOne", repeated}, {"faintFinds", faint}};
    if (notSaved > 0) result["triggersWithoutAClip"] = notSaved;
    if (!flashes.empty())
    {
        QJsonArray drawn;
        int seen = 0;
        for (const TrialFlash& flash : flashes)
        {
            QStringList by;
            for (const Found& one : found)
                if (one.test && apart(one.place, flash.place) <= kAtFlash && !by.contains(one.check)) by << one.check;
            seen += !by.isEmpty();
            drawn << QJsonObject{{"x", flash.place.x()}, {"y", flash.place.y()}, {"timesNoise", flash.timesNoise},
                {"foundBy", QJsonArray::fromStringList(by)}};
        }
        result["testFlashes"] = QJsonObject{{"drawn", static_cast<int>(flashes.size())}, {"found", seen}, {"each", drawn}};
    }
    return result;
}

QJsonObject drawTrialStack(const QString& folder, const std::optional<QRect>& around)
{
    const QDir trial(folder);
    const QStringList stacks = QDir(trial.filePath("stacks")).entryList({"*.fits"}, QDir::Files, QDir::Name);
    FitsImage stack;
    QString error;
    if (stacks.isEmpty() || !readFitsFloat(trial.filePath("stacks/" + stacks.last()), stack, error)) return {};
    double black = 0, white = 1;
    computeAutoStretchLevels(stack, black, white);
    const QImage whole = toneMapFitsToImage(stack, black, white, 1.0);
    QJsonObject out;
    if (const QString path = trial.filePath("trial-stack.png"); whole.save(path, "PNG")) out["picture"] = path;
    QRect part({}, QSize(std::min(480, whole.width()), std::min(360, whole.height())));
    part.moveCenter(around ? around->center() : whole.rect().center());
    part.moveLeft(std::clamp(part.left(), 0, whole.width() - part.width()));
    part.moveTop(std::clamp(part.top(), 0, whole.height() - part.height()));
    const QImage detail = whole.copy(part).scaled(part.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (const QString path = trial.filePath("trial-stack-detail.png"); detail.save(path, "PNG")) out["detail"] = path;
    out["detailRegion"] = QJsonArray{part.x(), part.y(), part.width(), part.height()};
    return out;
}
