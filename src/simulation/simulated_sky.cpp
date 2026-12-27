#include "simulation/simulated_sky.h"

#include "display/local_lunar_solver.h"
#include "sky/moon_position.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <array>
#include <numbers>

namespace {

constexpr double kDegrees = std::numbers::pi / 180.0;
// The canvas reaches this far beyond the camera's region, and is renewed when the
// Moon has moved more than kRenewShift from where the canvas was made for.
constexpr int kMargin = 256;
constexpr int kRenewShift = 150;
constexpr std::chrono::minutes kRenewAfter{5};
constexpr int kWarpCell = 64;

// The average of the full Moon, in electrons for each second, square metre and
// square arcsecond: 3.4 magnitudes for each square arcsecond in visible light on a
// monochrome sensor. Time-lapses of the sunlit Moon with known exposures agree
// within 30 %.
constexpr double kFullMoon = 5.85e8;
// Measured on the 80 mm clip of 13 December 2026, as parts of the light above: the
// ground under a full Earth, the sky, and the light that air and optics scatter
// around the sunlit part, for halos of these widths.
constexpr double kEarthlight = 0.54e-4;
constexpr double kSky = 4.6e-5;
struct Halo { double arcsec, share; };
constexpr std::array<Halo, 4> kHalos{{{10, 0.0205}, {40, 0.0033}, {160, 0.0032}, {640, 0.0044}}};

// How much of the Earth's light the Moon gets: the phase of a dull white ball.
double earthPhase(double moonPhaseAngleDeg)
{
    const double angle = (180.0 - std::clamp(moonPhaseAngleDeg, 0.0, 180.0)) * kDegrees;
    return (std::sin(angle) + (std::numbers::pi - angle) * std::cos(angle)) / std::numbers::pi;
}

// The Moon of now, lit from where the Sun stands at the chosen age.
LunarEphemeris moonOf(const SimulatedSkySettings& settings, std::optional<double> latitude, std::optional<double> longitude)
{
    LunarEphemeris moon = computeLunarEphemeris(std::chrono::system_clock::now(), latitude, longitude);
    if (!settings.moonAgeDays) return moon;
    const double age = std::fmod(*settings.moonAgeDays, SimulatedSkySettings::kSynodicDays) / SimulatedSkySettings::kSynodicDays;
    moon.sunLonDeg = std::remainder(180.0 - 360.0 * age, 360.0);
    moon.sunLatDeg = 0;
    const double cosine = std::cos(moon.lat0Deg * kDegrees) * std::cos((moon.sunLonDeg - moon.lon0Deg) * kDegrees);
    moon.phaseAngleDeg = std::acos(std::clamp(cosine, -1.0, 1.0)) / kDegrees;
    moon.phaseFraction = 0.5 * (1 + cosine);
    moon.waxing = age < 0.5;
    return moon;
}

// How long one shake of the air lasts, in seconds.
double airTime(double airSpeed) { return 0.08 / std::max(0.05, airSpeed); }

// A walk that forgets its past within tau and keeps unit variance.
float wander(float value, float keep, float push, float random) { return keep * value + push * random; }

} // namespace

SimulatedSky::SimulatedSky(std::shared_ptr<LocalLunarSolver> maps)
    : maps_(std::move(maps))
    , noise_(4'000'037)
{
    std::normal_distribution<float> normal(0.0f, 1.0f);
    for (float& value : noise_) value = normal(random_);
    thread_ = std::jthread([this](std::stop_token stop) { work(stop); });
}

SimulatedSky::~SimulatedSky()
{
    thread_.request_stop();
    wake_.notify_all();
}

double SimulatedSky::litShare(const SimulatedSkySettings& settings) { return moonOf(settings, {}, {}).phaseFraction; }

void SimulatedSky::setSettings(const SimulatedSkySettings& settings)
{
    std::lock_guard lock(mutex_);
    if (settings == settings_) return;
    SimulatedSkySettings before = settings_;
    settings_ = settings;
    // These count for each frame, not for the light.
    before.airSpeed = settings.airSpeed;
    before.noise = settings.noise;
    if (before != settings && sensor_) order(light_ ? light_->shiftX : 0, light_ ? light_->shiftY : 0);
}

SimulatedSkySettings SimulatedSky::settings() const
{
    std::lock_guard lock(mutex_);
    return settings_;
}

void SimulatedSky::setPlace(std::optional<double> latitudeDeg, std::optional<double> longitudeDeg)
{
    std::lock_guard lock(mutex_);
    latitudeDeg_ = latitudeDeg;
    longitudeDeg_ = longitudeDeg;
}

