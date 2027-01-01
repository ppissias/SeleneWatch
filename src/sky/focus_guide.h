#pragma once

#include "sky/star_focus.h"

#include <chrono>
#include <deque>
#include <optional>
#include <vector>

// Feature-147: focusing a wide lens by hand. Decides which exposure to try, which star to
// take, and what the widths of this star mean while the observer turns the lens.
//
// The exposure is set once for a star and then stays. A star that gets too bright for it looks
// wider than it is, but it is still smallest where the focus is best, and every other exposure
// would begin the comparison anew. How much it shows then depends on how far it is overexposed,
// so the exposure is chosen with room for a sharper star.
//
// It has no thread, no window and no camera. The owner does what work() and wantedExposure()
// ask for and brings the answers. Times are those at which an answer came, so that advice
// follows the observer's hand and not the clock of a recording.
class FocusGuide
{
public:
    using Time = std::chrono::steady_clock::time_point;

    enum class Say
    {
        Nothing,       // Not started.
        Searching,     // Tries exposures and looks for a star.
        NoStar,
        NoStarHere,    // Where the observer clicked.
        NotAlone,      // Another star is too close to the one that was clicked.
        Wait,          // The readings do not agree yet.
        TryATurn,      // The first steady reading.
        Sharper,
        Wider,
        CloseToBest,   // It got sharper, then wider, and is as small as the best again.
        SettingExposure, // For this star, once, before the lens is turned.
        TooFaint,      // Also with the longest exposure, or later with the one that was set.
        VerySmall,     // A very sharp star, or a hot pixel.
        Lost
    };
    enum class Work
    {
        None,
        Search,  // starsToFocus() of the next frame, then found().
        Measure  // starsNear() place() within kSurroundings in the next frame, then measured().
    };
    // The exposure of the camera, in seconds. Without a range it stays as it is.
    struct Exposure
    {
        double now{0}, shortest{0}, longest{0};
        [[nodiscard]] bool canChange() const { return now > 0 && longest > shortest; }
    };
    static constexpr double kLongest = 0.2; // Longer ones make the advice slow.
    // Twice as far as the star is looked for, to know what could be mistaken for it.
    static constexpr double kSurroundings = 2 * kFocusReach;

    // Find a star.
    void search(const Exposure& exposure);
    // The observer clicks a star. After Lost it is the same one, and the best width stays.
    void choose(QPointF place, double reach, const Exposure& exposure);
    void stop();

    [[nodiscard]] Work work() const;
    [[nodiscard]] QPointF place() const { return place_; }

    // An exposure to ask the camera for. Until exposureIs() no frame is used.
    [[nodiscard]] std::optional<double> wantedExposure() const { return wanted_; }
    void exposureIs(double seconds);
    // The observer has changed the camera. From now on the exposure is the observer's. Widths
    // are compared only with those of the same exposure, so the best one starts anew.
    void observerChangedCamera(double seconds);

    void found(std::vector<StarWidth> stars, int frameWidth, int frameHeight, Time now);
    void measured(const std::vector<StarWidth>& near, Time now);

    struct View
    {
        Say say{Say::Nothing};
        bool steady{false};          // The advice is of now.
        std::optional<double> now;   // The width of the star.
        std::optional<double> best;
        double widest{0};            // Of this star so far.
        bool overexposed{false};     // The star looks wider than it is.
        std::optional<QPointF> star;
        bool canChangeExposure{false};
    };
    [[nodiscard]] View view() const;

private:
    static constexpr int kRestless = 3;
    enum class Phase { Idle, Searching, Clicked, Following, Lost };
    struct Reading
    {
        StarWidth star;
        Time time;
    };
    // The lens at rest: the mean of what was read since it came to rest.
    struct Rest
    {
        double sum{0};
        int count{0};
        double margin{0}; // A smaller difference means nothing.
        [[nodiscard]] double width() const { return sum / count; }
    };
    struct Trial
    {
        StarWidth star;
        double exposure;
    };

    void forgetStar();
    void forgetReadings();
    void forgetWidths();
    void nextTrial();
    bool want(double seconds);
    bool wantLonger();
    [[nodiscard]] bool mayChangeExposure() const { return !fitted_ && !rest_ && !bestBefore_; }
    void fitExposure(const StarWidth& star);
    [[nodiscard]] bool alike(const StarWidth& star) const;
    [[nodiscard]] std::optional<StarWidth> sameStar(const std::vector<StarWidth>& near) const;
    void take(const StarWidth& star, const std::vector<StarWidth>& near, Time now);
    void judge();
    void rest(double width, double margin);

    Phase phase_{Phase::Idle};
    Say say_{Say::Nothing};
    Exposure exposure_;
    std::optional<double> wanted_;

    // Searching: the exposures still to try, and the stars of the first of two frames.
    std::vector<double> trials_;
    std::optional<std::vector<StarWidth>> firstLook_;
    std::optional<Trial> chosen_;

    // Following.
    QPointF place_;
    double clickReach_{0};
    std::deque<Reading> readings_;
    std::optional<StarWidth> last_;
    std::vector<QPointF> others_; // Alike enough to be mistaken for it, as seen from it.
    bool fitted_{false};  // The exposure is set for this star.
    int seenTimes_{0};    // With the present exposure.
    int missed_{0};       // In a row.
    int notSeen_{0};      // In this exposure.
    Time seen_{};
    int restless_{kRestless}; // Judgements in a row that found no agreement.
    std::optional<Rest> rest_;
    std::optional<double> bestBefore_; // Before the lens came to rest where it is now.
    double widest_{0};
    bool sharpened_{false}; // The best is sharper than something before it.
    int widened_{0};        // So many times the star got wider than the best.
};
