#pragma once

#include "core/frame.h"
#include "core/known_star.h"
#include "core/stream_info.h"
#include "recording/frame_timing.h"
#include "sky/plate_solve.h"

#include <QtCore/QPointF>
#include <QtCore/QString>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

// The delay of a camera, measured by the observer with a light of known time: from the end
// of an exposure to the time that SeleneWatch gives the frame. It depends on the settings
// of the camera and on the place on the sensor.
struct CameraDelay
{
    double ms{0}, uncertaintyMs{0};
    QString where;    // On the sensor, in the observer's words.
    QString settings; // Of the camera while it was measured.
    QString measured; // The date.
    bool operator==(const CameraDelay&) const = default;
};

// Everything about the camera on which its delay can depend, in one line: to show it, and to see
// later whether a measured delay belongs to other settings. What a camera does not tell is left out.
[[nodiscard]] QString cameraSettingsText(const Frame& frame, const StreamInfo& info, std::optional<double> gain);

// Feature-144: what is known about the recording of an occultation, for occultation.txt and
// the two pictures beside recording.ser. It only tells. The video, its times and frames.txt
// stay as they are, and other programs measure the star.
struct OccultationNote
{
    // One comparison with the time server.
    struct Clock
    {
        std::string record;             // As in recording.txt. Empty: not made.
        std::optional<double> offsetMs; // Server minus PC.
        double roundTripMs{0};
        bool operator==(const Clock&) const = default;
    };
    // The star's place in one frame.
    struct Seen
    {
        uint64_t frame{0};
        QPointF place;
        QString by; // How it was found.
        bool operator==(const Seen&) const = default;
    };
    KnownStar star;
    std::optional<std::chrono::system_clock::time_point> predicted, from, until; // The middle, and what was asked for.
    // From the solved picture, when the star was marked.
    FramePtr field;
    std::optional<StarSolution> solution;
    std::chrono::system_clock::time_point solvedAt{};
    double solvedExposure{0};
    QPointF place;
    bool identified{false};
    int compared{0};
    QString remark;
    // During the recording.
    std::vector<Seen> seen;
    QString light;            // How well the star stood out before the recording.
    double exposureSeconds{0};
    QString camera, settings; // As the recording was made.
    std::optional<CameraDelay> delay;
    Clock before, after;
    bool test{false};
};

// What was recorded.
struct RecordedSpan
{
    std::optional<std::chrono::system_clock::time_point> first, last;
    uint64_t frames{0}, missing{0};
    FrameTiming timing;
    QString ended; // Empty while it runs.
};

// From the time in recording.ser to the middle of the exposure. Three separate terms.
struct TimeTerms
{
    std::optional<double> clockMs, delayMs, exposureMs; // To be added, with their signs.
    double uncertaintyMs{0};                            // Of the first two, when both are known.
    [[nodiscard]] std::optional<double> sumMs() const;
};
[[nodiscard]] TimeTerms timeTerms(const OccultationNote& note);
// Why the recording may not hold what was asked for. Empty when nothing speaks against it.
[[nodiscard]] QString coverageProblem(const OccultationNote& note, const RecordedSpan& span);
[[nodiscard]] QString occultationText(const OccultationNote& note, const RecordedSpan& span);
// Writes occultation.txt, and star.png with star_marked.png when wanted. False with the reason.
bool saveOccultation(const QString& folder, const OccultationNote& note, const RecordedSpan& span, bool pictures, QString& error);