void SimulatedSky::setPointing(std::function<MoonOffset()> pointing)
{
    std::lock_guard lock(mutex_);
    pointing_ = std::move(pointing);
}

void SimulatedSky::setCamera(const SimulatedSensor& sensor, const Region& region)
{
    std::lock_guard lock(mutex_);
    if (light_ && sensor_ && sensor_->name == sensor.name && region_ == region) return;
    sensor_ = sensor;
    region_ = region;
    light_.reset();
    order(0, 0);
}

bool SimulatedSky::ready() const
{
    std::lock_guard lock(mutex_);
    return light_ != nullptr;
}

std::string SimulatedSky::problem() const
{
    std::lock_guard lock(mutex_);
    return problem_;
}

void SimulatedSky::order(double shiftX, double shiftY)
{
    ordered_ = Order{settings_, latitudeDeg_, longitudeDeg_, *sensor_, region_, shiftX, shiftY, ++orders_};
    wake_.notify_all();
}

void SimulatedSky::work(std::stop_token stop)
{
    std::unique_lock lock(mutex_);
    while (wake_.wait(lock, stop, [this] { return ordered_.has_value(); }))
    {
        const Order order = *std::exchange(ordered_, std::nullopt);
        lock.unlock();
        std::string problem;
        std::shared_ptr<const Light> light;
        try { light = makeLight(order, problem); }
        catch (const std::exception& error) { problem = error.what(); }
        lock.lock();
        problem_ = problem;
        // A newer order for another region must not get this light.
        if (light && region_ == order.region && sensor_ && sensor_->name == order.sensor.name) light_ = std::move(light);
    }
}

std::shared_ptr<const SimulatedSky::Light> SimulatedSky::makeLight(const Order& order, std::string& problem) const
{
    const SimulatedSkySettings& s = order.settings;
    const double scale = arcsecPerPixel(s, order.sensor);
    const LunarEphemeris moon = moonOf(s, order.latitudeDeg, order.longitudeDeg);
    // The Moon's own north against celestial north.
    const double axis = topocentricMoon(geocentricMoon(std::chrono::system_clock::now()),
        order.latitudeDeg.value_or(0), order.longitudeDeg.value_or(0)).northAngleDeg;

    MoonPlacement place;
    place.radiusPx = std::asin(kMoonRadiusKm / moon.distanceKm) / kDegrees * 3600.0 / scale;
    place.rotationDeg = s.cameraAngleDeg + axis;
    place.parity = s.mirrored ? -1 : 1;

    auto light = std::make_shared<Light>();
    light->number = order.number;
    light->shiftX = order.shiftX;
    light->shiftY = order.shiftY;
    light->arcsecPerPixel = scale;
    light->width = order.region.width + 2 * kMargin;
    light->height = order.region.height + 2 * kMargin;
    // The middle of the sensor is the optical axis.
    place.centreX = 0.5 * order.sensor.width - order.region.x + kMargin + order.shiftX;
    place.centreY = 0.5 * order.sensor.height - order.region.y + kMargin + order.shiftY;
    MoonLight seen;
    if (!maps_->moonLight(moon, place, light->width, light->height, seen))
    {
        problem = "The simulated camera has no Moon: the lunar maps (data/lunar_atlas) could not be read.";
        return {};
    }

    // Scattered light, for the whole Moon on a coarse grid of about 5 arcseconds.
    const double coarse = std::max(1.0, std::round(5.0 / scale));
    const int side = cv::getOptimalDFTSize(static_cast<int>(6000.0 / (coarse * scale)));
    MoonPlacement whole = place;
    whole.radiusPx = place.radiusPx / coarse;
    whole.centreX = whole.centreY = 0.5 * side;
    MoonLight all;
    if (!maps_->moonLight(moon, whole, side, side, all)) return {};
    cv::Mat scattered = cv::Mat::zeros(side, side, CV_32FC1);
    {
        cv::Mat kernel = cv::Mat::zeros(side, side, CV_32FC1), sunSpectrum, kernelSpectrum, product;
        for (const Halo& halo : kHalos)
        {
            const double width = std::max(1e-3, halo.arcsec / (coarse * scale));
            cv::Mat one(side, side, CV_32FC1);
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x)
                {
                    const double dx = std::min(x, side - x) / width, dy = std::min(y, side - y) / width;
                    one.at<float>(y, x) = static_cast<float>(std::pow(1.0 + dx * dx + dy * dy, -1.5));
                }
            kernel += one * (halo.share * s.scatteredLight / cv::sum(one)[0]);
        }
        cv::dft(cv::Mat(side, side, CV_32FC1, all.sunlit.data()), sunSpectrum);
        cv::dft(kernel, kernelSpectrum);
        cv::mulSpectrums(sunSpectrum, kernelSpectrum, product, 0);
        cv::dft(product, scattered, cv::DFT_INVERSE | cv::DFT_SCALE | cv::DFT_REAL_OUTPUT);
    }

    const double radiusM = s.apertureMm / 2000.0;
    const double perPixel = kFullMoon * std::numbers::pi * radiusM * radiusM * scale * scale;
    const float ground = static_cast<float>(perPixel * kEarthlight * earthPhase(moon.phaseAngleDeg));
    const float sun = static_cast<float>(perPixel);
    const float sky = static_cast<float>(perPixel * kSky);

    cv::Mat sharp(light->height, light->width, CV_32FC1);
    cv::Mat halo(light->height, light->width, CV_32FC1);
    const cv::Matx23d toCoarse(1 / coarse, 0, whole.centreX - place.centreX / coarse,
        0, 1 / coarse, whole.centreY - place.centreY / coarse);
    cv::warpAffine(scattered, halo, toCoarse, halo.size(), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    for (int y = 0; y < sharp.rows; ++y)
    {
        float* row = sharp.ptr<float>(y);
        const float* haze = halo.ptr<float>(y);
        const float* earthlit = &seen.ground[static_cast<size_t>(y) * light->width];
        const float* sunlit = &seen.sunlit[static_cast<size_t>(y) * light->width];
        for (int x = 0; x < sharp.cols; ++x) row[x] = ground * earthlit[x] + sun * (sunlit[x] + std::max(0.0f, haze[x])) + sky;
    }

    // The width of the air and of the aperture itself.
    const double aperture = 1.03 * 550e-9 / (2 * radiusM) / kDegrees * 3600.0;
    const auto blurred = [&](double air) {
        const double sigma = std::hypot(air * s.seeingArcsec, aperture) / 2.3548 / scale;
        cv::Mat out;
        if (sigma < 0.2) out = sharp;
        else cv::GaussianBlur(sharp, out, {}, sigma, sigma, cv::BORDER_REPLICATE);
        return std::vector<float>(out.begin<float>(), out.end<float>());
    };
    light->steady = blurred(0.8);
    light->restless = blurred(1.25);
    light->made = Clock::now();
    return light;
}

