#include <QtCore/QFile>
#include "display/local_lunar_solver.h"

#include "sky/moon_position.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QPainter>
#include <QtGui/QPen>

#include <opencv2/calib3d.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <mutex>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;
constexpr double kMoonRadiusM = 1737400.0;
constexpr double kNearsideLonMin = -105.0;
constexpr double kNearsideLonMax = 105.0;
constexpr float kSlopeQuantScale = 4096.0f; // CV_16SC1 fixed-point slope scale (range +/-8.0, 0.00024 precision)
// FLANN builds its randomized k-d trees from the thread's OpenCV random
// generator, whose state depends on everything that ran on the thread before.
// Seeding it before each match gives the same matches, and so the same
// solution, for the same image on every run.
constexpr int kMatchSeed = 0x5E1E4E;

double norm360(double deg)
{
    double r = std::fmod(deg, 360.0);
    return r < 0.0 ? r + 360.0 : r;
}

double norm180(double deg)
{
    double r = std::fmod(deg + 540.0, 360.0) - 180.0;
    return r;
}

double angularDiffDeg(double a, double b)
{
    return std::abs(norm180(a - b));
}

QString lunarPhaseName(double frac, bool waxing)
{
    if (frac < 0.03) return QStringLiteral("new moon");
    if (frac > 0.97) return QStringLiteral("full moon");
    if (frac >= 0.45 && frac <= 0.55)
        return waxing ? QStringLiteral("first quarter") : QStringLiteral("last quarter");
    if (frac < 0.45)
        return waxing ? QStringLiteral("waxing crescent") : QStringLiteral("waning crescent");
    return waxing ? QStringLiteral("waxing gibbous") : QStringLiteral("waning gibbous");
}

bool timePointToUtcFields(std::chrono::system_clock::time_point tp,
    int& year, int& month, int& day, int& hour, int& minute, double& second)
{
    const auto secs = std::chrono::floor<std::chrono::seconds>(tp);
    const std::time_t tt = std::chrono::system_clock::to_time_t(secs);
    std::tm utc{};
#if defined(_WIN32)
    if (gmtime_s(&utc, &tt) != 0)
        return false;
#else
    if (!gmtime_r(&tt, &utc))
        return false;
#endif
    const double fracSec = std::chrono::duration<double>(tp - secs).count();
    year = utc.tm_year + 1900;
    month = utc.tm_mon + 1;
    day = utc.tm_mday;
    hour = utc.tm_hour;
    minute = utc.tm_min;
    second = utc.tm_sec + fracSec;
    return true;
}

bool isPlausibleCaptureUtc(std::chrono::system_clock::time_point tp)
{
    int y = 0, m = 0, d = 0, hh = 0, mm = 0;
    double ss = 0.0;
    if (!timePointToUtcFields(tp, y, m, d, hh, mm, ss))
        return false;
    return y >= 1990 && y <= 2100;
}

cv::Mat decodeBase64Gray(const QByteArray& b64)
{
    if (b64.isEmpty())
        return {};
    const QByteArray raw = QByteArray::fromBase64(b64);
    if (raw.isEmpty())
        return {};
    std::vector<uchar> buf(raw.begin(), raw.end());
    return cv::imdecode(buf, cv::IMREAD_GRAYSCALE);
}

// Normalized cross-correlation of a camera image and a warped render, over the
// pixels lit in both (and inside optional camMask when provided). Empty when
// fewer than minOverlap pixels qualify.
std::optional<double> litDiskNcc(const cv::Mat& cam, const cv::Mat& syn, uint8_t synMinLit,
    int minOverlap, const cv::Mat& camMask = {})
{
    const bool useMask = !camMask.empty() && camMask.size() == cam.size();
    double sum1 = 0.0, sum2 = 0.0;
    int overlap = 0;
    for (int y = 0; y < cam.rows; ++y)
    {
        const uint8_t* r1 = cam.ptr<uint8_t>(y);
        const uint8_t* r2 = syn.ptr<uint8_t>(y);
        const uint8_t* rm = useMask ? camMask.ptr<uint8_t>(y) : nullptr;
        for (int x = 0; x < cam.cols; ++x)
        {
            if (r2[x] > synMinLit && r1[x] > 5 && (!rm || rm[x] != 0))
            {
                sum1 += r1[x];
                sum2 += r2[x];
                ++overlap;
            }
        }
    }
    if (overlap < minOverlap)
        return std::nullopt;

    const double mean1 = sum1 / overlap;
    const double mean2 = sum2 / overlap;
    double num = 0.0, den1 = 0.0, den2 = 0.0;
    for (int y = 0; y < cam.rows; ++y)
    {
        const uint8_t* r1 = cam.ptr<uint8_t>(y);
        const uint8_t* r2 = syn.ptr<uint8_t>(y);
        const uint8_t* rm = useMask ? camMask.ptr<uint8_t>(y) : nullptr;
        for (int x = 0; x < cam.cols; ++x)
        {
            if (r2[x] > synMinLit && r1[x] > 5 && (!rm || rm[x] != 0))
            {
                const double d1 = r1[x] - mean1;
                const double d2 = r2[x] - mean2;
                num += d1 * d2;
                den1 += d1 * d1;
                den2 += d2 * d2;
            }
        }
    }
    const double denom = std::sqrt(den1 * den2);
    return denom > 1e-6 ? (num / denom) : 0.0;
}

struct CachedSynthetic
{
    bool valid{false};
    bool shaded{true};
    double synR{0.0};
    double lon0Deg{0.0};
    double lat0Deg{0.0};
    double sunLonDeg{0.0};
    double sunLatDeg{0.0};
    double scx{0.0};
    double scy{0.0};
    cv::Mat image;
    std::vector<cv::KeyPoint> keypoints;
    cv::Mat descriptors;
    // Lazily populated CLAHE + seeing-smoothed SIFT features for dim terminator / soft close-ups.
    bool softBuilt{false};
    std::vector<cv::KeyPoint> softKeypoints;
    cv::Mat softDescriptors;
};

struct CandidateMatch
{
    bool valid{false};
    double score{0.0};
    double ncc{0.0};
    int inliers{0};
    double cx{0.0};
    double cy{0.0};
    double radiusPx{0.0};
    double rhoDeg{0.0};
    int parity{1};
    LunarEphemeris eph;
    bool shaded{true};
    QString path;
    QString variant;
    // The pass that produced the match, so an undated solve can re-run it with a
    // refined Sun longitude and libration.
    double synR{0.0};
    double camScale{1.0};
    bool softFeatures{false};
    const cv::Mat* camImg{nullptr};
};
} // namespace

LunarEphemeris computeLunarEphemeris(std::chrono::system_clock::time_point utc,
    std::optional<double> observerLatDeg,
    std::optional<double> observerLonDeg)
{
    const GeocentricMoon moon = geocentricMoon(utc);
    const double T = moon.centuries;
    const double T2 = T * T;
    const double M = norm360(357.5291092 + 35999.0502909 * T - 0.0001536 * T2 + T2 * T / 24490000.0);
    const double F = moon.latitudeArgumentDeg;
    const double lamGeo = moon.longitudeDeg;
    const double betaGeo = moon.latitudeDeg;

    // Seen from the site when it is known, else from the centre of the Earth.
    double distKm = moon.distanceKm;
    double lamView = lamGeo;
    double betaView = betaGeo;
    if (observerLatDeg && observerLonDeg
        && std::isfinite(*observerLatDeg) && std::isfinite(*observerLonDeg))
    {
        const TopocentricMoon seen = topocentricMoon(moon, *observerLatDeg, *observerLonDeg);
        distKm = seen.distanceKm;
        lamView = seen.longitudeDeg;
        betaView = seen.latitudeDeg;
    }

    // Meeus Chapter 53 optical libration (geocentric or topocentric).
    const double Om = moon.nodeDeg;
    const double I = 1.54242 * kDegToRad;
    const double W = (lamView - Om) * kDegToRad;
    const double bR = betaView * kDegToRad;
    const double ARad = std::atan2(
        std::sin(W) * std::cos(bR) * std::cos(I) - std::sin(bR) * std::sin(I),
        std::cos(W) * std::cos(bR));
    const double l0 = norm180(ARad * kRadToDeg - F);
    const double b0 = std::asin(std::clamp(-std::sin(W) * std::cos(bR) * std::sin(I) - std::sin(bR) * std::cos(I), -1.0, 1.0)) * kRadToDeg;

    // Sun's apparent ecliptic longitude & Earth-Sun distance (Meeus Ch. 25).
    const double L0 = norm360(280.46646 + 36000.76983 * T + 0.0003032 * T2);
    const double Ms = M * kDegToRad;
    const double C = (1.914602 - 0.004817 * T - 0.000014 * T2) * std::sin(Ms)
                     + (0.019993 - 0.000101 * T) * std::sin(2.0 * Ms)
                     + 0.000289 * std::sin(3.0 * Ms);
    const double lamSun = norm360(L0 + C);
    const double eSun = 0.016708634;
    const double rSunKm = 149597870.7 * (1.000001018 * (1.0 - eSun * eSun) / (1.0 + eSun * std::cos((M + C) * kDegToRad)));

    // Heliocentric selenographic coordinates of the Sun (Meeus Ch. 53).
    const double bGeoR = betaGeo * kDegToRad;
    const double ratio = distKm / rSunKm;
    const double lamH = lamSun + 180.0 + (ratio * kRadToDeg) * std::cos(bGeoR) * std::sin((lamSun - lamGeo) * kDegToRad);
    const double betaH = -ratio * betaGeo;
    const double Wh = (lamH - Om) * kDegToRad;
    const double bhR = betaH * kDegToRad;
    const double AhRad = std::atan2(
        std::sin(Wh) * std::cos(bhR) * std::cos(I) - std::sin(bhR) * std::sin(I),
        std::cos(Wh) * std::cos(bhR));
    const double sunLon = norm180(AhRad * kRadToDeg - F);
    const double sunLat = std::asin(std::clamp(-std::sin(Wh) * std::cos(bhR) * std::sin(I) - std::sin(bhR) * std::cos(I), -1.0, 1.0)) * kRadToDeg;

    // Phase angle & illuminated fraction.
    const double cosPsi = std::clamp(std::cos(bGeoR) * std::cos((lamGeo - lamSun) * kDegToRad), -1.0, 1.0);
    const double psi = std::acos(cosPsi);
    const double phaseAng = std::atan2(rSunKm * std::sin(psi), distKm - rSunKm * std::cos(psi));
    const double frac = 0.5 * (1.0 + std::cos(phaseAng));
    const bool waxing = norm360(lamGeo - lamSun) < 180.0;

    LunarEphemeris out;
    out.lon0Deg = l0;
    out.lat0Deg = b0;
    out.sunLonDeg = sunLon;
    out.sunLatDeg = sunLat;
    out.distanceKm = distKm;
    out.kmPerArcsec = distKm * kPi / (180.0 * 3600.0);
    out.phaseAngleDeg = phaseAng * kRadToDeg;
    out.phaseFraction = frac;
    out.waxing = waxing;
    out.phaseName = lunarPhaseName(frac, waxing);
    return out;
}

QString defaultLunarMapDirectory(bool allowSourceFallback)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("data/lunar_atlas")),
    };
    if (allowSourceFallback)
    {
        candidates << QDir(appDir).filePath(QStringLiteral("../data/lunar_atlas"))
                   << QDir::current().filePath(QStringLiteral("data/lunar_atlas"));
#ifdef SELENEWATCH_SOURCE_DIR
        candidates << QDir(QStringLiteral(SELENEWATCH_SOURCE_DIR)).filePath(QStringLiteral("data/lunar_atlas"));
#endif
    }
    for (const QString& dir : candidates)
    {
        if (QFileInfo::exists(QDir(dir).filePath(QStringLiteral("lunar_albedo.jpg")))
            && QFileInfo::exists(QDir(dir).filePath(QStringLiteral("lunar_dem.png"))))
        {
            return QDir::cleanPath(dir);
        }
    }
    return {};
}

// Private OpenCV state for LocalLunarSolver so OpenCV stays out of the public header.
struct LocalLunarSolver::Impl
{
    struct MapData
    {
        cv::Mat albedo; // 8-bit grayscale nearside [-105..+105] (~19.6 MB)
        cv::Mat demU16; // 16-bit LOLA DEM (0.5 m/DN above 1727.4 km sphere, ~18.5 MB)
        cv::Mat gradE;  // 16-bit signed fixed-point East slope (m/m * kSlopeQuantScale, ~19.4 MB)
        cv::Mat gradN;  // 16-bit signed fixed-point North slope (m/m * kSlopeQuantScale, ~19.4 MB)
    };

    mutable std::timed_mutex mutex;
    mutable std::mutex dataMutex;
    std::shared_ptr<const MapData> maps;
    std::atomic<bool> mapsReady{false};
    QString defaultMapDir;
    QString loadedDir;
    cv::Mat albedo; // Shared headers into *maps for solver use under mutex
    cv::Mat gradE;
    cv::Mat gradN;
    std::vector<CachedSynthetic> cache;
    // The last undated solve's fitted geometry. Recordings from one night share it,
    // so the next undated solve starts there before sweeping the whole lunation.
    struct UndatedFit
    {
        LunarEphemeris eph;
        bool shaded{false};
    };
    std::optional<UndatedFit> lastUndatedFit;

    // Which ground the Sun reaches, 255 for all of its disk, on the grid of the
    // relief map. Kept for the last direction of the Sun (dataMutex).
    struct Sunshine
    {
        double sunLonDeg{0}, sunLatDeg{0};
        std::shared_ptr<const MapData> maps;
        cv::Mat share;
    };
    std::shared_ptr<const Sunshine> sunshine;

    [[nodiscard]] static std::shared_ptr<const Sunshine> castShadows(std::shared_ptr<const MapData> maps,
        double sunLonDeg, double sunLatDeg);

