#pragma once

#include "core/frame.h"
#include "detection/detection_mask.h"

#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

// Feature-100: what the faint search made of a spot of light.
// Possible: as wide as a point of light, in one place, for a short time.
// TooSharp: narrower than the telescope and the air allow (a particle).
// Irregular: a track or a shape no point of light has.
// Moving: one of a row of spots along a line (a satellite).
// Lasting: still there after a second, or flickering before and after (a star).
enum class FaintVerdict { Possible, TooSharp, Irregular, Moving, Lasting };

// One spot the search has decided about. Places are native sensor pixels.
struct FaintFlash
{
    FaintVerdict verdict{FaintVerdict::Possible};
    // The brightest frame.
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point timestamp{};
    bool timestampKnown{true};
    int x{0}, y{0};
    // How far the whole spot stands out, in multiples of its noise.
    double score{0};
    // Found on one frame, or only in the sum of three.
    int framesSummed{1};
    // The height of the fitted spot over the background, and that background, in ADU.
    double heightAdu{0}, backgroundAdu{0};
    // The width that fits best, and the light on the frames from two before
    // the brightest one, each in multiples of its noise.
    double widthPixels{0};
    std::vector<float> light;
    std::vector<uint64_t> lightFrames; // The source frame of each of them: a live watch can skip frames.
    double searchWidthPixels{0};       // The width of a point of light that the search looked for.
    // About how many frames it was lit, from which to which, and how long before the brightest one it began.
    int framesLit{1};
    uint64_t firstLitFrame{0}, lastLitFrame{0};
    std::chrono::nanoseconds litBefore{};
    // Set when the frames ended this soon after the brightest one: too soon to
    // see whether the light stays or flickers.
    std::optional<int> endedAfter;
    // The place less the movement of the scene: the same number for the same
    // place on the Moon. samePlace counts the earlier possible flashes there.
    int groundX{0}, groundY{0};
    int samePlace{0};
    // The square around the place, unchanged samples, from before the flash until after it.
    std::vector<Frame> crops;
    int cropX{0}, cropY{0};
    size_t peakCrop{0};
};

// The search's own settings. pointWidthPixels is how wide a point of light is
// tonight; ignoreAboveShare and ignoreMarginPixels are the detector's Ignore
// brighter than and its margin, and mask its mask, in sensor pixels.
struct FaintSearchSettings
{
    double pointWidthPixels{5.5};
    // On calm ground. Ground that flickers and the Moon's edge need up to 8/7 of it (Feature-114).
    double minScore{7};
    double ignoreAboveShare{0}; // 0: off.
    int ignoreMarginPixels{0};
    DetectionMask mask;
};

// Feature-100: looks in the whole picture for spots with the shape of a
// flash that are too faint for FlashDetector, which starts from single
// bright pixels. It adds up the light of the whole spot, so its noise test is
// a different one and this is no second copy of the detector.
//
// It works on pictures of half the size. Each place has a learned mean and
// noise. The difference in multiples of the noise is matched with a spot as
// wide as a point of light, on one frame and in the sum of three. Where the
// brightness changes steeply (the Moon's edge, a bright crater) moving air
// makes flicker of the same shape, so a spot there must stand out more: the
// score is counted in multiples of the flicker measured at that place
// (Feature-108). Before enough frames were seen, an assumed flicker stands in.
//
// Feature-115: the maps keep to the ground, not to the sensor. Told where the
// Moon is in each frame, the search reads the frame moved by whole half-size
// pixels and compares it with the mean moved by the rest, so the frame's own
// noise is never smoothed. Places are still those of the frame.
//
// A spot is decided about one second after it was seen, when the frames that
// followed tell whether it moved or stayed. Nothing here triggers, writes or
// changes a frame. One thread at a time; mono frames only.
class FaintFlashSearch
{
public:
    explicit FaintFlashSearch(FaintSearchSettings settings = {});

    [[nodiscard]] static bool supports(const Frame& frame);
    // Forgets the picture, for example after the camera was changed. Counts and places stay.
    void restart();
    // The detector's mask, Ignore brighter than and its margin have changed. They count
    // from the next frame on. What was found before stays.
    void leaveOut(const DetectionMask& mask, double ignoreAboveShare, int ignoreMarginPixels);
    // The spots that were decided with this frame, oldest first. sceneX and
    // sceneY say how far the scene has moved in sensor pixels, right and down,
    // from any fixed place. They must go on evenly when the stabilization takes a new reference.
    std::vector<FaintFlash> add(const FramePtr& frame, double sceneX = 0, double sceneY = 0);
    // Decides about the spots still waiting.
    std::vector<FaintFlash> finish();

    struct Counts
    {
        uint64_t searched{0};  // Frames searched.
        uint64_t learning{0};  // Frames used only to learn the background.
        uint64_t disturbed{0}; // Frames with too many spots to judge: cloud, a slew, a jolt.
        uint64_t sharp{0}, irregular{0}, satellites{0}, lasting{0}, possible{0};
        uint64_t nearlyWide{0}; // Of the sharp ones, those just too narrow for the width that is set.
    };
    // Feature-108: how wide a point of light probably is when the width that is
    // set looks too large. Sensor hits are much narrower than a point of light;
    // when most sharp spots are only a little narrower, they are real light.
    [[nodiscard]] std::optional<double> likelierWidth() const;
    [[nodiscard]] const Counts& counts() const { return counts_; }
    [[nodiscard]] size_t hotPixelCount() const { return hotCount_; }

