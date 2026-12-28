// Rebuilds the lunar flash candidate worksheets (flash-N.html) of a saved
// Moon watch from the files the watch already holds: each clip's event.ser
// (the frames) and event.txt (its trigger records, stream and site). It
// calls the same writeFlashPhotometry the live capture calls after closing a
// clip, so the pages, including the Feature-81 neighbour-light evidence and
// the offline lunar solve, are what today's build writes.
//
// The SER, event.txt and every other clip file are only read. Existing
// flash-*.html files of the selected clips are replaced; keep a copy first
// when the old pages matter.
//
// Only brightening triggers of a watch without darkening get a worksheet, as
// in the live capture. A clip with none (a shadows watch, wide or manual
// triggers only) is skipped and its folder is left untouched.
//
// This is a one-off tool for watches saved before the current worksheets. It
// is not maintained and will be retired: do not extend it, and do not rely on
// it tracking later changes to the event.txt format.
//
// Usage: SeleneWatchFlashReplay <watch-folder> [--clip <clip-folder-name>]...

#include "capture/event_clip.h"
#include "recording/event_metadata.h"
#include "recording/flash_photometry.h"
#include "recording/ser_reader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTextStream>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::system_clock;

struct LedgerRow
{
    uint64_t frameIndex{0};
    QString utc;
    std::optional<uint64_t> dropped;
};

std::optional<Clock::time_point> parseUtc(const QString& text)
{
    const QDateTime time = QDateTime::fromString(text, Qt::ISODateWithMs);
    if (!time.isValid()) return std::nullopt;
    return Clock::time_point(std::chrono::milliseconds(time.toMSecsSinceEpoch()));
}

// "(a,b)" or "(a,b,c,d)" as numbers.
QList<int> numbers(const QString& text)
{
    QList<int> values;
    for (const QString& part : QString(text).remove('(').remove(')').split(',', Qt::SkipEmptyParts))
        values << part.toInt();
    return values;
}

StabilizationState stabilizationOf(const QString& name)
{
    if (name == "locked") return StabilizationState::Locked;
    if (name == "grace_hold") return StabilizationState::GraceHold;
    if (name == "lost_fallback") return StabilizationState::LostFallback;
    return StabilizationState::Off;
}

std::optional<double> optionalDouble(const QMap<QString, QString>& info, const char* key)
{
    bool ok = false;
    const double value = info.value(QString::fromLatin1(key)).toDouble(&ok);
    return ok ? std::optional<double>(value) : std::nullopt;
}

std::string utf8(const QString& value) { return value.toStdString(); }

struct Loaded
{
    EventClip clip;
    // flash_support_N as event.txt recorded it, to compare with the new result.
    QStringList expectedSupport;
    // No trigger the live capture writes a worksheet for: nothing was read.
    bool noFlashTrigger{false};
};

// The live capture writes a worksheet for a brightening trigger of a watch
// without darkening, and for a find of the faint search (writeFlashPhotometry).
// event.txt's trigger record says which it is: kind=faint, or kind=automatic
// with darkening=yes when darkening was on. Records
// written before Feature-9 (14 November 2026) have no kind; every trigger was
// then a brightening one.
bool isFlashTrigger(const QString& record)
{
    const QString line = " " + record;
    const QString kind = EventMetadata::field(line, "kind");
    return kind == "faint" || ((kind.isEmpty() || kind == "automatic") && EventMetadata::field(line, "darkening") != "yes");
}