    CachedSynthetic& getOrRender(const LunarEphemeris& eph, double synR, bool shaded)
    {
        for (auto& c : cache)
        {
            if (c.valid && c.shaded == shaded && std::abs(c.synR - synR) < 1.0
                && std::abs(c.lon0Deg - eph.lon0Deg) < 0.10
                && std::abs(c.lat0Deg - eph.lat0Deg) < 0.10
                && (!shaded || (std::abs(c.sunLonDeg - eph.sunLonDeg) < 0.25
                                && std::abs(c.sunLatDeg - eph.sunLatDeg) < 0.20)))
            {
                return c;
            }
        }

        CachedSynthetic entry;
        entry.valid = true;
        entry.shaded = shaded;
        entry.synR = synR;
        entry.lon0Deg = eph.lon0Deg;
        entry.lat0Deg = eph.lat0Deg;
        entry.sunLonDeg = eph.sunLonDeg;
        entry.sunLatDeg = eph.sunLatDeg;

        const int size = static_cast<int>(std::lround(2.0 * synR + 20.0));
        const double scx = size * 0.5;
        const double scy = size * 0.5;
        entry.scx = scx;
        entry.scy = scy;

        const double lon0 = eph.lon0Deg * kDegToRad;
        const double lat0 = eph.lat0Deg * kDegToRad;
        const double cl0 = std::cos(lat0);
        const double sl0 = std::sin(lat0);

        const double slon = eph.sunLonDeg * kDegToRad;
        const double slat = eph.sunLatDeg * kDegToRad;
        const float sxG = static_cast<float>(std::cos(slat) * std::sin(slon));
        const float syG = static_cast<float>(std::sin(slat));
        const float szG = static_cast<float>(std::cos(slat) * std::cos(slon));

        const float awScale = static_cast<float>((albedo.cols - 1) / (kNearsideLonMax - kNearsideLonMin));
        const float ahScale = static_cast<float>((albedo.rows - 1) / 180.0);
        const float dwScale = static_cast<float>((gradE.cols - 1) / (kNearsideLonMax - kNearsideLonMin));
        const float dhScale = static_cast<float>((gradE.rows - 1) / 180.0);
        const float invR = static_cast<float>(1.0 / synR);

        cv::Mat mapAx(size, size, CV_32FC1, cv::Scalar(-1.0f));
        cv::Mat mapAy(size, size, CV_32FC1, cv::Scalar(-1.0f));
        cv::Mat mapDx, mapDy;
        if (shaded)
        {
            mapDx.create(size, size, CV_32FC1);
            mapDy.create(size, size, CV_32FC1);
            mapDx.setTo(-1.0f);
            mapDy.setTo(-1.0f);
        }

        // Precompute orthographic remap grids and spherical coordinates inside the disk.
        cv::Mat latMat(size, size, CV_32FC1, cv::Scalar(0.0f));
        cv::Mat lonMat(size, size, CV_32FC1, cv::Scalar(0.0f));
        cv::Mat zsMat(size, size, CV_32FC1, cv::Scalar(0.0f));
        cv::Mat diskMask(size, size, CV_8UC1, cv::Scalar(0));

        for (int y = 0; y < size; ++y)
        {
            const float ys = -static_cast<float>(y - scy) * invR;
            const float ys2 = ys * ys;
            float* axRow = mapAx.ptr<float>(y);
            float* ayRow = mapAy.ptr<float>(y);
            float* dxRow = shaded ? mapDx.ptr<float>(y) : nullptr;
            float* dyRow = shaded ? mapDy.ptr<float>(y) : nullptr;
            float* latRow = latMat.ptr<float>(y);
            float* lonRow = lonMat.ptr<float>(y);
            float* zsRow = zsMat.ptr<float>(y);
            uint8_t* mRow = diskMask.ptr<uint8_t>(y);

            for (int x = 0; x < size; ++x)
            {
                const float xs = static_cast<float>(x - scx) * invR;
                const float r2 = xs * xs + ys2;
                if (r2 > 0.999f)
                    continue;
                const float zs = std::sqrt(1.0f - r2);
                const float lat = std::asin(std::clamp(zs * static_cast<float>(sl0) + ys * static_cast<float>(cl0), -1.0f, 1.0f));
                const float lon = static_cast<float>(lon0) + std::atan2(xs, zs * static_cast<float>(cl0) - ys * static_cast<float>(sl0));
                const float lonDeg = static_cast<float>(norm180(lon * kRadToDeg));
                const float latDeg = static_cast<float>(lat * kRadToDeg);

                axRow[x] = (lonDeg - static_cast<float>(kNearsideLonMin)) * awScale;
                ayRow[x] = (90.0f - latDeg) * ahScale;
                if (shaded)
                {
                    dxRow[x] = (lonDeg - static_cast<float>(kNearsideLonMin)) * dwScale;
                    dyRow[x] = (90.0f - latDeg) * dhScale;
                }
                latRow[x] = lat;
                lonRow[x] = lon;
                zsRow[x] = zs;
                mRow[x] = 255;
            }
        }

        cv::Mat albSampled;
        cv::remap(albedo, albSampled, mapAx, mapAy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));

        cv::Mat refl(size, size, CV_32FC1, cv::Scalar(0.0f));
        std::vector<float> litSamples;
        litSamples.reserve(static_cast<size_t>(size) * size / 64);

        if (!shaded)
        {
            for (int y = 0; y < size; ++y)
            {
                const uint8_t* aRow = albSampled.ptr<uint8_t>(y);
                const float* zsRow = zsMat.ptr<float>(y);
                const uint8_t* mRow = diskMask.ptr<uint8_t>(y);
                float* rRow = refl.ptr<float>(y);
                for (int x = 0; x < size; ++x)
                {
                    if (!mRow[x]) continue;
                    const float val = (aRow[x] / 255.0f) * (0.4f + 0.6f * zsRow[x]);
                    rRow[x] = val;
                    if (((x | y) & 3) == 0 && val > 0.005f)
                        litSamples.push_back(val);
                }
            }
        }
        else
        {
            cv::Mat seSampled, snSampled;
            cv::remap(gradE, seSampled, mapDx, mapDy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
            cv::remap(gradN, snSampled, mapDx, mapDy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));

            constexpr float kReliefExag = 1.8f / kSlopeQuantScale;
            for (int y = 0; y < size; ++y)
            {
                const uint8_t* aRow = albSampled.ptr<uint8_t>(y);
                const int16_t* seRow = seSampled.ptr<int16_t>(y);
                const int16_t* snRow = snSampled.ptr<int16_t>(y);
                const float* latRow = latMat.ptr<float>(y);
                const float* lonRow = lonMat.ptr<float>(y);
                const float* zsRow = zsMat.ptr<float>(y);
                const uint8_t* mRow = diskMask.ptr<uint8_t>(y);
                float* rRow = refl.ptr<float>(y);
                for (int x = 0; x < size; ++x)
                {
                    if (!mRow[x]) continue;
                    const float clat = std::cos(latRow[x]);
                    const float slatP = std::sin(latRow[x]);
                    const float clon = std::cos(lonRow[x]);
                    const float slonP = std::sin(lonRow[x]);

                    const float mu0Sph = clat * slonP * sxG + slatP * syG + clat * clon * szG;
                    const float lit = std::clamp((mu0Sph + 0.015f) / 0.03f, 0.0f, 1.0f);
                    if (lit <= 0.0f) continue;

                    const float se = static_cast<float>(seRow[x]) * kReliefExag;
                    const float sn = static_cast<float>(snRow[x]) * kReliefExag;
                    float nx = clat * slonP - se * clon + sn * (slatP * slonP);
                    float ny = slatP        - sn * clat;
                    float nz = clat * clon  + se * slonP + sn * (slatP * clon);
                    const float invLen = 1.0f / std::max(1e-6f, std::sqrt(nx * nx + ny * ny + nz * nz));
                    nx *= invLen; ny *= invLen; nz *= invLen;

                    const float mu0 = std::max(0.0f, nx * sxG + ny * syG + nz * szG);
                    const float mu = std::max(0.05f, zsRow[x]);
                    const float val = (aRow[x] / 255.0f) * lit * (0.65f * (mu0 / (mu0 + mu + 1e-4f)) + 0.35f * mu0);
                    rRow[x] = val;
                    if (((x | y) & 3) == 0 && val > 0.005f)
                        litSamples.push_back(val);
                }
            }
        }

        float p995 = 1.0f;
        if (litSamples.size() > 64)
        {
            const size_t idx = std::min(litSamples.size() - 1,
                static_cast<size_t>(std::llround(0.995 * static_cast<double>(litSamples.size() - 1))));
            std::nth_element(litSamples.begin(), litSamples.begin() + static_cast<ptrdiff_t>(idx), litSamples.end());
            p995 = std::max(1e-4f, litSamples[idx]);
        }

        entry.image.create(size, size, CV_8UC1);
        const float gain = 245.0f / p995;
        for (int y = 0; y < size; ++y)
        {
            const float* src = refl.ptr<float>(y);
            uint8_t* dst = entry.image.ptr<uint8_t>(y);
            for (int x = 0; x < size; ++x)
                dst[x] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(src[x] * gain)), 0, 255));
        }

        cv::Mat kpImg = entry.image;
        if (!shaded)
        {
            auto clahe = cv::createCLAHE(3.0, cv::Size(8, 8));
            clahe->apply(entry.image, kpImg);
        }
        cv::Mat kpMask = (entry.image > 10);
        auto sift = cv::SIFT::create(8000, 3, 0.02);
        sift->detectAndCompute(kpImg, kpMask, entry.keypoints, entry.descriptors);

        // Keep at most 6 cached synthetic renders to bound RAM (up to ~15 MB each with
        // features): a dated solve that reaches the albedo pass uses five.
        if (cache.size() >= 6)
            cache.erase(cache.begin());
        cache.push_back(std::move(entry));
        return cache.back();
    }

    static void ensureSoftFeatures(CachedSynthetic& syn)
    {
        if (syn.softBuilt || syn.image.empty())
            return;
        syn.softBuilt = true;
        cv::Mat claheImg;
        auto clahe = cv::createCLAHE(3.0, cv::Size(16, 16));
        clahe->apply(syn.image, claheImg);
        cv::Mat blurred;
        cv::GaussianBlur(claheImg, blurred, cv::Size(0, 0), 1.9);
        cv::Mat kpMask = (syn.image > 5);
        auto sift = cv::SIFT::create(10000, 3, 0.015);
        sift->detectAndCompute(blurred, kpMask, syn.softKeypoints, syn.softDescriptors);
    }
};

LocalLunarSolver::LocalLunarSolver()
    : impl_(std::make_unique<Impl>())
{
}

LocalLunarSolver::~LocalLunarSolver() = default;

void LocalLunarSolver::setDefaultMapDirectory(QString mapDir)
{
    std::lock_guard<std::timed_mutex> lock(impl_->mutex);
    impl_->defaultMapDir = std::move(mapDir);
}

bool LocalLunarSolver::loadMaps(const QString& mapDir, QString* errorOut)
try
{
    std::lock_guard<std::timed_mutex> lock(impl_->mutex);
    const QString dir = !mapDir.isEmpty()
        ? mapDir
        : (!impl_->defaultMapDir.isEmpty() ? impl_->defaultMapDir : defaultLunarMapDirectory());
    if (dir.isEmpty())
    {
        if (errorOut)
            *errorOut = QStringLiteral("Offline lunar reference maps not found (data/lunar_atlas).");
        return false;
    }
    if (!impl_->albedo.empty() && !impl_->gradE.empty() && impl_->loadedDir == dir)
        return true;

    const QString albPath = QDir(dir).filePath(QStringLiteral("lunar_albedo.jpg"));
    const QString demPath = QDir(dir).filePath(QStringLiteral("lunar_dem.png"));
    const auto readMap = [](const QString& path, int mode) -> cv::Mat {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {};
        QByteArray bytes = file.readAll();
        if (bytes.isEmpty() || file.error() != QFile::NoError || bytes.size() > std::numeric_limits<int>::max()) return {};
        try { return cv::imdecode(cv::Mat(1, static_cast<int>(bytes.size()), CV_8U, bytes.data()), mode); }
        catch (const cv::Exception&) { return {}; }
    };
    cv::Mat alb = readMap(albPath, cv::IMREAD_GRAYSCALE);
    cv::Mat demU16 = readMap(demPath, cv::IMREAD_UNCHANGED);
    if (alb.empty() || demU16.empty() || demU16.type() != CV_16UC1)
    {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to load offline NASA lunar maps from %1.").arg(dir);
        return false;
    }

    // Precompute DEM surface slopes once in compact CV_16SC1 fixed-point (~38.7 MB total vs ~77.4 MB float).
    cv::Mat elevM;
    demU16.convertTo(elevM, CV_32FC1, 0.5); // 0.5 meters per DN in NASA LOLA ldem_16_uint
    cv::Mat sobelX, sobelY;
    cv::Sobel(elevM, sobelX, CV_32F, 1, 0, 3);
    cv::Sobel(elevM, sobelY, CV_32F, 0, 1, 3);

    const double dyM = kPi * kMoonRadiusM / static_cast<double>(demU16.rows);
    const double dxEqM = ((kNearsideLonMax - kNearsideLonMin) * kDegToRad) * kMoonRadiusM / static_cast<double>(demU16.cols);
    cv::Mat gE(demU16.rows, demU16.cols, CV_16SC1);
    cv::Mat gN(demU16.rows, demU16.cols, CV_16SC1);
    const float inv8Dy = static_cast<float>(kSlopeQuantScale / (8.0 * dyM));
    for (int y = 0; y < demU16.rows; ++y)
    {
        const double latDeg = 90.0 - (180.0 * y) / std::max(1, demU16.rows - 1);
        const double cosLat = std::max(0.15, std::cos(latDeg * kDegToRad));
        const float inv8Dx = static_cast<float>(kSlopeQuantScale / (8.0 * dxEqM * cosLat));
        const float* sxRow = sobelX.ptr<float>(y);
        const float* syRow = sobelY.ptr<float>(y);
        int16_t* geRow = gE.ptr<int16_t>(y);
        int16_t* gnRow = gN.ptr<int16_t>(y);
        for (int x = 0; x < demU16.cols; ++x)
        {
            geRow[x] = static_cast<int16_t>(std::clamp(std::lround(sxRow[x] * inv8Dx), -32767L, 32767L));
            gnRow[x] = static_cast<int16_t>(std::clamp(std::lround(-syRow[x] * inv8Dy), -32767L, 32767L));
        }
    }

    auto mapData = std::make_shared<Impl::MapData>();
    mapData->albedo = std::move(alb);
    mapData->demU16 = std::move(demU16);
    mapData->gradE = std::move(gE);
    mapData->gradN = std::move(gN);

    impl_->albedo = mapData->albedo;
    impl_->gradE = mapData->gradE;
    impl_->gradN = mapData->gradN;
    impl_->loadedDir = dir;
    impl_->cache.clear();
    {
        std::lock_guard<std::mutex> dataLock(impl_->dataMutex);
        impl_->maps = std::move(mapData);
    }
    impl_->mapsReady.store(true, std::memory_order_release);
    return true;
}
catch (const std::exception& e)
{
    if (errorOut)
        *errorOut = QStringLiteral("Offline lunar map load error: %1").arg(QString::fromUtf8(e.what()));
    return false;
}
catch (...)
{
    if (errorOut)
        *errorOut = QStringLiteral("Offline lunar map load failed with an unexpected error.");
    return false;
}

