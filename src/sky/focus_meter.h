#pragma once

#include "sky/point_spread.h"
#include "sky/star_focus.h"

#include <chrono>
#include <deque>

// Feature-149. The telescope's meter belongs to the window thread. Only measure() runs
// in a worker. All times are steady clock times at the computer, including on replay.
class FocusMeter
{
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr auto history = std::chrono::minutes{3}; // Length of the graph.
    enum class Target { Looking, Edge, Star };
    enum class Mark { OtherStar, PictureMoved, CameraChanged };

    // A snapshot of the next task. A near search serves both clicks and tracking.
    struct Work
    {
        enum Kind { None, Edge, Search, Near } kind{None};
        QPointF place;
        double reach{0};
    };
    // A spot on the frame. Only the whole-picture search needs the sky test.
    struct Spot
    {
        StarWidth star;
        bool plain{false};
    };
    // The result contains no pixels and can be dropped if the task is stale.
    struct Result
    {
        FrameWidth edge;
        std::vector<Spot> spots;
    };
    // A dot and, when there is enough history, a point on the median line.
    struct Reading
    {
        Time time;
        double width;
        std::optional<double> median;
        QPointF centre; // Middle of the measured edge, in frame pixels.
    };
    // A change in the comparison. The graph and best value continue across it.
    struct Change
    {
        Time time;
        Mark mark;
    };
    // Everything shown in the tab and on the preview, owned by the meter.
    struct View
    {
        Target target{Target::Looking};
        bool nothing{false}, colour{false}, saturated{false}, missing{false}, badClick{false};
        std::optional<StarWidth> star;
        std::vector<QPointF> places;
        std::optional<double> now, best;
        std::deque<Reading> readings;
        std::deque<Change> marks;
    };

    void start(QSize size, bool colour);
    void edge(Time now);
    void click(QPointF place, double reach);
    void settling(bool active, Time now);
    void tick(Time now);
    [[nodiscard]] Work work(Time now) const;
    [[nodiscard]] static Result measure(const Frame& frame, Work task);
    void accept(const Result& result, Time now);
    [[nodiscard]] const View& view() const { return view_; }

private:
    void retry(Time now);
    void follow(StarWidth star, Time now, bool other);
    void read(double width, Time now, QPointF centre = {});
    void lookForStar(const std::vector<Spot>& spots, Time now);

    QSize size_;
    View view_;
    int tries_{0}, missed_{0};
    std::vector<Reading> trial_; // Show the first widths too, once the edge is chosen.
    bool settling_{false};
    Time retryAt_{}, messageUntil_{}, lastSeen_{};
    std::optional<Work> click_;
    std::optional<StarWidth> confirm_;
    std::optional<QPointF> reference_;
};