// Reads one clip's event.txt and event.ser into the EventClip the live capture
// handed to writeFlashPhotometry.
bool loadClip(const QDir& watchRoot, const QString& name, Loaded& loaded, QString& error)
{
    const QString relative = "clips/" + name;
    const QDir clipDir(watchRoot.filePath(relative));
    const EventMetadata::Clip meta = EventMetadata::inspect(watchRoot, relative, "event.txt", true);
    if (meta.info.isEmpty() && meta.triggers.isEmpty() && meta.frameIndices.empty())
    {
        error = "cannot read " + QDir::toNativeSeparators(clipDir.filePath("event.txt"));
        return false;
    }
    if (meta.info.contains("invalid_ledger"))
    {
        error = "event.txt has an invalid frame ledger";
        return false;
    }
    if (std::none_of(meta.triggers.cbegin(), meta.triggers.cend(), isFlashTrigger))
    {
        loaded.noFlashTrigger = true;
        return true;
    }

    // The frame ledger: "0000 <frame index> <UTC> ... sdk_dropped_frames=<n> ...".
    QFile metadata(clipDir.filePath("event.txt"));
    if (!metadata.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        error = "cannot open event.txt: " + metadata.errorString();
        return false;
    }
    std::vector<LedgerRow> ledger;
    QTextStream in(&metadata);
    while (!in.atEnd())
    {
        const QString line = in.readLine();
        if (line.isEmpty() || !line[0].isDigit()) continue;
        const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
        if (parts.size() < 3)
        {
            error = "malformed frame ledger line: " + line.left(60);
            return false;
        }
        LedgerRow row;
        bool ok = false;
        row.frameIndex = parts[1].toULongLong(&ok);
        if (!ok)
        {
            error = "malformed frame index in the ledger: " + parts[1];
            return false;
        }
        row.utc = parts[2];
        for (qsizetype i = 3; i < parts.size(); ++i)
        {
            if (!parts[i].startsWith("sdk_dropped_frames=")) continue;
            bool dropsOk = false;
            const uint64_t drops = parts[i].section('=', 1).toULongLong(&dropsOk);
            if (dropsOk) row.dropped = drops;
        }
        ledger.push_back(row);
    }

    SerReader reader;
    std::string readerError;
    const QFileInfo ser(clipDir.filePath("event.ser"));
    if (!ser.isFile())
    {
        error = "no event.ser";
        return false;
    }
    if (!reader.open(std::filesystem::path(ser.absoluteFilePath().toStdWString()), 30.0, readerError))
    {
        error = "event.ser: " + QString::fromStdString(readerError);
        return false;
    }
    if (static_cast<size_t>(reader.frameCount()) != ledger.size())
    {
        error = QString("event.ser has %1 frames but event.txt lists %2").arg(reader.frameCount()).arg(ledger.size());
        return false;
    }

    EventClip& clip = loaded.clip;
    const bool testSource = meta.info.value("contains_test_signal") == "yes";
    clip.frames.reserve(ledger.size());
    for (int i = 0; i < reader.frameCount(); ++i)
    {
        auto frame = std::make_shared<Frame>();
        frame->data.resize(reader.frameBytes());
        std::string frameError;
        if (!reader.readFrame(i, *frame, frameError))
        {
            error = "event.ser frame " + QString::number(i) + ": " + QString::fromStdString(frameError);
            return false;
        }
        const LedgerRow& row = ledger[static_cast<size_t>(i)];
        frame->frameIndex = row.frameIndex;
        // The SER trailer keeps each frame time to 100 ns, as the ledger's ser_utc_ticks
        // does. event.txt prints whole milliseconds, so read the trailer when it is there.
        if (reader.hasFrameTimes() && reader.hasAbsoluteTime())
        {
            frame->timestamp = reader.frameTime(i);
            frame->timestampKnown = true;
        }
        else if (const auto when = parseUtc(row.utc))
        {
            frame->timestamp = *when;
            frame->timestampKnown = true;
        }
        else
        {
            frame->timestampKnown = false;
        }
        frame->fallbackTiming = false;
        frame->replayed = false;
        frame->testSource = testSource;
        frame->sourceDroppedFrames = row.dropped;
        clip.frames.push_back(std::move(frame));
    }

    // Triggers, in the order event.txt records them.
    for (const QString& record : meta.triggers)
    {
        const QString line = " " + record;
        const auto f = [&](const char* key) { return EventMetadata::field(line, key); };
        ClipTrigger trigger;
        // The kind and the darkening setting as event_writer's triggerFields
        // wrote them, so writeFlashPhotometry skips shadow and wide triggers
        // exactly as the live capture did.
        const QString kind = f("kind");
        trigger.kind = kind == "manual" ? TriggerKind::Manual : kind == "faint" ? TriggerKind::Faint : TriggerKind::Automatic;
        trigger.faint.score = f("faint_score").toDouble();
        trigger.faint.widthPixels = f("faint_width_px").toDouble();
        trigger.faint.id = f("faint_id").toInt();
        trigger.faint.framesSummed = std::max(1, f("faint_frames_summed").toInt());
        trigger.faint.frameIndex = f("trigger_frame_index").toULongLong();
        trigger.faint.searchWidthPixels = f("faint_search_width_px").toDouble();
        for (const QString& reading : f("faint_readings").split(',', Qt::SkipEmptyParts))
            trigger.faint.readings.push_back({reading.section(':', 0, 0).toULongLong(), reading.section(':', 1, 1).toFloat()});
        if (kind == "darkening") trigger.change = ChangeKind::Fall;
        else if (kind == "brightening") trigger.change = ChangeKind::LargeRise;
        else if (kind == "large_darkening") trigger.change = ChangeKind::LargeFall;
        else trigger.change = ChangeKind::Rise;
        trigger.settings.darkening = f("darkening") == "yes";
        trigger.onsetFrameIndex = f("onset_frame_index").toULongLong();
        trigger.triggerFrameIndex = f("trigger_frame_index").toULongLong();
        if (const auto when = parseUtc(f("trigger_time")))
        {
            trigger.triggerTime = *when;
            trigger.timestampKnown = true;
        }
        else
        {
            trigger.timestampKnown = false;
        }
        trigger.brightPixelCount = f("bright_pixel_count").toInt();
        trigger.peakSigma = f("peak_sigma").toDouble();
        trigger.noiseFloor = f("noise_floor_adu").toDouble();
        if (const QList<int> peak = numbers(f("peak")); peak.size() == 2)
        {
            trigger.peakX = peak[0];
            trigger.peakY = peak[1];
        }
        if (const QList<int> box = numbers(f("box")); box.size() == 4)
        {
            trigger.boxX = box[0];
            trigger.boxY = box[1];
            trigger.boxWidth = box[2];
            trigger.boxHeight = box[3];
        }
        trigger.continuesPreviousClip = line.contains(" continues_previous_clip");
        trigger.stabilizationState = stabilizationOf(f("stabilization_state"));
        clip.triggers.push_back(trigger);
    }

    // What the live capture stores beside the clip, from event.txt's header.
    const auto info = [&](const char* key) { return utf8(meta.info.value(QString::fromLatin1(key))); };
    StreamInfo& stream = clip.stream;
    stream.source = info("source");
    stream.camera = info("camera");
    stream.serial = info("camera_serial");
    stream.sdkVersion = info("camera_sdk_version");
    stream.deviceId = info("camera_device_id");
    stream.transferSpeed = info("transfer_speed");
    stream.exposure = info("exposure");
    stream.gain = info("gain");
    stream.offset = info("offset");
    stream.binning = info("binning");
    stream.roi = info("roi");
    stream.sensorBits = info("sensor_adc_bits");
    stream.sampleLayout = info("sample_layout_policy");
    stream.usbBandwidth = info("usb_bandwidth");
    stream.highSpeed = info("high_speed");
    stream.frameRate = info("frame_rate");
    stream.frameTime = info("frame_time");
    stream.frameIndex = info("frame_index");
    stream.conversion = info("conversion");

    ObservingSite& site = clip.site;
    site.observer = info("observer");
    site.site = info("site");
    site.telescope = info("telescope");
    site.latitudeDeg = optionalDouble(meta.info, "site_latitude_deg");
    site.longitudeDeg = optionalDouble(meta.info, "site_longitude_deg");
    site.heightM = optionalDouble(meta.info, "site_height_m");
    site.apertureMm = meta.info.value("aperture_mm").toDouble();
    site.focalLengthMm = meta.info.value("focal_length_mm").toDouble();
    site.pixelSizeUm = meta.info.value("pixel_size_um").toDouble();

    clip.clockRecord = info("clock_check");
    {
        const QString line = " " + meta.info.value("point_width");
        PointWidth width;
        width.fwhmPixels = EventMetadata::field(line, "fwhm_px").toDouble();
        width.source = utf8(EventMetadata::field(line, "source"));
        width.detail = utf8(EventMetadata::field(line, "detail"));
        clip.pointWidth = width;
    }
    clip.captureSettings = CaptureSettings{};
    clip.captureSettings.target = Target::Moon;

    for (int i = 1; i <= static_cast<int>(clip.triggers.size()); ++i)
        loaded.expectedSupport << meta.info.value(QString("flash_support_%1").arg(i));
    return true;
}

