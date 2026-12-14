#pragma once

#include "autotune/auto_tune.h"
#include "autotune/auto_tune_watch.h"

#include <QtCore/QRect>
#include <QtWidgets/QWidget>

#include <optional>
#include <vector>

class HistogramPlot;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QTableWidget;
class QToolButton;
class QVBoxLayout;

// Feature-26: the auto-tune panel, in its own window (Feature-28), opened by
// the Auto-tune button at the top of the Detection dock.
//
// Step 1 tunes the camera: once asked, the window sets exposure and gain live
// until the brightness is in the aim (Feature-34), and the panel lists each
// round. Step 2 watches sensitivity (K) and suggests a quiet K. For Moon
// flashes, Step 3 lets the observer choose tonight's point-source width
// (measured on the Moon's limb, estimated from typical seeing and configured
// optics, or off) for the nightly report's sharpness check, with instant
// Minimum patch guidance. The panel measures nothing itself; the window runs
// the measurements, applies what is asked, and tells the panel what is allowed.
class AutoTunePanel final : public QWidget
{
    Q_OBJECT
public:
    explicit AutoTunePanel(QWidget* parent = nullptr);

    // What the window allows now, and what is being tuned.
    struct Situation
    {
        TuneWorkflow workflow{TuneWorkflow::MoonFlashes};
        bool preview{false};      // Preview is running.
        bool camera{false};       // The source is a camera, not a recording.
        bool recording{false};    // A manual recording is running.
        bool testingTools{false};
        bool busy{false};         // A measurement is waiting or running.
        bool adapting{false};     // Detector is in its initial learning period.
        bool haveBox{false};      // Moon flashes: an earthshine box is drawn.
        bool canRestore{false};   // The camera loop changed settings that can be set back.
        QString twilight;         // Advice about the Sun's altitude; empty when none.
    };
    void setSituation(const Situation& situation);

    // Moon flashes: what the earthshine area is, or why only the box is measured.
    void setAreaText(const QString& text);
    // Feature-74: the measured area's histogram and statistics against the
    // aim; what names the area. Hidden without a histogram.
    void setAreaHistogram(const std::optional<AreaHistogram>& histogram, const TuneAim& aim, const QString& what);
    void setDrawingBox(bool on);
    [[nodiscard]] bool boxOnly() const;
    // Sky: the longest exposure auto-tune uses, in microseconds. Feature-35:
    // each sky watch has its own, which the window sets and saves.
    [[nodiscard]] double skyMaxExposureUs() const;
    void setSkyMaxExposureMs(double milliseconds);
    [[nodiscard]] double watchSeconds() const;

    // The current measurement's progress, or the last result's state.
    void setProgress(const QString& text, double progress, bool running);

    // Step 1: the camera. The loop's rounds, one line each; then the verdict,
    // warnings, and the rows left for the observer (Offset, the follower).
    void clearCameraRounds();
    void addCameraRound(const QString& text);
    void setCameraSuggestion(const CameraSuggestion& suggestion);
    void clearCamera(const QString& why);
    [[nodiscard]] std::vector<TuneRow> tickedCameraRows() const;

    // Step 2: K. A watch's rows replace the table; with only the live
    // detector measured, each Try K adds its row to the earlier ones.
    void setKResults(const TuneWatchStatus& status);
    void clearK(const QString& why);
    [[nodiscard]] std::optional<double> suggestedK() const;
    [[nodiscard]] double highestTestedK() const;
    // For the log line: the K values tested, their raw and remaining counts.
    [[nodiscard]] QString kRecord() const;

    // The flash check's result.
    void setCheckResult(const QString& text, std::optional<bool> caught);

    // Step 3 (Moon flashes): how tonight's point-source width is supplied for
    // the nightly report's sharpness check and instant Minimum patch guidance.
    enum class PointWidthMode { Off, Limb, Seeing };

