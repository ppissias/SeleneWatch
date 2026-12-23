#include "timelapse/tile_alignment.h"

#include "timelapse/stack_image.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/imgproc.hpp>
#include <opencv2/video.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr int kPyramidLevels = 2;          // finds movements up to about four times a square's fine range
constexpr float kBothWaysTolerance = 0.3f; // px between a point and its match matched back
constexpr float kNeighbourTolerance = 1.0f;
constexpr double kLeastDetail = 3e-4;      // smaller eigenvalue of the gradients, as cv::calcOpticalFlowPyrLK scales it

cv::Point2f apply(const cv::Matx23d& m, cv::Point2f p)
{
    return {static_cast<float>(m(0, 0) * p.x + m(0, 1) * p.y + m(0, 2)),
        static_cast<float>(m(1, 0) * p.x + m(1, 1) * p.y + m(1, 2))};
}

QRect squareAt(cv::Point2f p, int side)
{
    return QRect(static_cast<int>(std::lround(p.x)) - side / 2, static_cast<int>(std::lround(p.y)) - side / 2, side, side);
}

// A blur wide enough to be done at a quarter of the size.
cv::Mat wideBlur(const cv::Mat& image, double sigma)
{
    if (image.cols < 64 || image.rows < 64)
    {
        cv::Mat out;
        cv::GaussianBlur(image, out, {}, sigma, sigma, cv::BORDER_REPLICATE);
        return out;
    }
    cv::Mat small, out;
    cv::resize(image, small, {(image.cols + 3) / 4, (image.rows + 3) / 4}, 0, 0, cv::INTER_AREA);
    cv::GaussianBlur(small, small, {}, sigma / 4, sigma / 4, cv::BORDER_REPLICATE);
    cv::resize(small, out, image.size(), 0, 0, cv::INTER_LINEAR);
    return out;
}

// Marks points that move differently from the points around them: noise that
// happened to match, a bird, or a square lying mostly on something else.
void rejectAgainstNeighbours(const std::vector<cv::Point2f>& points, std::vector<TileMatch>& matches, float radius)
{
    std::vector<char> bad(points.size(), 0);
    cv::parallel_for_(cv::Range(0, static_cast<int>(points.size())), [&](const cv::Range& range) {
        std::vector<float> xs, ys, spread;
        for (int i = range.start; i < range.end; ++i)
        {
            const size_t a = static_cast<size_t>(i);
            if (matches[a].state != AlignmentPointState::Used) continue;
            xs.clear(); ys.clear(); spread.clear();
            for (size_t b = 0; b < points.size(); ++b)
            {
                if (b == a || matches[b].state != AlignmentPointState::Used) continue;
                const cv::Point2f d = points[b] - points[a];
                if (d.dot(d) > radius * radius) continue;
                xs.push_back(matches[b].shift.x);
                ys.push_back(matches[b].shift.y);
            }
            if (xs.size() < 3) continue;
            const auto median = [](std::vector<float>& v) {
                std::nth_element(v.begin(), v.begin() + static_cast<ptrdiff_t>(v.size() / 2), v.end());
                return v[v.size() / 2];
            };
            for (size_t k = 0; k < xs.size(); ++k) spread.push_back(0.0f);
            const std::vector<float> x0 = xs, y0 = ys;
            const cv::Point2f middle(median(xs), median(ys));
            for (size_t k = 0; k < x0.size(); ++k)
                spread[k] = std::hypot(x0[k] - middle.x, y0[k] - middle.y);
            const cv::Point2f off = matches[a].shift - middle;
            if (std::hypot(off.x, off.y) > kNeighbourTolerance + 2.5f * median(spread)) bad[a] = 1;
        }
    });
    for (size_t i = 0; i < points.size(); ++i)
        if (bad[i]) matches[i].state = AlignmentPointState::AgainstNeighbours;
}

} // namespace

