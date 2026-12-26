#include "tests/watch_scenario_sky.h"

#include "display/local_lunar_solver.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtGui/QImage>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {

constexpr double kPixelUm = 3.75; // As the simulated camera reports.
constexpr double kMoonRadiusKm = 1737.4;
constexpr int kMargin = 16; // Room for the drift.
constexpr double kDriftPx = 5.0;
constexpr double kSkyLevel = 12.0;
constexpr double kMoonLevel = 26.0;
constexpr double kMoonContrast = 34.0;
constexpr int kFlashRadius = 7;

LunarEphemeris ephemerisAt(qint64 utcMs)
{
    return computeLunarEphemeris(std::chrono::system_clock::time_point{std::chrono::milliseconds{utcMs}});
}

// The telescope and the air blur the Moon as much as they blur a flash.
void blur(std::vector<float>& picture, int width, int height)
{
    constexpr int reach = 4;
    constexpr double sigma = ScenarioCamera::kFlashFwhmPx / 2.3548;
    std::array<float, 2 * reach + 1> weight{};
    float sum = 0;
    for (int i = -reach; i <= reach; ++i)
        sum += weight[static_cast<size_t>(i + reach)] = static_cast<float>(std::exp(-0.5 * i * i / (sigma * sigma)));
    for (const bool across : {true, false})
    {
        const std::vector<float> from = picture;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                float value = 0;
                for (int i = -reach; i <= reach; ++i)
                {
                    const int sx = across ? std::clamp(x + i, 0, width - 1) : x;
                    const int sy = across ? y : std::clamp(y + i, 0, height - 1);
                    value += weight[static_cast<size_t>(i + reach)] * from[static_cast<size_t>(sy) * width + sx];
                }
                picture[static_cast<size_t>(y) * width + x] = value / sum;
            }
    }
}

int canvasSize(const ScenarioTelescope& telescope)
{
    return 2 * static_cast<int>(std::ceil(telescope.moonRadiusPx)) + 40;
}

} // namespace

double lunarDistanceKm(double lonA, double latA, double lonB, double latB)
{
    constexpr double deg = std::numbers::pi / 180.0;
    const double c = std::sin(latA * deg) * std::sin(latB * deg)
        + std::cos(latA * deg) * std::cos(latB * deg) * std::cos((lonA - lonB) * deg);
    return kMoonRadiusKm * std::acos(std::clamp(c, -1.0, 1.0));
}

QJsonObject ScenarioTelescope::toJson() const
{
    return {{"name", name}, {"site", site}, {"aperture_mm", apertureMm}, {"width", width}, {"height", height},
        {"moon_radius_px", moonRadiusPx}, {"rotation_deg", rotationDeg}, {"centre_x", centreX}, {"centre_y", centreY},
        {"noise", noise}, {"locks_coordinates", locksCoordinates}, {"post_seconds", postSeconds}, {"threshold", threshold},
        {"min_pixels", minPixels}, {"enhanced_flashes", enhancedFlashes}, {"role", role}, {"testing_tools", testingTools},
        {"seed", static_cast<int>(seed)}, {"fps", fps}, {"flash_fwhm_px", flashFwhmPx}, {"recording", recording},
        {"arcsec_per_pixel", arcsecPerPixel}, {"lon0_deg", lon0Deg}, {"lat0_deg", lat0Deg}, {"known_within_km", knownWithinKm},
        {"lock_box", QJsonArray{lockBox.x(), lockBox.y(), lockBox.width(), lockBox.height()}}, {"mask", mask}};
}

ScenarioTelescope ScenarioTelescope::fromJson(const QJsonObject& json)
{
    ScenarioTelescope t;
    t.name = json["name"].toString();
    t.site = json["site"].toString();
    t.apertureMm = json["aperture_mm"].toDouble();
    t.width = json["width"].toInt();
    t.height = json["height"].toInt();
    t.moonRadiusPx = json["moon_radius_px"].toDouble();
    t.rotationDeg = json["rotation_deg"].toDouble();
    t.centreX = json["centre_x"].toDouble();
    t.centreY = json["centre_y"].toDouble();
    t.noise = json["noise"].toDouble();
    t.locksCoordinates = json["locks_coordinates"].toBool();
    t.postSeconds = json["post_seconds"].toDouble();
    t.threshold = json["threshold"].toDouble();
    t.minPixels = json["min_pixels"].toInt(t.minPixels);
    t.enhancedFlashes = json["enhanced_flashes"].toBool();
    t.role = json["role"].toString("recover");
    t.testingTools = json["testing_tools"].toBool();
    t.seed = static_cast<unsigned>(json["seed"].toInt());
    t.fps = json["fps"].toDouble(t.fps);
    t.flashFwhmPx = json["flash_fwhm_px"].toDouble(t.flashFwhmPx);
    t.recording = json["recording"].toString();
    t.arcsecPerPixel = json["arcsec_per_pixel"].toDouble();
    t.lon0Deg = json["lon0_deg"].toDouble();
    t.lat0Deg = json["lat0_deg"].toDouble();
    t.knownWithinKm = json["known_within_km"].toDouble();
    const QJsonArray box = json["lock_box"].toArray();
    t.lockBox = QRect(box[0].toInt(), box[1].toInt(), box[2].toInt(), box[3].toInt());
    t.mask = json["mask"].toString();
    return t;
}

