#pragma once

#include "sky/star_finder.h"

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

// Feature-144: follows the chosen star through the preview, on a thread of its own. It gets
// only the newest frame, so it never holds up the camera or the window. First a solved
// picture tells which star it is. What it finds is for the mark in the picture and for the
// choice of the exposure; the recording does not depend on it.
class StarWatch
{
public:
    // A picture whose stars were solved.
    struct Solved
    {
        FramePtr frame;
        StarSolution solution{};
        std::chrono::system_clock::time_point utc;
        double exposureSeconds{0};
    };
    // How the star did in the last frames, up to 20 of them.
    struct Light
    {
        int frames{0};
        int notSeen{0};     // Frames in which it did not stand out.
        int overexposed{0};
        double ratio{0};    // Its light against the scatter of this light from frame to frame.
        double peak{0};     // Its brightest pixel, as a share of the camera's range.
    };
    struct View
    {
        bool marking{false};          // The solved picture is being looked at.
        std::optional<StarMark> mark; // Of the solved picture.
        std::optional<Solved> solved;
        // In the last frame.
        std::optional<QPointF> place;
        StarFollower::By by{StarFollower::By::Nothing};
        int others{0};
        int width{0}, height{0};
        uint64_t frame{0};
        std::optional<std::chrono::system_clock::time_point> time;
        Light light;
    };

    StarWatch();
    ~StarWatch();

    // Looks for the star in this picture and follows it from there on. database: the folder of ASTAP.
    void mark(const KnownStar& star, Solved solved, const std::filesystem::path& database);
    void forget();
    // settings: exposure and gain in any words. Other ones start the readings anew.
    void addFrame(FramePtr frame, const QString& settings);
    [[nodiscard]] View view() const;

private:
    struct Order
    {
        KnownStar star;
        Solved solved;
        std::filesystem::path database;
    };
    struct Reading
    {
        double light;
        double peak;
        bool seen, overexposed;
    };
    void work(std::stop_token stop);
    [[nodiscard]] static Light summary(const std::deque<Reading>& readings);

    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::optional<Order> order_;
    FramePtr newest_;
    QString newestSettings_;
    uint64_t run_{0}; // Another one after each mark() and forget().
    View view_;
    std::jthread thread_;
};
