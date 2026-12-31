#pragma once

#include "ui/flash_ready.h"
#include "ui/occultation_watch.h"

// What the program knows about the preparations of an asteroid occultation (Feature-144).
struct OccultationFacts
{
    using Time = std::chrono::system_clock::time_point;
    std::optional<KnownStar> star;
    QString lookingUp;   // What is asked just now. Empty when nothing is.
    QString starProblem; // Why the last question found nothing.
    QString starRemark;
    Time now{};
    std::optional<Time> predicted;
    Time from{}, until{};
    // At the predicted time, as seen from the observer's place. Empty without a place.
    std::optional<double> height, azimuth, sunHeight;

    bool preview{false}; // A camera runs in Preview.
    bool simulated{false};
    bool solving{false};
    QString goToProblem, solveProblem; // Why these buttons cannot be used now.
    StarWatch::View stars;
    double exposureSeconds{0}, framesPerSecond{0};
    size_t frameBytes{0};
    std::optional<uint64_t> freeBytes; // Above the disk reserve.

    bool mount{false}, calibrating{false}, calibrated{false}, guiding{false};
    bool lock{false}, lockHolds{false}; // On the guide star.
    QString guideStarProblem;           // Why the last look for a guide star found none.
    double guidingError{0};             // Pixels.

    bool comparing{false};
    OccultationNote::Clock clock;
    std::optional<std::chrono::seconds> clockAge;
    QString camera, settings;
    std::optional<CameraDelay> delay;

    OccultationWatch::State state{OccultationWatch::State::Off};
    QString recordProblem, result;
    uint64_t recordedFrames{0};
};

// The preparations in the order in which they are best done. It only judges the facts.
struct OccultationSteps
{
    enum Step { Star, Find, Exposure, Guiding, Clock, Delay, Record, Count };
    std::array<ReadyStep, Count> steps;
};
[[nodiscard]] OccultationSteps judgeOccultation(const OccultationFacts& facts);
// "in 3 h 12 min", "in 45 s", "12 s ago".
[[nodiscard]] QString untilText(std::chrono::system_clock::time_point time, std::chrono::system_clock::time_point now);