    // Snapshot of Step 3's display and enablement state pushed by MainWindow.
    struct SharpnessState
    {
        PointWidthMode mode{PointWidthMode::Off};
        bool hasImageScale{false};   // Focal length and pixel size are known.
        QString opticsSummary;       // Configured focal length, pixel size and image scale.
        QString seeingPixelsText;    // Seeing converted to FWHM in pixels, or why unavailable.
        bool monoStream{true};       // False once a live colour/Bayer frame is confirmed.
        bool limbAvailable{false};   // Live mono stream running with frames.
        bool limbMeasuring{false};
        QString limbResult;          // Progress, measured result or failure reason.
        std::optional<QRect> limbBox;
        bool drawingLimbBox{false};
        QString activeSummary;       // What the nightly report uses right now.
        QString minPatchAdvice;      // Instant faint-flash footprint vs Minimum patch note.
        bool minPatchWarning{false}; // Highlight in amber when Minimum patch exceeds footprint.
    };

    [[nodiscard]] PointWidthMode pointWidthMode() const;
    [[nodiscard]] double seeingArcsec() const;
    void setSeeingArcsec(double arcsec);
    void setSharpnessState(const SharpnessState& state);

signals:
    void drawBoxToggled(bool on);
    void boxOnlyToggled(bool on);
    void tuneCameraRequested();
    void restoreCameraRequested();
    void applyCameraRequested();
    void watchRequested(bool higher);
    void tryKRequested(double k);
    void applyKRequested();
    void checkFlashRequested();
    void pointWidthModeChanged(AutoTunePanel::PointWidthMode mode);
    void seeingChanged(double arcsec);
    void configureOpticsRequested();
    void measureLimbRequested();
    void drawLimbBoxToggled(bool on);
    void clearLimbBoxRequested();
    void cancelRequested();
    void skyMaxExposureChanged(double milliseconds);

private:
    void showK();
    void updateButtons();

    Situation situation_;
    QLabel* aim_;
    QLabel* twilight_;
    QGroupBox* boxRow_;
    QToolButton* drawBox_;
    QCheckBox* boxOnly_;
    QLabel* area_;
    HistogramPlot* areaPlot_;
    QLabel* areaStats_;
    QPushButton* tuneCamera_;
    QPushButton* restoreCamera_;
    QLabel* cameraRounds_;
    QWidget* skyMaxRow_;
    QDoubleSpinBox* skyMax_;
    QLabel* cameraVerdict_;
    QVBoxLayout* cameraRowsLayout_;
    std::vector<std::pair<QCheckBox*, TuneRow>> cameraRows_;
    QLabel* cameraWarnings_;
    QPushButton* applyCamera_;
    QComboBox* length_;
    QPushButton* watch_;
    QPushButton* higher_;
    QWidget* tryRow_;
    QDoubleSpinBox* tryK_;
    QPushButton* tryButton_;
    QTableWidget* kTable_;
    QListWidget* events_;
    QLabel* kVerdict_;
    QPushButton* applyK_;
    QPushButton* checkFlash_;
    QLabel* checkResult_;
    QGroupBox* sharpnessBox_;
    QButtonGroup* widthModeGroup_;
    QRadioButton* modeLimb_;
    QRadioButton* modeSeeing_;
    QRadioButton* modeOff_;
    QPushButton* measureLimb_;
    QToolButton* drawLimbBox_;
    QToolButton* clearLimbBox_;
    QLabel* limbArea_;
    QLabel* limbResult_;
    QLabel* opticsSummary_;
    QPushButton* configureOptics_;
    QDoubleSpinBox* seeing_;
    QLabel* seeingPixels_;
    QLabel* pointWidthStatus_;
    QLabel* minPatchAdvice_;
    QLabel* status_;
    QProgressBar* progress_;
    QPushButton* cancel_;

    std::optional<CameraSuggestion> camera_;
    // Step 2's results: the rows shown, the watch length they are judged
    // against, and the observer's exclusions.
    std::vector<KRowResult> kRows_;
    double kWatchSeconds_{0};
    bool liveOnly_{false};
    double areaNoise_{0};
    PixelFormat format_{PixelFormat::Mono8};
    std::vector<TuneEventGroup> groups_;
    std::vector<bool> excluded_;
    KChoice choice_;
};
