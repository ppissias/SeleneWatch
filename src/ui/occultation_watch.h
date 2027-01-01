#pragma once

#include "recording/occultation_note.h"
#include "session/session.h"
#include "session/star_watch.h"

#include <QtCore/QObject>

// Feature-144: one asteroid occultation from the choice of the star to the finished files. It
// holds the star, the time, the mark, the recording and the comparisons of the clock
// together, also while its window is closed. The recording belongs to Preview: nothing
// searches the frames, and it ends by its own time.
//
// Everything here runs on the window's thread; tick() is called about twice a second.
class OccultationWatch final : public QObject
{
    Q_OBJECT
public:
    enum class State
    {
        Off,
        Waiting,   // The recording is scheduled.
        Recording,
        Finishing, // The clock is compared once more.
        Done
    };
    using Time = std::chrono::system_clock::time_point;
    // The camera as it is now.
    struct Camera
    {
        QString name;
        QString settings; // Size, exposure and gain in one line.
        bool live{false}; // Frames of now with a known time, and not a recording that is played.
        bool operator==(const Camera&) const = default;
    };

    explicit OccultationWatch(Session& session, QObject* parent = nullptr);

    // Another star forgets the mark. Ignored after the recording was switched on.
    void setStar(const std::optional<KnownStar>& star);
    [[nodiscard]] const std::optional<KnownStar>& star() const { return star_; }
    void setTime(std::optional<Time> predicted, std::chrono::seconds before, std::chrono::seconds after);
    [[nodiscard]] std::optional<Time> predicted() const { return predicted_; }
    [[nodiscard]] Time from() const { return predicted_.value_or(Time{}) - before_; }
    [[nodiscard]] Time until() const { return predicted_.value_or(Time{}) + after_; }
    void setClockServer(const QString& server) { server_ = server; }
    void setDelay(const std::optional<CameraDelay>& delay);
    [[nodiscard]] const std::optional<CameraDelay>& delay() const { return note_.delay; }

    // Which star is it, in this solved picture.
    void mark(StarWatch::Solved solved, const std::filesystem::path& database);
    void addFrame(const FramePtr& frame, bool settling, const Camera& camera);
    [[nodiscard]] StarWatch::View stars() const { return stars_.view(); }
    [[nodiscard]] const Camera& camera() const { return camera_; }
    // By the frames' own numbers and times, over the last seconds. 0 while not known.
    [[nodiscard]] double framesPerSecond() const { return rate_; }
    [[nodiscard]] size_t frameBytes() const { return frameBytes_; }

    // Switches the recording on: it starts at its time, or now when that has come. The reason
    // when it cannot.
    [[nodiscard]] QString record();
    [[nodiscard]] QString recordProblem() const;
    // Takes it back. A recording that runs is ended.
    void cancel();

    void compareClock();
    [[nodiscard]] bool comparingClock() const { return asked_ != Asked::Nothing; }
    // The last comparison, and how long ago. Empty when there was none.
    [[nodiscard]] const OccultationNote::Clock& clock() const { return note_.after.record.empty() ? note_.before : note_.after; }
    [[nodiscard]] std::optional<std::chrono::seconds> clockAge() const;

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] bool locked() const { return state_ == State::Waiting || state_ == State::Recording || state_ == State::Finishing; }
    // How the last recording went, in one or two sentences, and its folder.
    [[nodiscard]] const QString& result() const { return result_; }
    [[nodiscard]] const QString& folder() const { return folder_; }

    void tick(Time now = std::chrono::system_clock::now());

signals:
    // Something that the observer has to know, whichever window is open.
    void message(const QString& text);
    void finished(const QString& result);

private:
    enum class Asked { Nothing, Before, After };
    using Steady = std::chrono::steady_clock;

    void ask(Asked which);
    void takeClock();
    void takeMark(); // From the picture that was solved last into the note.
    void send();
    void finish();
    void stopWaiting(const QString& why);

    Session& session_;
    StarWatch stars_;
    std::optional<KnownStar> star_;
    std::optional<Time> predicted_;
    std::chrono::seconds before_{120}, after_{120};
    QString server_;
    OccultationNote note_;
    Camera camera_;
    bool test_{false};
    // Where the solved picture came from. Empty while there is none.
    struct Origin { QString camera; bool drawn; bool operator==(const Origin&) const = default; };
    std::optional<Origin> solvedWith_;
    // For the rate: a frame some seconds ago.
    struct Mile { uint64_t index; std::chrono::nanoseconds time; };
    std::optional<Mile> mile_;
    double rate_{0};
    size_t frameBytes_{0};

    State state_{State::Off};
    Asked asked_{Asked::Nothing};
    bool afterDone_{false};
    std::optional<Steady::time_point> clockAt_, endedAt_;
    std::optional<OccultationNote::Seen> lastSeen_;
    std::optional<OccultationNote> sent_;
    RecordingWriter::Status ended_;
    QString name_; // The folder of the recording, once it is made.
    QString result_, folder_;
};
