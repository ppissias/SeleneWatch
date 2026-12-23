#pragma once

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/core.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include "timelapse/alignment_points.h"

#include <QtCore/QRect>

#include <vector>

// Feature-96: tile alignment. Seeing moves each part of the Moon differently,
// so one shift for a whole picture leaves its parts shaking and blurred. Here
// many small squares ("points") are matched between a picture and a reference,
// and their movements are joined into one smooth field that bends the picture
// onto the reference. The burst stacker and Process time-lapse use the same
// steps. Only for the .cpp files of this folder and the probes.

// One point matched in one picture. shift is what the first, whole-image map
// leaves over, in pixels of the reference; it is set only when Used or
// AgainstNeighbours.
struct TileMatch
{
    cv::Point2f shift{0, 0};
    AlignmentPointState state{AlignmentPointState::NoMatch};
    // How unlike the two squares still are where they match best, in grey levels
    // of the matching picture. Only for comparing the same point over frames.
    float difference{0};
};

// The picture's luminance prepared for matching: broad brightness taken out and
// the contrast made even, so that a shadow's edge does not outweigh the ground.
[[nodiscard]] cv::Mat tileMatchingImage(const cv::Mat& lum);

// Measured on the observer's recordings (features.md, Feature-96): denser points
// gain little more and cost time, smaller squares fail on smooth ground.
inline constexpr int kTileSpacing = 24;
inline constexpr int kTileSide = 40;

// Where alignment points go when the observer has not placed any: an even grid
// over the lit ground, without looking for contrast, because the strongest
// contrast on the Moon is the edge of a moving shadow. Squares that overlap a
// zone or leave the valid ground get no point. With maxPoints > 0 the grid is
// widened until no more than that many are left.
struct TileGridRequest
{
    int spacing{kTileSpacing}; // px between points
    int side{kTileSide};       // px, the side of the square matched at each point
    int maxPoints{0};          // 0 = no limit beyond StackAlignment::kMaxPoints
    std::vector<QRect> zones;
};
// The points found for a request.
struct TileGrid
{
    std::vector<cv::Point2f> points;
    int spacing{0}; // px, after any widening
};
[[nodiscard]] TileGrid tileGrid(const cv::Mat& refLum, const cv::Mat& valid, const TileGridRequest& request);

// A reference picture and its points, prepared once and matched to many pictures.
class TileReference
{
public:
    TileReference(const cv::Mat& refLum, std::vector<cv::Point2f> points, int side);

    // Finds every point in the picture. refToPicture is the whole-image map
    // found before (2x3, from reference pixels to picture pixels). valid marks
    // the picture's pixels that are not a border; empty when all are.
    [[nodiscard]] std::vector<TileMatch> match(const cv::Mat& lum, const cv::Matx23d& refToPicture,
        const cv::Mat& valid = {}) const;

    [[nodiscard]] const std::vector<cv::Point2f>& points() const { return points_; }
    [[nodiscard]] int side() const { return side_; }
    [[nodiscard]] cv::Size size() const { return size_; }

private:
    cv::Size size_;
    int side_{0};
    std::vector<cv::Point2f> points_;
    std::vector<cv::Mat> pyramid_;
};

// The better whole-image map from all points used: shift, and rotation or
// rotation with slight stretch and skew. Returns the given map when too few
// points, or points too close together, support a new one.
enum class WholeImageFit { Shift, ShiftRotation, ShiftRotationStretch };
[[nodiscard]] cv::Matx23d refineWholeImageMap(const std::vector<cv::Point2f>& points,
    const std::vector<TileMatch>& matches, const cv::Matx23d& refToPicture, WholeImageFit fit);

// The movement left at each point, joined into a smooth field on a coarse grid.
// Far from any point it fades to zero, which leaves the whole-image map.
class TileField
{
public:
    // reaches: how far a point's movement spreads, in px (a Gaussian's sigma),
    // widest first. Each pass adds what the passes before it left over, so the
    // field follows dense points closely and stays smooth where there are few.
    TileField(cv::Size size, const std::vector<cv::Point2f>& points,
        const std::vector<TileMatch>& matches, const std::vector<float>& reaches);
    [[nodiscard]] cv::Point2f at(cv::Point2f p) const;
    [[nodiscard]] bool empty() const { return nodes_.empty(); }
    // The largest movement in the field, in px.
    [[nodiscard]] float largest() const { return largest_; }
    // Source coordinates for cv::remap: every reference pixel through the field
    // and the whole-image map in one step, so that the picture is interpolated once.
    void pictureMap(const cv::Matx23d& refToPicture, cv::Mat& mapXY) const;

private:
    cv::Size size_;
    int step_{0};
    cv::Mat nodes_; // CV_32FC2
    float largest_{0};
};

// The passes that measured best for points this far apart.
[[nodiscard]] std::vector<float> tileReaches(const std::vector<cv::Point2f>& points);

// The spacing the points really have: the median distance to the nearest one.
[[nodiscard]] float typicalPointDistance(const std::vector<cv::Point2f>& points);