cv::Mat tileMatchingImage(const cv::Mat& lum)
{
    double top = 0;
    cv::minMaxLoc(lum, nullptr, &top);
    cv::Mat smooth;
    cv::GaussianBlur(lum, smooth, {}, 0.8, 0.8, cv::BORDER_REPLICATE);
    const cv::Mat detail = smooth - wideBlur(smooth, 12);
    cv::Mat spread;
    cv::sqrt(cv::max(wideBlur(detail.mul(detail), 24), 0.0), spread);
    cv::Mat out;
    cv::divide(detail, spread + std::max(1e-6, 0.004 * top), out, 40.0);
    out.convertTo(out, CV_8U, 1.0, 128.0);
    return out;
}

TileGrid tileGrid(const cv::Mat& refLum, const cv::Mat& valid, const TileGridRequest& request)
{
    TileGrid out;
    const int side = std::max(8, request.side) & ~1;
    cv::Mat litSum, validSum;
    // Smoothed, so that noise does not decide whether dim ground such as a mare is lit.
    cv::Mat smooth;
    cv::GaussianBlur(refLum, smooth, {}, 2.0);
    cv::integral(targetForegroundMask(smooth) / 255, litSum, CV_32S);
    cv::integral(valid / 255, validSum, CV_32S);
    const auto inSquare = [](const cv::Mat& sum, const QRect& r) {
        const int x0 = r.x(), y0 = r.y(), x1 = x0 + r.width(), y1 = y0 + r.height();
        return sum.at<int>(y1, x1) - sum.at<int>(y0, x1) - sum.at<int>(y1, x0) + sum.at<int>(y0, x0);
    };
    const auto at = [&](int spacing) {
        std::vector<cv::Point2f> points;
        const QRect frame(0, 0, refLum.cols, refLum.rows);
        for (int y = (refLum.rows % spacing) / 2 + spacing / 2; y < refLum.rows; y += spacing)
            for (int x = (refLum.cols % spacing) / 2 + spacing / 2; x < refLum.cols; x += spacing)
            {
                const QRect square = squareAt({static_cast<float>(x), static_cast<float>(y)}, side);
                if (!frame.contains(square)) continue;
                if (std::any_of(request.zones.begin(), request.zones.end(), [&](const QRect& z) { return z.intersects(square); }))
                    continue;
                if (inSquare(validSum, square) < side * side || inSquare(litSum, square) < side * side * 7 / 10) continue;
                points.emplace_back(static_cast<float>(x), static_cast<float>(y));
            }
        return points;
    };
    const int limit = request.maxPoints > 0 ? std::min(request.maxPoints, StackAlignment::kMaxPoints) : StackAlignment::kMaxPoints;
    out.spacing = std::max(4, request.spacing);
    out.points = at(out.spacing);
    while (static_cast<int>(out.points.size()) > limit)
        out.points = at(++out.spacing);
    return out;
}

TileReference::TileReference(const cv::Mat& refLum, std::vector<cv::Point2f> points, int side)
    : size_(refLum.size()), side_(side), points_(std::move(points))
{
    cv::buildOpticalFlowPyramid(tileMatchingImage(refLum), pyramid_, {side_ + 1, side_ + 1}, kPyramidLevels);
}