// The air: a shake of the whole picture, small shifts that differ from place to
// place, and better and worse moments. A long exposure averages over them.
void SimulatedSky::moveAir(double seconds, double airSpeed, int width, int height)
{
    const int cellsX = width / kWarpCell + 2, cellsY = height / kWarpCell + 2;
    const double tau = airTime(airSpeed);
    std::normal_distribution<float> normal(0.0f, 1.0f);
    const bool first = warpWidth_ != cellsX || warpHeight_ != cellsY;
    const float keep = first ? 0.0f : static_cast<float>(std::exp(-seconds / tau)), push = std::sqrt(1.0f - keep * keep);
    if (first)
    {
        warpWidth_ = cellsX;
        warpHeight_ = cellsY;
        warpX_.assign(static_cast<size_t>(cellsX) * cellsY, 0.0f);
        warpY_ = warpX_;
    }
    for (size_t i = 0; i < warpX_.size(); ++i)
    {
        warpX_[i] = wander(warpX_[i], keep, push, normal(random_));
        warpY_[i] = wander(warpY_[i], keep, push, normal(random_));
    }
    swayX_ = wander(static_cast<float>(swayX_), keep, push, normal(random_));
    swayY_ = wander(static_cast<float>(swayY_), keep, push, normal(random_));
    // Better and worse moments last longer than one shake.
    const float keepCalm = static_cast<float>(std::exp(-seconds / (5 * tau)));
    calm_ = wander(static_cast<float>(calm_), keepCalm, std::sqrt(1.0f - keepCalm * keepCalm), normal(random_));
}

