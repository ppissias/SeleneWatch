#include "timelapse/moon_size.h"

#include "core/statistics.h"
#include "display/local_lunar_solver.h"
#include "timelapse/fits_io.h"
#include "timelapse/stack_processor.h"

#include <QtCore/QFileInfo>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/core.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegree = std::numbers::pi / 180.0;

// Each stack has its own seeing, so more of them give a better mean. With 60 the
// change of 0.4 % on 16 December 2026 is known to 0.02 %, in about 7 seconds.
constexpr int kStacksMeasured = 60;
constexpr int kFewestStacks = 4;
// With fewer points, or points on a small part of the picture, a change of a few
// tenths of a percent is lost in the seeing.
constexpr int kFewestPoints = 30;
// Near the terminator the shadows move, near the limb the ground is seen at a
// slant, and both look like a change of size.
constexpr double kLowestSunDeg = 12;
constexpr double kLeastForeshortening = 0.35;

// A 2x2 matrix that is the same across its diagonal: how much a picture is
// stretched, without any turn.
struct Stretch
{
    double xx{1}, xy{0}, yy{1};

    [[nodiscard]] double along(cv::Point2d d) const { return xx * d.x * d.x + 2 * xy * d.x * d.y + yy * d.y * d.y; }
};

// Up to the zenith on the reference picture. The Moon keeps its face to the
// picture, so what turns during the night is the zenith around the Moon.
cv::Point2d upOnPicture(const LunarView& view, const TopocentricMoon& moon)
{
    const double rho = view.rhoDeg * kDegree;
    const cv::Point2d north(-std::sin(rho), -std::cos(rho));
    // East on the sky is towards the Moon's own west.
    const cv::Point2d east(-view.parity * std::cos(rho), view.parity * std::sin(rho));
    const double fromNorth = (moon.zenithAngleDeg - moon.northAngleDeg) * kDegree;
    return north * std::cos(fromNorth) + east * std::sin(fromNorth);
}

cv::Point2d levelOf(cv::Point2d up) { return {-up.y, up.x}; }

// The Moon at the time of one stack, and what the solver needs of it.
struct StackMoon
{
    MoonMoment moment;
    LunarEphemeris libration;
    cv::Point2d up;
};

// The disk of one moment as a stretch of an undistorted one of a fixed size.
Stretch diskStretch(const StackMoon& moon, double ofArcsec)
{
    const double size = moon.moment.diameterArcsec / ofArcsec;
    const double flat = moon.moment.flatteningArcsec.value_or(0) / ofArcsec;
    return {size - flat * moon.up.x * moon.up.x, -flat * moon.up.x * moon.up.y, size - flat * moon.up.y * moon.up.y};
}

// Straight-line fit of the points of one stack to where they should be: a turn,
// a shift and a stretch. The points that disagree lose their weight.
struct StretchFit
{
    Stretch stretch;
    cv::Matx22d turn;
    cv::Point2d centre;   // of the points before the change
    cv::Point2d centreTo; // and after it
    // Standard errors of the stretch along any direction.
    double error{0};
    int points{0};
};

