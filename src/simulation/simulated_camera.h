#pragma once

#include "cameras/zwo_api.h"
#include "simulation/simulated_sky.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

// Feature-118: a camera that is not there, behind the interface of the real one, so
// that frames take the whole normal way: ZwoSource, the camera panel, live controls
// and ROI. Its frames are marked as a test source. It needs no SDK and no USB.
//
// It delivers a frame at the end of each exposure, or as fast as the sensor and its USB
// connection allow. The frames are drawn on a thread of its own, as a real camera works
// beside the program: drawing never makes the program late. A computer that cannot draw
// fast enough gives a slower camera, not lost frames. Like the SDK it keeps a few frames
// when the program is late, and then loses some and counts them.
class SimulatedCameraApi final : public ZwoApi
{
public:
    explicit SimulatedCameraApi(std::shared_ptr<SimulatedSky> sky);
    ~SimulatedCameraApi() override;

    [[nodiscard]] SimulatedSky& sky() const { return *sky_; }

    std::string version() const override { return "simulated"; }
    std::vector<ZwoCameraInfo> cameras() override;
    void open(int id) override;
    void initialize(int) override {}
    void close(int id) noexcept override { stopVideo(id); }
    std::string serial(int) override { return {}; }
    std::vector<ZwoControlInfo> controls(int id) override;
    void setControl(int id, ZwoControl kind, int64_t value) override;
    ZwoSettings roi(int id) override;
    void setRoi(int id, const ZwoSettings& settings) override;
    void disableDarkSubtract(int) override {}
    void normalMode(int) override {}
    void startVideo(int id) override;
    void stopVideo(int) noexcept override;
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
    // The camera's own thread, from startVideo to stopVideo.
    void run(std::stop_token stop, int id);
    void expose(std::stop_token stop, int id);

    std::shared_ptr<SimulatedSky> sky_;
    mutable std::mutex mutex_;
    std::vector<Camera> cameras_;
    int dropped_{0};
    // An exposure that was set while one was under way: it begins at once.
    bool newExposure_{false};
    // Finished frames that wait for the program, the oldest first, and used buffers.
    std::deque<std::vector<uint8_t>> kept_;
    std::vector<std::vector<uint8_t>> buffers_;
    std::string problem_; // Why the camera has stopped.
    std::condition_variable_any changed_;
    std::jthread thread_; // Last: it uses everything above.
};