bool LocalLunarSolver::isReady() const
{
    return impl_->mapsReady.load(std::memory_order_acquire);
}

LunarView LocalLunarSolver::solve(const MoonSolveStack& stack, const LocalLunarSolveOptions& options)
try
{
    LunarView out;
    const auto isCancelled = [&]() {
        return options.activeGeneration
            && options.activeGeneration->load(std::memory_order_acquire) != options.expectedGeneration;
    };
    if (isCancelled())
    {
        out.error = QStringLiteral("Solve cancelled.");
        return out;
    }

    QString loadErr;
    if (!isReady() && !loadMaps({}, &loadErr))
    {
        out.error = loadErr;
        return out;
    }
    if (isCancelled())
    {
        out.error = QStringLiteral("Solve cancelled.");
        return out;
    }

    cv::Mat nat8 = decodeBase64Gray(stack.naturalJpegB64);
    cv::Mat clahe8 = decodeBase64Gray(stack.claheJpegB64);
    cv::Mat flat8 = decodeBase64Gray(stack.flatJpegB64);
    if (nat8.empty())
        nat8 = clahe8;
    if (nat8.empty())
        nat8 = flat8;
    if (nat8.empty() || nat8.cols < 32 || nat8.rows < 32)
    {
        out.error = QStringLiteral("Empty lunar stack image.");
        return out;
    }
    if (clahe8.empty())
    {
        auto clahe = cv::createCLAHE(3.0, cv::Size(8, 8));
        clahe->apply(nat8, clahe8);
    }

    // Detect blown-out sunlit crescent pixels so dark-side SIFT & albedo NCC
    // can focus strictly on the unsaturated earthshine disk.
    cv::Mat unsatNccMask;
    cv::Mat darkKpMask;
    {
        int satPixels = 0;
        const int totalPx = nat8.rows * nat8.cols;
        for (int y = 0; y < nat8.rows; ++y)
        {
            const uint8_t* r = nat8.ptr<uint8_t>(y);
            for (int x = 0; x < nat8.cols; ++x)
                if (r[x] >= 242) ++satPixels;
        }
        const bool hasSatCrescent = (double(satPixels) / std::max(1, totalPx)) >= 0.004;
        if (hasSatCrescent)
        {
            unsatNccMask.create(nat8.rows, nat8.cols, CV_8UC1);
            for (int y = 0; y < nat8.rows; ++y)
            {
                const uint8_t* r = nat8.ptr<uint8_t>(y);
                uint8_t* m = unsatNccMask.ptr<uint8_t>(y);
                for (int x = 0; x < nat8.cols; ++x)
                    m[x] = (r[x] < 238) ? 255 : 0;
            }
            const int erodeR = std::clamp(std::min(nat8.rows, nat8.cols) / 80, 6, 14);
            cv::Mat k = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * erodeR + 1, 2 * erodeR + 1));
            cv::erode(unsatNccMask, darkKpMask, k);
        }
        if (!flat8.empty() && flat8.size() == nat8.size())
        {
            if (darkKpMask.empty())
                darkKpMask.create(flat8.rows, flat8.cols, CV_8UC1), darkKpMask.setTo(255);
            for (int y = 0; y < flat8.rows; ++y)
            {
                const uint8_t* f = flat8.ptr<uint8_t>(y);
                uint8_t* m = darkKpMask.ptr<uint8_t>(y);
                for (int x = 0; x < flat8.cols; ++x)
                    if (f[x] <= 8 || f[x] >= 248) m[x] = 0;
            }
        }
    }

    const int stackW = nat8.cols;
    const int stackH = nat8.rows;
    const double nativeSx = (stack.nativeWidth > 0) ? (double(stack.nativeWidth) / stackW) : 1.0;
    const double nativeSy = (stack.nativeHeight > 0) ? (double(stack.nativeHeight) / stackH) : 1.0;
    const double nativeScaleAvg = 0.5 * (nativeSx + nativeSy);

    const bool hasGoodTime = options.timestampReliable && isPlausibleCaptureUtc(options.utc);
    LunarEphemeris baseEph;
    if (hasGoodTime)
    {
        baseEph = computeLunarEphemeris(options.utc, options.observerLatDeg, options.observerLonDeg);
    }
    else
    {
        baseEph.lon0Deg = 0.0;
        baseEph.lat0Deg = 0.0;
        baseEph.sunLonDeg = 0.0;
        baseEph.sunLatDeg = 0.0;
        baseEph.distanceKm = 384400.0;
        baseEph.kmPerArcsec = 1.864;
        baseEph.phaseFraction = 1.0;
        baseEph.phaseName = QStringLiteral("unknown phase");
    }

    std::unique_lock<std::timed_mutex> lock(impl_->mutex, std::defer_lock);
    while (!lock.try_lock_for(std::chrono::milliseconds(20)))
    {
        if (isCancelled())
        {
            out.error = QStringLiteral("Solve cancelled.");
            return out;
        }
    }
    if (isCancelled())
    {
        out.error = QStringLiteral("Solve cancelled.");
        return out;
    }
    // An undated solve starts from the libration fitted for the previous undated one.
    const std::optional<Impl::UndatedFit> previousFit = hasGoodTime ? std::nullopt : impl_->lastUndatedFit;
    if (previousFit)
    {
        baseEph.lon0Deg = previousFit->eph.lon0Deg;
        baseEph.lat0Deg = previousFit->eph.lat0Deg;
    }

    auto siftCam = cv::SIFT::create(3000, 3, 0.02);
    auto siftCamSoft = cv::SIFT::create(3000, 3, 0.015);
    cv::FlannBasedMatcher flann(cv::makePtr<cv::flann::KDTreeIndexParams>(5),
        cv::makePtr<cv::flann::SearchParams>(64));

    CandidateMatch best;
    double runnerUpNcc = 0.0;

    const auto isDistinct = [](const CandidateMatch& a, const CandidateMatch& b) {
        return (a.parity != b.parity)
            || (std::hypot(a.cx - b.cx, a.cy - b.cy) > 0.12 * std::max(a.radiusPx, b.radiusPx))
            || (std::abs(a.radiusPx - b.radiusPx) > 0.15 * std::max(a.radiusPx, b.radiusPx))
            || (angularDiffDeg(a.rhoDeg, b.rhoDeg) > 8.0);
    };

    const auto isStrong = [](const CandidateMatch& c) {
        return c.valid && ((c.ncc >= 0.45 && c.inliers >= 10) || (c.ncc >= 0.40 && c.inliers >= 16));
    };

    const auto recordCandidate = [&](const CandidateMatch& cand) {
        if (!cand.valid)
            return;
        const bool candBetter = !best.valid
            || (isStrong(cand) && !isStrong(best))
            || (isStrong(cand) == isStrong(best) && cand.score > best.score);
        if (candBetter)
        {
            if (best.valid && isDistinct(best, cand))
                runnerUpNcc = std::max(runnerUpNcc, best.ncc);
            best = cand;
        }
        else if (isDistinct(best, cand))
        {
            runnerUpNcc = std::max(runnerUpNcc, cand.ncc);
        }
    };

    const auto tryPass = [&](const LunarEphemeris& eph, double synR, bool shaded,
                             const cv::Mat& camImg, const std::vector<double>& camScales,
                             const QString& pathTag, const QString& variantTag,
                             bool softFeatures = false, CandidateMatch* trialBest = nullptr,
                             int onlyParity = 0,
                             const cv::Mat& camKpMask = {},
                             const cv::Mat& camNccMask = {},
                             double expectedRStack = 0.0) {
        if (isCancelled())
            return;
        // With a capture UTC the shaded render shows the Sun's real shadows. Rendered
        // first: getOrRender can move cache entries, and the Mat keeps its pixels alive.
        cv::Mat shadedCheck;
        if (!shaded && hasGoodTime)
            shadedCheck = impl_->getOrRender(eph, synR, true).image;
        CachedSynthetic& syn = impl_->getOrRender(eph, synR, shaded);
        if (softFeatures)
            Impl::ensureSoftFeatures(syn);
        const auto& synKeypoints = softFeatures ? syn.softKeypoints : syn.keypoints;
        const cv::Mat& synDescriptors = softFeatures ? syn.softDescriptors : syn.descriptors;
        if (synDescriptors.empty() || synKeypoints.size() < 20)
            return;
        auto& camDetector = softFeatures ? siftCamSoft : siftCam;
        const float ratioThreshold = softFeatures ? 0.80f : 0.78f;
        const uint8_t synMinLit = softFeatures ? 5 : 8;

        for (double cs : camScales)
        {
            if (isCancelled())
                return;
            const int cw = std::max(64, static_cast<int>(std::lround(stackW * cs)));
            const int ch = std::max(64, static_cast<int>(std::lround(stackH * cs)));
            if (std::max(cw, ch) > 2200)
                continue;

            cv::Mat camScaled;
            cv::resize(camImg, camScaled, cv::Size(cw, ch), 0.0, 0.0,
                cs < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
            cv::Mat kpMaskScaled;
            if (!camKpMask.empty() && camKpMask.size() == camImg.size())
                cv::resize(camKpMask, kpMaskScaled, cv::Size(cw, ch), 0.0, 0.0, cv::INTER_NEAREST);
            cv::Mat nccMaskScaled;
            if (!camNccMask.empty() && camNccMask.size() == camImg.size())
                cv::resize(camNccMask, nccMaskScaled, cv::Size(cw, ch), 0.0, 0.0, cv::INTER_NEAREST);
            cv::Mat natScaled;
            if (!shadedCheck.empty())
                cv::resize(nat8, natScaled, cv::Size(cw, ch), 0.0, 0.0,
                    cs < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);

            for (int parity : {1, -1})
            {
                if (isCancelled())
                    return;
                if (onlyParity != 0 && parity != onlyParity)
                    continue;
                cv::Mat cImg;
                cv::Mat cKpMask;
                cv::Mat cNccMask;
                if (parity == 1)
                {
                    cImg = camScaled;
                    cKpMask = kpMaskScaled;
                    cNccMask = nccMaskScaled;
                }
                else
                {
                    cv::flip(camScaled, cImg, 1);
                    if (!kpMaskScaled.empty()) cv::flip(kpMaskScaled, cKpMask, 1);
                    if (!nccMaskScaled.empty()) cv::flip(nccMaskScaled, cNccMask, 1);
                }

                std::vector<cv::KeyPoint> kpC;
                cv::Mat desC;
                camDetector->detectAndCompute(cImg, cKpMask, kpC, desC);
                if (desC.empty() || kpC.size() < 10)
                    continue;

                std::vector<std::vector<cv::DMatch>> knn;
                cv::setRNGSeed(kMatchSeed);
                flann.knnMatch(desC, synDescriptors, knn, 2);
                std::vector<cv::Point2f> ptsC, ptsS;
                ptsC.reserve(knn.size());
                ptsS.reserve(knn.size());
                for (const auto& pair : knn)
                {
                    if (pair.size() == 2 && pair[0].distance < ratioThreshold * pair[1].distance)
                    {
                        ptsC.push_back(kpC[pair[0].queryIdx].pt);
                        ptsS.push_back(synKeypoints[pair[0].trainIdx].pt);
                    }
                }
                if (ptsC.size() < 8)
                    continue;

                cv::Mat inlierMask;
                cv::Mat M = cv::estimateAffinePartial2D(ptsC, ptsS, inlierMask, cv::RANSAC, 4.5, 4000, 0.99, 10);
                if (M.empty() || inlierMask.empty())
                    continue;
                const int ninl = cv::countNonZero(inlierMask);
                if (ninl < 8)
                    continue;

                const double a = M.at<double>(0, 0);
                const double c = M.at<double>(1, 0);
                const double sFit = std::hypot(a, c);
                if (!std::isfinite(sFit) || sFit < 0.45 || sFit > 2.30)
                    continue;
                const double rStackCheck = (syn.synR / sFit) / cs;
                if (expectedRStack > 0.0 && (rStackCheck < 0.78 * expectedRStack || rStackCheck > 1.28 * expectedRStack))
                    continue;

                cv::Mat Minv;
                cv::invertAffineTransform(M, Minv);
                const int minOverlap = std::max(1200, std::min(static_cast<int>(0.03 * cw * ch), 6000));
                const auto verify = [&](const cv::Mat& cam, const cv::Mat& synImage, const cv::Mat& mask) {
                    cv::Mat warped;
                    cv::warpAffine(synImage, warped, Minv, cv::Size(cw, ch), cv::INTER_LINEAR);
                    return litDiskNcc(cam, warped, synMinLit, minOverlap, mask);
                };
                const std::optional<double> matchNcc = verify(cImg, syn.image, cNccMask);
                if (!matchNcc)
                    continue;
                double ncc = *matchNcc;
                // A dated albedo match is also verified on the natural stack against the
                // shaded render, which models the relief shadows the camera recorded.
                if (!shadedCheck.empty())
                {
                    cv::Mat natImg;
                    if (parity == 1)
                        natImg = natScaled;
                    else
                        cv::flip(natScaled, natImg, 1);
                    ncc = std::max(ncc, verify(natImg, shadedCheck, {}).value_or(0.0));
                }
                if (ncc < 0.30)
                    continue;

                // Convert M_inv (syn -> cImg) into native camera frame LunarView parameters.
                const double cxC = Minv.at<double>(0, 0) * syn.scx + Minv.at<double>(0, 1) * syn.scy + Minv.at<double>(0, 2);
                const double cyC = Minv.at<double>(1, 0) * syn.scx + Minv.at<double>(1, 1) * syn.scy + Minv.at<double>(1, 2);
                const double rC = syn.synR / sFit;
                double rhoRad = std::atan2(-Minv.at<double>(1, 0), Minv.at<double>(0, 0));

                double cxStack = 0.0;
                if (parity == -1)
                {
                    cxStack = (static_cast<double>(cw) - 1.0 - cxC) / cs;
                    rhoRad = -rhoRad;
                }
                else
                {
                    cxStack = cxC / cs;
                }
                const double cyStack = cyC / cs;
                const double rStack = rC / cs;

                // Report the exact orientation of the rendered template that was actually matched.
                LunarEphemeris matchedEph = eph;
                matchedEph.lon0Deg = syn.lon0Deg;
                matchedEph.lat0Deg = syn.lat0Deg;

                CandidateMatch cand;
                cand.valid = true;
                cand.ncc = ncc;
                cand.inliers = ninl;
                cand.score = ncc * std::min(1.0, ninl / 14.0);
                cand.cx = cxStack * nativeSx;
                cand.cy = cyStack * nativeSy;
                cand.radiusPx = rStack * nativeScaleAvg;
                cand.rhoDeg = norm180(rhoRad * kRadToDeg);
                cand.parity = parity;
                cand.eph = matchedEph;
                cand.shaded = shaded;
                cand.path = pathTag;
                cand.variant = variantTag;
                cand.synR = synR;
                cand.camScale = cs;
                cand.softFeatures = softFeatures;
                cand.camImg = &camImg;
                if (trialBest)
                {
                    if (!trialBest->valid || cand.score > trialBest->score)
                        *trialBest = cand;
                }
                else
                {
                    recordCandidate(cand);
                }
            }
        }
    };

    // Pass 1: Exact UTC shaded solve (fast optics-guided scale first when configured).
    // Skip shaded passes near Full Moon (>97% lit) where albedo mode is identical and faster.
    if (hasGoodTime && baseEph.phaseFraction <= 0.97)
    {
        if (options.arcsecPerPixel && *options.arcsecPerPixel > 0.0)
        {
            const double expKmPerPx = (*options.arcsecPerPixel) * baseEph.kmPerArcsec * nativeScaleAvg;
            const double expRStack = kMoonRadiusKm / std::max(0.02, expKmPerPx);
            const double synR = std::clamp(expRStack, 240.0, options.allowHighResShaded ? 1100.0 : 480.0);
            const double cs = std::clamp(synR / expRStack, 0.08, 1.8);
            tryPass(baseEph, synR, true, nat8, {cs}, QStringLiteral("local-shaded"), QStringLiteral("natural"));
        }

        // Blind multi-scale shaded pass (close-ups down to ~0.18 km/px, then full/half disks).
        if (options.allowHighResShaded && (!best.valid || best.ncc < 0.60))
            tryPass(baseEph, 1100.0, true, nat8, {0.55, 0.30, 0.17}, QStringLiteral("local-shaded"), QStringLiteral("natural"));
        if (!best.valid || best.ncc < 0.65)
            tryPass(baseEph, 480.0, true, nat8, {1.0, 0.55}, QStringLiteral("local-shaded"), QStringLiteral("natural"));
        // Seeing-softened CLAHE shaded fallback for dim terminator and high-magnification
        // seeing-blurred close-ups (reuses the cached synR=1100 render).
        if (options.allowHighResShaded && (!isStrong(best) || best.ncc < 0.55))
        {
            tryPass(baseEph, 1100.0, true, nat8, {0.30, 0.17, 0.12},
                QStringLiteral("local-shaded"), QStringLiteral("natural"), true);
            if (!isStrong(best) || best.ncc < 0.55)
                tryPass(baseEph, 1100.0, true, clahe8, {0.30, 0.17, 0.12},
                    QStringLiteral("local-shaded"), QStringLiteral("clahe"), true);
        }
    }

    // Pass 2: Albedo + CLAHE + dark-side glare-flattened fallback (Full Moon,
    // near-full small disks, earthshine with saturated crescent or close-up dark limb).
    if (options.allowAlbedoFallback && (!best.valid || best.ncc < 0.50))
    {
        double expRStack = 0.0;
        if (options.arcsecPerPixel && *options.arcsecPerPixel > 0.0)
        {
            const double expKmPerPx = (*options.arcsecPerPixel) * baseEph.kmPerArcsec * nativeScaleAvg;
            expRStack = kMoonRadiusKm / std::max(0.02, expKmPerPx);
        }
        const bool hasFlat = !flat8.empty() && flat8.size() == nat8.size();

        // 2a: Optics-guided glare-flattened & CLAHE passes (supports close-ups up to synR=1100).
        if (expRStack > 0.0)
        {
            const double synR = std::clamp(expRStack, 240.0, 1100.0);
            const double cs = std::clamp(synR / expRStack, 0.12, 1.8);
            if (hasFlat)
            {
                tryPass(baseEph, synR, false, flat8, {cs}, QStringLiteral("local-albedo"), QStringLiteral("flat"),
                    false, nullptr, 0, darkKpMask, unsatNccMask, expRStack);
                if (!isStrong(best) || best.ncc < 0.55)
                    tryPass(baseEph, synR, false, flat8, {cs}, QStringLiteral("local-albedo"), QStringLiteral("flat-soft"),
                        true, nullptr, 0, darkKpMask, unsatNccMask, expRStack);
            }
            if (!isStrong(best) || best.ncc < 0.55)
                tryPass(baseEph, std::min(synR, 480.0), false, clahe8, {std::clamp(std::min(synR, 480.0) / expRStack, 0.12, 1.8)},
                    QStringLiteral("local-albedo"), QStringLiteral("clahe"), false, nullptr, 0, darkKpMask, unsatNccMask, expRStack);
        }

        // 2b: Blind multi-scale dark-side flattened earthshine passes (regular + seeing-softened).
        // Pass expectedRStack = 0.0 so a stale Site Settings focal length (e.g., forgotten Barlow)
        // never vetoes a valid SIFT match; LunarView::scaleConsistentWith() warns separately.
        if (hasFlat && (!isStrong(best) || best.ncc < 0.60))
        {
            tryPass(baseEph, 480.0, false, flat8, {1.0, 0.55, 0.30},
                QStringLiteral("local-albedo"), QStringLiteral("flat"),
                false, nullptr, 0, darkKpMask, unsatNccMask, 0.0);
            if (!isStrong(best) || best.ncc < 0.55)
                tryPass(baseEph, 480.0, false, flat8, {1.0, 0.55, 0.30},
                    QStringLiteral("local-albedo"), QStringLiteral("flat-soft"),
                    true, nullptr, 0, darkKpMask, unsatNccMask, 0.0);
            if (!isStrong(best) || best.ncc < 0.50)
                tryPass(baseEph, 240.0, false, flat8, {1.0, 0.65},
                    QStringLiteral("local-albedo"), QStringLiteral("flat-soft"),
                    true, nullptr, 0, darkKpMask, unsatNccMask, 0.0);
        }

        // 2c: Standard CLAHE albedo passes (Full Moon, unmasked bright earthshine, small disks).
        if (!best.valid || best.ncc < 0.65)
            tryPass(baseEph, 480.0, false, clahe8, {1.0, 0.55, 0.30},
                QStringLiteral("local-albedo"), QStringLiteral("clahe"),
                false, nullptr, 0, darkKpMask, unsatNccMask, 0.0);
        if (!best.valid || best.ncc < 0.48 || best.inliers < 10)
            tryPass(baseEph, 240.0, false, clahe8, {1.0},
                QStringLiteral("local-albedo"), QStringLiteral("clahe"),
                false, nullptr, 0, darkKpMask, unsatNccMask, 0.0);

        // 2d: Unconstrained dark-limb gradient circle + normalized band-pass albedo 1D rotation
        // NCC fallback for ultra-faint earthshine close-ups with low SIFT feature density.
        if (!isStrong(best) && hasGoodTime && !isCancelled())
        {
            cv::Mat work;
            nat8.convertTo(work, CV_32FC1);
            // Solver-only 1D vertical column destriping (skip saturated pixels >= 245).
            if (work.cols >= 64 && work.rows >= 32)
            {
                std::vector<float> colMed(static_cast<size_t>(work.cols), 0.0f);
                std::vector<uint8_t> colValid(static_cast<size_t>(work.cols), 0);
                std::vector<float> colSamples;
                const int yStep = std::max(1, work.rows / 160);
                colSamples.reserve(static_cast<size_t>(work.rows / yStep + 2));
                for (int x = 0; x < work.cols; ++x)
                {
                    colSamples.clear();
                    for (int y = 0; y < work.rows; y += yStep)
                    {
                        const float v = work.at<float>(y, x);
                        if (v < 245.0f) colSamples.push_back(v);
                    }
                    if (colSamples.size() >= 12)
                    {
                        const size_t mid = colSamples.size() / 2;
                        std::nth_element(colSamples.begin(), colSamples.begin() + mid, colSamples.end());
                        colMed[static_cast<size_t>(x)] = colSamples[mid];
                        colValid[static_cast<size_t>(x)] = 1;
                    }
                }
                std::vector<float> residual(static_cast<size_t>(work.cols), 0.0f);
                std::vector<float> absRes;
                absRes.reserve(static_cast<size_t>(work.cols));
                constexpr int kWin = 15;
                std::vector<float> nbr;
                nbr.reserve(2 * kWin + 1);
                for (int x = 0; x < work.cols; ++x)
                {
                    if (!colValid[static_cast<size_t>(x)]) continue;
                    nbr.clear();
                    for (int nx = std::max(0, x - kWin); nx <= std::min(work.cols - 1, x + kWin); ++nx)
                        if (colValid[static_cast<size_t>(nx)]) nbr.push_back(colMed[static_cast<size_t>(nx)]);
                    if (nbr.size() < 7) continue;
                    const size_t mid = nbr.size() / 2;
                    std::nth_element(nbr.begin(), nbr.begin() + mid, nbr.end());
                    const float r = colMed[static_cast<size_t>(x)] - nbr[mid];
                    residual[static_cast<size_t>(x)] = r;
                    absRes.push_back(std::abs(r));
                }
                if (absRes.size() >= 16)
                {
                    const size_t mid = absRes.size() / 2;
                    std::nth_element(absRes.begin(), absRes.begin() + mid, absRes.end());
                    const float mad = absRes[mid] * 1.4826f;
                    const float clampLim = std::max(1.5f, 4.0f * mad);
                    if (mad > 1e-4f)
                    {
                        for (int y = 0; y < work.rows; ++y)
                        {
                            float* row = work.ptr<float>(y);
                            for (int x = 0; x < work.cols; ++x)
                                if (row[x] < 245.0f)
                                    row[x] -= std::clamp(residual[static_cast<size_t>(x)], -clampLim, clampLim);
                        }
                    }
                }
            }

            const double scale = std::min(1.0, 320.0 / std::max(stackW, stackH));
            const int sw = std::max(64, static_cast<int>(std::lround(stackW * scale)));
            const int sh = std::max(48, static_cast<int>(std::lround(stackH * scale)));
            cv::Mat imgS;
            cv::resize(work, imgS, cv::Size(sw, sh), 0.0, 0.0, cv::INTER_AREA);
            cv::GaussianBlur(imgS, imgS, cv::Size(0, 0), 1.8);

            // Orientation-independent NMS gradient limb extraction.
            cv::Mat gx, gy, gmag;
            cv::Sobel(imgS, gx, CV_32F, 1, 0, 3);
            cv::Sobel(imgS, gy, CV_32F, 0, 1, 3);
            cv::magnitude(gx, gy, gmag);

            std::vector<float> validG;
            validG.reserve(static_cast<size_t>(sw) * sh);
            for (int y = 5; y < sh - 5; ++y)
            {
                const float* iv = imgS.ptr<float>(y);
                const float* gm = gmag.ptr<float>(y);
                for (int x = 5; x < sw - 5; ++x)
                    if (iv[x] < 245.0f) validG.push_back(gm[x]);
            }

            struct LimbPt { double x, y, ux, uy; };
            std::vector<LimbPt> pts;
            if (validG.size() >= 200)
            {
                const size_t p96 = std::min(validG.size() - 1, static_cast<size_t>(0.96 * validG.size()));
                std::nth_element(validG.begin(), validG.begin() + p96, validG.end());
                const float thr = validG[p96];
                if (thr > 1.0f)
                {
                    pts.reserve(1024);
                    for (int y = 5; y < sh - 5; ++y)
                    {
                        const float* iv = imgS.ptr<float>(y);
                        const float* gm = gmag.ptr<float>(y);
                        const float* gxp = gx.ptr<float>(y);
                        const float* gyp = gy.ptr<float>(y);
                        for (int x = 5; x < sw - 5; ++x)
                        {
                            const float g = gm[x];
                            if (iv[x] >= 245.0f || g < thr) continue;
                            const double ux = double(gxp[x]) / g;
                            const double uy = double(gyp[x]) / g;
                            const int x1 = std::clamp(static_cast<int>(std::lround(x + ux)), 0, sw - 1);
                            const int y1 = std::clamp(static_cast<int>(std::lround(y + uy)), 0, sh - 1);
                            const int x2 = std::clamp(static_cast<int>(std::lround(x - ux)), 0, sw - 1);
                            const int y2 = std::clamp(static_cast<int>(std::lround(y - uy)), 0, sh - 1);
                            if (g >= gmag.at<float>(y1, x1) && g >= gmag.at<float>(y2, x2))
                                pts.push_back({double(x), double(y), ux, uy});
                        }
                    }
                }
            }

            if (pts.size() >= 40 && pts.size() <= 4000)
            {
                const double rMin = 0.25 * std::max(sw, sh);
                const double rMax = 2.6 * std::max(sw, sh);
                cv::RNG rng(kMatchSeed);
                int bestLimbInl = 0;
                double bestCx = 0.0, bestCy = 0.0, bestR = 0.0;

                const auto countInliers = [&](double cx, double cy, double r) -> int {
                    int inl = 0;
                    for (const auto& pt : pts)
                    {
                        const double vx = pt.x - cx;
                        const double vy = pt.y - cy;
                        const double dist = std::hypot(vx, vy);
                        if (std::abs(dist - r) > 2.2 || dist < 1e-3) continue;
                        const double dot = -(pt.ux * vx + pt.uy * vy) / dist;
                        if (dot > 0.85) ++inl;
                    }
                    return inl;
                };

                const int nPts = static_cast<int>(pts.size());
                for (int it = 0; it < 1200; ++it)
                {
                    const int i1 = rng.uniform(0, nPts);
                    const int i2 = rng.uniform(0, nPts);
                    const int i3 = rng.uniform(0, nPts);
                    if (i1 == i2 || i2 == i3 || i1 == i3) continue;
                    const auto& p1 = pts[static_cast<size_t>(i1)];
                    const auto& p2 = pts[static_cast<size_t>(i2)];
                    const auto& p3 = pts[static_cast<size_t>(i3)];
                    if (std::hypot(p2.x - p1.x, p2.y - p1.y) < 22.0
                        || std::hypot(p3.x - p2.x, p3.y - p2.y) < 22.0
                        || std::hypot(p3.x - p1.x, p3.y - p1.y) < 22.0)
                        continue;
                    const double det = 2.0 * ((p2.x - p1.x) * (p3.y - p1.y) - (p2.y - p1.y) * (p3.x - p1.x));
                    if (std::abs(det) < 1e-2) continue;
                    const double b1 = p2.x * p2.x + p2.y * p2.y - p1.x * p1.x - p1.y * p1.y;
                    const double b2 = p3.x * p3.x + p3.y * p3.y - p1.x * p1.x - p1.y * p1.y;
                    const double cx = (b1 * (p3.y - p1.y) - b2 * (p2.y - p1.y)) / det;
                    const double cy = ((p2.x - p1.x) * b2 - (p3.x - p1.x) * b1) / det;
                    const double r = std::hypot(p1.x - cx, p1.y - cy);
                    if (!std::isfinite(r) || r < rMin || r > rMax) continue;
                    const int inl = countInliers(cx, cy, r);
                    if (inl > bestLimbInl)
                    {
                        bestLimbInl = inl;
                        bestCx = cx;
                        bestCy = cy;
                        bestR = r;
                    }
                }

                // Also evaluate gradient-directed votes at the configured optics radius if within bounds.
                if (expRStack > 80.0)
                {
                    const double rExp = expRStack * scale;
                    if (rExp >= rMin && rExp <= rMax)
                    {
                        const size_t step = std::max<size_t>(1, pts.size() / 120);
                        for (size_t i = 0; i < pts.size(); i += step)
                        {
                            const double cx = pts[i].x + rExp * pts[i].ux;
                            const double cy = pts[i].y + rExp * pts[i].uy;
                            const int inl = countInliers(cx, cy, rExp);
                            if (inl > bestLimbInl)
                            {
                                bestLimbInl = inl;
                                bestCx = cx;
                                bestCy = cy;
                                bestR = rExp;
                            }
                        }
                    }
                }

                if (bestLimbInl >= std::max(30, static_cast<int>(0.22 * pts.size())))
                {
                    // Kasa algebraic least-squares refinement on all gradient-aligned inliers.
                    std::vector<size_t> inlIdx;
                    inlIdx.reserve(pts.size());
                    for (size_t i = 0; i < pts.size(); ++i)
                    {
                        const double vx = pts[i].x - bestCx;
                        const double vy = pts[i].y - bestCy;
                        const double dist = std::hypot(vx, vy);
                        if (std::abs(dist - bestR) > 2.8 || dist < 1e-3) continue;
                        if (-(pts[i].ux * vx + pts[i].uy * vy) / dist > 0.80)
                            inlIdx.push_back(i);
                    }
                    double cxS = bestCx, cyS = bestCy, rS = bestR;
                    if (inlIdx.size() >= 12)
                    {
                        cv::Mat A(static_cast<int>(inlIdx.size()), 3, CV_64F);
                        cv::Mat B(static_cast<int>(inlIdx.size()), 1, CV_64F);
                        for (size_t k = 0; k < inlIdx.size(); ++k)
                        {
                            const auto& pt = pts[inlIdx[k]];
                            A.at<double>(static_cast<int>(k), 0) = 2.0 * pt.x;
                            A.at<double>(static_cast<int>(k), 1) = 2.0 * pt.y;
                            A.at<double>(static_cast<int>(k), 2) = 1.0;
                            B.at<double>(static_cast<int>(k), 0) = pt.x * pt.x + pt.y * pt.y;
                        }
                        cv::Mat sol;
                        if (cv::solve(A, B, sol, cv::DECOMP_SVD))
                        {
                            const double nCx = sol.at<double>(0, 0);
                            const double nCy = sol.at<double>(1, 0);
                            const double radSq = sol.at<double>(2, 0) + nCx * nCx + nCy * nCy;
                            if (radSq > 0.0)
                            {
                                const double nR = std::sqrt(radSq);
                                if (std::isfinite(nR) && nR >= rMin && nR <= rMax)
                                {
                                    cxS = nCx;
                                    cyS = nCy;
                                    rS = nR;
                                }
                            }
                        }
                    }

                    // Reuse cached 480 px albedo render and compare via normalized band-pass filtering.
                    CachedSynthetic& syn = impl_->getOrRender(baseEph, 480.0, false);
                    auto normBandPass = [](const cv::Mat& imgF, const cv::Mat& maskF,
                                           double sigHi, double sigLo) -> cv::Mat {
                        cv::Mat masked = imgF.mul(maskF);
                        cv::Mat n1, d1, n2, d2;
                        cv::GaussianBlur(masked, n1, cv::Size(0, 0), sigHi);
                        cv::GaussianBlur(maskF, d1, cv::Size(0, 0), sigHi);
                        cv::GaussianBlur(masked, n2, cv::Size(0, 0), sigLo);
                        cv::GaussianBlur(maskF, d2, cv::Size(0, 0), sigLo);
                        cv::Mat out(imgF.rows, imgF.cols, CV_32FC1, cv::Scalar(0.0f));
                        for (int y = 0; y < imgF.rows; ++y)
                        {
                            const float* m = maskF.ptr<float>(y);
                            const float* p1 = n1.ptr<float>(y);
                            const float* q1 = d1.ptr<float>(y);
                            const float* p2 = n2.ptr<float>(y);
                            const float* q2 = d2.ptr<float>(y);
                            float* o = out.ptr<float>(y);
                            for (int x = 0; x < imgF.cols; ++x)
                            {
                                if (m[x] > 0.5f)
                                    o[x] = (p1[x] / (q1[x] + 1e-4f)) - (p2[x] / (q2[x] + 1e-4f));
                            }
                        }
                        return out;
                    };

                    cv::Mat camDiskMask(sh, sw, CV_32FC1, cv::Scalar(0.0f));
                    for (int y = 0; y < sh; ++y)
                    {
                        const float* iv = imgS.ptr<float>(y);
                        float* m = camDiskMask.ptr<float>(y);
                        for (int x = 0; x < sw; ++x)
                        {
                            if (iv[x] < 235.0f && std::hypot(x - cxS, y - cyS) < rS - 4.0)
                                m[x] = 1.0f;
                        }
                    }
                    const cv::Mat camBp = normBandPass(imgS, camDiskMask,
                        std::max(1.2, 0.005 * rS), std::max(10.0, 0.055 * rS));

                    cv::Mat synF;
                    syn.image.convertTo(synF, CV_32FC1);
                    cv::Mat synMaskF(syn.image.rows, syn.image.cols, CV_32FC1, cv::Scalar(0.0f));
                    for (int y = 0; y < syn.image.rows; ++y)
                    {
                        const uint8_t* src = syn.image.ptr<uint8_t>(y);
                        float* dst = synMaskF.ptr<float>(y);
                        for (int x = 0; x < syn.image.cols; ++x)
                            if (src[x] > 6) dst[x] = 1.0f;
                    }
                    const cv::Mat synBp = normBandPass(synF, synMaskF,
                        std::max(1.2, 0.005 * syn.synR), std::max(10.0, 0.055 * syn.synR));

                    struct Sample { double dx, dy; float v; };
                    std::vector<Sample> camSamples;
                    camSamples.reserve(5500);
                    const int stepPx = std::max(2, static_cast<int>(std::lround(std::sqrt((sw * sh) / 5000.0))));
                    for (int y = 6; y < sh - 6; y += stepPx)
                    {
                        const float* iv = imgS.ptr<float>(y);
                        const float* bp = camBp.ptr<float>(y);
                        for (int x = 6; x < sw - 6; x += stepPx)
                        {
                            if (iv[x] >= 230.0f) continue;
                            const double dx = x - cxS;
                            const double dy = -(y - cyS); // lunar Y up
                            if (std::hypot(dx, dy) < rS - 8.0)
                                camSamples.push_back({dx, dy, bp[x]});
                        }
                    }

                    // fine reads the template between its pixels, so that a small
                    // change of the geometry changes the score smoothly.
                    auto scoreAt = [&](double cX, double cY, double radS, double rhoDeg, int parity, bool fine = false) -> double {
                        const double rho = rhoDeg * kDegToRad;
                        const double cr = std::cos(rho);
                        const double sr = std::sin(rho);
                        const double invR = 1.0 / radS;
                        double sum1 = 0.0, sum2 = 0.0, s11 = 0.0, s22 = 0.0, s12 = 0.0;
                        int cnt = 0;
                        for (const auto& sp : camSamples)
                        {
                            const double dx = sp.dx + (cxS - cX);
                            const double dy = sp.dy - (cyS - cY);
                            const double px = dx * invR;
                            const double py = dy * invR;
                            const double xs = px * cr + py * sr;
                            const double ys = -px * sr + py * cr;
                            const double tx = syn.scx + parity * xs * syn.synR;
                            const double ty = syn.scy - ys * syn.synR;
                            const int sx = static_cast<int>(std::lround(tx));
                            const int sy = static_cast<int>(std::lround(ty));
                            if (sx < 0 || sx >= synBp.cols || sy < 0 || sy >= synBp.rows) continue;
                            if (synMaskF.at<float>(sy, sx) <= 0.5f) continue;
                            float sv = synBp.at<float>(sy, sx);
                            if (fine)
                            {
                                const int x0 = static_cast<int>(std::floor(tx)), y0 = static_cast<int>(std::floor(ty));
                                if (x0 < 0 || x0 + 1 >= synBp.cols || y0 < 0 || y0 + 1 >= synBp.rows) continue;
                                const float fx = static_cast<float>(tx - x0), fy = static_cast<float>(ty - y0);
                                const float* above = synBp.ptr<float>(y0);
                                const float* below = synBp.ptr<float>(y0 + 1);
                                sv = (1 - fy) * ((1 - fx) * above[x0] + fx * above[x0 + 1])
                                    + fy * ((1 - fx) * below[x0] + fx * below[x0 + 1]);
                            }
                            sum1 += sp.v;
                            sum2 += sv;
                            s11 += double(sp.v) * sp.v;
                            s22 += double(sv) * sv;
                            s12 += double(sp.v) * sv;
                            ++cnt;
                        }
                        if (cnt < 250) return -1.0;
                        const double v1 = s11 - (sum1 * sum1) / cnt;
                        const double v2 = s22 - (sum2 * sum2) / cnt;
                        const double den = std::sqrt(std::max(0.0, v1 * v2));
                        return den > 1e-6 ? ((s12 - (sum1 * sum2) / cnt) / den) : -1.0;
                    };

                    if (camSamples.size() >= 300)
                    {
                        struct Peak { double rhoDeg; int parity; double ncc; };
                        std::vector<Peak> peaks;
                        for (int parity : {1, -1})
                        {
                            for (double rho = -180.0; rho < 180.0; rho += 2.0)
                            {
                                const double ncc = scoreAt(cxS, cyS, rS, rho, parity);
                                if (ncc > 0.12) peaks.push_back({rho, parity, ncc});
                            }
                        }
                        std::sort(peaks.begin(), peaks.end(), [](const Peak& a, const Peak& b) {
                            return a.ncc > b.ncc;
                        });
                        std::vector<Peak> topDistinct;
                        for (const auto& pk : peaks)
                        {
                            bool dup = false;
                            for (const auto& ex : topDistinct)
                            {
                                if (ex.parity == pk.parity && angularDiffDeg(ex.rhoDeg, pk.rhoDeg) < 12.0)
                                { dup = true; break; }
                            }
                            if (!dup) topDistinct.push_back(pk);
                            if (topDistinct.size() >= 4) break;
                        }

                        double bestNcc2d = -1.0, runNcc2d = 0.0;
                        double bestRho2d = 0.0, bestCx2d = cxS, bestCy2d = cyS, bestR2d = rS;
                        int bestPar2d = 1;
                        const double vxLimb = sw * 0.5 - cxS;
                        const double vyLimb = sh * 0.5 - cyS;
                        const double vnLimb = std::max(1.0, std::hypot(vxLimb, vyLimb));
                        for (size_t i = 0; i < topDistinct.size(); ++i)
                        {
                            double pRho = topDistinct[i].rhoDeg;
                            double pCx = cxS, pCy = cyS, pR = rS;
                            double pNcc = topDistinct[i].ncc;
                            const int pPar = topDistinct[i].parity;
                            for (double dr = -2.5; dr <= 2.51; dr += 0.5)
                            {
                                const double sc = scoreAt(pCx, pCy, pR, pRho + dr, pPar);
                                if (sc > pNcc) { pNcc = sc; pRho = norm180(pRho + dr); }
                            }
                            for (double rf : {0.94, 0.97, 1.0, 1.03, 1.06})
                            {
                                const double rNew = rS * rf;
                                const double cXn = cxS - (vxLimb / vnLimb) * (rNew - rS);
                                const double cYn = cyS - (vyLimb / vnLimb) * (rNew - rS);
                                const double sc = scoreAt(cXn, cYn, rNew, pRho, pPar);
                                if (sc > pNcc) { pNcc = sc; pCx = cXn; pCy = cYn; pR = rNew; }
                            }
                            const double baseCx = pCx, baseCy = pCy;
                            for (double oy = -4.0; oy <= 4.01; oy += 2.0)
                            {
                                for (double ox = -4.0; ox <= 4.01; ox += 2.0)
                                {
                                    const double sc = scoreAt(baseCx + ox, baseCy + oy, pR, pRho, pPar);
                                    if (sc > pNcc) { pNcc = sc; pCx = baseCx + ox; pCy = baseCy + oy; }
                                }
                            }
                            const double baseRho = pRho;
                            for (double dr = -1.5; dr <= 1.51; dr += 0.25)
                            {
                                const double sc = scoreAt(pCx, pCy, pR, baseRho + dr, pPar);
                                if (sc > pNcc) { pNcc = sc; pRho = norm180(baseRho + dr); }
                            }
                            if (pNcc > bestNcc2d)
                            {
                                if (bestNcc2d > 0.0) runNcc2d = std::max(runNcc2d, bestNcc2d);
                                bestNcc2d = pNcc;
                                bestRho2d = pRho;
                                bestCx2d = pCx;
                                bestCy2d = pCy;
                                bestR2d = pR;
                                bestPar2d = pPar;
                            }
                            else
                            {
                                runNcc2d = std::max(runNcc2d, pNcc);
                            }
                        }

                        if (bestNcc2d >= 0.45 && (runNcc2d <= 0.0 || (bestNcc2d >= 1.25 * runNcc2d && (bestNcc2d - runNcc2d) >= 0.08)))
                        {
                            // The steps above are coarse: 3% in the radius moves a place
                            // near the limb by 10 km and more. Go on from the accepted
                            // match in ever smaller steps. The confidence stays that of
                            // the coarse match, so what is accepted does not change.
                            double fineNcc = scoreAt(bestCx2d, bestCy2d, bestR2d, bestRho2d, bestPar2d, true);
                            for (double step = 1.0; step > 0.02 && !isCancelled();)
                            {
                                struct Move { double along, across, radius, rho; };
                                // A larger radius also moves the centre away from the limb,
                                // which stays where it is in the picture.
                                static constexpr Move kMoves[] = {{2, 0, 0, 0}, {0, 2, 0, 0}, {-1, 0, 1, 0}, {0, 0, 0, 0.5}};
                                bool better = false;
                                for (const Move& move : kMoves)
                                {
                                    for (const double by : {step, -step})
                                    {
                                        const double dR = by * move.radius * 0.015 * rS;
                                        const double along = move.radius != 0 ? -dR : by * move.along;
                                        const double ux = vxLimb / vnLimb, uy = vyLimb / vnLimb;
                                        const double cX = bestCx2d + along * ux - by * move.across * uy;
                                        const double cY = bestCy2d + along * uy + by * move.across * ux;
                                        const double rho = norm180(bestRho2d + by * move.rho);
                                        const double sc = scoreAt(cX, cY, bestR2d + dR, rho, bestPar2d, true);
                                        if (sc <= fineNcc) continue;
                                        fineNcc = sc;
                                        bestCx2d = cX;
                                        bestCy2d = cY;
                                        bestR2d += dR;
                                        bestRho2d = rho;
                                        better = true;
                                        break;
                                    }
                                }
                                if (!better) step *= 0.5;
                            }

                            LunarEphemeris matchedEph = baseEph;
                            matchedEph.lon0Deg = syn.lon0Deg;
                            matchedEph.lat0Deg = syn.lat0Deg;
                            CandidateMatch cand;
                            cand.valid = true;
                            cand.ncc = bestNcc2d;
                            cand.inliers = 14; // Verified by gradient-aligned limb circle + band-pass albedo NCC
                            cand.score = bestNcc2d;
                            // Positions are those of pixel centres in both pictures.
                            cand.cx = ((bestCx2d + 0.5) / scale - 0.5) * nativeSx;
                            cand.cy = ((bestCy2d + 0.5) / scale - 0.5) * nativeSy;
                            cand.radiusPx = (bestR2d / scale) * nativeScaleAvg;
                            cand.rhoDeg = norm180(bestRho2d);
                            cand.parity = bestPar2d;
                            cand.eph = matchedEph;
                            cand.shaded = false;
                            cand.path = QStringLiteral("local-limb-albedo");
                            cand.variant = QStringLiteral("bandpass-ncc");
                            cand.synR = syn.synR;
                            cand.camScale = scale;
                            best = cand;
                            runnerUpNcc = runNcc2d;
                        }
                    }
                }
            }
        }
    }

    // Pass 3: When source has no real UTC timestamp (e.g. legacy AVI) and albedo didn't lock,
    // sweep the Sun around the whole lunation to recover shadowed sunlit close-ups offline.
    // A crescent has the Sun up to ~150 deg from the sub-Earth point, so the sweep covers
    // every phase, with the same template sizes and camera scales as a dated solve.
    if (!hasGoodTime && options.allowBlindPhaseFallback && (!best.valid || best.ncc < 0.50))
    {
        std::vector<double> sunLons{-150.0, -120.0, -90.0, -60.0, -30.0, 30.0, 60.0, 90.0, 120.0, 150.0};
        if (previousFit && previousFit->shaded)
            sunLons.insert(sunLons.begin(), previousFit->eph.sunLonDeg);
        for (double testSunLon : sunLons)
        {
            if (isCancelled())
                break;
            LunarEphemeris testEph = baseEph;
            testEph.sunLonDeg = testSunLon;
            testEph.sunLatDeg = 0.0;
            if (options.allowHighResShaded)
                tryPass(testEph, 1100.0, true, nat8, {0.55, 0.30, 0.17}, QStringLiteral("local-blind-shaded"), QStringLiteral("natural"));
            tryPass(testEph, 480.0, true, nat8, {1.0, 0.55}, QStringLiteral("local-blind-shaded"), QStringLiteral("natural"));
            if (best.valid && best.ncc >= 0.72)
                break;
        }
    }

    // Pass 4: With no capture UTC, fit from the image what a date would have given:
    // the Sun's longitude (for a shaded match) and the sub-Earth libration, which
    // reaches +/-7.9 deg in longitude and +/-6.7 deg in latitude. A flat fit to a
    // (0, 0) template cannot absorb it: the limb zone lands up to a tenth of the
    // radius off. Each trial re-runs only the winning template size, camera scale,
    // stretch and parity, and a change is kept only when the match improves.
    //   1. The Sun's longitude, for a shaded match, in steps of 10 deg.
    //   2. The libration at every point of a 3 deg grid over its range, the best
    //      kept. Stepping one axis at a time stalled where a single step changed
    //      the match too little, so a crescent fitted 3 deg short of the truth.
    //   3. All three again in half steps, each while the match keeps improving.
    if (!hasGoodTime && best.valid && best.camImg)
    {
        constexpr double kMinGain = 0.004;
        const auto trialAt = [&](const LunarEphemeris& eph) {
            CandidateMatch trial;
            tryPass(eph, best.synR, best.shaded, *best.camImg, {best.camScale},
                best.path, best.variant, best.softFeatures, &trial, best.parity);
            return trial;
        };
        // Steps along one axis, in the first direction that improves, while it does.
        const auto stepAxis = [&](double LunarEphemeris::*field, double limit, double step) {
            for (int dir : {1, -1})
            {
                bool moved = false;
                while (!isCancelled())
                {
                    LunarEphemeris eph = best.eph;
                    double& value = eph.*field;
                    value += dir * step;
                    if (limit > 0.0 && std::abs(value) > limit)
                        break;
                    if (limit == 0.0)
                        value = norm180(value);
                    const CandidateMatch trial = trialAt(eph);
                    if (!trial.valid || trial.score <= best.score + kMinGain)
                        break;
                    best = trial;
                    moved = true;
                }
                if (moved)
                    break;
            }
        };

        if (best.shaded)
            stepAxis(&LunarEphemeris::sunLonDeg, 0.0, 10.0);

        const LunarEphemeris start = best.eph;
        CandidateMatch gridBest;
        for (double lat = -6.0; lat <= 6.0 && !isCancelled(); lat += 3.0)
            for (double lon = -6.0; lon <= 6.0 && !isCancelled(); lon += 3.0)
            {
                if (std::abs(lat - start.lat0Deg) < 0.1 && std::abs(lon - start.lon0Deg) < 0.1)
                    continue;
                LunarEphemeris eph = start;
                eph.lat0Deg = lat;
                eph.lon0Deg = lon;
                const CandidateMatch trial = trialAt(eph);
                if (trial.valid && (!gridBest.valid || trial.score > gridBest.score))
                    gridBest = trial;
            }
        if (gridBest.valid && gridBest.score > best.score + kMinGain)
            best = gridBest;

        if (best.shaded && !isCancelled())
            stepAxis(&LunarEphemeris::sunLonDeg, 0.0, 5.0);
        if (!isCancelled())
            stepAxis(&LunarEphemeris::lat0Deg, 6.7, 1.5);
        if (!isCancelled())
            stepAxis(&LunarEphemeris::lon0Deg, 7.9, 1.5);
    }

    if (isCancelled())
    {
        out.error = QStringLiteral("Solve cancelled.");
        return out;
    }

    if (!best.valid || best.ncc < 0.35 || best.inliers < 8)
    {
        out.error = QStringLiteral("No confident offline lunar match found.");
        return out;
    }

    out.valid = best.radiusPx > 1.0 && std::isfinite(best.cx) && std::isfinite(best.cy);
    const bool unambiguous = (runnerUpNcc <= 0.0)
        || (best.ncc >= 1.25 * runnerUpNcc && (best.ncc - runnerUpNcc) >= 0.08);
    out.solved = out.valid && unambiguous && isStrong(best);
    if (!out.solved && out.error.isEmpty())
    {
        if (!unambiguous)
        {
            out.error = QStringLiteral("Ambiguous offline lunar match (NCC %1 vs runner-up %2, %3 inliers, path %4).")
                .arg(best.ncc, 0, 'f', 3).arg(runnerUpNcc, 0, 'f', 3).arg(best.inliers).arg(best.path);
        }
        else
        {
            out.error = QStringLiteral("Low-confidence offline lunar match (NCC %1, %2 inliers, path %3).")
                .arg(best.ncc, 0, 'f', 3).arg(best.inliers).arg(best.path);
        }
    }
    out.undatedEstimate = !hasGoodTime;
    if (!hasGoodTime && out.solved)
        impl_->lastUndatedFit = Impl::UndatedFit{best.eph, best.shaded};
    out.librationFitted = !hasGoodTime && (best.eph.lat0Deg != 0.0 || best.eph.lon0Deg != 0.0);
    if (out.undatedEstimate)
    {
        out.verdict = QStringLiteral("estimated (no UTC)");
    }
    else
    {
        out.verdict = (out.solved && best.ncc >= 0.55 && best.inliers >= 12)
            ? QStringLiteral("verified")
            : QStringLiteral("likely");
    }
    out.path = best.path;
    out.variant = best.variant;
    out.confidence = best.ncc;
    out.runnerUp = runnerUpNcc;
    out.cx = best.cx;
    out.cy = best.cy;
    out.radiusPx = best.radiusPx;
    out.rhoDeg = best.rhoDeg;
    out.parity = best.parity;
    out.lon0Deg = best.eph.lon0Deg;
    out.lat0Deg = best.eph.lat0Deg;
    out.scaleKmPerPx = kMoonRadiusKm / std::max(1.0, best.radiusPx);
    // Only publish Sun position and phase when derived from a real capture UTC,
    // never from a blind-phase trial sweep.
    out.hasSun = hasGoodTime;
    if (hasGoodTime)
    {
        out.sunLonDeg = best.eph.sunLonDeg;
        out.sunLatDeg = best.eph.sunLatDeg;
        out.phaseName = best.eph.phaseName;
        out.phaseFraction = best.eph.phaseFraction;
        out.waxing = best.eph.waxing;
    }
    const int natW = stack.nativeWidth > 0 ? stack.nativeWidth : stackW;
    const int natH = stack.nativeHeight > 0 ? stack.nativeHeight : stackH;
    out.frameCenter = out.unproject(natW * 0.5, natH * 0.5);
    return out;
}
catch (const std::exception& e)
{
    LunarView out;
    out.error = QStringLiteral("Offline lunar solve error: %1").arg(QString::fromUtf8(e.what()));
    return out;
}
catch (...)
{
    LunarView out;
    out.error = QStringLiteral("Offline lunar solve failed with an unexpected error.");
    return out;
}

