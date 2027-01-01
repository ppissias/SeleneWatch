#pragma once

#include "core/frame.h"
#include "timelapse/clip_avi.h"
#include "timelapse/clip_ser.h"
#include "timelapse/timelapse_settings.h"

#include <QtWidgets/QDialog>

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <optional>

class ClipTimeline;
class FineSleepResolution;
class PreviewWidget;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;
class SerReader;

// Tracks playback pacing and detects sustained slow playback in ClipViewerDialog.
// Pure state machine over caller-supplied steady-clock timestamps so tests can
// drive it deterministically without sleeping.
class ClipPlaybackPacer
{
public:
    // Warn when sustained playback falls more than 25% below the recorded rate,
    // and clear once it recovers to at least 85% (hysteresis avoids flicker).
    static constexpr double kSlowThreshold = 0.75;
    static constexpr double kRecoverThreshold = 0.85;
    static constexpr double kWindowSeconds = 1.0;
    static constexpr double kMinMeasureSeconds = 0.5;
    static constexpr int kMinSamples = 4;

    void reset(std::chrono::steady_clock::time_point now = {});
    // Schedules the initial wait right after Play starts on the current frame.
    [[nodiscard]] std::chrono::nanoseconds startWait(std::chrono::steady_clock::time_point now,
        double nextExpectedSeconds);
    // Records that one frame step with recorded duration expectedSeconds finished
    // rendering at wall time now. Returns how long to wait before the next frame.
    [[nodiscard]] std::chrono::nanoseconds recordStep(std::chrono::steady_clock::time_point now,
        double expectedSeconds, double nextExpectedSeconds);

    [[nodiscard]] bool isSlow() const { return slow_; }
    [[nodiscard]] double actualFps() const { return actualFps_; }
    [[nodiscard]] double recordedFps() const { return recordedFps_; }

private:
    struct Sample
    {
        std::chrono::steady_clock::time_point wall;
        double expectedSeconds{0.0};
    };

    std::deque<Sample> samples_;
    std::chrono::steady_clock::time_point nextFrameAt_{};
    bool slow_{false};
    double actualFps_{0.0};
    double recordedFps_{0.0};
};

// Feature-89: in-app SER recording viewer opened from reports. Plays a SER
// file with frame stepping and a range timeline, applies black/white levels
// with Gamma or colour-preserving Asinh stretch, supports wheel zoom and drag
// panning through PreviewWidget, lets the observer draw a crop at the
// current zoom, and exports the selected frame range to an animated GIF.
// Feature-94 adds the selected frames as an uncompressed AVI, and Feature-107
// the crop of the selected frames as an unprocessed SER. A worker thread writes
// both while a modal progress dialog shows.
// The SER file is only read; exports go to the path the observer chooses.
class ClipViewerDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit ClipViewerDialog(const QString& serPath, QWidget* parent = nullptr);
    ~ClipViewerDialog() override;

    [[nodiscard]] bool isValid() const { return valid_; }
    [[nodiscard]] QString errorText() const { return errorText_; }
    [[nodiscard]] int frameCount() const { return frameCount_; }
    [[nodiscard]] int currentFrame() const { return currentIndex_; }
    [[nodiscard]] int rangeStart() const { return rangeFirst_; }
    [[nodiscard]] int rangeEnd() const { return rangeLast_; }
    [[nodiscard]] double sourceFps() const { return sourceFps_; }
    [[nodiscard]] bool isPlaying() const { return playing_; }
    // Exports the current range, stretch curve and crop to outputPath. Used by
    // the Export button after its Save dialog and by tests.
    [[nodiscard]] bool exportGifToPath(const QString& outputPath, QString& error);
    // Exports the current range as an AVI with its CSV of frame times, and
    // returns when it is finished or cancelled. The window stays alive.
    [[nodiscard]] bool exportAviToPath(const QString& outputPath, QString& error);
    // The same for a SER with the crop of the current range, unprocessed.
    [[nodiscard]] bool exportSerToPath(const QString& outputPath, QString& error);

protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    void buildUi();
    bool openRecording();
    bool readFrame(int index);
    bool showFrame(int index, bool fromPlayback = false);
    void refreshToneImage();
    void playPause();
    void stopPlayback();
    void advancePlayback();
    [[nodiscard]] std::optional<int> nextPlaybackIndex() const;
    [[nodiscard]] double stepDurationSeconds(int fromIndex, int toIndex) const;
    void schedulePlaybackWait(std::chrono::nanoseconds wait);
    void updatePlaybackWarning();
    void stepFrame(int delta);
    void updateFrameLabel();
    void updateRangeControls();
    void updateToneControls();
    void updateZoomControls(double zoom, bool fitToWindow);
    void updateCropStatus();
    void updateDragTools();
    void onRegionSelected(const QRect& region);
    void clearCrop();
    void chooseGifOutput();
    void chooseAviOutput();
    void chooseSerOutput();
    void updateAviSummary();
    void updateSerSummary();
    // Runs write(progress, cancel) on a worker thread and returns when it is
    // done. The progress dialog's Cancel sets cancel. kind is "AVI" or "SER".
    void runExport(const QString& kind,
        const std::function<void(const std::function<void(int, int)>& progress, const std::atomic<bool>& cancel)>& write);
    [[nodiscard]] ClipSerExportOptions serOptions() const;
    [[nodiscard]] ClipAviExportOptions aviOptions() const;
    [[nodiscard]] VideoToneSettings currentTone() const;
    [[nodiscard]] QString suggestedGifPath() const;
    void setControlsEnabled(bool enabled);

    QString serPath_;
    QString errorText_;
    bool valid_{false};
    std::unique_ptr<SerReader> reader_;
    Frame frame_;
    int frameCount_{0};
    int currentIndex_{0};
    int rangeFirst_{0};
    int rangeLast_{0};
    double sourceFps_{10.0};
    double autoBlack_{0.0};
    double autoWhite_{1.0};
    bool playing_{false};
    bool exporting_{false};
    bool updatingTone_{false};
    bool updatingRange_{false};
    std::optional<TimelapseExportCrop> exportCrop_;
    QTimer* playTimer_{nullptr};
    ClipPlaybackPacer playbackPacer_;
    std::unique_ptr<FineSleepResolution> playbackTimerResolution_;

    PreviewWidget* preview_{nullptr};
    ClipTimeline* timeline_{nullptr};
    QLabel* infoLabel_{nullptr};
    QLabel* frameLabel_{nullptr};
    QLabel* zoomLabel_{nullptr};
    QLabel* cropStatus_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* playbackWarning_{nullptr};
    QPushButton* playBtn_{nullptr};
    QToolButton* prevBtn_{nullptr};
    QToolButton* nextBtn_{nullptr};
    QCheckBox* loopRange_{nullptr};
    QSpinBox* startSpin_{nullptr};
    QSpinBox* endSpin_{nullptr};
    QToolButton* setStartBtn_{nullptr};
    QToolButton* setEndBtn_{nullptr};
    QToolButton* fitBtn_{nullptr};
    QToolButton* zoom100Btn_{nullptr};
    QToolButton* zoom200Btn_{nullptr};
    QToolButton* zoom400Btn_{nullptr};
    QToolButton* drawCropBtn_{nullptr};
    QToolButton* clearCropBtn_{nullptr};
    QCheckBox* autoStretch_{nullptr};
    QDoubleSpinBox* blackLevel_{nullptr};
    QDoubleSpinBox* whiteLevel_{nullptr};
    QSlider* blackSlider_{nullptr};
    QSlider* whiteSlider_{nullptr};
    QComboBox* stretchCurve_{nullptr};
    QDoubleSpinBox* gamma_{nullptr};
    QDoubleSpinBox* asinhStretch_{nullptr};
    QSlider* gammaSlider_{nullptr};
    QSlider* asinhSlider_{nullptr};
    QWidget* gammaRow_{nullptr};
    QWidget* asinhRow_{nullptr};
    QSpinBox* gifFps_{nullptr};
    QPushButton* exportBtn_{nullptr};
    QComboBox* aviColour_{nullptr};
    QComboBox* aviFormat_{nullptr};
    QCheckBox* aviLevels_{nullptr};
    QLabel* aviSummary_{nullptr};
    QPushButton* aviExportBtn_{nullptr};
    QLabel* serSummary_{nullptr};
    QPushButton* serExportBtn_{nullptr};
};