void SimulatedSky::draw(std::span<uint8_t> pixels, const Exposure& exposure, Clock::time_point at)
{
    std::shared_ptr<const Light> light;
    SimulatedSkySettings settings;
    std::function<MoonOffset()> pointing;
    SimulatedSensor sensor;
    Region region;
    {
        std::lock_guard lock(mutex_);
        light = light_;
        settings = settings_;
        pointing = pointing_;
        if (sensor_) sensor = *sensor_;
        region = region_;
    }
    if (!light) throw std::runtime_error("The simulated Moon is not ready");
    const int bin = std::max(1, exposure.bin);
    const int width = region.width / bin, height = region.height / bin;
    if (pixels.size() != frameBytes(width, height, exposure.format)) throw std::runtime_error("The frame does not fit the simulated camera's region");

    // Where the mount leaves the Moon: east is left when north is up.
    const MoonOffset offset = pointing ? pointing() : MoonOffset{};
    const double angle = settings.cameraAngleDeg * kDegrees;
    const double right = -offset.east / light->arcsecPerPixel, down = -offset.north / light->arcsecPerPixel;
    double shiftX = std::cos(angle) * right + std::sin(angle) * down;
    const double shiftY = -std::sin(angle) * right + std::cos(angle) * down;
    if (settings.mirrored) shiftX = -shiftX;
    if (std::hypot(shiftX - light->shiftX, shiftY - light->shiftY) > kRenewShift || Clock::now() - light->made > kRenewAfter)
    {
        std::lock_guard lock(mutex_);
        // One order at a time: the one under way is for a place close by.
        if (light_ == light && !ordered_ && orders_ == light->number) order(shiftX, shiftY);
    }

    const double seconds = drawn_ ? std::clamp(std::chrono::duration<double>(at - *drawn_).count(), 0.0, 10.0) : 10.0;
    drawn_ = at;
    moveAir(seconds, settings.airSpeed, region.width, region.height);
    const double tau = airTime(settings.airSpeed);
    const double average = std::sqrt(1.0 / (1.0 + exposure.seconds / tau));
    // The guiding records of 13 and 16 December 2026 show a shake of 0.6 arcseconds
    // with exposures of 30 ms, which this gives at 3 arcseconds of seeing.
    const double sway = 0.24 * settings.seeingArcsec / light->arcsecPerPixel * average;
    const double warp = 0.12 * settings.seeingArcsec / light->arcsecPerPixel * average;
    const float restless = static_cast<float>(std::clamp(0.45 + 0.25 * calm_ * average + 0.5 * (1 - average), 0.0, 1.0));

    // Which point of the light falls on each pixel.
    cv::Mat gridX(warpHeight_, warpWidth_, CV_32FC1, warpX_.data()), gridY(warpHeight_, warpWidth_, CV_32FC1, warpY_.data());
    const float baseX = static_cast<float>(kMargin - (shiftX - light->shiftX) - sway * swayX_);
    const float baseY = static_cast<float>(kMargin - (shiftY - light->shiftY) - sway * swayY_);
    const cv::Mat steadyLight(light->height, light->width, CV_32FC1, const_cast<float*>(light->steady.data()));
    const cv::Mat restlessLight(light->height, light->width, CV_32FC1, const_cast<float*>(light->restless.data()));
    // Electrons for each second on the binned pixels of the rows top to bottom.
    const auto lightOn = [&](int top, int bottom) {
        cv::Mat mapX((bottom - top) * bin, region.width, CV_32FC1), mapY(mapX.size(), CV_32FC1);
        for (int y = top * bin; y < bottom * bin; ++y)
        {
            const float gy = static_cast<float>(y) / kWarpCell;
            const int cy = static_cast<int>(gy);
            const float fy = gy - cy;
            float* toX = mapX.ptr<float>(y - top * bin);
            float* toY = mapY.ptr<float>(y - top * bin);
            for (int cx = 0; cx * kWarpCell < region.width; ++cx)
            {
                const auto between = [&](const cv::Mat& grid, int column) {
                    return static_cast<float>(warp) * (grid.at<float>(cy, column) * (1 - fy) + grid.at<float>(cy + 1, column) * fy);
                };
                const float x0 = between(gridX, cx), x1 = between(gridX, cx + 1), y0 = between(gridY, cx), y1 = between(gridY, cx + 1);
                const int start = cx * kWarpCell, end = std::min(region.width, start + kWarpCell);
                for (int x = start; x < end; ++x)
                {
                    const float fx = static_cast<float>(x - start) / kWarpCell;
                    toX[x] = baseX + x + x0 + (x1 - x0) * fx;
                    toY[x] = baseY + y + y0 + (y1 - y0) * fx;
                }
            }
        }
        cv::Mat good, bad, rate;
        cv::remap(steadyLight, good, mapX, mapY, cv::INTER_LINEAR, cv::BORDER_REPLICATE);
        cv::remap(restlessLight, bad, mapX, mapY, cv::INTER_LINEAR, cv::BORDER_REPLICATE);
        cv::addWeighted(good, 1.0 - restless, bad, restless, 0.0, rate);
        if (bin > 1)
        {
            cv::resize(rate, rate, {width, bottom - top}, 0, 0, cv::INTER_AREA);
            rate *= static_cast<double>(bin) * bin;
        }
        return rate;
    };

    if (patternOf_ != sensor.name)
    {
        patternOf_ = sensor.name;
        std::mt19937 fixed(7);
        std::normal_distribution<float> normal(0.0f, 1.0f);
        std::uniform_real_distribution<float> chance(0.0f, 1.0f);
        pattern_.resize(static_cast<size_t>(sensor.width) * sensor.height);
        columns_.resize(sensor.width);
        for (float& value : pattern_) value = static_cast<float>(sensor.pixelPatternE) * normal(fixed);
        for (float& value : columns_) value = static_cast<float>(sensor.columnPatternE) * normal(fixed);
        // A few hot pixels, which stand out like in the real clips.
        for (int i = 0; i < 40; ++i)
            pattern_[static_cast<size_t>(chance(fixed) * (pattern_.size() - 1))] += 15.0f + 70.0f * chance(fixed);
    }

    const double perAdc = sensor.electronsPerAdc(exposure.gain);
    const float gain = static_cast<float>(1.0 / perAdc), black = static_cast<float>(exposure.offset * sensor.blackAdcPerOffset);
    const float maxAdc = static_cast<float>(sensor.maxAdc()), fullWell = static_cast<float>(sensor.fullWellE * bin * bin);
    const double read = sensor.readNoise(exposure.gain);
    const float readVariance = static_cast<float>(read * read), loud = static_cast<float>(settings.noise);
    const float time = static_cast<float>(exposure.seconds);
    std::uniform_int_distribution<size_t> anywhere(0, noise_.size() - static_cast<size_t>(width) - 1);
    std::vector<size_t> starts(height);
    for (size_t& start : starts) start = anywhere(random_);
    const int shiftUp = 16 - sensor.adcBits, shiftDown = sensor.adcBits - 8;
    // A strip at a time, from the light to the bytes: the maps of a whole frame of 26
    // megapixels would need a gigabyte. At most four threads, because the camera is a
    // guest on this computer.
    constexpr int kStrip = 32;
    cv::parallel_for_(cv::Range(0, (height + kStrip - 1) / kStrip), [&](const cv::Range& strips) {
        std::vector<float> value(width);
        for (int strip = strips.start; strip < strips.end; ++strip)
        {
            const int top = strip * kStrip, bottom = std::min(height, top + kStrip);
            const cv::Mat rate = lightOn(top, bottom);
            for (int y = top; y < bottom; ++y)
            {
                const float* light_s = rate.ptr<float>(y - top);
                const float* random = &noise_[starts[y]];
                const float* own = &pattern_[static_cast<size_t>(region.y + y * bin) * sensor.width + region.x];
                const float* column = &columns_[region.x];
                for (int x = 0; x < width; ++x)
                {
                    const float electrons = std::min(light_s[x] * time, fullWell);
                    const float variance = electrons + readVariance;
                    const float z = random[x];
                    // Light comes in single electrons: few of them spread more to the bright side.
                    const float spread = std::sqrt(variance) * z + electrons / (6.0f * variance) * (z * z - 1.0f);
                    value[x] = black + gain * (electrons + loud * (spread + own[x * bin] + column[x * bin]));
                }
                if (exposure.format == PixelFormat::Mono8)
                {
                    uint8_t* out = &pixels[static_cast<size_t>(y) * width];
                    for (int x = 0; x < width; ++x)
                        out[x] = static_cast<uint8_t>(static_cast<int>(std::clamp(value[x] + 0.5f, 0.0f, maxAdc)) >> shiftDown);
                }
                else
                {
                    uint8_t* out = &pixels[static_cast<size_t>(y) * width * 2];
                    for (int x = 0; x < width; ++x)
                    {
                        const int word = static_cast<int>(std::clamp(value[x] + 0.5f, 0.0f, maxAdc)) << shiftUp;
                        out[2 * x] = static_cast<uint8_t>(word & 255);
                        out[2 * x + 1] = static_cast<uint8_t>(word >> 8);
                    }
                }
            }
        }
    }, 4);
}
