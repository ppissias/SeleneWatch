#pragma once

#include "core/frame.h"
#include "detection/detection_mask.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

// Where a moving light was on one searched picture. Places are sensor pixels.
struct StreakPlace
{
    // The frames that were added together for the picture. Often only one.
    uint64_t firstFrame{0}, lastFrame{0};
    std::chrono::system_clock::time_point firstTime{}, lastTime{};
    double x{0}, y{0};
    // How far its light stands out on that picture. Of several frames added
    // together it is their common value, never that of a single one.
    double sigma{0};
};

// A faint light that moved on by the same step on three searched pictures in a row or more.
struct FaintStreak
{
    int id{0};
    std::vector<StreakPlace> places;
    double sigma{0}; // Of the best three in a row, taken together.
    double pixelsPerSecond{0};
    int cellPixels{2};         // How finely it was searched for.
    bool timestampKnown{true}; // Of its frames.
    bool testFrames{false};    // At least one of them is no real camera frame.
};

// How finely the search looks, and how far a find must stand out.
struct StreakSearchSettings
{
    int framesTogether{1}; // See FaintStreakSearch::framesTogether.
    int cellPixels{2};     // The side of a cell.
    double minSigma{11}; // For three pictures taken together.
    DetectionMask mask;
};

// Feature-148: looks in the whole picture for meteors that are too faint for
// FlashDetector. A fast meteor draws its light out into a line, and then no
// single pixel may stand out, although the line as a whole does.
//
// Neighbouring pixels are added to cells, and with a fast camera several frames
// to one picture. Each cell is compared with the sky of the last two seconds.
// The light is then added up along short lines in twelve directions. A find
// needs three pictures in a row on which such a line moves on by the same step,
// along itself, over places that were dark shortly before. That leaves out
// lamps, blinking lights that stay, twinkling stars and particle hits.
//
// Places that go on with the same motion are one find, so a meteor counts once.
// After a lost frame the three in a row begin anew. What was learned about the
// sky stays, unless the frames go back in time, pause for long or change their size.
//
// Any pixel format. Nothing here triggers, writes or changes a frame. One thread at a time.
class FaintStreakSearch
{
public:
    explicit FaintStreakSearch(StreakSearchSettings settings = {});

    // How many frames of a camera make one picture, so that 25 to 50 pictures
    // a second are searched. A short meteor lasts 0.15 seconds, and three are needed.
    [[nodiscard]] static int framesTogether(double framesPerSecond);

    // The finds that are new or went on with this frame. One that goes on
    // comes again with the same id and one more place.
    std::vector<FaintStreak> add(const Frame& frame);
    // The next frame does not follow the last one, and the sky may look different.
    void forgetSky();

    struct Counts
    {
        uint64_t pictures{0};              // Searched, without those used only to learn the sky.
        std::chrono::nanoseconds ready{}; // The time in which a meteor could have been found.
    };
    [[nodiscard]] const Counts& counts() const { return counts_; }

private:
    static constexpr int kLine = 7;        // Cells of a line.
    static constexpr int kDirections = 12; // 15 degrees apart.
    static constexpr int kKept = 6;        // Pictures whose light is remembered.

    // A cell where more light comes together than around it.
    struct Peak
    {
        float x, y;
        float sigma;
        int direction; // Of its line. -1: a round spot.
    };
    struct Picture
    {
        uint64_t firstFrame{0}, lastFrame{0};
        std::chrono::system_clock::time_point firstTime{}, lastTime{};
        std::chrono::nanoseconds begin{}; // On the clock of the intervals.
        bool timestampKnown{true}, testFrames{false};
        std::vector<Peak> peaks;          // From top to bottom.
    };
    // The same light on the last three pictures, oldest first.
    struct Triple
    {
        std::array<const Peak*, 3> peaks{};
        float sigma{0};
    };

    // A find that may still go on, with its first and last picture on the clock of the intervals.
    struct Open
    {
        FaintStreak streak;
        std::chrono::nanoseconds first{}, last{};
    };

    void resize(const Frame& frame);
    void addToSum(const Frame& frame);
    void searchPicture(std::vector<FaintStreak>& finds);
    // Learns the sky from the picture, and turns it into multiples of the noise.
    // How much brighter than the sky the whole picture is, on average, in multiples of the noise.
    double compareWithSky(float weight, bool learning);
    void smoothExcess();
    void addUpAlongLines();
    [[nodiscard]] std::vector<Peak> findPeaks() const;
    [[nodiscard]] std::vector<Triple> triplesInARow() const;
    // The most light around a place so many pictures ago.
    [[nodiscard]] float lightAt(const Peak& peak, int picturesAgo) const;
    void follow(const Triple& triple, std::vector<FaintStreak>& finds);
    [[nodiscard]] bool goesOn(const Open& open, const Triple& triple) const;
    [[nodiscard]] StreakPlace placeOf(const Peak& peak, const Picture& picture) const;
    [[nodiscard]] std::vector<int16_t>& lightOf(uint64_t picture) { return light_[picture % kKept]; }

    StreakSearchSettings settings_;
    Counts counts_;
    std::optional<FrameInfo> last_;

    // The maps have a border of dark cells, so that a line can reach over the
    // edge of the picture. stride_ is their width with it.
    int columns_{0}, rows_{0}, stride_{0};
    size_t cells_{0};
    std::array<std::array<ptrdiff_t, kLine>, kDirections> line_{};
    std::array<int16_t, kDirections> lineScale_{}; // From a sum along it to light_.
    std::vector<size_t> hidden_;   // The cells under the mask.
    std::vector<uint32_t> sum_;    // Of the samples of each cell, over the frames added together.
    std::vector<float> mean_, variance_;
    std::vector<int16_t> excess_, smooth_; // The picture less the sky, in 1/128 of the noise.
    std::array<std::vector<int16_t>, kKept> light_; // Along the best line, in 1/16 of the noise.

    int added_{0};                 // Frames in sum_.
    uint64_t picture_{0};          // Counts since the sky was forgotten.
    std::chrono::nanoseconds learned_{};
    std::optional<std::chrono::nanoseconds> previousPicture_;
    Picture now_;
    std::vector<Picture> row_;     // The last pictures without a gap, three at most.
    std::vector<Open> open_;
    int found_{0};
};