std::vector<TileMatch> TileReference::match(const cv::Mat& lum, const cv::Matx23d& refToPicture,
    const cv::Mat& valid) const
{
    std::vector<TileMatch> out(points_.size());
    if (points_.empty()) return out;

    // A pure shift needs no warping: the search starts at the shifted place.
    const bool shiftOnly = std::abs(refToPicture(0, 0) - 1) < 1e-9 && std::abs(refToPicture(1, 1) - 1) < 1e-9
        && std::abs(refToPicture(0, 1)) < 1e-9 && std::abs(refToPicture(1, 0)) < 1e-9;
    cv::Mat picture = tileMatchingImage(lum);
    cv::Matx23d start = refToPicture;
    if (!shiftOnly)
    {
        cv::Mat onReference;
        cv::warpAffine(picture, onReference, refToPicture, size_, cv::INTER_CUBIC | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
        picture = onReference;
        start = cv::Matx23d(1, 0, 0, 0, 1, 0);
    }

    std::vector<cv::Point2f> found(points_.size());
    std::vector<size_t> asked;
    const QRect frame(0, 0, lum.cols, lum.rows);
    for (size_t i = 0; i < points_.size(); ++i)
    {
        found[i] = apply(start, points_[i]);
        const QRect square = squareAt(apply(refToPicture, points_[i]), side_);
        if (!frame.contains(square)
            || (!valid.empty() && cv::countNonZero(valid(cv::Rect(square.x(), square.y(), side_, side_))) < side_ * side_))
            out[i].state = AlignmentPointState::OutsidePicture;
    }
    const std::vector<cv::Point2f> begin = found;
    const cv::Size window(side_ + 1, side_ + 1);
    const cv::TermCriteria until(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, 20, 0.01);
    std::vector<cv::Mat> pyramid;
    cv::buildOpticalFlowPyramid(picture, pyramid, window, kPyramidLevels);
    std::vector<uchar> ok, okBack;
    std::vector<float> detail, difference;
    cv::calcOpticalFlowPyrLK(pyramid_, pyramid, points_, found, ok, detail, window, kPyramidLevels, until,
        cv::OPTFLOW_USE_INITIAL_FLOW | cv::OPTFLOW_LK_GET_MIN_EIGENVALS, 1e-6);
    std::vector<cv::Point2f> back = points_;
    cv::calcOpticalFlowPyrLK(pyramid, pyramid_, found, back, okBack, difference, window, 0, until,
        cv::OPTFLOW_USE_INITIAL_FLOW, 1e-6);
    for (size_t i = 0; i < points_.size(); ++i)
    {
        if (out[i].state == AlignmentPointState::OutsidePicture) continue;
        const cv::Point2f away = back[i] - points_[i];
        out[i].shift = found[i] - begin[i];
        out[i].difference = difference[i];
        if (detail[i] < kLeastDetail) out[i].state = AlignmentPointState::TooLittleDetail;
        else if (!ok[i] || !okBack[i] || std::hypot(away.x, away.y) > kBothWaysTolerance) out[i].state = AlignmentPointState::NoMatch;
        else out[i].state = AlignmentPointState::Used;
    }
    rejectAgainstNeighbours(points_, out, 2.9f * typicalPointDistance(points_));
    return out;
}

cv::Matx23d refineWholeImageMap(const std::vector<cv::Point2f>& points,
    const std::vector<TileMatch>& matches, const cv::Matx23d& refToPicture, WholeImageFit fit)
{
    std::vector<cv::Point2d> from, to;
    for (size_t i = 0; i < points.size(); ++i)
        if (matches[i].state == AlignmentPointState::Used)
        {
            from.emplace_back(points[i]);
            to.emplace_back(points[i] + matches[i].shift);
        }
    if (from.size() < static_cast<size_t>(StackAlignment::kFewestPoints)) return refToPicture;

    // Points in one corner or on one line fix a shift, not a rotation, and a few
    // points not a stretch: what they do not support would swing the far side.
    cv::Point2d middle(0, 0);
    for (const auto& p : from) middle += p;
    middle *= 1.0 / static_cast<double>(from.size());
    double xx = 0, xy = 0, yy = 0;
    for (const auto& p : from)
    {
        const cv::Point2d d = p - middle;
        xx += d.x * d.x; xy += d.x * d.y; yy += d.y * d.y;
    }
    const double n = static_cast<double>(from.size());
    const double mean = (xx + yy) / 2 / n, half = std::hypot((xx - yy) / 2, xy) / n;
    const double longSpread = std::sqrt(mean + half), shortSpread = std::sqrt(std::max(0.0, mean - half));
    if (longSpread < 24) fit = WholeImageFit::Shift;
    else if (fit == WholeImageFit::ShiftRotationStretch && (from.size() < 20 || shortSpread < 60))
        fit = WholeImageFit::ShiftRotation;

    std::vector<double> weight(from.size(), 1.0);
    cv::Matx23d step(1, 0, 0, 0, 1, 0);
    for (int round = 0; round < 6; ++round)
    {
        double sum = 0;
        cv::Point2d a(0, 0), b(0, 0);
        for (size_t i = 0; i < from.size(); ++i) { sum += weight[i]; a += weight[i] * from[i]; b += weight[i] * to[i]; }
        if (sum < 2) return refToPicture;
        a *= 1 / sum; b *= 1 / sum;
        cv::Matx22d linear(1, 0, 0, 1);
        if (fit != WholeImageFit::Shift)
        {
            cv::Matx22d cross(0, 0, 0, 0), own(0, 0, 0, 0);
            for (size_t i = 0; i < from.size(); ++i)
            {
                const cv::Point2d p = from[i] - a, q = to[i] - b;
                cross += weight[i] * cv::Matx22d(q.x * p.x, q.x * p.y, q.y * p.x, q.y * p.y);
                own += weight[i] * cv::Matx22d(p.x * p.x, p.x * p.y, p.y * p.x, p.y * p.y);
            }
            const double angle = std::atan2(cross(1, 0) - cross(0, 1), cross(0, 0) + cross(1, 1));
            const cv::Matx22d turned(std::cos(angle), -std::sin(angle), std::sin(angle), std::cos(angle));
            linear = turned;
            if (fit == WholeImageFit::ShiftRotationStretch && std::abs(cv::determinant(own)) > 1e-6)
            {
                // Refraction and the Moon's distance change the picture by a few
                // tenths of a percent in a night. More than that is a bad fit.
                constexpr double kMostStretch = 0.02;
                const cv::Matx22d stretched = cross * own.inv();
                if (cv::norm(stretched - turned, cv::NORM_INF) < kMostStretch) linear = stretched;
            }
        }
        step = {linear(0, 0), linear(0, 1), b.x - linear(0, 0) * a.x - linear(0, 1) * a.y,
            linear(1, 0), linear(1, 1), b.y - linear(1, 0) * a.x - linear(1, 1) * a.y};
        // Points far off the common movement count less.
        std::vector<double> off(from.size());
        for (size_t i = 0; i < from.size(); ++i)
            off[i] = std::hypot(step(0, 0) * from[i].x + step(0, 1) * from[i].y + step(0, 2) - to[i].x,
                step(1, 0) * from[i].x + step(1, 1) * from[i].y + step(1, 2) - to[i].y);
        std::vector<double> sorted = off;
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<ptrdiff_t>(sorted.size() / 2), sorted.end());
        const double limit = std::max(0.3, 2.5 * sorted[sorted.size() / 2]);
        for (size_t i = 0; i < off.size(); ++i) weight[i] = off[i] < limit ? 1.0 : 0.0;
    }
    // refToPicture after step.
    const auto& g = refToPicture;
    return {g(0, 0) * step(0, 0) + g(0, 1) * step(1, 0), g(0, 0) * step(0, 1) + g(0, 1) * step(1, 1),
        g(0, 0) * step(0, 2) + g(0, 1) * step(1, 2) + g(0, 2),
        g(1, 0) * step(0, 0) + g(1, 1) * step(1, 0), g(1, 0) * step(0, 1) + g(1, 1) * step(1, 1),
        g(1, 0) * step(0, 2) + g(1, 1) * step(1, 2) + g(1, 2)};
}