    // Frames a decision waits for, and the raw frames kept around a spot.
    static constexpr int kDecisionFrames = 40;
    // With fewer frames after a flash, nobody can say whether its light stays or flickers.
    static constexpr int kLeastAfter = kDecisionFrames / 2 + 7;
    static constexpr int kFramesBefore = 14;
    static constexpr int kCropSide = 96;

private:
    // A picture of half the size, or a map over it.
    using Map = std::vector<float>;
    struct Seen
    {
        uint64_t frame;
        int x, y;
        double score;
    };
    struct Open
    {
        FaintFlash flash;
        uint64_t first, last; // Counted by the search, not by the camera.
        uint64_t peak;
        int column{0}, row{0}; // On the maps.
        size_t peakLight{0};  // The brightest frame's place in flash.light.
        int framesBefore{0};  // Lit frames before the brightest one.
        int reach{0};         // Light this near belongs to the same flash.
    };
    // How the light around a place is spread on the last frames.
    struct Shape
    {
        FaintVerdict verdict{FaintVerdict::Possible};
        double width{0}, height{0}, background{0};
        bool overexposed{false};
    };

    // Lays out the maps for the frame's size.
    void resize(const Frame& frame);
    void markMasked();
    // Finds how the maps lie on a frame. True when it had to move them because the scene has gone too far.
    bool follow(double sceneX, double sceneY);
    void moveMaps(int columns, int rows);
    // The mask stays with the camera, so it lies elsewhere on the maps when the scene moves.
    [[nodiscard]] bool maskedOnMap(int column, int row) const;
    // Learns persistent isolated sensor hot pixels in sensor coordinates (never cleared mid-watch).
    void updateHotPixels(const Frame& frame);
    [[nodiscard]] bool isHotPixel(int x, int y) const;
    // The frame in half size as it lies on the maps, and its difference from the mean.
    void halve(const Frame& frame);
    void subtractMean();
    void learn(double rate);
    // Under the mask is an obstacle, not the ground. The maps go on there as the ground
    // beside it does, so that its edge disturbs nothing.
    void fillHidden();
    void prepare();
    void match();
    // The flicker that moving air is assumed to cause, as a variance of the matched picture.
    [[nodiscard]] Map assumedFlicker();
    // One frame's lesson about the matched picture's variance at each watched place.
    void learnFlicker(const Map& matched, Map& flicker) const;
    // From a variance to the factor that turns a matched picture into scores.
    void scaleByFlicker(const Map& flicker, Map& scale);
    // The score a spot needs at a place of the half-size picture.
    [[nodiscard]] float leastScore(const Map& scale, size_t place) const;
    void collect(const FramePtr& frame);
    void see(const FramePtr& frame, int column, int row, double score, int summed);
    // Whether the frame shows a place of the maps, away from its border and the mask.
    [[nodiscard]] bool inView(int column, int row) const;
    // The spot still waiting that light at this place belongs to.
    [[nodiscard]] std::vector<Open>::iterator openAt(int x, int y);
    // summed frames, lit for some frames before them.
    [[nodiscard]] Shape shapeAt(int x, int y, int summed, int lit) const;
    [[nodiscard]] bool moves(const Open& spot) const;
    // The frames after the brightest one that still show its light.
    [[nodiscard]] static int stillLit(const Open& spot);
    void addCrop(FaintFlash& flash, const Frame& frame) const;
    // The raw frames still show most of the light about a second later, or the
    // place flickers more than its surroundings before and after the flash.
    [[nodiscard]] static bool stays(const FaintFlash& flash);
    std::vector<FaintFlash> decide(bool all);

    FaintSearchSettings settings_;
    Counts counts_;
    int width_{0}, height_{0}; // Of the half-size picture.
    int sensorWidth_{0}, sensorHeight_{0};
    bool leftOutChanged_{false};
    uint64_t now_{0};          // Frames since the last restart.
    int disturbedInARow_{0};
    std::optional<std::chrono::nanoseconds> previousTime_;
    double sceneX_{0}, sceneY_{0};   // Where the scene is on this frame, in sensor pixels.
    double originX_{0}, originY_{0}; // Where the scene was when the maps lay evenly on the frame, in half-size pixels.
    int atX_{0}, atY_{0};            // The maps' first place on this frame, in half-size pixels,
    double restX_{0}, restY_{0};     // and what whole pixels leave over.
    Map half_, mean_, variance_, inverseNoise_, score_, work_;
    Map difference_; // The frame less the mean.
    std::vector<uint8_t> age_; // Frames each place was learned from, up to kLearningFrames.
    // Of the matched picture, on one frame and in the sum of three.
    Map flicker_, flickerOfThree_, scale_, scaleOfThree_;
    Map steepness_; // The assumed flicker of the picture as it is now.
    int flickerFrames_{0}; // How many frames the flicker was learned from.
    std::vector<uint8_t> watched_, masked_;
    // Sensor-coordinate hot pixels: 1 byte per 2x2 cell, bit ((y & 1) << 1) | (x & 1).
    std::vector<uint8_t> hotCell_;
    // A possible hot pixel, and whether the present round over the sensor saw it too.
    struct HotHits
    {
        uint8_t count{1};
        bool thisRound{true};
    };
    std::unordered_map<size_t, HotHits> hotHits_;
    size_t hotCount_{0};
    int hotScanRow_{2};
    std::deque<Map> matched_;     // The last three frames' matched pictures.
    std::deque<FramePtr> recent_; // The last frames, shared, never copied.
    std::deque<Seen> seen_;       // Spots of the last seconds that are no particles.
    std::vector<Open> open_;
    std::vector<std::pair<int, int>> places_; // On the ground, of every possible flash so far.
    std::optional<uint64_t> lastMoving_;
};

// "possible", "sharp", "irregular", "moving" or "lasting", as faint.txt records it.
[[nodiscard]] const char* faintVerdictName(FaintVerdict verdict);
