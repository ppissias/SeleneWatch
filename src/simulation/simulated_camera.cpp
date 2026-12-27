#include "simulation/simulated_camera.h"

#include <algorithm>
#include <stdexcept>

namespace {

// Frames that the camera keeps for a program that is late: four, or fewer when they are large.
constexpr size_t kKeptFrames = 4;
constexpr size_t kKeptBytes = 128 * 1024 * 1024;

} // namespace

SimulatedCameraApi::SimulatedCameraApi(std::shared_ptr<SimulatedSky> sky)
    : sky_(std::move(sky))
{
    for (const SimulatedSensor& sensor : simulatedSensors())
    {
        ZwoSettings settings;
        settings.width = sensor.width;
        settings.height = sensor.height;
        settings.controls = {{ZwoControl::Exposure, 30000}, {ZwoControl::Gain, sensor.startGain},
            {ZwoControl::Offset, sensor.startOffset}, {ZwoControl::Bandwidth, 100}};
        cameras_.push_back({sensor, settings});
    }
}

SimulatedCameraApi::~SimulatedCameraApi() { stopVideo(0); }

SimulatedCameraApi::Camera& SimulatedCameraApi::camera(int id)
{
    if (id < 0 || id >= static_cast<int>(cameras_.size())) throw std::runtime_error("There is no such simulated camera");
    return cameras_[id];
}

std::vector<ZwoCameraInfo> SimulatedCameraApi::cameras()
{
    std::lock_guard lock(mutex_);
    std::vector<ZwoCameraInfo> found;
    for (size_t i = 0; i < cameras_.size(); ++i)
    {
        const SimulatedSensor& sensor = cameras_[i].sensor;
        ZwoCameraInfo info;
        info.id = static_cast<int>(i);
        info.width = sensor.width;
        info.height = sensor.height;
        info.sensorBits = sensor.adcBits;
        info.name = sensor.name;
        info.bins = {1, 2};
        info.formats = {PixelFormat::Mono8, PixelFormat::Mono16};
        info.usb3 = true;
        info.testSource = true;
        info.pixelSizeUm = sensor.pixelUm;
        found.push_back(info);
    }
    return found;
}

void SimulatedCameraApi::open(int id)
{
    std::lock_guard lock(mutex_);
    (void)camera(id);
}

std::vector<ZwoControlInfo> SimulatedCameraApi::controls(int id)
{
    std::lock_guard lock(mutex_);
    const Camera& c = camera(id);
    const auto value = [&](ZwoControl kind) { return c.settings.controls.at(kind); };
    return {{ZwoControl::Exposure, "Exposure", 32, 60'000'000, value(ZwoControl::Exposure), true, false},
        {ZwoControl::Gain, "Gain", 0, c.sensor.maxGain, value(ZwoControl::Gain), true, false},
        {ZwoControl::Offset, "Offset", 0, c.sensor.maxOffset, value(ZwoControl::Offset), true, false},
        {ZwoControl::Bandwidth, "USB bandwidth", 40, 100, value(ZwoControl::Bandwidth), true, false}};
}

void SimulatedCameraApi::setControl(int id, ZwoControl kind, int64_t value)
{
    std::lock_guard lock(mutex_);
    auto& controls = camera(id).settings.controls;
    if (!controls.contains(kind)) throw std::runtime_error("The simulated camera has no such control");
    controls[kind] = value;
    if (kind != ZwoControl::Exposure) return;
    newExposure_ = true;
    changed_.notify_all();
}

ZwoSettings SimulatedCameraApi::roi(int id)
{
    std::lock_guard lock(mutex_);
    return camera(id).settings;
}

void SimulatedCameraApi::setRoi(int id, const ZwoSettings& settings)
{
    std::lock_guard lock(mutex_);
    Camera& c = camera(id);
    const auto controls = c.settings.controls;
    c.settings = settings;
    c.settings.controls = controls;
}

void SimulatedCameraApi::startVideo(int id)
{
    stopVideo(id);
    std::lock_guard lock(mutex_);
    const Camera& c = camera(id);
    const int bin = c.settings.bin;
    sky_->setCamera(c.sensor, {c.settings.x * bin, c.settings.y * bin, c.settings.width * bin, c.settings.height * bin});
    dropped_ = 0;
    newExposure_ = false;
    problem_.clear();
    thread_ = std::jthread([this, id](std::stop_token stop) { run(std::move(stop), id); });
}

