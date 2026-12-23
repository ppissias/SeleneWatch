#include "timelapse/burst_tiles.h"

#include "timelapse/stack_image.h"

#include <algorithm>
#include <cmath>

namespace {

// A square is covered when it differs from the reference by this many times what
// is usual for it in this burst, and by more than noise alone could (in the grey
// levels of tileMatchingImage, whose contrast is 40).
constexpr float kCoveredTimes = 1.5f;
constexpr float kCoveredLeast = 2.0f;
// With more of a frame's points uncertain than this, one shift is safer.
constexpr double kFewestUsedShare = 0.5;

std::vector<cv::Point2f> burstPoints(const cv::Mat& reference)
{
    return tileGrid(reference, cv::Mat(reference.size(), CV_8U, cv::Scalar(255)), {}).points;
}

float middleOf(std::vector<float>& values)
{
    const auto middle = values.begin() + static_cast<ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

} // namespace

void TrimmedMean::add(const cv::Mat& picture)
{
    if (count_++ == 0)
    {
        picture.copyTo(sum_);
        picture.copyTo(least_);
        picture.copyTo(most_);
        return;
    }
    sum_ += picture;
    cv::min(least_, picture, least_);
    cv::max(most_, picture, most_);
}

cv::Mat TrimmedMean::mean() const
{
    if (count_ < 3) return sum_ * (1.0 / std::max(1, count_));
    return (sum_ - least_ - most_) * (1.0 / (count_ - 2));
}

BurstTiles::BurstTiles(const cv::Mat& reference)
    : reference_(reference, burstPoints(reference), kTileSide), reaches_(tileReaches(reference_.points()))
{
}

void BurstTiles::measure(const cv::Mat& lum, cv::Point2d shift)
{
    FrameMovement frame;
    frame.map = {1, 0, -shift.x, 0, 1, -shift.y};
    frame.matches = reference_.match(lum, frame.map);
    frames_.push_back(std::move(frame));
}

// Marks squares that something passes over, and the squares that overlap them.
void BurstTiles::rejectCovered()
{
    const auto& points = reference_.points();
    std::vector<float> usual(points.size(), 0);
    for (size_t p = 0; p < points.size(); ++p)
    {
        std::vector<float> all;
        for (const FrameMovement& frame : frames_)
            if (frame.matches[p].state != AlignmentPointState::OutsidePicture) all.push_back(frame.matches[p].difference);
        if (all.empty()) continue;
        usual[p] = middleOf(all);
    }
    // Half a square more, for what only just touches the squares beside it.
    const float side = 1.5f * static_cast<float>(reference_.side());
    for (FrameMovement& frame : frames_)
    {
        std::vector<size_t> covered;
        for (size_t p = 0; p < points.size(); ++p)
            if (frame.matches[p].state != AlignmentPointState::OutsidePicture
                && frame.matches[p].difference > kCoveredTimes * usual[p] + kCoveredLeast)
                covered.push_back(p);
        for (const size_t c : covered)
            for (size_t p = 0; p < points.size(); ++p)
                if (std::abs(points[p].x - points[c].x) < side && std::abs(points[p].y - points[c].y) < side
                    && frame.matches[p].state == AlignmentPointState::Used)
                    frame.matches[p].state = AlignmentPointState::NoMatch;
    }
}

// What all frames share at a point is the reference's own bending, or a ghost in
// it. Without it the stack has the average shape of the whole burst.
void BurstTiles::removeSharedMovement()
{
    for (size_t p = 0; p < reference_.points().size(); ++p)
    {
        std::vector<float> xs, ys;
        for (const FrameMovement& frame : frames_)
            if (frame.matches[p].state == AlignmentPointState::Used)
            {
                xs.push_back(frame.matches[p].shift.x);
                ys.push_back(frame.matches[p].shift.y);
            }
        if (xs.empty()) continue;
        const cv::Point2f shared(middleOf(xs), middleOf(ys));
        for (FrameMovement& frame : frames_) frame.matches[p].shift -= shared;
    }
}

bool BurstTiles::finish()
{
    const auto& points = reference_.points();
    if (points.size() < static_cast<size_t>(StackAlignment::kFewestPoints) || frames_.empty()) return false;
    rejectCovered();
    size_t usedPoints = 0;
    for (FrameMovement& frame : frames_)
    {
        const auto used = static_cast<size_t>(std::count_if(frame.matches.begin(), frame.matches.end(),
            [](const TileMatch& m) { return m.state == AlignmentPointState::Used; }));
        if (static_cast<double>(used) < kFewestUsedShare * static_cast<double>(points.size()))
        {
            for (TileMatch& m : frame.matches) m.state = AlignmentPointState::NoMatch;
            ++singleShiftFrames_;
            continue;
        }
        usedPoints += used;
        // The common part of the movement belongs to the shift, so that ground
        // without points follows the whole picture.
        const cv::Matx23d whole = refineWholeImageMap(points, frame.matches, frame.map, WholeImageFit::Shift);
        const cv::Point2f common(static_cast<float>(whole(0, 2) - frame.map(0, 2)), static_cast<float>(whole(1, 2) - frame.map(1, 2)));
        for (TileMatch& m : frame.matches) m.shift -= common;
        frame.map = whole;
    }
    removeSharedMovement();
    usedShare_ = static_cast<double>(usedPoints) / static_cast<double>(points.size() * frames_.size());
    return singleShiftFrames_ * 2 <= static_cast<int>(frames_.size());
}

void BurstTiles::frameMap(size_t frame, cv::Mat& mapXY) const
{
    const FrameMovement& f = frames_[frame];
    TileField(reference_.size(), reference_.points(), f.matches, reaches_).pictureMap(f.map, mapXY);
}

size_t BurstTiles::workingBytes(int width, int height)
{
    // The map (8 bytes a pixel), the matching picture's steps in float (four at
    // a time) and two pyramids with their slopes.
    constexpr size_t kBytesPerPixel = 8 + 4 * 4 + 2 * 7;
    return static_cast<size_t>(width) * static_cast<size_t>(height) * kBytesPerPixel;
}
