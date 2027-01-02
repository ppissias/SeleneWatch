#include "tools/load_probe.h"

#include "cameras/zwo_source.h"
#include "detection/faint_flash_search.h"
#include "detection/target_defaults.h"
#include "display/local_lunar_solver.h"
#include "session/session.h"
#include "simulation/simulated_camera.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>

#include <algorithm>
#include <atomic>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace std::chrono;

namespace {

// Frames that are ready, over and over, at a camera's rate. Like the SDK it keeps a few
// that wait, and counts those that are lost.
class ReadyFrames final : public FrameSource
{
public:
    ReadyFrames(std::vector<FramePtr> frames, StreamInfo info, double fps) : frames_(std::move(frames)), info_(std::move(info)), fps_(fps) {}
    ~ReadyFrames() override { stop(); }
    bool open(std::string&) override { return true; }
    StreamInfo streamInfo() const override { return info_; }
    void start(FrameSourceListener& listener) override
    {
        worker_ = std::jthread([this, &listener](std::stop_token stop) {
            constexpr uint64_t kWaiting = 4;
            const auto interval = duration_cast<steady_clock::duration>(duration<double>(1 / fps_));
            const auto began = steady_clock::now();
            for (uint64_t next = 0, lost = 0; !stop.stop_requested(); ++next)
            {
                const auto now = steady_clock::now();
                const auto finished = static_cast<uint64_t>((now - began) / interval); // Of the camera.
                if (finished > next + kWaiting)
                {
                    lost += finished - next - kWaiting;
                    next = finished - kWaiting;
                }
                std::this_thread::sleep_until(began + (next + 1) * interval);
                const Frame& ready = *frames_[next % frames_.size()];
                auto frame = pool_.acquire(ready.data.size());
                BudgetVector<uint8_t> data = std::move(frame->data);
                *frame = Frame{};
                frame->data = std::move(data);
                std::copy(ready.data.begin(), ready.data.end(), frame->data.begin());
                frame->width = ready.width;
                frame->height = ready.height;
                frame->format = ready.format;
                frame->significantBits = ready.significantBits;
                frame->alignment = ready.alignment;
                frame->bayer = ready.bayer;
                frame->testSource = true;
                frame->timestamp = system_clock::now();
                frame->timestampKnown = true;
                frame->steadyTimestamp = steady_clock::now();
                frame->frameIndex = next;
                frame->sourceDroppedFrames = lost;
                listener.onFrame(std::move(frame));
            }
        });
    }
    void stop() override
    {
        worker_.request_stop();
        if (worker_.joinable()) worker_.join();
    }

private:
    std::vector<FramePtr> frames_;
    StreamInfo info_;
    double fps_;
    std::jthread worker_;
};

// Keeps the first frames of a camera.
struct Collector final : FrameSourceListener
{
    explicit Collector(size_t many) : wanted(many) {}
    void onFrame(std::shared_ptr<Frame> frame) override
    {
        if (frames.size() < wanted) frames.push_back(std::move(frame));
        if (frames.size() == wanted) done = true;
    }
    void onDiscontinuity() override {}
    void onEnded() override { done = true; }
    void onFailed(const std::string& message) override { failure = message; done = true; }
    size_t wanted;
    std::vector<FramePtr> frames;
    std::string failure;
    std::atomic<bool> done{false};
};

// The mean time of the faint search for one frame, in ms, after it has learned the picture.
double faintSearchMs(const std::vector<FramePtr>& frames, double fps)
{
    FaintSearchSettings settings;
    settings.ignoreAboveShare = 0.3;
    FaintFlashSearch search(settings);
    constexpr int kLearning = 45, kMeasured = 40;
    qint64 spent = 0;
    for (int i = 0; i < kLearning + kMeasured; ++i)
    {
        // The pictures are shared, only their times are new. The search reads the interval between them.
        auto frame = std::make_shared<Frame>(*frames[static_cast<size_t>(i) % frames.size()]);
        frame->timestamp = system_clock::time_point{} + duration_cast<system_clock::duration>(duration<double>(i / fps));
        frame->steadyTimestamp = {};
        QElapsedTimer timer;
        timer.start();
        search.add(frame);
        if (i >= kLearning) spent += timer.nsecsElapsed();
    }
    return static_cast<double>(spent) / 1e6 / kMeasured;
}

} // namespace

