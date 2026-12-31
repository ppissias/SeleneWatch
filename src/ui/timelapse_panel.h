#pragma once

#include "timelapse/timelapse_settings.h"
#include "timelapse/timelapse_session.h"

#include <QtCore/QDateTime>
#include <QtCore/QRect>
#include <QtGui/QImage>
#include <QtWidgets/QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTimer;
class QToolButton;
class ModeHeaderBadge;

// Right-sidebar panel for Mode: Time-lapse. Owns persisted time-lapse burst,
// lunar anchor, and transit-watch controls; forwards start/stop, processing, and
// anchor-drawing requests to MainWindow and displays live TimelapseSession
// progress, telemetry, and warnings without touching capture threads directly.
class TimelapsePanel : public QWidget
{
    Q_OBJECT
public:
    explicit TimelapsePanel(QWidget* parent = nullptr);

    [[nodiscard]] TimelapseSettings settings() const;
    void setSettings(const TimelapseSettings& settings);
    // As if the observer had set them: also saved for the next night.
    void applySettings(const TimelapseSettings& settings);
    void setTransitOptions(bool moonWatch, bool hasSavedSettings, bool editable, bool stabilized = false);
    // Feature-141: only a live camera can change its exposure between two bursts.
    void setLiveCamera(bool live);
    void setLongExposure(double seconds);

    void setStreamInfo(bool running, bool monitoring, bool recording, bool timeLapsing,
        double estimatedFps, int frameWidth, int frameHeight, int bytesPerPixel, int stackChannels, bool hasLock,
        bool finalizing = false);

    void setLunarAnchor(const std::optional<QRect>& rect);
    [[nodiscard]] bool selectingAnchor() const;
    void setSelectingAnchor(bool active);
    void cancelAnchorSelection();

    void updateStatus(const TimelapseStatus& status);
    void onSessionFinished(const TimelapseFinishResult& result);
    void clearRunVisuals();
    void refreshTheme();

signals:
    void startRequested();
    void stopRequested();
    void processRequested(const QString& sessionDir);
    void configureTransitsRequested();
    void findExposuresRequested();
    void anchorSelectionChanged(bool active);
    void anchorChanged(const std::optional<QRect>& rect);
    void stackCompleted(int stackNumber, const QImage& image, const QString& summary);
    void runVisualsCleared();

private:
    [[nodiscard]] TimelapsePreset selectedPreset() const;
    void loadBurstSettings(TimelapsePreset preset, bool resetFrameSelection);
    void updateFramingControls();
    void showAnchor();
    void updateEstimates();
    void updateTransitControls();
    void updateLongExposureControls();
    // Planet, a live camera and an exposure set.
    [[nodiscard]] bool twoExposures() const;
    [[nodiscard]] int estimatedKeptFrames() const;
    [[nodiscard]] double rawSerGiBPerHour() const;
    // Asks the observer to confirm turning raw SER bursts on; true when confirmed.
    bool confirmRawSer();
    void loadFromQSettings();
    void saveToQSettings() const;

    bool updating_{false};
    bool running_{false};
    bool monitoring_{false};
    bool recording_{false};
    bool timeLapsing_{false};
    bool finalizing_{false};
    bool moonWatch_{true};
    bool transitEditable_{true};
    bool transitSettingsSaved_{false};
    bool transitStabilized_{false};
    double estimatedFps_{30.0};
    int frameWidth_{640};
    int frameHeight_{480};
    int bytesPerPixel_{1};
    int stackChannels_{1};
    bool hasLock_{false};
    bool liveCamera_{true};
    std::optional<QRect> lunarAnchor_;

    ModeHeaderBadge* modeHeader_{nullptr};
    QFormLayout* form_{nullptr};
    QComboBox* preset_{nullptr};
    QDoubleSpinBox* interval_{nullptr};
    QDoubleSpinBox* window_{nullptr};
    QDoubleSpinBox* longExposure_{nullptr}; // ms
    QDoubleSpinBox* longWindow_{nullptr};
    QLabel* longHelp_{nullptr};
    QPushButton* findExposures_{nullptr};
    QDoubleSpinBox* keepPercent_{nullptr};
    QSpinBox* maxFrames_{nullptr};
    QCheckBox* cropToLock_{nullptr};
    QToolButton* selectAnchor_{nullptr};
    QPushButton* clearAnchor_{nullptr};
    QLabel* anchorLabel_{nullptr};

    QComboBox* stopKind_{nullptr};
    QSpinBox* targetStacks_{nullptr};

    QCheckBox* saveRawSer_{nullptr};
    QCheckBox* watchTransits_{nullptr};
    QCheckBox* alignTiles_{nullptr};
    QLabel* transitHelp_{nullptr};
    QPushButton* configureTransits_{nullptr};
    QLabel* estimateLabel_{nullptr};

    QPushButton* startStopButton_{nullptr};
    QPushButton* processButton_{nullptr};
    QPushButton* openTransitsButton_{nullptr};

    QProgressBar* progressBar_{nullptr};
    QLabel* timingLabel_{nullptr};
    QLabel* transitStatus_{nullptr};
    QLabel* statsLabel_{nullptr};
    QLabel* warningLabel_{nullptr};

    QString lastSessionDir_;
    QString lastTransitFolder_;
    int lastSeenStacks_{0};
};