std::optional<StretchFit> fitStretch(const std::vector<cv::Point2d>& from, const std::vector<cv::Point2d>& to)
{
    if (from.size() < static_cast<size_t>(kFewestPoints)) return std::nullopt;
    const int n = static_cast<int>(from.size());
    cv::Point2d centre;
    for (const auto& p : from) centre += p;
    centre *= 1.0 / n;

    std::vector<double> weight(from.size(), 1.0);
    cv::Matx33d normal;
    cv::Matx32d solution;
    double noise = 0, weights = 0;
    for (int pass = 0; pass < 12; ++pass)
    {
        normal = {};
        cv::Matx32d right;
        weights = 0;
        for (int i = 0; i < n; ++i)
        {
            const cv::Vec3d a(from[i].x - centre.x, from[i].y - centre.y, 1);
            for (int r = 0; r < 3; ++r)
            {
                for (int c = 0; c < 3; ++c) normal(r, c) += weight[i] * a[r] * a[c];
                right(r, 0) += weight[i] * a[r] * to[i].x;
                right(r, 1) += weight[i] * a[r] * to[i].y;
            }
            weights += weight[i];
        }
        if (std::abs(cv::determinant(normal)) < 1e-9 || weights < kFewestPoints / 2.0) return std::nullopt;
        solution = normal.inv() * right;

        std::vector<double> off(from.size());
        for (int i = 0; i < n; ++i)
        {
            const double x = from[i].x - centre.x, y = from[i].y - centre.y;
            off[i] = std::hypot(solution(0, 0) * x + solution(1, 0) * y + solution(2, 0) - to[i].x,
                solution(0, 1) * x + solution(1, 1) * y + solution(2, 1) - to[i].y);
        }
        // The median distance of a normal scatter in two directions is 1.18 of its sigma.
        std::vector<double> sorted = off;
        std::nth_element(sorted.begin(), sorted.begin() + n / 2, sorted.end());
        noise = std::max(sorted[n / 2] / 1.1774, 1e-4);
        for (int i = 0; i < n; ++i)
        {
            const double u = off[i] / (4.7 * noise);
            weight[i] = u < 1 ? (1 - u * u) * (1 - u * u) : 0;
        }
    }

    // The picture is this matrix times the reference: a turn after a stretch.
    const cv::Matx22d map(solution(0, 0), solution(1, 0), solution(0, 1), solution(1, 1));
    cv::Matx22d u, vt;
    cv::Matx21d w;
    cv::SVD::compute(map, w, u, vt);
    if (cv::determinant(u) * cv::determinant(vt) < 0) return std::nullopt; // a mirror image is no match
    const cv::Matx22d s = vt.t() * cv::Matx22d(w(0), 0, 0, w(1)) * vt;
    const cv::Matx33d spread = normal.inv();
    return StretchFit{{s(0, 0), (s(0, 1) + s(1, 0)) / 2, s(1, 1)}, u * vt, centre, {solution(2, 0), solution(2, 1)},
        noise * std::sqrt(std::max(spread(0, 0), spread(1, 1))),
        static_cast<int>(std::count_if(weight.begin(), weight.end(), [](double value) { return value > 0; }))};
}

// The change from the first to the last value of a smooth curve through all.
struct CurveChange
{
    double change{0};
    double error{0};
};

CurveChange changeOverTime(const std::vector<double>& at, const std::vector<double>& values)
{
    const int n = static_cast<int>(at.size());
    const int terms = n >= 6 ? 3 : 2;
    cv::Mat a(n, terms, CV_64F), b(n, 1, CV_64F);
    const double span = at.back() - at.front();
    for (int i = 0; i < n; ++i)
    {
        const double t = (at[i] - at.front()) / span;
        for (int k = 0; k < terms; ++k) a.at<double>(i, k) = std::pow(t, k);
        b.at<double>(i) = values[i];
    }
    const cv::Mat inverse = (a.t() * a).inv(cv::DECOMP_SVD);
    const cv::Mat x = inverse * a.t() * b;
    const cv::Mat left = b - a * x;
    const double variance = left.dot(left) / std::max(1, n - terms);
    CurveChange out;
    double spread = 0;
    for (int k = 1; k < terms; ++k)
    {
        out.change += x.at<double>(k);
        for (int m = 1; m < terms; ++m) spread += inverse.at<double>(k, m);
    }
    out.error = std::sqrt(variance * spread);
    return out;
}

// The stacks to measure, spread evenly over the time-lapse, first and last included.
std::vector<size_t> evenlySpread(size_t count)
{
    std::vector<size_t> out;
    const size_t wanted = std::min(count, static_cast<size_t>(kStacksMeasured));
    for (size_t i = 0; i < wanted; ++i)
        out.push_back(wanted < 2 ? 0 : (i * (count - 1) + (wanted - 1) / 2) / (wanted - 1));
    return out;
}

} // namespace

