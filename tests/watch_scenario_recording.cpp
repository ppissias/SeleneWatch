#include "tests/watch_scenario_recording.h"

#include "recording/ser_reader.h"
#include "recording/ser_writer.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace {

// Forwards and backwards through 0 … end, without showing an end twice.
int thereAndBack(int step, int end)
{
    const int place = step % (2 * end);
    return place <= end ? place : 2 * end - place;
}

// What triggered may already show faintly on the last frames before the trigger,
// so these are shown only once, just before it.
constexpr int kNotQuiet = 10;

// The clip's frame that is shown as frame number of the recording. Counted from
// the trigger, so that the frames just before it are in their real order.
int clipFrame(const RealClip& clip, int number, int triggerNumber)
{
    const int after = number - triggerNumber;
    if (after < 0) return -after <= clip.trigger ? clip.trigger + after : thereAndBack(-after - clip.trigger, clip.trigger - kNotQuiet);
    if (clip.trigger + after <= clip.quietTo) return clip.trigger + after;
    return clip.quietTo - thereAndBack(clip.trigger + after - clip.quietTo, clip.quietTo - clip.quietFrom);
}

void drawFlash(Frame& frame, QPointF at, double peak, double fwhmPx)
{
    const double sigma = fwhmPx / 2.3548;
    const int reach = static_cast<int>(std::ceil(4 * sigma));
    const int cx = static_cast<int>(std::lround(at.x())), cy = static_cast<int>(std::lround(at.y()));
    for (int y = std::max(0, cy - reach); y <= std::min(frame.height - 1, cy + reach); ++y)
        for (int x = std::max(0, cx - reach); x <= std::min(frame.width - 1, cx + reach); ++x)
        {
            uint8_t& pixel = frame.data[static_cast<size_t>(y) * frame.width + x];
            const double light = peak * std::exp(-0.5 * (std::pow(x - at.x(), 2) + std::pow(y - at.y(), 2)) / (sigma * sigma));
            pixel = static_cast<uint8_t>(std::min(255.0, pixel + std::round(light)));
        }
}

} // namespace

QString makeRecording(const RealClip& clip, const ScenarioTelescope& telescope, const QList<ScenarioFlash>& flashes,
    double seconds, const QString& recording, const QString& frameList)
{
    using namespace std::chrono;
    SerReader reader;
    std::string error;
    if (!reader.open(clip.file.toStdWString(), telescope.fps, error)) return QString::fromStdString(error);
    const int lastFrame = reader.frameCount() - 1;
    if (clip.trigger <= kNotQuiet || clip.quietFrom <= clip.trigger || clip.quietTo <= clip.quietFrom || clip.quietTo > lastFrame || !reader.hasAbsoluteTime())
        return "This is not the clip that the scenario was written for: " + clip.file;
    const auto interval = (reader.frameTime(lastFrame) - reader.frameTime(0)) / lastFrame;
    const auto numberAt = [&](double ms) { return static_cast<int>(std::lround(ms / duration<double, std::milli>(interval).count())); };
    const auto real = std::find_if(flashes.begin(), flashes.end(),
        [&](const auto& f) { return f.real && !f.hiddenAt.contains(telescope.name); });
    const int triggerNumber = real != flashes.end() ? numberAt(static_cast<double>(real->utcMs)) : numberAt(seconds * 1000);

    std::vector<Frame> source(static_cast<size_t>(clip.quietTo) + 1);
    for (int i = 0; i <= clip.quietTo; ++i)
    {
        source[static_cast<size_t>(i)].data.resize(reader.frameBytes());
        if (!reader.readFrame(i, source[static_cast<size_t>(i)], error)) return QString::fromStdString(error);
        if (source[static_cast<size_t>(i)].format != PixelFormat::Mono8) return "The clip does not have 8 bits: " + clip.file;
    }

    QFile output(recording), list(frameList);
    if (!output.open(QIODevice::WriteOnly) || !list.open(QIODevice::WriteOnly)) return "The recording cannot be written: " + recording;
    list.write("utc_ms,late_ms,sha1,flash\n");
    SerWriter writer(output);
    QString failed;
    Frame changed;
    const int frames = numberAt(seconds * 1000);
    for (int number = 0; number < frames; ++number)
    {
        Frame* frame = &source[static_cast<size_t>(clipFrame(clip, number, triggerNumber))];
        QString shown;
        for (const ScenarioFlash& flash : flashes)
        {
            const int begins = numberAt(static_cast<double>(flash.utcMs));
            if (flash.hiddenAt.contains(telescope.name) || number < begins || number >= begins + flash.frames) continue;
            shown = flash.id;
            if (flash.real) break;
            const auto at = flash.pixelIn(telescope);
            if (!at) return "Flash " + flash.id + " is on the far side of the Moon";
            changed = *frame;
            drawFlash(changed, *at, flash.strengthIn(telescope) * telescope.noise, flash.widthIn(telescope));
            frame = &changed;
            break;
        }
        frame->timestamp = reader.frameTime(0) + number * interval;
        frame->timestampKnown = true;
        if (number == 0 && !writer.start(*frame, "TEST recording " + telescope.name.toStdString(), failed)) return failed;
        if (!writer.append(*frame, failed)) return failed;
        const QByteArray checksum = QCryptographicHash::hash(
            QByteArrayView(reinterpret_cast<const char*>(frame->data.data()), static_cast<qsizetype>(frame->data.size())), QCryptographicHash::Sha1);
        const double utc = duration<double, std::milli>(frame->timestamp.time_since_epoch()).count();
        list.write(QByteArray::number(utc, 'f', 1) + ",0," + checksum.toHex() + ',' + shown.toUtf8() + '\n');
    }
    if (!writer.finish(failed)) return failed;
    return list.flush() && output.flush() ? QString{} : "The recording could not be written completely: " + recording;
}