TileField::TileField(cv::Size size, const std::vector<cv::Point2f>& points,
    const std::vector<TileMatch>& matches, const std::vector<float>& reaches)
    : size_(size)
{
    if (reaches.empty() || std::none_of(matches.begin(), matches.end(), [](const TileMatch& m) { return m.state == AlignmentPointState::Used; }))
        return;
    step_ = std::max(4, static_cast<int>(*std::min_element(reaches.begin(), reaches.end()) / 3));
    const int cols = (size.width + step_ - 1) / step_ + 1, rows = (size.height + step_ - 1) / step_ + 1;
    nodes_ = cv::Mat::zeros(rows, cols, CV_32FC2);
    cv::Mat sum(rows, cols, CV_32FC2), weights(rows, cols, CV_32F);
    std::vector<cv::Point2f> left(points.size());
    std::vector<float> across(static_cast<size_t>(cols));
    for (const float reach : reaches)
    {
        // What the wider passes have not explained yet.
        for (size_t i = 0; i < points.size(); ++i) left[i] = matches[i].shift - at(points[i]);
        sum.setTo(cv::Scalar::all(0));
        weights.setTo(0);
        const auto weight = [reach](float d) { return std::exp(-d * d / (2 * reach * reach)); };
        for (size_t i = 0; i < points.size(); ++i)
        {
            if (matches[i].state != AlignmentPointState::Used) continue;
            const cv::Point2f p = points[i];
            const int x0 = std::max(0, static_cast<int>((p.x - 3 * reach) / step_)), x1 = std::min(cols - 1, static_cast<int>((p.x + 3 * reach) / step_) + 1);
            const int y0 = std::max(0, static_cast<int>((p.y - 3 * reach) / step_)), y1 = std::min(rows - 1, static_cast<int>((p.y + 3 * reach) / step_) + 1);
            for (int x = x0; x <= x1; ++x) across[static_cast<size_t>(x)] = weight(static_cast<float>(x * step_) - p.x);
            for (int y = y0; y <= y1; ++y)
            {
                auto* v = sum.ptr<cv::Point2f>(y);
                auto* w = weights.ptr<float>(y);
                const float down = weight(static_cast<float>(y * step_) - p.y);
                for (int x = x0; x <= x1; ++x)
                {
                    const float g = down * across[static_cast<size_t>(x)];
                    v[x] += g * left[i];
                    w[x] += g;
                }
            }
        }
        constexpr float kFade = 0.05f; // the weight at which half of the correction is left
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x)
                nodes_.at<cv::Point2f>(y, x) += sum.at<cv::Point2f>(y, x) * (1 / (weights.at<float>(y, x) + kFade));
    }
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x)
        {
            const cv::Point2f v = nodes_.at<cv::Point2f>(y, x);
            largest_ = std::max(largest_, std::hypot(v.x, v.y));
        }
}