LunarView ScenarioTelescope::trueView(qint64 utcMs) const
{
    const LunarEphemeris moon = ephemerisAt(utcMs);
    LunarView view;
    view.valid = true;
    view.cx = centreX;
    view.cy = centreY;
    view.radiusPx = moonRadiusPx;
    view.rhoDeg = rotationDeg;
    view.lon0Deg = recording.isEmpty() ? moon.lon0Deg : lon0Deg;
    view.lat0Deg = recording.isEmpty() ? moon.lat0Deg : lat0Deg;
    view.scaleKmPerPx = kMoonRadiusKm / moonRadiusPx;
    return view;
}

double ScenarioTelescope::focalLengthMm(qint64 utcMs) const
{
    if (arcsecPerPixel > 0) return 206.264806 * kPixelUm / arcsecPerPixel;
    const double radiusArcsec = kMoonRadiusKm / ephemerisAt(utcMs).distanceKm * 206264.806;
    return 206.264806 * kPixelUm / (radiusArcsec / moonRadiusPx);
}

QJsonObject ScenarioFlash::toJson() const
{
    return {{"id", id}, {"utc_ms", static_cast<double>(utcMs)}, {"lon_deg", lonDeg}, {"lat_deg", latDeg},
        {"strength", strength}, {"frames", frames}, {"hidden_at", QJsonArray::fromStringList(hiddenAt)},
        {"beside_radii", besideRadii}, {"beside_deg", besideDeg}, {"fwhm_px", fwhmPx}, {"real", real}};
}

ScenarioFlash ScenarioFlash::fromJson(const QJsonObject& json)
{
    return {json["id"].toString(), static_cast<qint64>(json["utc_ms"].toDouble()), json["lon_deg"].toDouble(),
        json["lat_deg"].toDouble(), json["strength"].toDouble(), json["frames"].toInt(),
        json["hidden_at"].toVariant().toStringList(), json["beside_radii"].toDouble(), json["beside_deg"].toDouble(), json["fwhm_px"].toDouble(),
        json["real"].toBool()};
}

std::optional<QPointF> ScenarioFlash::pixelIn(const ScenarioTelescope& telescope, double dx, double dy) const
{
    if (besideRadii <= 1) return telescope.trueView(utcMs).project(lonDeg, latDeg, dx, dy);
    const double angle = besideDeg * std::numbers::pi / 180.0, radius = besideRadii * telescope.moonRadiusPx;
    return QPointF(telescope.centreX + radius * std::cos(angle) + dx, telescope.centreY + radius * std::sin(angle) + dy);
}

double ScenarioFlash::strengthIn(const ScenarioTelescope& telescope) const
{
    const double light = telescope.apertureMm / 200.0, width = widthIn(telescope) / 3.0;
    return strength * light * light / (width * width);
}

FlashVisibility visibility(const ScenarioFlash& flash, const ScenarioTelescope& telescope)
{
    // Clear of the border for the search as well, whatever the drift.
    constexpr double border = 40;
    const auto at = flash.pixelIn(telescope);
    if (!at || at->x() < -border || at->y() < -border || at->x() > telescope.width + border || at->y() > telescope.height + border)
        return FlashVisibility::OutsideField;
    if (at->x() < border || at->y() < border || at->x() > telescope.width - border || at->y() > telescope.height - border)
        return FlashVisibility::Uncertain;
    const double strength = flash.hiddenAt.contains(telescope.name) ? 0 : flash.strengthIn(telescope);
    if (strength <= 1) return FlashVisibility::NotVisible;
    if (strength >= 2.4 * telescope.threshold) return FlashVisibility::Detected;
    if (strength >= 8.5 && strength <= 0.95 * telescope.threshold) return FlashVisibility::FoundWhenTold;
    return FlashVisibility::Uncertain;
}

