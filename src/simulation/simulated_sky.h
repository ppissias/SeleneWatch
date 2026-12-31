#pragma once

#include "core/frame.h"
#include "simulation/simulated_sensor.h"
#include "simulation/star_direction.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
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

// What the simulated telescope looks at. The stars are Feature-124.
enum class SimulatedPicture { Moon, Stars };

// Feature-118: the telescope, the Moon and the air in front of the simulated camera.
struct SimulatedSkySettings
{
    SimulatedPicture picture{SimulatedPicture::Moon};
    double apertureMm{200};
    double focalLengthMm{1280};
    // Celestial north in the picture, counter-clockwise from up; mirrored as by a
    // star diagonal.
    double cameraAngleDeg{0};
    bool mirrored{false};
    // Days since new Moon. Empty: the real phase of now. The face that the Moon
    // turns to us is always the one of now, so coordinates stay right.
    std::optional<double> moonAgeDays;
    // For tests: the Moon's face, size and axis of this moment and not of now, so that
    // a test sees the same ground every day. The stars do not follow it.
    std::optional<std::chrono::system_clock::time_point> moonMoment;
    // The width of a point of light (FWHM), and how fast the air moves.
    double seeingArcsec{3};
    double airSpeed{1};
    // Factors on what is calculated.
    double noise{1};
    double scatteredLight{1};
    // How crooked the mount stands. It counts for the stars only: the Moon is followed
    // from where the mount pointed at first.
    AxisError axis;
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
//
// The stars take the same way, from another map of light. They stand where the mount
// really looks (star_direction.h). While their map for that place is not ready, and
// while the mount slews, the frames show the sky without stars, never those of before.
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

    // For the stars: how the mount stands. Empty while nothing is known of it.
    void setStance(std::function<std::optional<MountStance>()> stance);
    // As clouds would, until it is called again. Not a setting: nothing keeps it.
    void hideStars(bool hidden) { starsHidden_ = hidden; }
    // Feature-144, for practice: the star at this place is gone between these two moments, as
    // when an asteroid passes in front of it. Not a setting either. Empty: every star stays.
    struct Occultation
    {
        SkyVector star{};
        std::chrono::system_clock::time_point from, until;
    };
    void occult(const std::optional<Occultation>& occultation);
    // The folder of ASTAP with its star database.
    void setCatalogue(const std::filesystem::path& folder);

    // Camera thread. A new sensor or region needs new light.
    void setCamera(const SimulatedSensor& sensor, const Region& region);
    [[nodiscard]] bool ready() const;
    // Why there is no Moon or no stars, for example missing maps.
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
        std::optional<SkyPose> pose; // Or that of the stars. Empty: only the sky.
        std::filesystem::path catalogue;
        std::optional<SkyVector> occulted;
        uint64_t number{0};
    };
    // Electrons for each second on every pixel, blurred by the air in a good and in
    // a bad moment.
    struct Light
    {
        uint64_t number{0};
        SimulatedSkySettings settings;
        double shiftX{0}, shiftY{0};
        std::optional<SkyPose> pose;
        double arcsecPerPixel{1};
        int width{0}, height{0};
        std::vector<float> steady, restless;
        // The part of it that comes from the star which will be occulted. Empty without one.
        struct Part { int x{0}, y{0}, width{0}, height{0}; std::vector<float> steady, restless; } star;
        Clock::time_point made{};
    };

    void work(std::stop_token stop);
    [[nodiscard]] std::shared_ptr<const Light> makeLight(const Order& order, std::string& problem) const;
    // The light before the air blurs it, on the canvas of light. False with the problem.
    [[nodiscard]] bool drawMoon(const Order& order, const Light& light, std::vector<float>& sharp, std::string& problem) const;
    // alone: the light of the star that will be occulted, once more. Stays empty without one.
    static void drawStars(const Order& order, const Light& light, std::vector<float>& sharp, std::vector<float>& alone);
    // Where the frame's pixels lie on the canvas: two rows of a matrix for x, y and 1.
    // Empty: outside of it.
    using Place = std::array<double, 6>;
    [[nodiscard]] static std::optional<Place> onCanvas(const Light& light, const SkyPose& pose, const SimulatedSensor& sensor, const Region& region);
    // With mutex_ held.
    void order(double shiftX, double shiftY, const std::optional<SkyPose>& pose = {});
    void orderAsBefore();
    void moveAir(double seconds, double airSpeed, int width, int height);

    std::shared_ptr<LocalLunarSolver> maps_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    SimulatedSkySettings settings_;
    std::optional<double> latitudeDeg_, longitudeDeg_;
    std::function<MoonOffset()> pointing_;
    std::function<std::optional<MountStance>()> stance_;
    std::filesystem::path catalogue_;
    std::atomic<bool> starsHidden_{false};
    std::optional<Occultation> occultation_;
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