MoonSizeMeasurement measureMoonSize(const std::vector<QString>& stacks, const ObservingSite& site,
    const std::function<void(int, int)>& progress, const std::atomic<bool>* cancel)
{
    MoonSizeMeasurement out;
    const auto refuse = [&out](const QString& why) { out.notMeasured = why; out.samples.clear(); return out; };
    if (!site.hasPosition()) return refuse("The latitude and longitude of the site are not known.");
    if (stacks.size() < static_cast<size_t>(kFewestStacks))
        return refuse(QString("There are fewer than %1 stacks.").arg(kFewestStacks));
    const std::vector<size_t> chosen = evenlySpread(stacks.size());
    const int steps = static_cast<int>(chosen.size()) + 1;

    // The reference: a sharp stack from the middle of the night, so that the
    // others are as little different from it as possible.
    size_t reference = stacks.size() / 2;
    double best = -1;
    for (size_t i = stacks.size() / 3; i <= stacks.size() * 2 / 3 && i < stacks.size(); ++i)
    {
        FitsMetadata meta;
        int w = 0, h = 0, channels = 0;
        QString error;
        if (readFitsMetadata(stacks[i], meta, w, h, channels, error) && meta.qualityScore > best)
        {
            best = meta.qualityScore;
            reference = i;
        }
    }
    FitsImage refStack;
    QString error;
    if (!readFitsFloat(stacks[reference], refStack, error)) return refuse(error);
    if (refStack.meta.sourceRelativeSeconds) return refuse("The recording has no date and time.");
    out.referenceFile = QFileInfo(stacks[reference]).fileName();

    const double latitude = *site.latitudeDeg, longitude = *site.longitudeDeg, height = site.heightM.value_or(0);
    const auto middleOf = [](const FitsMetadata& meta) {
        return meta.dateAvg > meta.dateObs ? meta.dateAvg : meta.dateObs;
    };
    const auto refTime = middleOf(refStack.meta);
    LocalLunarSolver solver;
    LocalLunarSolveOptions options;
    options.utc = refTime;
    options.arcsecPerPixel = site.arcsecPerPixel();
    options.observerLatDeg = latitude;
    options.observerLonDeg = longitude;
    options.allowBlindPhaseFallback = false;
    double black = 0, white = 1;
    std::array<double, 3> channelBlack{};
    const bool perChannel = resolveStretchLevels(refStack, {}, {}, black, white, channelBlack);
    out.view = solver.solve(buildMoonSolveImage(toneMapFitsToImage(refStack, black, white, 1.0, 1.0, {}, 0, nullptr,
        BrightnessLevellingMode::Off, true, perChannel ? &channelBlack : nullptr)), options);
    if (progress) progress(1, steps);
    if (!out.view.valid || !out.view.solved)
        return refuse("The picture could not be matched with the lunar maps, so the places on the Moon are not known.");

    const auto moonAt = [&](std::chrono::system_clock::time_point utc) {
        return StackMoon{moonMoment(utc, latitude, longitude, height), computeLunarEphemeris(utc, latitude, longitude),
            upOnPicture(out.view, topocentricMoon(geocentricMoon(utc), latitude, longitude, height))};
    };
    const StackMoon refMoon = moonAt(refTime);
    out.arcsecPerPixel = refMoon.moment.diameterArcsec / (2 * out.view.radiusPx);
    const Stretch refDisk = diskStretch(refMoon, refMoon.moment.diameterArcsec);

    StackAlignment alignment;
    alignment.mode = StackRealignMode::Tiles;
    for (size_t k = 0; k < chosen.size(); ++k)
    {
        if (cancel && cancel->load()) return refuse("cancelled");
        if (chosen[k] == reference) continue;
        FitsImage stack;
        if (!readFitsFloat(stacks[chosen[k]], stack, error)) continue;
        const StackMoon moon = moonAt(middleOf(stack.meta));
        const SessionAlignResult matched = realignStackToReference(stack, refStack, alignment);

        // Where each piece of ground would be if only the libration had moved it.
        LunarView then = out.view;
        then.lon0Deg += moon.libration.lon0Deg - refMoon.libration.lon0Deg;
        then.lat0Deg += moon.libration.lat0Deg - refMoon.libration.lat0Deg;
        std::vector<cv::Point2d> from, to;
        cv::Point2d onReference;
        for (const AlignmentPoint& point : matched.points.points)
        {
            if (point.state != AlignmentPointState::Used) continue;
            const auto ground = out.view.unproject(point.centre.x(), point.centre.y());
            if (!ground || out.view.foreshortening(ground->lonDeg, ground->latDeg) < kLeastForeshortening
                || out.view.solarElevationDeg(ground->lonDeg, ground->latDeg).value_or(90) < kLowestSunDeg) continue;
            const auto turned = then.project(ground->lonDeg, ground->latDeg);
            if (!turned) continue;
            onReference += cv::Point2d(point.centre.x(), point.centre.y());
            from.emplace_back(turned->x(), turned->y());
            to.emplace_back(point.centre.x() + point.movedBefore.x(), point.centre.y() + point.movedBefore.y());
        }
        const std::optional<StretchFit> fit = fitStretch(from, to);
        if (progress) progress(static_cast<int>(k) + 2, steps);
        if (!fit) continue;

        // Against an undistorted Moon of the reference's size, as the calculation is.
        const cv::Matx22d measured = cv::Matx22d(fit->stretch.xx, fit->stretch.xy, fit->stretch.xy, fit->stretch.yy)
            * cv::Matx22d(refDisk.xx, refDisk.xy, refDisk.xy, refDisk.yy);
        const Stretch seen{measured(0, 0), (measured(0, 1) + measured(1, 0)) / 2, measured(1, 1)};
        const Stretch expected = diskStretch(moon, refMoon.moment.diameterArcsec);
        const auto percent = [&](const Stretch& s) {
            return MoonSizePercent{100 * (s.along(levelOf(moon.up)) - 1), 100 * (s.along(moon.up) - 1)};
        };
        out.samples.push_back({QFileInfo(stacks[chosen[k]]).fileName(), moon.moment, percent(expected), percent(seen),
            100 * fit->error, fit->points, QPointF(moon.up.x, moon.up.y), {}});
        const cv::Matx22d& r = fit->turn;
        const cv::Point2d centre = onReference * (1.0 / static_cast<double>(from.size()));
        out.samples.back().turnAndShift = QTransform(r(0, 0), r(1, 0), r(0, 1), r(1, 1),
            fit->centreTo.x - r(0, 0) * centre.x - r(0, 1) * centre.y, fit->centreTo.y - r(1, 0) * centre.x - r(1, 1) * centre.y);
    }
    if (out.samples.size() < static_cast<size_t>(kFewestStacks))
        return refuse("Too few of the stacks had enough places in common to compare them.");

    std::vector<double> at, level, upDown;
    for (const MoonSizeSample& s : out.samples)
    {
        at.push_back(std::chrono::duration<double>(s.moon.utc.time_since_epoch()).count());
        level.push_back(s.measured.level);
        upDown.push_back(s.measured.upDown);
    }
    const CurveChange levelChange = changeOverTime(at, level), upDownChange = changeOverTime(at, upDown);
    out.measuredChange = {levelChange.change, upDownChange.change};
    out.changeError = {levelChange.error, upDownChange.error};
    out.calculatedChange = {out.samples.back().calculated.level - out.samples.front().calculated.level,
        out.samples.back().calculated.upDown - out.samples.front().calculated.upDown};
    return out;
}