QByteArray drawScenarioMoon(const ScenarioTelescope& telescope, qint64 utcMs)
{
    LocalLunarSolver maps;
    if (!maps.loadMaps(defaultLunarMapDirectory())) return {};
    const int size = canvasSize(telescope);
    return QByteArray::fromBase64(maps.renderSyntheticMoonJpeg(ephemerisAt(utcMs), telescope.moonRadiusPx, size, size,
        /*shaded=*/false, telescope.rotationDeg, 1));
}

ScenarioCamera::ScenarioCamera(const ScenarioTelescope& telescope, const QByteArray& moonPicture, const QString& frameList)
    : telescope_(telescope), api_(std::make_shared<FakeZwoApi>()), random_(telescope.seed), frameList_(frameList)
{
    if (!frameList_.open(QIODevice::WriteOnly | QIODevice::Append)) throw std::runtime_error("The list of frames cannot be written.");
    if (frameList_.size() == 0) frameList_.write("utc_ms,late_ms,sha1,flash\n");
    const QImage drawn = QImage::fromData(moonPicture).convertToFormat(QImage::Format_Grayscale8);
    moonWidth_ = telescope.width + 2 * kMargin;
    const int moonHeight = telescope.height + 2 * kMargin;
    moon_.resize(static_cast<size_t>(moonWidth_) * moonHeight);
    // The map's own centre is at the middle of its square picture.
    const double offsetX = drawn.width() * 0.5 - telescope.centreX - kMargin;
    const double offsetY = drawn.height() * 0.5 - telescope.centreY - kMargin;
    const double radius = telescope.moonRadiusPx;
    for (int y = 0; y < moonHeight; ++y)
        for (int x = 0; x < moonWidth_; ++x)
        {
            const int mx = static_cast<int>(std::lround(x + offsetX)), my = static_cast<int>(std::lround(y + offsetY));
            float level = static_cast<float>(kSkyLevel);
            if (drawn.rect().contains(mx, my)
                && std::hypot(mx - drawn.width() * 0.5, my - drawn.height() * 0.5) < radius)
                level = static_cast<float>(kMoonLevel + kMoonContrast * drawn.constScanLine(my)[mx] / 255.0);
            moon_[static_cast<size_t>(y) * moonWidth_ + x] = level;
        }
    blur(moon_, moonWidth_, moonHeight);
    // One long strip of noise; every frame begins at another place in it.
    std::normal_distribution<float> noise(0.0f, static_cast<float>(telescope.noise));
    noise_.resize(4'000'037);
    for (float& value : noise_) value = noise(random_);

    // Frames marked as synthetic are not solved after a clip, so these pass as
    // a camera's. The names in every file say that it is a test.
    api_->camera.testSource = false;
    api_->camera.name = "TEST ASI120 " + telescope.name.toStdString();
    api_->camera.width = telescope.width;
    api_->camera.height = telescope.height;
    api_->settings.width = telescope.width;
    api_->settings.height = telescope.height;
    for (auto& control : api_->caps)
        if (control.kind == ZwoControl::Exposure) control.value = 33000;
    api_->customFrame = [this](std::span<uint8_t> pixels, int, int, PixelFormat) { draw(pixels); };
}

void ScenarioCamera::setFlashes(const QList<ScenarioFlash>& flashes)
{
    std::lock_guard lock(mutex_);
    flashes_ = flashes;
}