int runLoadProbe(const QStringList& arguments)
{
    QTextStream out(stdout);
    const auto valueOf = [&](const QString& name, double otherwise) {
        const auto at = arguments.indexOf(name);
        return at > 0 && at + 1 < arguments.size() ? arguments[at + 1].toDouble() : otherwise;
    };
    const auto has = [&](const char* name) { return arguments.contains(QLatin1String(name)); };
    const auto sensors = simulatedSensors();
    const auto sensor = std::find_if(sensors.begin(), sensors.end(), [&](const SimulatedSensor& s) {
        return arguments.size() > 3 && QString::fromStdString(s.name).contains(arguments[3], Qt::CaseInsensitive);
    });
    if (sensor == sensors.end())
        throw std::invalid_argument("Usage: SeleneWatchProbe camera-load OUTPUT ASI120|ASI174|ASI178|ASI533|ASI2600 [--seconds N] [--exposure MS] [--fps N] "
            "[--raw16] [--live] [--monitoring] [--enhanced] [--no-stabilize] [--no-faint] [--ignore SHARE] [--ram GIB] [--sky]");

    auto maps = std::make_shared<LocalLunarSolver>();
    if (!maps->loadMaps()) throw std::runtime_error("The lunar maps cannot be read.");
    auto sky = std::make_shared<SimulatedSky>(maps);
    SimulatedSkySettings evening;
    evening.moonAgeDays = 4;
    evening.focalLengthMm = 1200;
    sky->setSettings(evening);
    auto api = std::make_shared<SimulatedCameraApi>(sky);
    ZwoProfile profile;
    for (const ZwoCameraInfo& info : api->cameras())
        if (info.name == sensor->name) profile = ZwoSource::inspect(api, info.id);
    if (profile.camera.name.empty()) throw std::runtime_error("The simulated camera is not there.");
    ZwoSettings settings = profile.current;
    settings.controls[ZwoControl::Exposure] = static_cast<int64_t>(1000 * valueOf("--exposure", 33));
    settings.format = has("--raw16") ? PixelFormat::Mono16 : PixelFormat::Mono8;

    std::unique_ptr<FrameSource> source;
    std::optional<double> faintMs;
    if (has("--live")) source = std::make_unique<ZwoSource>(api, profile, settings);
    else
    {
        ZwoSource drawing(api, profile, settings);
        std::string error;
        if (!drawing.open(error)) throw std::runtime_error(error);
        Collector collector(12);
        drawing.start(collector);
        while (!collector.done) std::this_thread::sleep_for(milliseconds(20));
        drawing.stop();
        if (!collector.failure.empty()) throw std::runtime_error(collector.failure);
        const double bytes = static_cast<double>(collector.frames.front()->data.size());
        double fastest = std::min(1000 / valueOf("--exposure", 33), sensor->bytesPerSecond / bytes);
        if (sensor->rowsPerSecond > 0) fastest = std::min(fastest, sensor->rowsPerSecond / sensor->height);
        const double fps = valueOf("--fps", fastest);
        if (!has("--no-faint") && !has("--sky")) faintMs = faintSearchMs(collector.frames, fps);
        source = std::make_unique<ReadyFrames>(collector.frames, drawing.streamInfo(), fps);
    }

    QObject context;
    QString failure;
    Session::Notifications notices;
    notices.failed = [&](const QString& reason) { failure = reason; };
    Session session(&context, arguments[2], std::move(notices));
    CaptureSettings capture;
    // The fast sky watch gets the same pictures. The time does not depend on what they show.
    const Watch watch = has("--sky") ? Watch::Sky : Watch::MoonFlashes;
    capture.target = watchTarget(watch);
    capture.memoryBytes = static_cast<size_t>(valueOf("--ram", 2) * 1024 * 1024 * 1024);
    session.setCaptureSettings(capture);
    session.setWatch(watch);
    DetectionSettings detection = defaultDetectionSettings(watch);
    detection.sigma = 12; // Nothing is there to be found.
    if (watch == Watch::MoonFlashes)
    {
        detection.stabilizeDetection = !has("--no-stabilize");
        detection.enhancedFlashes = has("--enhanced");
        detection.ignoreAboveShare = valueOf("--ignore", 0.3);
    }
    session.setDetectionSettings(detection);
    session.setFaintSearch(!has("--no-faint"));
    session.setFaintMeteors(!has("--no-faint"));
    session.setSource(std::move(source));
    QString error;
    if (!session.start(error, has("--monitoring") ? Session::Mode::Monitoring : Session::Mode::Preview)) throw std::runtime_error(error.toStdString());

    QElapsedTimer timer;
    const auto wait = [&](double seconds) {
        timer.start();
        while (timer.elapsed() < 1000 * seconds && failure.isEmpty()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
    };
    wait(5); // The detector learns.
    const uint64_t framesBefore = session.acquiredFrames();
    const uint64_t lostBefore = session.droppedFrames().value_or(0);
    const double seconds = valueOf("--seconds", 10);
    wait(seconds / 2);
    if (has("--sky") && has("--monitoring")) (void)session.requestManualSave(); // A clip is saved meanwhile.
    wait(seconds / 2);
    const ProcessingReading reading = session.processing();
    const uint64_t frames = session.acquiredFrames() - framesBefore, lost = session.droppedFrames().value_or(0) - lostBefore;
    const FaintFlashWatch::Status faint = session.faintSearchStatus();
    const FaintMeteorWatch::Status meteors = session.faintMeteorStatus();
    session.stop();
    if (!failure.isEmpty()) throw std::runtime_error(failure.toStdString());
    out << QString("%1 %2 %3 | %4 fps, lost %5 of %6 (%7%) | ms a frame: total %8 (p95 %9), detector %10, stabilization %11, fits %12%13%14\n")
        .arg(QString::fromStdString(sensor->name).section(' ', 1), has("--raw16") ? "RAW16" : "RAW8", arguments.mid(4).join(' '))
        .arg(static_cast<double>(frames) / seconds, 0, 'f', 1).arg(lost).arg(frames + lost)
        .arg(100.0 * static_cast<double>(lost) / static_cast<double>(std::max<uint64_t>(1, frames + lost)), 0, 'f', 0)
        .arg(reading.mean.total, 0, 'f', 1).arg(reading.p95Ms, 0, 'f', 1).arg(reading.mean.detector, 0, 'f', 1)
        .arg(reading.mean.alignment, 0, 'f', 1).arg(reading.mean.fits, 0, 'f', 1)
        .arg(faintMs ? QString(" | faint search alone %1").arg(*faintMs, 0, 'f', 1) : QString())
        .arg(faint.active ? QString(" | in the watch %1 searched, %2 skipped%3").arg(faint.searched).arg(faint.skipped).arg(faint.problem.isEmpty() ? "" : ", " + faint.problem) : QString());
    if (meteors.active) out << "    " << faintMeteorLine(meteors) << " Cells of " << meteors.cellPixels << " pixels.\n";
    return 0;
}