void usage(QTextStream& out)
{
    out << "SeleneWatchFlashReplay - rebuild the Flash Analysis pages of a saved Moon watch\n"
           "Usage: SeleneWatchFlashReplay <watch-folder> [--clip <clip-folder-name>]...\n"
           "Rewrites clips/<clip>/flash-N.html from each clip's event.ser and event.txt with the\n"
           "current writeFlashPhotometry, including the neighbour-light evidence and lunar solve.\n"
           "The SER, event.txt and other clip files are only read. Back up old Flash Analysis pages first.\n";
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);
    const QStringList args = app.arguments();
    if (args.size() < 2)
    {
        usage(out);
        return 2;
    }
    const QDir watch(QFileInfo(args[1]).absoluteFilePath());
    QStringList only;
    for (qsizetype i = 2; i < args.size(); ++i)
    {
        if (args[i] == "--clip" && i + 1 < args.size()) only << args[++i];
        else if (args[i].startsWith("--clip=")) only << args[i].mid(7);
        else
        {
            err << "Unknown option: " << args[i] << "\n";
            usage(out);
            return 2;
        }
    }
    const QDir clipsDir(watch.filePath("clips"));
    if (!clipsDir.exists())
    {
        err << "No clips folder in " << watch.absolutePath() << "\n";
        return 1;
    }
    QStringList names;
    for (const QString& name : clipsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (only.isEmpty() || only.contains(name)) names << name;
    for (const QString& name : only)
        if (!names.contains(name)) err << "No such clip folder: " << name << "\n";

    int processed = 0, failed = 0, analyses = 0, mismatches = 0, skipped = 0;
    QMap<QString, int> supportCounts;
    for (const QString& name : names)
    {
        Loaded loaded;
        QString error;
        if (!loadClip(watch, name, loaded, error))
        {
            err << name << ": " << error << "\n";
            ++failed;
            continue;
        }
        if (loaded.noFlashTrigger)
        {
            out << name << " - no flash trigger (darkening, wide or manual only), left untouched\n";
            ++skipped;
            continue;
        }
        QDir clipDir(watch.filePath("clips/" + name));
        QStringList support;
        const QString note = writeFlashPhotometry(clipDir, loaded.clip, nullptr, nullptr, &support);
        if (note.isEmpty())
        {
            err << name << ": no Flash Analysis written\n";
            ++failed;
            continue;
        }
        const int sheets = static_cast<int>(clipDir.entryList({"flash-*.html"}, QDir::Files).size());
        ++processed;
        analyses += sheets;
        QString changed;
        for (qsizetype i = 0; i < support.size(); ++i)
        {
            if (!support[i].isEmpty()) supportCounts[support[i]] += 1;
            if (i < loaded.expectedSupport.size() && loaded.expectedSupport[i] != support[i])
            {
                ++mismatches;
                changed += QString(" [trigger %1: event.txt %2, now %3]")
                               .arg(i + 1)
                               .arg(loaded.expectedSupport[i], support[i]);
            }
        }
        out << name << " - " << loaded.clip.frames.size() << " frames, " << loaded.clip.triggers.size()
            << " triggers, " << note << "; support: " << support.join(", ") << changed << "\n";
    }
    QStringList counts;
    for (auto it = supportCounts.cbegin(); it != supportCounts.cend(); ++it)
        counts << it.key() + " " + QString::number(it.value());
    out << "Clips: " << processed << ", skipped: " << skipped << ", analyses: " << analyses << ", failed: " << failed
        << ", support: " << counts.join(", ") << ", support differs from event.txt: " << mismatches << "\n";
    return failed ? 1 : 0;
}
