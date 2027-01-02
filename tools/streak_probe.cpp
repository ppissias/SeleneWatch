#include "tools/streak_probe.h"

#include "detection/faint_streak_search.h"
#include "recording/recording_reader.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QTextStream>

#include <algorithm>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <vector>

namespace {

double framesPerSecond(const RecordingReader& reader)
{
    std::vector<double> intervals;
    for (int i = 1; i < std::min(reader.frameCount(), 500); ++i)
        intervals.push_back(std::chrono::duration<double>(reader.frameTime(i) - reader.frameTime(i - 1)).count());
    if (intervals.empty()) return 0;
    const auto middle = intervals.begin() + static_cast<ptrdiff_t>(intervals.size() / 2);
    std::nth_element(intervals.begin(), middle, intervals.end());
    return *middle > 0 ? 1 / *middle : 0;
}

QString timeText(std::chrono::system_clock::time_point time, bool absolute)
{
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
    return absolute ? QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString("yyyy-MM-ddTHH:mm:ss.zzzZ") : QString::number(static_cast<double>(ms) / 1000, 'f', 3) + "s";
}

} // namespace

int runStreakProbe(const QStringList& arguments)
{
    QTextStream out(stdout);
    StreakSearchSettings settings;
    QStringList files;
    for (int i = 2; i < arguments.size(); ++i)
    {
        const QString& a = arguments[i];
        if (a == "--sigma" && i + 1 < arguments.size()) settings.minSigma = arguments[++i].toDouble();
        else if (a == "--cells" && i + 1 < arguments.size()) settings.cellPixels = std::clamp(arguments[++i].toInt(), 1, 4);
        else if (a == "--mask" && i + 1 < arguments.size()) settings.mask = DetectionMask::fromText(arguments[++i].toStdString());
        else files << a;
    }
    if (files.isEmpty())
        throw std::invalid_argument("usage: SeleneWatchProbe streak-search [--sigma S] [--cells PIXELS] [--mask \"x,y,w,h;...\"] RECORDING...");
    size_t finds = 0;
    uint64_t frames = 0, pictures = 0;
    double milliseconds = 0, longest = 0, readySeconds = 0;
    for (const QString& path : files)
    {
        std::string error;
        const auto reader = openRecordingReader(std::filesystem::path(path.toStdWString()), 30, error);
        if (!reader) throw std::runtime_error(error);
        const QFileInfo file(path);
        const QString name = file.fileName() == "event.ser" ? file.dir().dirName() : file.fileName();
        const double fps = framesPerSecond(*reader);
        settings.framesTogether = FaintStreakSearch::framesTogether(fps);
        FaintStreakSearch search(settings);
        std::map<int, FaintStreak> found;
        Frame frame;
        frame.data.resize(reader->frameBytes());
        for (int position = 0; position < reader->frameCount(); ++position)
        {
            if (!reader->readFrame(position, frame, error)) throw std::runtime_error(error);
            frame.frameIndex = reader->frameNumber(position);
            frame.timestamp = reader->frameTime(position);
            QElapsedTimer timer;
            timer.start();
            for (FaintStreak& find : search.add(frame)) found[find.id] = std::move(find);
            const double ms = static_cast<double>(timer.nsecsElapsed()) / 1e6;
            milliseconds += ms;
            longest = std::max(longest, ms);
            ++frames;
        }
        for (const auto& [id, find] : found)
        {
            const StreakPlace &first = find.places.front(), &last = find.places.back();
            out << name << " " << timeText(first.firstTime, reader->hasAbsoluteTime()) << " frames=" << first.firstFrame << "-" << last.lastFrame
                << " from=" << qRound(first.x) << "," << qRound(first.y) << " to=" << qRound(last.x) << "," << qRound(last.y)
                << " speed=" << qRound(find.pixelsPerSecond) << " sigma=" << QString::number(find.sigma, 'f', 1) << " pictures=" << find.places.size()
                << " together=" << settings.framesTogether << "\n";
        }
        finds += found.size();
        pictures += search.counts().pictures;
        readySeconds += std::chrono::duration<double>(search.counts().ready).count();
    }
    out << "total recordings=" << files.size() << " frames=" << frames << " pictures=" << pictures << " ready_minutes=" << QString::number(readySeconds / 60, 'f', 1)
        << " finds=" << finds << " finds_per_hour=" << (readySeconds > 0 ? QString::number(static_cast<double>(finds) * 3600 / readySeconds, 'f', 1) : QString("unknown"))
        << " ms_per_frame=" << QString::number(milliseconds / static_cast<double>(std::max<uint64_t>(1, frames)), 'f', 2)
        << " longest_ms=" << QString::number(longest, 'f', 1) << "\n";
    return 0;
}
