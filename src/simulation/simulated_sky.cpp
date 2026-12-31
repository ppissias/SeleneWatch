#include "simulation/simulated_sky.h"

#include "display/local_lunar_solver.h"
#include "sky/star_catalogue.h"
#include "sky/moon_position.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <array>
#include <numbers>

namespace {

// The width of the air in a good and in a bad moment, in its usual width.
constexpr double kSteadyAir = 0.8, kRestlessAir = 1.25;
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

// The same light for a star, by its magnitude, and for the sky of an ordinary night
// without the Moon: 20 magnitudes for each square arcsecond.
double starLight(double magnitude) { return kFullMoon * std::pow(10.0, 0.4 * (3.4 - magnitude)); }
constexpr double kNightSky = 20;

double dot(const SkyVector& a, const SkyVector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

double lightArea(const SimulatedSkySettings& settings) { return std::numbers::pi * std::pow(settings.apertureMm / 2000.0, 2); }

// Electrons for each second on one pixel.
double nightSky(const SimulatedSkySettings& settings, double arcsecPerPixel)
{
    return starLight(kNightSky) * lightArea(settings) * arcsecPerPixel * arcsecPerPixel;
}

// Whether a map of the light still holds. The rest counts for each frame.
bool sameLight(SimulatedSkySettings a, const SimulatedSkySettings& b)
{
    a.airSpeed = b.airSpeed;
    a.noise = b.noise;
    a.axis = b.axis;
    return a == b;
}

// How much of the Earth's light the Moon gets: the phase of a dull white ball.
double earthPhase(double moonPhaseAngleDeg)
{
    const double angle = (180.0 - std::clamp(moonPhaseAngleDeg, 0.0, 180.0)) * kDegrees;
    return (std::sin(angle) + (std::numbers::pi - angle) * std::cos(angle)) / std::numbers::pi;
}

std::chrono::system_clock::time_point momentOf(const SimulatedSkySettings& settings)
{
    return settings.moonMoment.value_or(std::chrono::system_clock::now());
}

// The Moon of now, lit from where the Sun stands at the chosen age.
LunarEphemeris moonOf(const SimulatedSkySettings& settings, std::optional<double> latitude, std::optional<double> longitude)
{
    LunarEphemeris moon = computeLunarEphemeris(momentOf(settings), latitude, longitude);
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
    const bool same = sameLight(settings_, settings);
    settings_ = settings;
    if (!same) orderAsBefore();
}

void SimulatedSky::orderAsBefore()
{
    if (!sensor_) return;
    if (light_) order(light_->shiftX, light_->shiftY, light_->pose);
    else order(0, 0);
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

void SimulatedSky::setStance(std::function<std::optional<MountStance>()> stance)
{
    std::lock_guard lock(mutex_);
    stance_ = std::move(stance);
}

void SimulatedSky::occult(const std::optional<Occultation>& occultation)
{
    std::lock_guard lock(mutex_);
    const bool same = occultation.has_value() == occultation_.has_value() && (!occultation || occultation->star == occultation_->star);
    occultation_ = occultation;
    if (!same && settings_.picture == SimulatedPicture::Stars) orderAsBefore();
}

void SimulatedSky::setCatalogue(const std::filesystem::path& folder)
{
    std::lock_guard lock(mutex_);
    if (folder == catalogue_) return;
    catalogue_ = folder;
    if (settings_.picture == SimulatedPicture::Stars) orderAsBefore();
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

void SimulatedSky::order(double shiftX, double shiftY, const std::optional<SkyPose>& pose)
{
    ordered_ = Order{settings_, latitudeDeg_, longitudeDeg_, *sensor_, region_, shiftX, shiftY, pose, catalogue_,
        occultation_ ? std::optional(occultation_->star) : std::nullopt, ++orders_};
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
    auto light = std::make_shared<Light>();
    light->number = order.number;
    light->settings = s;
    light->shiftX = order.shiftX;
    light->shiftY = order.shiftY;
    light->pose = order.pose;
    light->arcsecPerPixel = scale;
    light->width = order.region.width + 2 * kMargin;
    light->height = order.region.height + 2 * kMargin;
    std::vector<float> drawn(static_cast<size_t>(light->width) * light->height), alone;
    if (s.picture == SimulatedPicture::Stars) drawStars(order, *light, drawn, alone);
    else if (!drawMoon(order, *light, drawn, problem)) return {};
    const cv::Mat all(light->height, light->width, CV_32FC1, drawn.data());

    // The width of the air and of the aperture itself.
    const double aperture = 1.03 * 550e-9 / (s.apertureMm / 1000.0) / kDegrees * 3600.0;
    const auto width = [&](double air) { return std::hypot(air * s.seeingArcsec, aperture) / 2.3548 / scale; };
    const auto blurred = [&](const cv::Mat& sharp, double air) {
        const double sigma = width(air);
        cv::Mat out;
        if (sigma < 0.2) out = sharp;
        else cv::GaussianBlur(sharp, out, {}, sigma, sigma, cv::BORDER_REPLICATE);
        return std::vector<float>(out.begin<float>(), out.end<float>());
    };
    light->steady = blurred(all, kSteadyAir);
    light->restless = blurred(all, kRestlessAir);
    if (!alone.empty())
    {
        const cv::Mat star(light->height, light->width, CV_32FC1, alone.data());
        cv::Point at;
        cv::minMaxLoc(star, nullptr, nullptr, nullptr, &at);
        const int reach = 4 + static_cast<int>(std::ceil(6 * width(kRestlessAir)));
        const cv::Rect part = cv::Rect(at.x - reach, at.y - reach, 2 * reach + 1, 2 * reach + 1) & cv::Rect({}, star.size());
        light->star = {part.x, part.y, part.width, part.height, blurred(star(part), kSteadyAir), blurred(star(part), kRestlessAir)};
    }
    light->made = Clock::now();
    return light;
}

void SimulatedSky::drawStars(const Order& order, const Light& light, std::vector<float>& sharp, std::vector<float>& alone)
{
    const StarCatalogue catalogue(order.catalogue);
    std::ranges::fill(sharp, static_cast<float>(nightSky(order.settings, light.arcsecPerPixel)));
    if (!order.pose) return;
    const CameraAxes camera = cameraAxes(*order.pose, order.settings.cameraAngleDeg, order.settings.mirrored);
    const double pixels = 3600.0 / kDegrees / light.arcsecPerPixel; // For each radian.
    const double axisX = 0.5 * (order.sensor.width - 1) - order.region.x + kMargin;
    const double axisY = 0.5 * (order.sensor.height - 1) - order.region.y + kMargin;
    const double corner = std::hypot(std::max(axisX, light.width - axisX), std::max(axisY, light.height - axisY));
    const double area = lightArea(order.settings);
    for (const CatalogueStar& star : catalogue.around(camera.centre, std::atan(corner / pixels) / kDegrees))
    {
        const double depth = dot(star.direction, camera.centre);
        if (depth <= 0.1) continue;
        const double x = axisX + pixels * dot(star.direction, camera.right) / depth;
        const double y = axisY - pixels * dot(star.direction, camera.up) / depth;
        const int left = static_cast<int>(std::floor(x)), top = static_cast<int>(std::floor(y));
        if (left < 0 || top < 0 || left + 1 >= light.width || top + 1 >= light.height) continue;
        // Shared among four pixels, so that the middle of its light is at the right place.
        const double fx = x - left, fy = y - top, light_s = starLight(star.magnitude) * area;
        const auto add = [&](std::vector<float>& map) {
            float* above = &map[static_cast<size_t>(top) * light.width + left];
            float* below = above + light.width;
            above[0] += static_cast<float>(light_s * (1 - fx) * (1 - fy));
            above[1] += static_cast<float>(light_s * fx * (1 - fy));
            below[0] += static_cast<float>(light_s * (1 - fx) * fy);
            below[1] += static_cast<float>(light_s * fx * fy);
        };
        add(sharp);
        if (order.occulted && dot(star.direction, *order.occulted) > std::cos(3.0 / 3600 * kDegrees))
        {
            alone.resize(sharp.size());
            add(alone);
        }
    }
}

std::optional<SimulatedSky::Place> SimulatedSky::onCanvas(const Light& light, const SkyPose& pose, const SimulatedSensor& sensor, const Region& region)
{
    const SimulatedSkySettings& s = light.settings;
    const CameraAxes now = cameraAxes(pose, s.cameraAngleDeg, s.mirrored), then = cameraAxes(*light.pose, s.cameraAngleDeg, s.mirrored);
    if (dot(now.centre, then.centre) < std::cos(5 * kDegrees)) return {};
    const double pixels = 3600.0 / kDegrees / light.arcsecPerPixel;
    const double axisX = 0.5 * (sensor.width - 1) - region.x, axisY = 0.5 * (sensor.height - 1) - region.y;
    const auto place = [&](double x, double y) {
        SkyVector ray{};
        for (size_t i = 0; i < 3; ++i) ray[i] = now.centre[i] + (x - axisX) / pixels * now.right[i] - (y - axisY) / pixels * now.up[i];
        const double depth = dot(ray, then.centre);
        return cv::Vec2d(axisX + kMargin + pixels * dot(ray, then.right) / depth, axisY + kMargin - pixels * dot(ray, then.up) / depth);
    };
    // A shift and a turn, taken from three corners: the fourth one shows that this is enough.
    const double width = region.width - 1, height = region.height - 1;
    const cv::Vec2d origin = place(0, 0), alongX = (place(width, 0) - origin) / width, alongY = (place(0, height) - origin) / height;
    for (const cv::Vec2d corner : {origin, place(width, 0), place(0, height), place(width, height)})
        if (corner[0] < 0 || corner[1] < 0 || corner[0] > light.width - 1 || corner[1] > light.height - 1) return {};
    return Place{alongX[0], alongY[0], origin[0], alongX[1], alongY[1], origin[1]};
}

bool SimulatedSky::drawMoon(const Order& order, const Light& light, std::vector<float>& sharp, std::string& problem) const
{
    const SimulatedSkySettings& s = order.settings;
    const double scale = light.arcsecPerPixel;
    const LunarEphemeris moon = moonOf(s, order.latitudeDeg, order.longitudeDeg);
    // The Moon's own north against celestial north.
    const double axis = topocentricMoon(geocentricMoon(momentOf(s)),
        order.latitudeDeg.value_or(0), order.longitudeDeg.value_or(0)).northAngleDeg;

    MoonPlacement place;
    place.radiusPx = std::asin(kMoonRadiusKm / moon.distanceKm) / kDegrees * 3600.0 / scale;
    place.rotationDeg = s.cameraAngleDeg + axis;
    place.parity = s.mirrored ? -1 : 1;

    // The middle of the sensor is the optical axis.
    place.centreX = 0.5 * order.sensor.width - order.region.x + kMargin + order.shiftX;
    place.centreY = 0.5 * order.sensor.height - order.region.y + kMargin + order.shiftY;
    MoonLight seen;
    if (!maps_->moonLight(moon, place, light.width, light.height, seen))
    {
        problem = "The simulated camera has no Moon: the lunar maps (data/lunar_atlas) could not be read.";
        return false;
    }

    // Scattered light, for the whole Moon on a coarse grid of about 5 arcseconds.
    const double coarse = std::max(1.0, std::round(5.0 / scale));
    const int side = cv::getOptimalDFTSize(static_cast<int>(6000.0 / (coarse * scale)));
    MoonPlacement whole = place;
    whole.radiusPx = place.radiusPx / coarse;
    whole.centreX = whole.centreY = 0.5 * side;
    MoonLight all;
    if (!maps_->moonLight(moon, whole, side, side, all)) return false;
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

    const double perPixel = kFullMoon * lightArea(s) * scale * scale;
    const float ground = static_cast<float>(perPixel * kEarthlight * earthPhase(moon.phaseAngleDeg));
    const float sun = static_cast<float>(perPixel);
    const float sky = static_cast<float>(perPixel * kSky);

    cv::Mat halo(light.height, light.width, CV_32FC1);
    const cv::Matx23d toCoarse(1 / coarse, 0, whole.centreX - place.centreX / coarse,
        0, 1 / coarse, whole.centreY - place.centreY / coarse);
    cv::warpAffine(scattered, halo, toCoarse, halo.size(), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    for (int y = 0; y < light.height; ++y)
    {
        float* row = &sharp[static_cast<size_t>(y) * light.width];
        const float* haze = halo.ptr<float>(y);
        const float* earthlit = &seen.ground[static_cast<size_t>(y) * light.width];
        const float* sunlit = &seen.sunlit[static_cast<size_t>(y) * light.width];
        for (int x = 0; x < light.width; ++x) row[x] = ground * earthlit[x] + sun * (sunlit[x] + std::max(0.0f, haze[x])) + sky;
    }
    return true;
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
    std::function<std::optional<MountStance>()> stance;
    std::optional<double> latitude, longitude;
    SimulatedSensor sensor;
    Region region;
    std::optional<Occultation> occultation;
    {
        std::lock_guard lock(mutex_);
        light = light_;
        occultation = occultation_;
        settings = settings_;
        pointing = pointing_;
        stance = stance_;
        latitude = latitudeDeg_;
        longitude = longitudeDeg_;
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
    bool renew = std::hypot(shiftX - light->shiftX, shiftY - light->shiftY) > kRenewShift || Clock::now() - light->made > kRenewAfter;
    // The part of the light that falls on the frame, before the air moves it.
    Place place{1, 0, kMargin - (shiftX - light->shiftX), 0, 1, kMargin - (shiftY - light->shiftY)};
    std::optional<SkyPose> pose;
    const auto utcEnd = std::chrono::system_clock::now() + std::chrono::duration_cast<std::chrono::system_clock::duration>(at - Clock::now());
    bool dark = false; // Only the sky.
    if (settings.picture == SimulatedPicture::Stars)
    {
        const auto mount = stance ? stance() : std::nullopt;
        if (mount && latitude && longitude)
            pose = skyPose(*mount, settings.axis, *latitude, *longitude, utcEnd);
        const auto found = pose && light->pose && sameLight(light->settings, settings) ? onCanvas(*light, *pose, sensor, region) : std::nullopt;
        if (found) place = *found;
        // Far enough at any corner, also by a turn around the middle, as near the pole.
        renew = pose && !found;
        for (const double x : {0, region.width})
            for (const double y : {0, region.height})
                if (found) renew |= std::hypot(place[0] * x + place[1] * y + place[2] - x - kMargin, place[3] * x + place[4] * y + place[5] - y - kMargin) > kRenewShift;
        // A slew spreads the light of the stars until nothing can be seen of them.
        dark = !found || starsHidden_ || mount->since > at - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(exposure.seconds));
    }
    else dark = light->settings.picture != SimulatedPicture::Moon;
    if (renew)
    {
        std::lock_guard lock(mutex_);
        // One order at a time: the one under way is for a place close by.
        if (light_ == light && !ordered_ && orders_ == light->number) order(shiftX, shiftY, pose);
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
    const float baseX = static_cast<float>(place[2] - sway * swayX_), baseY = static_cast<float>(place[5] - sway * swayY_);
    // Beyond a plain shift: nothing for the Moon, a small turn for the stars.
    const float turnXX = static_cast<float>(place[0] - 1), turnXY = static_cast<float>(place[1]);
    const float turnYX = static_cast<float>(place[3]), turnYY = static_cast<float>(place[4] - 1);
    const double onlySky = nightSky(settings, arcsecPerPixel(settings, sensor)) * bin * bin;
    cv::Mat steadyLight(light->height, light->width, CV_32FC1, const_cast<float*>(light->steady.data()));
    cv::Mat restlessLight(light->height, light->width, CV_32FC1, const_cast<float*>(light->restless.data()));
    if (occultation && light->star.width > 0)
    {
        // The share of the exposure in which the star was gone.
        const auto began = std::chrono::duration<double>((occultation->from - utcEnd)).count() + exposure.seconds;
        const auto ended = std::chrono::duration<double>((occultation->until - utcEnd)).count() + exposure.seconds;
        const double gone = (std::clamp(ended, 0.0, exposure.seconds) - std::clamp(began, 0.0, exposure.seconds)) / std::max(1e-6, exposure.seconds);
        if (gone > 0)
        {
            const cv::Rect part(light->star.x, light->star.y, light->star.width, light->star.height);
            const auto without = [&](cv::Mat& map, const std::vector<float>& star) {
                map = map.clone();
                map(part) -= gone * cv::Mat(part.size(), CV_32FC1, const_cast<float*>(star.data()));
            };
            without(steadyLight, light->star.steady);
            without(restlessLight, light->star.restless);
        }
    }
    // Electrons for each second on the binned pixels of the rows top to bottom.
    const auto lightOn = [&](int top, int bottom) {
        if (dark) return cv::Mat(bottom - top, width, CV_32FC1, cv::Scalar(onlySky));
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
                    toX[x] = baseX + x + x0 + (x1 - x0) * fx + (turnXX * x + turnXY * y);
                    toY[x] = baseY + y + y0 + (y1 - y0) * fx + (turnYX * x + turnYY * y);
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
