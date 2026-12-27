#pragma once

#include "cameras/zwo_api.h"
#include "simulation/simulated_sky.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

// Feature-118: a camera that is not there, behind the interface of the real one, so
// that frames take the whole normal way: ZwoSource, the camera panel, live controls
// and ROI. Its frames are marked as a test source. It needs no SDK and no USB.
//
// It delivers a frame at the end of each exposure, or as fast as its USB connection
// allows. Like the SDK it keeps a few frames when the program is late, and then
// loses some and counts them.
class SimulatedCameraApi final : public ZwoApi
{
public:
    explicit SimulatedCameraApi(std::shared_ptr<SimulatedSky> sky);

    [[nodiscard]] SimulatedSky& sky() const { return *sky_; }

    std::string version() const override { return "simulated"; }
    std::vector<ZwoCameraInfo> cameras() override;
    void open(int id) override;
    void initialize(int) override {}
    void close(int) noexcept override {}
    std::string serial(int) override { return {}; }
    std::vector<ZwoControlInfo> controls(int id) override;
    void setControl(int id, ZwoControl kind, int64_t value) override;
    ZwoSettings roi(int id) override;
    void setRoi(int id, const ZwoSettings& settings) override;
    void disableDarkSubtract(int) override {}
    void normalMode(int) override {}
    void startVideo(int id) override;
    void stopVideo(int) noexcept override {}
    bool read(int id, std::span<uint8_t> destination, int waitMs) override;
    int dropped(int) override;

private:
    using Clock = std::chrono::steady_clock;
    struct Camera
    {
        SimulatedSensor sensor;
        ZwoSettings settings;
    };
    [[nodiscard]] Camera& camera(int id);

    std::shared_ptr<SimulatedSky> sky_;
    mutable std::mutex mutex_;
    std::vector<Camera> cameras_;
    int dropped_{0};
    Clock::time_point due_{};
    Clock::duration drawing_{};
};