void SimulatedCameraApi::stopVideo(int) noexcept
{
    if (thread_.joinable())
    {
        thread_.request_stop();
        thread_.join();
    }
    std::lock_guard lock(mutex_);
    kept_.clear();
    buffers_.clear();
}

void SimulatedCameraApi::run(std::stop_token stop, int id)
{
    std::string problem;
    try { expose(stop, id); }
    catch (const std::exception& error) { problem = error.what(); }
    if (problem.empty()) return;
    std::lock_guard lock(mutex_);
    problem_ = problem;
    changed_.notify_all();
}

void SimulatedCameraApi::expose(std::stop_token stop, int id)
{
    using namespace std::chrono;
    std::unique_lock lock(mutex_);
    // The first light takes a moment, as a real camera does after it is opened.
    while (!sky_->ready())
    {
        if (const std::string problem = sky_->problem(); !problem.empty()) throw std::runtime_error(problem);
        changed_.wait_for(lock, stop, milliseconds(5), [] { return false; });
        if (stop.stop_requested()) return;
    }
    Clock::duration drawing{};
    auto lastEnd = Clock::now(); // When the exposure before this one ended.
    while (!stop.stop_requested())
    {
        const Camera& c = camera(id);
        const ZwoSettings& s = c.settings;
        const auto value = [&](ZwoControl kind) { return static_cast<double>(s.controls.at(kind)); };
        const SimulatedSky::Exposure exposure{value(ZwoControl::Exposure) / 1e6, value(ZwoControl::Gain), value(ZwoControl::Offset), s.bin, s.format};
        const size_t bytes = frameBytes(s.width, s.height, s.format);
        const size_t most = std::clamp(kKeptBytes / bytes, size_t{2}, kKeptFrames);
        double slowest = std::max(exposure.seconds, static_cast<double>(bytes) / (c.sensor.bytesPerSecond * value(ZwoControl::Bandwidth) / 100));
        if (c.sensor.rowsPerSecond > 0) slowest = std::max(slowest, s.height * s.bin / c.sensor.rowsPerSecond);
        const auto interval = std::max(duration_cast<Clock::duration>(duration<double>(slowest)), drawing + drawing / 8);
        auto due = lastEnd + interval;

        // Drawn as late as possible, with the mount and the controls as they are then.
        const auto restarted = [this] { return newExposure_; };
        if (changed_.wait_until(lock, stop, due - drawing - drawing / 2, restarted) || stop.stop_requested())
        {
            newExposure_ = false;
            lastEnd = Clock::now();
            continue;
        }
        // No room: the program is late, and every frame until it comes back is lost.
        while (kept_.size() >= most && !stop.stop_requested())
        {
            if (changed_.wait_until(lock, stop, due, [&] { return kept_.size() < most; }) || stop.stop_requested()) break;
            ++dropped_;
            due += interval;
        }
        if (stop.stop_requested()) return;

        std::vector<uint8_t> frame;
        if (!buffers_.empty())
        {
            frame = std::move(buffers_.back());
            buffers_.pop_back();
        }
        lock.unlock();
        frame.resize(bytes);
        const auto began = Clock::now();
        sky_->draw(frame, exposure, due);
        const auto drawn = Clock::now();
        lock.lock();
        drawing = drawing == Clock::duration{} ? drawn - began : (3 * drawing + (drawn - began)) / 4;
        if (changed_.wait_until(lock, stop, due, restarted))
        {
            newExposure_ = false;
            lastEnd = Clock::now();
            continue;
        }
        if (stop.stop_requested()) return;
        kept_.push_back(std::move(frame));
        changed_.notify_all();
        // A picture that was drawn a little late does not shift the ones after it.
        lastEnd = std::max(due, drawn - interval);
    }
}

bool SimulatedCameraApi::read(int id, std::span<uint8_t> destination, int waitMs)
{
    std::unique_lock lock(mutex_);
    (void)camera(id);
    if (!changed_.wait_for(lock, std::chrono::milliseconds(waitMs), [this] { return !kept_.empty() || !problem_.empty(); })) return false;
    if (kept_.empty()) throw std::runtime_error(problem_);
    std::vector<uint8_t> frame = std::move(kept_.front());
    kept_.pop_front();
    changed_.notify_all();
    lock.unlock();
    if (frame.size() != destination.size()) throw std::runtime_error("The frame does not fit the simulated camera's region");
    std::copy(frame.begin(), frame.end(), destination.begin());
    lock.lock();
    buffers_.push_back(std::move(frame));
    return true;
}

int SimulatedCameraApi::dropped(int)
{
    std::lock_guard lock(mutex_);
    return dropped_;
}
