#pragma once

#include "timelapse/tile_alignment.h"

#include <vector>

// The mean of pictures without the darkest and the brightest value of every
// pixel. A bird is somewhere else in every frame, so it leaves no ghost in the
// reference that the ground of all frames is compared with.
class TrimmedMean
{
public:
    void add(const cv::Mat& picture);
    [[nodiscard]] cv::Mat mean() const; // the plain mean of fewer than three

private:
    cv::Mat sum_, least_, most_;
    int count_{0};
};

// Feature-96, tiles inside one burst: how the ground of every kept frame moves
// against the burst's reference picture, beyond the one shift each frame has
// already. Measured for all frames first, so that a frame can be compared with
// the others: a bird or an aircraft over the ground makes its squares look unlike
// the same squares in the rest of the burst, and those take no part.
class BurstTiles
{
public:
    // reference: the TrimmedMean of the sharpest frames after their single shift.
    explicit BurstTiles(const cv::Mat& reference);

    [[nodiscard]] int points() const { return static_cast<int>(reference_.points().size()); }

    // Frame by frame, in order. shift moves the frame onto the reference.
    void measure(const cv::Mat& lum, cv::Point2d shift);
    // After the last frame. False when hardly any frame could be matched.
    bool finish();

    // Source coordinates for cv::remap that put a frame onto the reference.
    void frameMap(size_t frame, cv::Mat& mapXY) const;
    // The share of the points used, over all frames, and the frames that keep
    // one shift for the whole picture because too much of them was uncertain.
    [[nodiscard]] double usedShare() const { return usedShare_; }
    [[nodiscard]] int singleShiftFrames() const { return singleShiftFrames_; }

    // Working memory beside the burst itself, for the memory budget.
    [[nodiscard]] static size_t workingBytes(int width, int height);

private:
    struct FrameMovement
    {
        cv::Matx23d map; // reference pixels to frame pixels
        std::vector<TileMatch> matches;
    };
    void rejectCovered();
    void removeSharedMovement();

    TileReference reference_;
    std::vector<float> reaches_;
    std::vector<FrameMovement> frames_;
    double usedShare_{0};
    int singleShiftFrames_{0};
};