cv::Point2f TileField::at(cv::Point2f p) const
{
    if (nodes_.empty()) return {0, 0};
    const float x = std::clamp(p.x / step_, 0.0f, nodes_.cols - 1.001f), y = std::clamp(p.y / step_, 0.0f, nodes_.rows - 1.001f);
    const int ix = static_cast<int>(x), iy = static_cast<int>(y);
    const float fx = x - ix, fy = y - iy;
    const auto* a = nodes_.ptr<cv::Point2f>(iy);
    const auto* b = nodes_.ptr<cv::Point2f>(iy + 1);
    return (a[ix] * (1 - fx) + a[ix + 1] * fx) * (1 - fy) + (b[ix] * (1 - fx) + b[ix + 1] * fx) * fy;
}

void TileField::pictureMap(const cv::Matx23d& m, cv::Mat& mapXY) const
{
    mapXY.create(size_, CV_32FC2);
    cv::parallel_for_(cv::Range(0, size_.height), [&](const cv::Range& range) {
        for (int y = range.start; y < range.end; ++y)
        {
            auto* row = mapXY.ptr<cv::Point2f>(y);
            for (int x = 0; x < size_.width; ++x)
            {
                const cv::Point2f p(static_cast<float>(x), static_cast<float>(y));
                row[x] = apply(m, p + at(p));
            }
        }
    });
}

std::vector<float> tileReaches(const std::vector<cv::Point2f>& points)
{
    const float apart = std::max(8.0f, typicalPointDistance(points));
    return {3 * apart, 1.5f * apart, 0.75f * apart, 0.75f * apart};
}

float typicalPointDistance(const std::vector<cv::Point2f>& points)
{
    if (points.size() < 2) return 0;
    std::vector<float> nearest(points.size(), std::numeric_limits<float>::max());
    for (size_t a = 0; a < points.size(); ++a)
        for (size_t b = a + 1; b < points.size(); ++b)
        {
            const cv::Point2f d = points[b] - points[a];
            const float q = d.dot(d);
            nearest[a] = std::min(nearest[a], q);
            nearest[b] = std::min(nearest[b], q);
        }
    std::nth_element(nearest.begin(), nearest.begin() + static_cast<ptrdiff_t>(nearest.size() / 2), nearest.end());
    return std::sqrt(nearest[nearest.size() / 2]);
}
