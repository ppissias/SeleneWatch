#pragma once

#include "core/frame.h"
#include "core/known_star.h"
#include "sky/plate_solve.h"
#include "sky/star_catalogue.h"

#include <QtCore/QPointF>
#include <QtCore/QString>

#include <chrono>
#include <optional>
#include <vector>

// Feature-144: the stars of one frame, which of them is the chosen one, and where it is in
// the frames after that. Works on mono, RGB and raw Bayer frames of 8 to 16 bits. Raw Bayer
// is read in blocks of 2 x 2 pixels, so that the colours do not disturb. Places are native
// pixels from the top left corner of the frame; the middle of the first pixel is at 0.5.

// One star, measured in one frame. Light in the numbers of the camera.
struct FrameStar
{
    QPointF place;
    double light{0};    // The sum above the sky around it.
    double noise{0};    // Of this sum, from the sky alone.
    double peak{0};     // Its brightest pixel, as a share of the camera's range.
    bool overexposed{false};
};

// The brightest first. Leaves out single hot pixels. For a large frame this takes a
// noticeable part of a second.
[[nodiscard]] std::vector<FrameStar> findStars(const Frame& frame, size_t most = 400);
// The brightest star within so many pixels of a place. Fast. Empty when nothing stands out.
[[nodiscard]] std::optional<FrameStar> starNear(const Frame& frame, QPointF place, double within);
// The light at a place, whether a star stands out there or not.
[[nodiscard]] std::optional<FrameStar> lightAt(const Frame& frame, QPointF place);

// A star to guide on while the chosen one is watched: the brightest that is not overexposed,
// stands out well, and is alone. The guiding looks for its star within so many pixels, and
// there it must not meet another one, nor the chosen star, which is going to vanish.
// stars: all of the frame, the brightest first.
[[nodiscard]] std::optional<FrameStar> guideStar(const std::vector<FrameStar>& stars, QPointF chosen, int width, int height, double reach);

// Where a place on the sky is in a solved picture. Empty on the other side of the sky.
[[nodiscard]] std::optional<QPointF> pixelOf(const StarSolution& solution, StarPosition place, int width, int height);

// The chosen star in a solved picture.
struct StarMark
{
    bool inPicture{false};
    // A star is there, alone and about as bright as expected. Only then it gets the name.
    bool identified{false};
    QString reason;              // Why not, or a remark.
    QPointF place;               // Measured when a star was found there, else calculated.
    std::optional<FrameStar> seen;
    int compared{0};             // Stars of the database that were found in the picture.
    std::vector<FrameStar> others; // The brightest other stars of this picture.
    int width{0}, height{0};
    bool rawBayer{false};
    double arcsecPerPixel{0};
};
// database: the stars of ASTAP's database around this field. Without them a star cannot be
// checked and its calculated place is all there is.
[[nodiscard]] StarMark markStar(const Frame& frame, const KnownStar& star, const StarSolution& solution,
    std::chrono::system_clock::time_point utc, const std::vector<CatalogueStar>& database);

// Keeps the mark at its place in the frames after the solved picture, by the other stars, so
// that it stays there while the star is gone. After a cloud the field is recognised again by
// at least three stars; until then there is no mark.
class StarFollower
{
public:
    using Clock = std::chrono::steady_clock;

    // How the place in the last frame was found.
    enum class By
    {
        Others,  // By other stars.
        Itself,  // Only the star itself was bright enough.
        Memory,  // Nothing was seen for some seconds; where it was last.
        Nothing  // Lost.
    };

    StarFollower(StarMark mark, Clock::time_point taken);

    // One frame after another. The time is that of the frame.
    void update(const Frame& frame, Clock::time_point taken);
    // The exposure or the gain is another one now.
    void lightChanged();
    // The camera delivers another region of the same field: it has to be recognised there.
    void regionChanged(int width, int height);

    [[nodiscard]] By by() const { return by_; }
    [[nodiscard]] int others() const { return others_; } // Seen in the last frame.
    [[nodiscard]] std::optional<QPointF> place() const;
    [[nodiscard]] const StarMark& mark() const { return mark_; }

private:
    // One star of the solved picture.
    struct Anchor
    {
        QPointF then;
        double light{0}; // In the present exposure; 0 while not known.
    };
    // One of them in the frame in hand.
    struct Match
    {
        size_t anchor;
        FrameStar star;
    };
    [[nodiscard]] QPointF now(QPointF then) const;
    void fit(const std::vector<Match>& matches);
    [[nodiscard]] std::vector<Match> followed(const Frame& frame, double within) const;
    [[nodiscard]] bool recognise(const Frame& frame);

    StarMark mark_;
    std::vector<Anchor> anchors_; // The first is the chosen star.
    double unit_{1};              // Pixels of one measured block: 2 for raw Bayer.
    double reach_{0};             // Across the solved picture: so far the field can have moved.
    double cos_{1}, sin_{0};
    QPointF middle_, shift_;      // Turned around the chosen star, then shifted.
    Clock::time_point lastSeen_, lastSearch_{};
    By by_{By::Memory};
    int others_{0};
};
