#pragma once

#include "core/frame.h"
#include "simulation/simulated_sensor.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <vector>

class LocalLunarSolver;

// Feature-118: the telescope, the Moon and the air in front of the simulated camera.
struct SimulatedSkySettings
{
    double apertureMm{200};
    double focalLengthMm{1280};
    // Celestial north in the picture, counter-clockwise from up; mirrored as by a
    // star diagonal.
    double cameraAngleDeg{0};
    bool mirrored{false};
    // Days since new Moon. Empty: the real phase of now. The face that the Moon
    // turns to us is always the one of now, so coordinates stay right.
    std::optional<double> moonAgeDays;
    // The width of a point of light (FWHM), and how fast the air moves.
    double seeingArcsec{3};
    double airSpeed{1};
    // Factors on what is calculated.
    double noise{1};
    double scatteredLight{1};
    bool operator==(const SimulatedSkySettings&) const = default;

    static constexpr double kSynodicDays = 29.530589;
};

// Where the Moon's centre stands on the sky, seen from the middle of the picture,
// in arcseconds to the east and to the north.
struct MoonOffset
{
    double east{0}, north{0};
};

// Draws what the camera sees: electrons first, as light, aperture and exposure
// give them, then the sensor's noise, gain and black level.
//
// The light of the Moon at the telescope's scale is worked out on a thread of its
// own, for the camera's region with a margin around it. It is renewed when the
// settings change, when the telescope has moved towards the margin, and every few
// minutes because the Sun moves on. Each frame then only shifts, warps and blurs it,
// and adds the noise. Until the first light is ready, ready() is false.
class SimulatedSky
{
public:
    using Clock = std::chrono::steady_clock;

    // The part of the sensor that is read, before binning.
    struct Region
    {
        int x{0}, y{0}, width{0}, height{0};
        bool operator==(const Region&) const = default;
    };
    struct Exposure
    {
        double seconds{0.03};
        double gain{0}, offset{0};
        int bin{1};
        PixelFormat format{PixelFormat::Mono8};
    };

    // The lunar maps can be shared with the window.
    explicit SimulatedSky(std::shared_ptr<LocalLunarSolver> maps);
    ~SimulatedSky();
    SimulatedSky(const SimulatedSky&) = delete;
    SimulatedSky& operator=(const SimulatedSky&) = delete;

    // Any thread, also while frames are drawn.
    void setSettings(const SimulatedSkySettings& settings);
    [[nodiscard]] SimulatedSkySettings settings() const;
    // The observer's place, for the Moon's distance and face. Without one: the
    // centre of the Earth.
    void setPlace(std::optional<double> latitudeDeg, std::optional<double> longitudeDeg);
    // Where the mount leaves the Moon. Asked once for each frame, on the thread that
    // draws. Empty: it stays in the middle.
    void setPointing(std::function<MoonOffset()> pointing);

    // Camera thread. A new sensor or region needs new light.
    void setCamera(const SimulatedSensor& sensor, const Region& region);
    [[nodiscard]] bool ready() const;
    // Why there is no Moon, for example missing maps.
    [[nodiscard]] std::string problem() const;
    // One thread at a time. pixels is the binned region in the given format. at is the
    // end of the exposure.
    void draw(std::span<uint8_t> pixels, const Exposure& exposure, Clock::time_point at);

    [[nodiscard]] static double arcsecPerPixel(const SimulatedSkySettings& settings, const SimulatedSensor& sensor)
    {
        return 206.264806 * sensor.pixelUm / settings.focalLengthMm;
    }
    // The Moon now or at the chosen age: the lit share of its disk, 0 to 1.
    [[nodiscard]] static double litShare(const SimulatedSkySettings& settings);

private:
    struct Order
    {
        SimulatedSkySettings settings;
        std::optional<double> latitudeDeg, longitudeDeg;
        SimulatedSensor sensor;
        Region region;
        double shiftX{0}, shiftY{0}; // The Moon's place that the light is centred on, pixels.
        uint64_t number{0};
    };
    // Electrons for each second on every pixel, blurred by the air in a good and in
    // a bad moment.
    struct Light
    {
        uint64_t number{0};
        double shiftX{0}, shiftY{0};
        double arcsecPerPixel{1};
        int width{0}, height{0};
        std::vector<float> steady, restless;
        Clock::time_point made{};
    };

    void work(std::stop_token stop);
    [[nodiscard]] std::shared_ptr<const Light> makeLight(const Order& order, std::string& problem) const;
    void order(double shiftX, double shiftY); // With mutex_ held.
    void moveAir(double seconds, double airSpeed, int width, int height);

    std::shared_ptr<LocalLunarSolver> maps_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    SimulatedSkySettings settings_;
    std::optional<double> latitudeDeg_, longitudeDeg_;
    std::function<MoonOffset()> pointing_;
    std::optional<SimulatedSensor> sensor_;
    Region region_;
    std::optional<Order> ordered_;
    uint64_t orders_{0};
    std::shared_ptr<const Light> light_;
    std::string problem_;

    // Camera thread only.
    std::mt19937 random_{20261213};
    std::vector<float> noise_;
    std::vector<float> pattern_, columns_; // Of the whole sensor.
    std::string patternOf_;
    std::vector<float> warpX_, warpY_;     // The air's shifts on a coarse grid, unit variance.
    int warpWidth_{0}, warpHeight_{0};
    double swayX_{0}, swayY_{0}, calm_{0}; // Unit variance.
    std::optional<Clock::time_point> drawn_;

    std::jthread thread_;
};