void ScenarioCamera::draw(std::span<uint8_t> pixels)
{
    using namespace std::chrono;
    if (pixels.size() != static_cast<size_t>(telescope_.width) * telescope_.height)
        throw std::runtime_error("The window asked for a frame of " + std::to_string(pixels.size()) + " bytes, not the whole TEST camera in 8 bits");
    const auto interval = duration_cast<steady_clock::duration>(duration<double>(1.0 / kFps));
    auto now = steady_clock::now();
    if (first_ == steady_clock::time_point{})
    {
        first_ = now;
        firstUtc_ = system_clock::now();
    }
    // A camera that was closed and opened again starts a new rhythm.
    if (due_ == steady_clock::time_point{} || now - due_ > seconds{1}) due_ = now;
    due_ += interval;

    // Counted from the first frame. The PC's clock read for every frame would
    // give a flash two or four frames instead of three.
    const auto utc = firstUtc_ + duration_cast<system_clock::duration>(due_ - first_);
    const double t = duration<double>(due_ - first_).count();
    const double driftX = kDriftPx * std::sin(2 * std::numbers::pi * t / 60.0);
    const double driftY = 0.7 * kDriftPx * std::sin(2 * std::numbers::pi * t / 47.0 + 1.0);

    const double sourceX = kMargin - driftX, sourceY = kMargin - driftY;
    const int ix = static_cast<int>(std::floor(sourceX)), iy = static_cast<int>(std::floor(sourceY));
    const float fx = static_cast<float>(sourceX - ix), fy = static_cast<float>(sourceY - iy);
    const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
    const size_t noiseStart = std::uniform_int_distribution<size_t>(0, noise_.size() - pixels.size() - 1)(random_);

    QString drawnFlash;
    std::vector<float> spot;
    int spotX = 0, spotY = 0;
    {
        std::lock_guard lock(mutex_);
        for (const ScenarioFlash& flash : flashes_)
        {
            const system_clock::time_point begins{milliseconds{flash.utcMs}};
            if (utc < begins || utc >= begins + flash.frames * interval) continue;
            const auto at = flash.pixelIn(telescope_, driftX, driftY);
            if (!at || flash.hiddenAt.contains(telescope_.name)) continue;
            spotX = static_cast<int>(std::lround(at->x()));
            spotY = static_cast<int>(std::lround(at->y()));
            if (spotX < 0 || spotY < 0 || spotX >= telescope_.width || spotY >= telescope_.height) continue;
            const double sigma = flash.widthIn(telescope_) / 2.3548;
            const double peak = flash.strengthIn(telescope_) * telescope_.noise;
            for (int y = -kFlashRadius; y <= kFlashRadius; ++y)
                for (int x = -kFlashRadius; x <= kFlashRadius; ++x)
                {
                    const double dx = spotX + x - at->x(), dy = spotY + y - at->y();
                    spot.push_back(static_cast<float>(peak * std::exp(-0.5 * (dx * dx + dy * dy) / (sigma * sigma))));
                }
            drawnFlash = flash.id;
            break;
        }
    }
    // Simple loops over whole rows, which the compiler turns into fast code:
    // the largest picture must be ready in much less than one frame's time.
    std::vector<float> values(static_cast<size_t>(telescope_.width));
    for (int y = 0; y < telescope_.height; ++y)
    {
        const float* row = &moon_[static_cast<size_t>(y + iy) * moonWidth_ + ix];
        const float* below = row + moonWidth_;
        const float* noise = &noise_[noiseStart + static_cast<size_t>(y) * telescope_.width];
        uint8_t* out = &pixels[static_cast<size_t>(y) * telescope_.width];
        float* value = values.data();
        const int width = telescope_.width;
        for (int x = 0; x < width; ++x)
            value[x] = row[x] * w00 + row[x + 1] * w10 + below[x] * w01 + below[x + 1] * w11 + noise[x];
        if (!spot.empty() && std::abs(y - spotY) <= kFlashRadius)
            for (int x = std::max(0, spotX - kFlashRadius); x <= std::min(width - 1, spotX + kFlashRadius); ++x)
                value[x] += spot[static_cast<size_t>((y - spotY + kFlashRadius) * (2 * kFlashRadius + 1) + x - spotX + kFlashRadius)];
        for (int x = 0; x < width; ++x)
            out[x] = static_cast<uint8_t>(static_cast<int>(std::min(std::max(value[x] + 0.5f, 0.0f), 255.0f)));
    }
    const QByteArray checksum = QCryptographicHash::hash(
        QByteArrayView(reinterpret_cast<const char*>(pixels.data()), static_cast<qsizetype>(pixels.size())), QCryptographicHash::Sha1);

    now = steady_clock::now();
    const double lateMs = duration<double, std::milli>(now - due_).count();
    if (lateMs < 0) std::this_thread::sleep_until(due_);
    std::lock_guard lock(mutex_);
    // Written at once, so that the list is right when this process is killed.
    frameList_.write(QByteArray::number(static_cast<qint64>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count())) + ','
        + QByteArray::number(std::max(0.0, lateMs), 'f', 1) + ',' + checksum.toHex() + ',' + drawnFlash.toUtf8() + '\n');
    frameList_.flush();
}

bool ScenarioCamera::frameListIsComplete() const
{
    std::lock_guard lock(mutex_);
    return frameList_.error() == QFileDevice::NoError;
}
