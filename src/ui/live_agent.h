#pragma once

#include "remote/agent_link.h"
#include "ui/live_trial.h"

#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QObject>
#include <QtCore/QRect>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class Guider;
class MainWindow;
class QTimer;
struct Frame;
struct DetectionMap;
struct DetectionSettings;
struct DetectionView;
struct TimelapseFinishResult;
struct TimelapseStatus;

// Feature-119, experimental: carries out what the observer's own agent asks for with
// "SeleneWatchCli live ...". It looks at the live picture, sets the camera, the lock,
// the guiding, the mask and the detection, and tries them. It does each step with the
// same functions as the window's own controls and keeps no settings of its own.
//
// It never starts a watch: a trial is a Monitoring of a few minutes in a folder of its
// own, and the observer starts the real one. Guiding that the agent turned on goes on in it. Settings change only in Preview. It has no
// command for slews, polar alignment, Watch together or the output folder.
//
// Everything runs on the window's thread; pictures and measurements are worked out on
// workers. A command that takes longer is a job. Only one job that changes something
// runs at a time; looking and measuring go on beside it.
class LiveAgent final : public QObject
{
    Q_OBJECT
public:
    explicit LiveAgent(MainWindow& window);
    ~LiveAgent() override;

    // One setting that the agent changed, for the list in the window and in "status".
    struct Change
    {
        QDateTime at;
        QString what, before, after;
    };

    // Opens the way in with a new code. False with the reason.
    bool open(QString& error);
    // Ends the job under way and closes the way in. Nothing answers afterwards.
    void close(const QString& why);
    [[nodiscard]] bool isOpen() const { return link_.isOpen(); }
    [[nodiscard]] QString code() const { return link_.code(); }
    // Stands in the shown prompt where the copied one has the code.
    static constexpr const char* kCodePlace = "CODE";
    // The agent has asked something since the way in was opened.
    [[nodiscard]] bool connected() const { return asked_; }
    [[nodiscard]] QString lastStep() const { return lastStep_; }
    [[nodiscard]] const std::vector<Change>& changes() const { return changes_; }
    [[nodiscard]] bool trialRunning() const { return trial_ != nullptr; }
    // Where pictures and trials go: the folder "agent" in the output folder.
    [[nodiscard]] QString folder() const;

    // The two texts for the observer to copy (mainwindow_agent.cpp). The first has kCodePlace in it.
    [[nodiscard]] QString setupPrompt() const;
    [[nodiscard]] QString questionPrompt() const;

    // The agent turned guiding on, and since then it has neither stopped by itself nor
    // been changed by the observer.
    [[nodiscard]] bool guides() const;
    // From the window: the observer has started a watch while guides() was true. The start of
    // the stream turned guiding off, and here it is turned on again as soon as the lock holds.
    void guideOnInWatch();
    // From the window: the observer used Calibrate, Start or Stop guiding, or Disconnect.
    void onObserverGuides();
    // From the window: each shown frame's measurements, a camera readback, each status of a
    // time-lapse and its end, in the order in which they happened.
    void onView(const DetectionView& view);
    void onCameraReadBack() { ++readBacks_; }
    void onTimelapseChanged(const TimelapseStatus& status);
    void onTimelapseFinished(const TimelapseFinishResult& result);

signals:
    // The connection, the last step or the list of changes.
    void changed();

private:
    using Reply = AgentLinkServer::Reply;
    // Asked again and again until it gives the answer. It may refuse by throwing.
    using Poll = std::function<std::optional<QJsonObject>()>;
    // A command that is not answered at once.
    struct Job
    {
        QString command;
        bool exclusive{false};
        Poll poll;
        std::function<void()> stop; // Undoes what it holds when it is ended early.
        Reply reply;                // Empty once "still running" was answered.
        QElapsedTimer waiting, running;
    };
    struct Trial;
    // Every start of the stream turns guiding off (safety rule 1). This turns it on again when
    // it was on before, but never after guiding has stopped by itself.
    struct KeptGuiding
    {
        int stopsBefore{0};
        QString stopped; // Why it stopped by itself. Then nothing more is asked of the mount.
        QElapsedTimer asked;
        void step(Guider& guider);
    };

    void ask(const QStringList& args, const Reply& reply);
    void startJob(const QString& command, bool exclusive, const Reply& reply, Poll poll, std::function<void()> stop = {});
    void step();
    void finish(Job& job, QJsonObject answer);
    void endJobs(const QString& why);
    void record(const QString& what, const QString& before, const QString& after);
    void requirePicture() const;
    void requireChangesAllowed() const;

    [[nodiscard]] QJsonObject help(const QStringList& args) const;
    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] QJsonObject cameraStatus() const;
    [[nodiscard]] QJsonObject guidingStatus() const;
    [[nodiscard]] QJsonObject timelapseStatus() const;
    [[nodiscard]] Poll look(QStringList args);
    [[nodiscard]] Poll measure(QStringList args);
    [[nodiscard]] Poll camera(QStringList args);
    [[nodiscard]] Poll aim(const QRect& area);
    [[nodiscard]] Poll lock(QStringList args);
    [[nodiscard]] Poll guide(QStringList args);
    [[nodiscard]] QJsonObject mask(QStringList args);
    [[nodiscard]] QJsonObject detect(const QStringList& args);
    [[nodiscard]] QJsonObject timelapse(const QStringList& args);
    [[nodiscard]] Poll noise(QStringList args);
    [[nodiscard]] Poll preview();
    [[nodiscard]] Poll trial(QStringList args);
    void endTrial();
    void stepWatchGuiding();
    void applyDetection(const DetectionSettings& settings);

    // Building blocks of the jobs.
    [[nodiscard]] Poll measureArea(const QRect& area, bool limb);
    [[nodiscard]] Poll collectFrames(int count, std::function<Poll(std::vector<std::shared_ptr<const Frame>>)> then);

    MainWindow& window_;
    AgentLinkServer link_;
    QTimer* timer_{nullptr};
    std::vector<std::unique_ptr<Job>> jobs_;
    // The answer of an exclusive job that nobody was waiting for any more.
    std::optional<QJsonObject> finished_;
    bool asked_{false};
    QString lastStep_;
    std::vector<Change> changes_;
    // The area measured last, which a trial's test flashes use.
    QRect area_;
    std::vector<QPoint> triggers_; // Of the last trial, for "look".
    std::shared_ptr<const DetectionMap> excluded_;
    int excludedWanted_{0};
    bool settling_{false}; // The camera has new settings and its picture is not steady yet.
    int readBacks_{0};
    int pictures_{0};
    std::shared_ptr<Trial> trial_;
    // Since the agent turned guiding on: how often it had stopped by itself until then.
    std::optional<int> guidesSince_;
    // While guiding is turned on again after the observer's start of a watch.
    std::optional<KeptGuiding> watchGuiding_;
    QElapsedTimer watchStarted_, guidingSteady_;
};
