#pragma once

#include "core/frame.h"
#include "detection/detection_mask.h"
#include "sky/focus_guide.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QObject>
#include <QtGui/QImage>

#include <chrono>
#include <future>
#include <utility>

class QTimer;
class Session;

// Feature-147: one focusing of a wide lens, from the search for a star until the observer
// leaves the tab. A worker reads the newest frame, FocusGuide decides, and the Session lends
// the exposure. stop() gives it back. Everything here runs on the window's thread.
class FocusRun final : public QObject
{
    Q_OBJECT
public:
    explicit FocusRun(Session& session, QObject* parent = nullptr);
    ~FocusRun() override;

    // range: what the camera offers, in seconds. Empty when its exposure cannot change now.
    using Range = std::optional<std::pair<double, double>>;
    void find(const Range& range, const DetectionMask& mask);
    void choose(QPointF place, double reach, const Range& range);
    void stop();
    [[nodiscard]] bool active() const { return active_; }

    void addFrame(const FramePtr& frame, bool settling);
    // The observer has changed the camera by hand: this stays, and nothing is put back.
    void observerChangedCamera();
    void cameraReadBack(double exposureSeconds);

    struct View
    {
        FocusGuide::View guide;
        QImage picture;  // The star and the sky around it, a pixel of the frame for each of its own.
        QString problem; // Why it cannot go on.
    };
    [[nodiscard]] View view() const;
    // The side of the picture, in pixels of the frame.
    static constexpr int kPicture = 48;

signals:
    void changed();

private:
    struct Found
    {
        std::vector<StarWidth> stars;
        QImage picture;
    };
    struct Job
    {
        std::future<Found> result;
        FocusGuide::Work work;
        FocusGuide::Time taken;
        int width, height;
        bool stale{false}; // The camera or the star is another one meanwhile.
    };

    void begin();
    void takeResult();
    void askCamera();

    Session& session_;
    QTimer* timer_;
    FocusGuide guide_;
    DetectionMask mask_;
    bool active_{false};
    bool byHand_{false};  // The observer's own change is not read back yet.
    std::optional<double> asked_;
    QDeadlineTimer answer_;
    std::optional<Job> job_;
    std::chrono::steady_clock::time_point lastReading_{};
    uint64_t lastFrame_{0};
    QImage picture_;
    QString problem_;
};