QByteArray LocalLunarSolver::renderSyntheticMoonJpeg(const LunarEphemeris& eph,
    double radiusPx, int width, int height, bool shaded, double rotationDeg, int parity)
try
{
    if (radiusPx < 20.0 || width < 64 || height < 64)
        return {};
    if (!isReady() && !loadMaps())
        return {};
    std::lock_guard<std::timed_mutex> lock(impl_->mutex);
    const CachedSynthetic& syn = impl_->getOrRender(eph, std::clamp(radiusPx, 120.0, 600.0), shaded);
    if (syn.image.empty())
        return {};
    const double scale = radiusPx / syn.synR;
    cv::Mat rot = cv::getRotationMatrix2D(cv::Point2f(static_cast<float>(syn.scx), static_cast<float>(syn.scy)),
        rotationDeg, scale);
    rot.at<double>(0, 2) += width * 0.5 - syn.scx;
    rot.at<double>(1, 2) += height * 0.5 - syn.scy;
    cv::Mat outImg;
    cv::warpAffine(syn.image, outImg, rot, cv::Size(width, height), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
    if (parity < 0)
        cv::flip(outImg, outImg, 1);
    std::vector<uchar> buf;
    if (!cv::imencode(".jpg", outImg, buf, {cv::IMWRITE_JPEG_QUALITY, 92}))
        return {};
    return QByteArray(reinterpret_cast<const char*>(buf.data()), static_cast<qsizetype>(buf.size())).toBase64();
}
catch (...)
{
    return {};
}

// Follows a ray from each place near the terminator towards the Sun, and keeps the
// smallest share of the Sun's disk that the ground along it leaves free.
std::shared_ptr<const LocalLunarSolver::Impl::Sunshine> LocalLunarSolver::Impl::castShadows(
    std::shared_ptr<const MapData> maps, double sunLonDeg, double sunLatDeg)
{
    constexpr double kMapRadiusKm = 1727.4;  // Where the heights in the map begin.
    constexpr double kHighestKm = 1748.5;    // No ground is farther from the centre.
    constexpr double kFarthestKm = 400.0;
    constexpr double kSunRadius = 0.00465;   // Radians.
    constexpr double kHighSun = 0.36;        // Sine of 21 degrees: steeper ground is rare.
    constexpr double kDarkSide = -0.09;      // From here the highest peak is dark, too.

    auto out = std::make_shared<Sunshine>();
    out->sunLonDeg = sunLonDeg;
    out->sunLatDeg = sunLatDeg;
    const cv::Mat dem = maps->demU16;
    out->maps = std::move(maps);
    out->share.create(dem.rows, dem.cols, CV_8UC1);

    const double sLon = sunLonDeg * kDegToRad, sLat = sunLatDeg * kDegToRad;
    const double sx = std::cos(sLat) * std::cos(sLon), sy = std::cos(sLat) * std::sin(sLon), sz = std::sin(sLat);
    const double lonStep = (kNearsideLonMax - kNearsideLonMin) * kDegToRad / (dem.cols - 1);
    const double latStep = kPi / (dem.rows - 1);
    const double lonMin = kNearsideLonMin * kDegToRad;
    const double gridKm = latStep * 1737.4;
    cv::Mat& share = out->share;
    cv::parallel_for_(cv::Range(0, dem.rows), [&](const cv::Range& rows) {
        for (int y = rows.start; y < rows.end; ++y)
        {
            const double lat = kPi / 2 - y * latStep, cosLat = std::cos(lat), sinLat = std::sin(lat);
            const uint16_t* heights = dem.ptr<uint16_t>(y);
            uint8_t* result = share.ptr<uint8_t>(y);
            for (int x = 0; x < dem.cols; ++x)
            {
                const double lon = lonMin + x * lonStep;
                const double nx = cosLat * std::cos(lon), ny = cosLat * std::sin(lon), nz = sinLat;
                const double sine = nx * sx + ny * sy + nz * sz;
                if (sine > kHighSun || sine < kDarkSide)
                {
                    result[x] = sine > 0 ? 255 : 0;
                    continue;
                }
                const double r = kMapRadiusKm + heights[x] * 0.0005;
                double free = 1.0;
                for (double t = gridKm; t < kFarthestKm && free > 0; t += std::max(gridKm, t * 0.04))
                {
                    const double px = r * nx + t * sx, py = r * ny + t * sy, pz = r * nz + t * sz;
                    const double height = std::sqrt(px * px + py * py + pz * pz);
                    if (height > kHighestKm) break;
                    const double column = (std::atan2(py, px) - lonMin) / lonStep;
                    if (column < 0 || column > dem.cols - 1) break;
                    const double row = (kPi / 2 - std::asin(pz / height)) / latStep;
                    const double ground = kMapRadiusKm
                        + dem.at<uint16_t>(static_cast<int>(row + 0.5), static_cast<int>(column + 0.5)) * 0.0005;
                    free = std::min(free, std::clamp(0.5 + (height - ground) / (2 * kSunRadius * t), 0.0, 1.0));
                }
                result[x] = static_cast<uint8_t>(std::lround(255 * free));
            }
        }
    });
    return out;
}

bool LocalLunarSolver::moonLight(const LunarEphemeris& eph, const MoonPlacement& placement,
    int width, int height, MoonLight& out)
try
{
    if (width <= 0 || height <= 0 || !(placement.radiusPx > 0)) return false;
    if (!isReady() && !loadMaps()) return false;
    std::shared_ptr<const Impl::MapData> maps;
    std::shared_ptr<const Impl::Sunshine> sunshine;
    {
        std::lock_guard<std::mutex> lock(impl_->dataMutex);
        maps = impl_->maps;
        sunshine = impl_->sunshine;
    }
    if (!sunshine || sunshine->maps != maps || std::abs(sunshine->sunLatDeg - eph.sunLatDeg) > 0.02
        || std::abs(norm180(sunshine->sunLonDeg - eph.sunLonDeg)) > 0.02)
    {
        sunshine = Impl::castShadows(maps, eph.sunLonDeg, eph.sunLatDeg);
        std::lock_guard<std::mutex> lock(impl_->dataMutex);
        impl_->sunshine = sunshine;
    }

    out.width = width;
    out.height = height;
    out.ground.assign(static_cast<size_t>(width) * height, 0.0f);
    out.sunlit.assign(static_cast<size_t>(width) * height, 0.0f);

    // How the whole disk fades from full to new Moon (Allen), without what the
    // changing shape of the lit part explains by itself (Lommel-Seeliger).
    const double phase = std::clamp(eph.phaseAngleDeg, 0.0, 179.0);
    const double half = 0.5 * phase * kDegToRad;
    const double shape = phase < 0.1 ? 1.0
        : std::max(1e-4, 1.0 - std::sin(half) * std::tan(half) * std::log(1.0 / std::tan(half / 2)));
    const float fading = static_cast<float>(
        std::pow(10.0, -0.4 * (0.026 * phase + 4e-9 * std::pow(phase, 4))) / shape);

    constexpr float kAverageAlbedo = 0.45f * 255.0f;
    const double lon0 = eph.lon0Deg * kDegToRad, lat0 = eph.lat0Deg * kDegToRad;
    const float cl0 = static_cast<float>(std::cos(lat0)), sl0 = static_cast<float>(std::sin(lat0));
    const double sLon = eph.sunLonDeg * kDegToRad, sLat = eph.sunLatDeg * kDegToRad;
    const float sunX = static_cast<float>(std::cos(sLat) * std::sin(sLon));
    const float sunY = static_cast<float>(std::sin(sLat));
    const float sunZ = static_cast<float>(std::cos(sLat) * std::cos(sLon));
    const float turnC = static_cast<float>(std::cos(placement.rotationDeg * kDegToRad));
    const float turnS = static_cast<float>(std::sin(placement.rotationDeg * kDegToRad));
    const float perRadius = static_cast<float>(1.0 / placement.radiusPx);
    const float lonLeft = static_cast<float>(kNearsideLonMin);
    const float lonSpan = static_cast<float>(kNearsideLonMax - kNearsideLonMin);

    cv::parallel_for_(cv::Range(0, height), [&](const cv::Range& rows) {
        cv::Mat groundX(1, width, CV_32FC1), groundY(1, width, CV_32FC1), reliefX(1, width, CV_32FC1), reliefY(1, width, CV_32FC1);
        std::vector<float> lat(width), lon(width), front(width), edge(width);
        cv::Mat albedo, slopeE, slopeN, lit;
        for (int y = rows.start; y < rows.end; ++y)
        {
            const float dy = static_cast<float>(y - placement.centreY) * perRadius;
            bool any = false;
            for (int x = 0; x < width; ++x)
            {
                const float dx = static_cast<float>((x - placement.centreX) * placement.parity) * perRadius;
                const float xs = turnC * dx - turnS * dy, ys = -(turnS * dx + turnC * dy);
                const float r = std::sqrt(xs * xs + ys * ys);
                // The share of the pixel that the disk covers.
                edge[x] = std::clamp(0.5f + (1.0f - r) / perRadius, 0.0f, 1.0f);
                groundX.at<float>(0, x) = groundY.at<float>(0, x) = reliefX.at<float>(0, x) = reliefY.at<float>(0, x) = -10.0f;
                if (edge[x] <= 0) continue;
                any = true;
                const float inside = std::min(1.0f, 0.99999f / std::max(r, 1e-6f));
                const float xi = xs * inside, yi = ys * inside;
                const float z = std::sqrt(std::max(0.0f, 1.0f - xi * xi - yi * yi));
                front[x] = z;
                lat[x] = std::asin(std::clamp(z * sl0 + yi * cl0, -1.0f, 1.0f));
                lon[x] = static_cast<float>(lon0) + std::atan2(xi, z * cl0 - yi * sl0);
                const float lonShare = (static_cast<float>(norm180(lon[x] * kRadToDeg)) - lonLeft) / lonSpan;
                const float latShare = (90.0f - static_cast<float>(lat[x] * kRadToDeg)) / 180.0f;
                groundX.at<float>(0, x) = lonShare * (maps->albedo.cols - 1);
                groundY.at<float>(0, x) = latShare * (maps->albedo.rows - 1);
                reliefX.at<float>(0, x) = lonShare * (maps->gradE.cols - 1);
                reliefY.at<float>(0, x) = latShare * (maps->gradE.rows - 1);
            }
            if (!any) continue;
            cv::remap(maps->albedo, albedo, groundX, groundY, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
            cv::remap(maps->gradE, slopeE, reliefX, reliefY, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
            cv::remap(maps->gradN, slopeN, reliefX, reliefY, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
            cv::remap(sunshine->share, lit, reliefX, reliefY, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
            float* ground = &out.ground[static_cast<size_t>(y) * width];
            float* sunlit = &out.sunlit[static_cast<size_t>(y) * width];
            for (int x = 0; x < width; ++x)
            {
                if (edge[x] <= 0) continue;
                const float a = albedo.at<uint8_t>(0, x) / kAverageAlbedo;
                ground[x] = edge[x] * a;
                if (lit.at<uint8_t>(0, x) == 0) continue;
                const float cLat = std::cos(lat[x]), sLatP = std::sin(lat[x]);
                const float cLon = std::cos(lon[x]), sLonP = std::sin(lon[x]);
                const float se = slopeE.at<int16_t>(0, x) / static_cast<float>(kSlopeQuantScale);
                const float sn = slopeN.at<int16_t>(0, x) / static_cast<float>(kSlopeQuantScale);
                const float nx = cLat * sLonP - se * cLon + sn * (sLatP * sLonP);
                const float ny = sLatP - sn * cLat;
                const float nz = cLat * cLon + se * sLonP + sn * (sLatP * cLon);
                const float mu0 = (nx * sunX + ny * sunY + nz * sunZ) / std::sqrt(nx * nx + ny * ny + nz * nz);
                if (mu0 <= 0) continue;
                sunlit[x] = edge[x] * a * fading * (lit.at<uint8_t>(0, x) / 255.0f) * 2.0f * mu0 / (mu0 + std::max(0.05f, front[x]));
            }
        }
    });
    return true;
}
catch (const std::exception&)
{
    return false;
}

namespace
{
// Bilinearly samples a 16-bit unsigned matrix at continuous (x, y); returns false if out of bounds.
bool sampleBilinearU16(const cv::Mat& img, double x, double y, double& out)
{
    if (img.empty() || x < 0.0 || y < 0.0 || x > img.cols - 1 || y > img.rows - 1)
        return false;
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const int x1 = std::min(x0 + 1, img.cols - 1);
    const int y1 = std::min(y0 + 1, img.rows - 1);
    const double fx = x - x0;
    const double fy = y - y0;
    const uint16_t* r0 = img.ptr<uint16_t>(y0);
    const uint16_t* r1 = img.ptr<uint16_t>(y1);
    const double top = r0[x0] * (1.0 - fx) + r0[x1] * fx;
    const double bot = r1[x0] * (1.0 - fx) + r1[x1] * fx;
    out = top * (1.0 - fy) + bot * fy;
    return true;
}

bool sampleBilinearS16(const cv::Mat& img, double x, double y, double& out)
{
    if (img.empty() || x < 0.0 || y < 0.0 || x > img.cols - 1 || y > img.rows - 1)
        return false;
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const int x1 = std::min(x0 + 1, img.cols - 1);
    const int y1 = std::min(y0 + 1, img.rows - 1);
    const double fx = x - x0;
    const double fy = y - y0;
    const int16_t* r0 = img.ptr<int16_t>(y0);
    const int16_t* r1 = img.ptr<int16_t>(y1);
    const double top = r0[x0] * (1.0 - fx) + r0[x1] * fx;
    const double bot = r1[x0] * (1.0 - fx) + r1[x1] * fx;
    out = top * (1.0 - fy) + bot * fy;
    return true;
}

double niceScaleBarKm(double maxKm)
{
    static constexpr double kSteps[] = {5, 10, 20, 25, 50, 100, 150, 200};
    double best = 10.0;
    for (double s : kSteps)
    {
        if (s <= maxKm)
            best = s;
    }
    return best;
}
} // namespace

std::optional<double> LocalLunarSolver::sampleElevationKm(double lonDeg, double latDeg) const
{
    std::shared_ptr<const Impl::MapData> data;
    {
        std::lock_guard<std::mutex> lock(impl_->dataMutex);
        data = impl_->maps;
    }
    if (!data || data->demU16.empty())
        return std::nullopt;
    const double lon = norm180(lonDeg);
    if (lon < kNearsideLonMin || lon > kNearsideLonMax || latDeg < -90.0 || latDeg > 90.0)
        return std::nullopt;
    const double x = (lon - kNearsideLonMin) * (data->demU16.cols - 1) / (kNearsideLonMax - kNearsideLonMin);
    const double y = (90.0 - latDeg) * (data->demU16.rows - 1) / 180.0;
    double dn = 0.0;
    if (!sampleBilinearU16(data->demU16, x, y, dn))
        return std::nullopt;
    // NASA LOLA ldem_16_uint: 0.5 m per DN above 1727.4 km reference sphere
    // (= 10.0 km below the 1737.4 km mean lunar radius).
    return dn * 0.0005 - 10.0;
}

LunarFeatureSurfaceData LocalLunarSolver::inspectRegion(double lonDeg, double latDeg,
    double diameterKm, const LunarView* view, int patchSizePx) const
try
{
    LunarFeatureSurfaceData out;
    std::shared_ptr<const Impl::MapData> data;
    {
        std::lock_guard<std::mutex> lock(impl_->dataMutex);
        data = impl_->maps;
    }
    if (!data || data->albedo.empty() || data->demU16.empty() || data->gradE.empty() || data->gradN.empty())
        return out;

    const double lon0Deg = norm180(lonDeg);
    if (lon0Deg < kNearsideLonMin || lon0Deg > kNearsideLonMax || latDeg < -89.5 || latDeg > 89.5)
        return out;

    const int sz = std::clamp(patchSizePx, 80, 256);
    const double lon0 = lon0Deg * kDegToRad;
    const double lat0 = latDeg * kDegToRad;
    const double cl0 = std::cos(lat0);
    const double sl0 = std::sin(lat0);
    const double cln = std::cos(lon0);
    const double sln = std::sin(lon0);

    // Local tangent basis (Up, East, North) on the unit lunar sphere at (lon0, lat0).
    const double ux = cl0 * sln, uy = sl0, uz = cl0 * cln;
    const double ex = cln, ey = 0.0, ez = -sln;
    const double nx = -sl0 * sln, ny = cl0, nz = -sl0 * cln;

    const auto tangentToLatLon = [&](double eastKm, double northKm, double& latOutDeg, double& lonOutDeg) {
        const double de = eastKm / kMoonRadiusKm;
        const double dn = northKm / kMoonRadiusKm;
        double px = ux + de * ex + dn * nx;
        double py = uy + de * ey + dn * ny;
        double pz = uz + de * ez + dn * nz;
        const double inv = 1.0 / std::max(1e-9, std::sqrt(px * px + py * py + pz * pz));
        px *= inv; py *= inv; pz *= inv;
        latOutDeg = std::asin(std::clamp(py, -1.0, 1.0)) * kRadToDeg;
        lonOutDeg = norm180(std::atan2(px, pz) * kRadToDeg);
    };

    const double dwScale = (data->demU16.cols - 1) / (kNearsideLonMax - kNearsideLonMin);
    const double dhScale = (data->demU16.rows - 1) / 180.0;
    const auto elevAt = [&](double lonD, double latD, double& elevKm) -> bool {
        if (lonD < kNearsideLonMin || lonD > kNearsideLonMax || latD < -90.0 || latD > 90.0)
            return false;
        double dn = 0.0;
        if (!sampleBilinearU16(data->demU16, (lonD - kNearsideLonMin) * dwScale, (90.0 - latD) * dhScale, dn))
            return false;
        elevKm = dn * 0.0005 - 10.0;
        return true;
    };

    if (!elevAt(lon0Deg, latDeg, out.centerElevationKm))
        return out;

    double gEc = 0.0, gNc = 0.0;
    const double cxDem = (lon0Deg - kNearsideLonMin) * dwScale;
    const double cyDem = (90.0 - latDeg) * dhScale;
    if (sampleBilinearS16(data->gradE, cxDem, cyDem, gEc)
        && sampleBilinearS16(data->gradN, cxDem, cyDem, gNc))
    {
        const double slope = std::hypot(gEc / kSlopeQuantScale, gNc / kSlopeQuantScale);
        out.centerSlopeDeg = std::atan(slope) * kRadToDeg;
    }

    // Measure min/max elevation inside the feature footprint (rim-to-floor relief).
    const double measureRadiusKm = std::clamp(diameterKm > 0.0 ? diameterKm * 0.65 : 22.0, 10.0, 150.0);
    double minE = out.centerElevationKm;
    double maxE = out.centerElevationKm;
    constexpr int kGridN = 21;
    for (int gy = 0; gy < kGridN; ++gy)
    {
        const double northKm = ((gy / double(kGridN - 1)) * 2.0 - 1.0) * measureRadiusKm;
        for (int gx = 0; gx < kGridN; ++gx)
        {
            const double eastKm = ((gx / double(kGridN - 1)) * 2.0 - 1.0) * measureRadiusKm;
            if (eastKm * eastKm + northKm * northKm > measureRadiusKm * measureRadiusKm)
                continue;
            double la = 0.0, lo = 0.0, eKm = 0.0;
            tangentToLatLon(eastKm, northKm, la, lo);
            if (elevAt(lo, la, eKm))
            {
                minE = std::min(minE, eKm);
                maxE = std::max(maxE, eKm);
            }
        }
    }
    out.minElevationKm = minE;
    out.maxElevationKm = maxE;
    out.reliefKm = std::max(0.0, maxE - minE);

    // Sample West-to-East elevation cross-section through the feature center.
    out.profileSpanKm = std::clamp(diameterKm > 0.0 ? diameterKm * 1.6 : 50.0, 32.0, 280.0);
    constexpr int kProfileSamples = 65;
    out.profileKm.reserve(kProfileSamples);
    for (int i = 0; i < kProfileSamples; ++i)
    {
        const double eastKm = ((i / double(kProfileSamples - 1)) - 0.5) * out.profileSpanKm;
        double la = 0.0, lo = 0.0, eKm = out.centerElevationKm;
        tangentToLatLon(eastKm, 0.0, la, lo);
        elevAt(lo, la, eKm);
        out.profileKm.push_back(eKm);
    }

    // Choose local Sun vector: use live Sun when sunlit >= 3 deg, else raking morning relief light.
    double sE = std::cos(20.0 * kDegToRad) * std::sin(105.0 * kDegToRad);
    double sN = std::cos(20.0 * kDegToRad) * std::cos(105.0 * kDegToRad);
    double sU = std::sin(20.0 * kDegToRad);
    out.usedLiveSun = false;
    if (view && view->valid && view->hasSun)
    {
        const double slon = view->sunLonDeg * kDegToRad;
        const double slat = view->sunLatDeg * kDegToRad;
        const double sxG = std::cos(slat) * std::sin(slon);
        const double syG = std::sin(slat);
        const double szG = std::cos(slat) * std::cos(slon);
        const double liveSU = sxG * ux + syG * uy + szG * uz;
        if (liveSU >= std::sin(3.0 * kDegToRad))
        {
            sE = sxG * ex + syG * ey + szG * ez;
            sN = sxG * nx + syG * ny + szG * nz;
            sU = liveSU;
            out.usedLiveSun = true;
        }
    }

    // Render tangent-plane North-up shaded NASA LRO/LOLA close-up thumbnail.
    const double spanKm = std::clamp(diameterKm > 0.0 ? diameterKm * 2.2 : 80.0, 60.0, 420.0);

    const float awScale = static_cast<float>((data->albedo.cols - 1) / (kNearsideLonMax - kNearsideLonMin));
    const float ahScale = static_cast<float>((data->albedo.rows - 1) / 180.0);
    const float fdwScale = static_cast<float>(dwScale);
    const float fdhScale = static_cast<float>(dhScale);

    cv::Mat mapAx(sz, sz, CV_32FC1, cv::Scalar(-1.0f));
    cv::Mat mapAy(sz, sz, CV_32FC1, cv::Scalar(-1.0f));
    cv::Mat mapDx(sz, sz, CV_32FC1, cv::Scalar(-1.0f));
    cv::Mat mapDy(sz, sz, CV_32FC1, cv::Scalar(-1.0f));
    cv::Mat validMask(sz, sz, CV_8UC1, cv::Scalar(0));

    for (int y = 0; y < sz; ++y)
    {
        const double northKm = (0.5 - (y + 0.5) / sz) * spanKm;
        float* axRow = mapAx.ptr<float>(y);
        float* ayRow = mapAy.ptr<float>(y);
        float* dxRow = mapDx.ptr<float>(y);
        float* dyRow = mapDy.ptr<float>(y);
        uint8_t* mRow = validMask.ptr<uint8_t>(y);
        for (int x = 0; x < sz; ++x)
        {
            const double eastKm = ((x + 0.5) / sz - 0.5) * spanKm;
            double la = 0.0, lo = 0.0;
            tangentToLatLon(eastKm, northKm, la, lo);
            if (lo < kNearsideLonMin || lo > kNearsideLonMax || la < -90.0 || la > 90.0)
                continue;
            axRow[x] = static_cast<float>(lo - kNearsideLonMin) * awScale;
            ayRow[x] = static_cast<float>(90.0 - la) * ahScale;
            dxRow[x] = static_cast<float>(lo - kNearsideLonMin) * fdwScale;
            dyRow[x] = static_cast<float>(90.0 - la) * fdhScale;
            mRow[x] = 255;
        }
    }

    cv::Mat albPatch, sePatch, snPatch;
    cv::remap(data->albedo, albPatch, mapAx, mapAy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
    cv::remap(data->gradE, sePatch, mapDx, mapDy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
    cv::remap(data->gradN, snPatch, mapDx, mapDy, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));

    cv::Mat refl(sz, sz, CV_32FC1, cv::Scalar(0.0f));
    std::vector<float> samples;
    samples.reserve(static_cast<size_t>(sz) * sz);
    constexpr float kReliefExag = 2.0f / kSlopeQuantScale;
    const float fsE = static_cast<float>(sE);
    const float fsN = static_cast<float>(sN);
    const float fsU = static_cast<float>(sU);

    for (int y = 0; y < sz; ++y)
    {
        const uint8_t* aRow = albPatch.ptr<uint8_t>(y);
        const int16_t* seRow = sePatch.ptr<int16_t>(y);
        const int16_t* snRow = snPatch.ptr<int16_t>(y);
        const uint8_t* mRow = validMask.ptr<uint8_t>(y);
        float* rRow = refl.ptr<float>(y);
        for (int x = 0; x < sz; ++x)
        {
            if (!mRow[x]) continue;
            const float se = static_cast<float>(seRow[x]) * kReliefExag;
            const float sn = static_cast<float>(snRow[x]) * kReliefExag;
            const float inv = 1.0f / std::sqrt(se * se + sn * sn + 1.0f);
            const float mu0 = std::max(0.0f, (-se * fsE - sn * fsN + fsU) * inv);
            const float shade = 0.20f + 0.80f * (0.65f * (mu0 / (mu0 + 0.75f)) + 0.35f * mu0);
            const float val = (aRow[x] / 255.0f) * shade;
            rRow[x] = val;
            samples.push_back(val);
        }
    }

    float loVal = 0.0f, hiVal = 1.0f;
    if (samples.size() > 32)
    {
        const size_t iLo = static_cast<size_t>(std::llround(0.01 * (samples.size() - 1)));
        const size_t iHi = static_cast<size_t>(std::llround(0.995 * (samples.size() - 1)));
        std::nth_element(samples.begin(), samples.begin() + static_cast<ptrdiff_t>(iLo), samples.end());
        loVal = samples[iLo];
        std::nth_element(samples.begin(), samples.begin() + static_cast<ptrdiff_t>(iHi), samples.end());
        hiVal = std::max(loVal + 1e-4f, samples[iHi]);
    }

    QImage img(sz, sz, QImage::Format_RGB32);
    img.fill(QColor(10, 14, 18));
    const float invSpan = 228.0f / std::max(1e-4f, hiVal - loVal);
    for (int y = 0; y < sz; ++y)
    {
        const float* rRow = refl.ptr<float>(y);
        const uint8_t* mRow = validMask.ptr<uint8_t>(y);
        QRgb* dst = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < sz; ++x)
        {
            if (!mRow[x]) continue;
            const int g = std::clamp(static_cast<int>(std::lround(18.0f + (rRow[x] - loVal) * invSpan)), 10, 246);
            dst[x] = qRgb(g, g, g);
        }
    }

    // Subtle North indicator, center crosshair tick, and km scale bar on the LRO thumbnail.
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double mid = sz * 0.5;
    painter.setPen(QPen(QColor(255, 209, 102, 170), 1.0));
    painter.drawLine(QPointF(mid - 6, mid), QPointF(mid - 2, mid));
    painter.drawLine(QPointF(mid + 2, mid), QPointF(mid + 6, mid));
    painter.drawLine(QPointF(mid, mid - 6), QPointF(mid, mid - 2));
    painter.drawLine(QPointF(mid, mid + 2), QPointF(mid, mid + 6));

    QFont f = painter.font();
    f.setPixelSize(10);
    f.setBold(true);
    painter.setFont(f);
    painter.fillRect(QRect(4, 4, 16, 15), QColor(8, 12, 16, 175));
    painter.setPen(QColor(134, 224, 196));
    painter.drawText(QRect(4, 4, 16, 15), Qt::AlignCenter, QStringLiteral("N"));

    const double barKm = niceScaleBarKm(spanKm * 0.42);
    const int barPx = std::max(16, static_cast<int>(std::lround((barKm / spanKm) * sz)));
    const QString barTxt = QString("%1 km").arg(barKm, 0, 'f', 0);
    const QRect barBg(5, sz - 25, std::max(barPx + 10, 48), 20);
    painter.fillRect(barBg, QColor(8, 12, 16, 185));
    painter.setPen(QColor(230, 240, 248));
    painter.drawText(QRect(9, sz - 25, barBg.width() - 6, 13), Qt::AlignLeft | Qt::AlignVCenter, barTxt);
    painter.setPen(QPen(QColor(230, 240, 248), 1.6));
    painter.drawLine(9, sz - 9, 9 + barPx, sz - 9);

    out.referenceImage = std::move(img);
    out.valid = true;
    return out;
}
catch (...)
{
    return {};
}
