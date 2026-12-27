#include "simulation/simulated_camera.h"

#include <algorithm>
#include <stdexcept>
#include <thread>

namespace {

// Frames that the camera keeps for a program that is late.
constexpr int kKeptFrames = 4;

} // namespace

SimulatedCameraApi::SimulatedCameraApi(std::shared_ptr<SimulatedSky> sky)
    : sky_(std::move(sky))
{
    for (const SimulatedSensor& sensor : {simulatedAsi120(), simulatedAsi178()})
    {
        ZwoSettings settings;
        settings.width = sensor.width;
        settings.height = sensor.height;
        settings.controls = {{ZwoControl::Exposure, 30000}, {ZwoControl::Gain, sensor.startGain},
            {ZwoControl::Offset, sensor.startOffset}, {ZwoControl::Bandwidth, 100}};
        cameras_.push_back({sensor, settings});
    }
}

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
    // A changed exposure begins now; it does not hurry the frame under way.
    if (kind == ZwoControl::Exposure) due_ = Clock::now() + std::chrono::microseconds(value);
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
    std::lock_guard lock(mutex_);
    const Camera& c = camera(id);
    const int bin = c.settings.bin;
    sky_->setCamera(c.sensor, {c.settings.x * bin, c.settings.y * bin, c.settings.width * bin, c.settings.height * bin});
    dropped_ = 0;
    due_ = {};
}

bool SimulatedCameraApi::read(int id, std::span<uint8_t> destination, int waitMs)
{
    using namespace std::chrono;
    const auto latest = Clock::now() + milliseconds(waitMs);
    // The first light takes a moment, as a real camera does after it is opened.
    while (!sky_->ready())
    {
        if (const std::string problem = sky_->problem(); !problem.empty()) throw std::runtime_error(problem);
        if (Clock::now() >= latest) return false;
        std::this_thread::sleep_for(milliseconds(5));
    }
    SimulatedSky::Exposure exposure;
    Clock::time_point due;
    Clock::duration interval;
    {
        std::lock_guard lock(mutex_);
        const Camera& c = camera(id);
        const auto value = [&](ZwoControl kind) { return static_cast<double>(c.settings.controls.at(kind)); };
        exposure = {value(ZwoControl::Exposure) / 1e6, value(ZwoControl::Gain), value(ZwoControl::Offset), c.settings.bin, c.settings.format};
        const double transfer = static_cast<double>(destination.size()) / (c.sensor.bytesPerSecond * value(ZwoControl::Bandwidth) / 100);
        interval = std::max(duration_cast<Clock::duration>(duration<double>(std::max(exposure.seconds, transfer))), drawing_ + drawing_ / 8);
        const auto now = Clock::now();
        if (due_ == Clock::time_point{}) due_ = now + interval;
        if (now - due_ > kKeptFrames * interval)
        {
            const auto lost = (now - due_) / interval - kKeptFrames + 1;
            dropped_ += static_cast<int>(lost);
            due_ += lost * interval;
        }
        due = due_;
    }
    if (due > latest)
    {
        std::this_thread::sleep_until(latest);
        return false;
    }
    const auto began = Clock::now();
    sky_->draw(destination, exposure, due);
    const auto drawn = Clock::now();
    if (drawn < due) std::this_thread::sleep_until(due);
    std::lock_guard lock(mutex_);
    drawing_ = (3 * drawing_ + (drawn - began)) / 4;
    // Unless a new exposure began meanwhile.
    if (due_ == due) due_ = due + interval;
    return true;
}

int SimulatedCameraApi::dropped(int)
{
    std::lock_guard lock(mutex_);
    return dropped_;
}
