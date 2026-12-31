#pragma once

#include "timelapse/fits_io.h"
#include "timelapse/timelapse_settings.h"
#include "timelapse/video_exporter.h"

#include <QtWidgets/QDialog>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

class CollapsibleSection;
class HistogramPlot;
class PreviewWidget;
class StackQualityPlot;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;
class QTimer;
class QToolButton;

// Post-capture time-lapse processing dialog (Results → Process
// time-lapse...). Lets the observer compare synchronized Before/After previews
// while adjusting optional stack re-alignment, linear sharpening, cloud
// brightness levelling, quality filtering with per-stack overrides, and
// MP4/GIF/SER video assembly on a background worker thread without modifying
// the original raw FITS stacks.
class ResharpenDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ResharpenDialog(QString timelapsesRoot, const QString& initialSessionDir = {},
        QWidget* parent = nullptr);
    ~ResharpenDialog() override;

    void openSession(const QString& sessionDir);

    // Distinct FITS float pixel bytes and unique FitsImage buffers currently
    // retained in memory by this dialog (shared pointers counted once).
    [[nodiscard]] size_t retainedFitsBytes() const;
    [[nodiscard]] int retainedFitsImageCount() const;
    [[nodiscard]] bool isReferenceProbeRunning() const { return probeRunning_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    using SharedFits = std::shared_ptr<const FitsImage>;

    void loadSelectedStack();
    void updatePreview();
    void schedulePreviewUpdate();
    void refreshSavedProfiles();
    [[nodiscard]] SharpeningSettings currentSharpening() const;
    [[nodiscard]] VideoToneSettings currentTone() const;
    void setControlsFromSettings(const SharpeningSettings& sharp, const VideoToneSettings& tone);
    void onApplyAll();
    // Feature-96: new stacks from the raw recordings, into a folder of their own.
    void rebuildFromRaw();
    void combineBothExposures();
    // A new session folder made from this one in the worker, which then opens.
    struct NewSession
    {
        QString folder; // empty when it failed
        QString error;
        QString done; // what was made, for the status line
        QStringList leftOut;
    };
    using JobProgress = std::function<void(int done, int total)>;
    void makeNewSession(const QString& doing, std::function<NewSession(const JobProgress&)> job);
    // Feature-99: report.html of the last processing run or of the opened folder.
    [[nodiscard]] QString reportFile() const;
    void cancelPendingExport();
    void setBusy(bool busy);
    void syncPreviewView(PreviewWidget* target, bool fitToWindow, double zoom, QPointF pan);
    void updateZoomControls(double effectiveZoom, bool fitToWindow);
    void updateQualityFilterControls();
    void updateSharpeningControls();
    void updateWaveletLayerLabels();
    void measurePsfFromLimb();
    void choosePsfImage();
    void setBlink(bool on);
    void updateToneControls();
    void refreshQualityFilter();
    void stepDroppedStack(int direction);
    void onStackTableItemChanged(QTableWidgetItem* item);
    [[nodiscard]] std::map<QString, bool> currentStackOverrides() const;
    [[nodiscard]] StackRealignMode currentRealignMode() const;
    [[nodiscard]] bool isRealignActive() const;
    // Every choice under Re-align, as the preview and the export use it.
    [[nodiscard]] StackAlignment currentAlignment() const;
    // Points and zones belong to the reference: shows it before one is drawn,
    // and keeps the automatic choice from replacing it afterwards.
    void showReferenceForEditing();
    void afterPointEdit();
    [[nodiscard]] int effectiveRealignRefIndex() const;
    [[nodiscard]] const FitsImage* ensureBestRawLoaded();
    [[nodiscard]] const FitsImage* ensureLoadedSharpened(int idx);
    [[nodiscard]] const FitsImage* ensureBestSharpened();
    [[nodiscard]] const FitsImage* ensureRealignReferenceLoaded(int refIdx);
    void releaseTransientPreviewBuffers();
    void cancelReferenceProbe();
    void startReferenceProbe(const QRect& statsCrop);
    void updateRealignControls();
    void updateRealignPointOverlay();
    void updateAfterHistogram();
    void invalidateRealignCache();
    void handleManualRegionDrawn(QRect region);
    void setExportCropFromPreview(const QRect& region);
    [[nodiscard]] QRect exportProcessingArea(const VideoToneSettings& tone) const;
    void updateExportCropControls();
    void updatePreviewDragTools();
    void setWorkflow(TimelapsePreset preset, bool fromUser, bool detectedFromSession = false);
    void rebuildBrightnessOptions(BrightnessLevellingMode preferred);
    void rebuildRealignOptions(StackRealignMode preferred);
    [[nodiscard]] QString featureBoxLegendLabel() const;
    [[nodiscard]] int highestQualityStackIndex() const;

    QString timelapsesRoot_;
    QString sessionDir_;
    bool hasOriginalStacks_{false};
    bool hasSharpenedStacks_{false};
    QString lastOutputDir_;
    std::vector<QString> stackFiles_;
    std::vector<double> stackQualities_;
    std::vector<std::optional<bool>> stackManualOverrides_;
    std::vector<StackFilterDecision> filterDecisions_;
    int bestStackIndex_{-1};
    std::optional<QRect> sessionOverlap_;
    SharedFits loadedRaw_;
    int loadedRawIdx_{-1};
    SharedFits loadedSharpened_;
    int loadedSharpenedIdx_{-1};
    SharedFits bestRaw_;
    SharedFits bestSharpened_;
    int bestSharpenedIdx_{-1};
    std::optional<FitsImage> cachedBestApplied_;
    SharpeningSettings cachedBestSharpSettings_;
    VideoToneSettings cachedBestMaskTone_;
    bool cachedBestAppliedValid_{false};
    std::vector<SavedSharpeningProfile> savedProfiles_;
    bool updating_{false};
    QImage cachedBeforeImg_;
    double cachedBeforeBlack_{-1.0};
    double cachedBeforeWhite_{-1.0};
    double cachedBeforeGamma_{-1.0};
    StretchCurve cachedBeforeCurve_{StretchCurve::Gamma};
    double cachedBeforeAsinh_{-1.0};
    std::array<double, 3> cachedBeforeChannelBlack_{-1.0, -1.0, -1.0};
    bool cachedBeforeAutoStretch_{false};
    QRect cachedBeforeCrop_;
    QRect lastPreviewCrop_;
    std::optional<QRect> manualRegion_;
    std::optional<TimelapseExportCrop> exportCrop_; // Full coordinates of the After stack.

    std::optional<QRect> realignBox_;
    AlignmentPointEditor pointEditor_; // hand-placed points and exclusion zones
    int realignRefIndex_{-1};
    int realignRefRawIdx_{-1};
    SharedFits realignRefRaw_;
    bool cachedAlignedValid_{false};
    int cachedAlignedStackIdx_{-1};
    int cachedAlignedRefIdx_{-1};
    StackAlignment cachedAlignment_;
    uint64_t realignRevision_{0};
    SessionAlignResult cachedAlignedResult_;

    // The reference's alignment points, and the choices they were made with.
    AlignmentPoints realignRefPoints_;
    StackAlignment realignPointsFor_;
    int realignPointsRefIdx_{-1};
    bool realignPointsValid_{false};

    QTimer* previewTimer_{nullptr};
    TimelapsePreset workflow_{TimelapsePreset::Moon};
    bool workflowDetectedFromSession_{false};
    QLabel* sessionLabel_{nullptr};
    QPushButton* browseBtn_{nullptr};
    QComboBox* stackCombo_{nullptr};
    QToolButton* workflowMoonBtn_{nullptr};
    QToolButton* workflowPlanetBtn_{nullptr};
    QToolButton* workflowFixedBtn_{nullptr};
    QLabel* workflowHint_{nullptr};
    QComboBox* profileCombo_{nullptr};
    QPushButton* saveProfileBtn_{nullptr};
    QPushButton* deleteProfileBtn_{nullptr};

    CollapsibleSection* framesSection_{nullptr};
    CollapsibleSection* sharpeningSection_{nullptr};
    CollapsibleSection* stretchSection_{nullptr};
    CollapsibleSection* dualRegionSection_{nullptr};
    CollapsibleSection* exportSection_{nullptr};
    QFormLayout* qualForm_{nullptr};
    QWidget* qualThreshRow_{nullptr};
    QFormLayout* stretchForm_{nullptr};

    QWidget* realignGroupWidget_{nullptr};
    QComboBox* realignMode_{nullptr};
    QWidget* realignBoxRow_{nullptr};
    QToolButton* drawFeatureBoxBtn_{nullptr};
    QToolButton* clearFeatureBoxBtn_{nullptr};
    QWidget* realignExclusionRow_{nullptr};
    QToolButton* drawExclusionBtn_{nullptr};
    QToolButton* clearExclusionBtn_{nullptr};
    QWidget* realignPointsRow_{nullptr};
    QCheckBox* showPoints_{nullptr}; // points and zones on the previews; the alignment uses them either way
    QToolButton* editPointsBtn_{nullptr};
    QToolButton* undoPointsBtn_{nullptr};
    QToolButton* clearPointsBtn_{nullptr};
    QToolButton* automaticPointsBtn_{nullptr};
    QSpinBox* autoPointCount_{nullptr};
    QSpinBox* autoPointSpacing_{nullptr};
    QSpinBox* autoPointRectangleSize_{nullptr};
    QWidget* realignRefRow_{nullptr};
    QToolButton* setRealignRefBtn_{nullptr};
    QWidget* realignOptsBox_{nullptr};
    QWidget* correctRotationRow_{nullptr};
    QCheckBox* correctRotation_{nullptr};
    QCheckBox* saveAlignedStacks_{nullptr};
    QLabel* realignStatus_{nullptr};

    QComboBox* deconvMethod_{nullptr};
    QWidget* deconvBox_{nullptr};
    QFormLayout* deconvForm_{nullptr};
    QComboBox* psfShape_{nullptr};
    QWidget* psfSigmaRow_{nullptr};
    QDoubleSpinBox* psfSigma_{nullptr};
    QSlider* psfSigmaSlider_{nullptr};
    QToolButton* measureLimbBtn_{nullptr};
    QLabel* psfStatus_{nullptr};
    QWidget* moffatBetaRow_{nullptr};
    QDoubleSpinBox* moffatBeta_{nullptr};
    QSlider* moffatBetaSlider_{nullptr};
    QWidget* psfImageRow_{nullptr};
    QLabel* psfImageLabel_{nullptr};
    QToolButton* psfImageBrowse_{nullptr};
    QString psfImagePath_;
    QWidget* deconvIterationsRow_{nullptr};
    QSpinBox* deconvIterations_{nullptr};
    QDoubleSpinBox* deconvRegularization_{nullptr};
    QSlider* deconvRegularizationSlider_{nullptr};
    QCheckBox* deconvDeringing_{nullptr};
    QComboBox* sharpMethod_{nullptr};
    QWidget* waveletsBox_{nullptr};
    QComboBox* waveletPreset_{nullptr};
    QComboBox* waveletScales_{nullptr};
    std::array<QLabel*, SharpeningSettings::kWaveletLayers> waveletLayerLabels_{};
    std::array<QDoubleSpinBox*, SharpeningSettings::kWaveletLayers> waveletStrength_{};
    std::array<QSlider*, SharpeningSettings::kWaveletLayers> waveletStrengthSlider_{};
    std::array<QDoubleSpinBox*, SharpeningSettings::kWaveletLayers> waveletDenoise_{};
    QCheckBox* waveletSharedThreshold_{nullptr};
    QWidget* usmBox_{nullptr};
    QDoubleSpinBox* radius_{nullptr};
    QSlider* radiusSlider_{nullptr};
    QDoubleSpinBox* amount_{nullptr};
    QSlider* amountSlider_{nullptr};
    QDoubleSpinBox* threshold_{nullptr};
    QSlider* thresholdSlider_{nullptr};
    QDoubleSpinBox* denoise_{nullptr};
    QSlider* denoiseSlider_{nullptr};
    QDoubleSpinBox* haloGuard_{nullptr};
    QSlider* haloGuardSlider_{nullptr};
    QWidget* luminanceOnlyRow_{nullptr};
    QCheckBox* luminanceOnly_{nullptr};
    QWidget* sharpenRegionOnlyRow_{nullptr};
    QCheckBox* sharpenRegionOnly_{nullptr};

    QCheckBox* autoStretch_{nullptr};
    QWidget* neutralizeBgRow_{nullptr};
    QCheckBox* neutralizeBg_{nullptr};
    QDoubleSpinBox* blackLevel_{nullptr};
    QSlider* blackSlider_{nullptr};
    QDoubleSpinBox* whiteLevel_{nullptr};
    QSlider* whiteSlider_{nullptr};
    QComboBox* stretchCurve_{nullptr};
    QWidget* gammaRow_{nullptr};
    QDoubleSpinBox* gamma_{nullptr};
    QSlider* gammaSlider_{nullptr};
    QWidget* asinhRow_{nullptr};
    QDoubleSpinBox* asinhStretch_{nullptr};
    QSlider* asinhSlider_{nullptr};
    QComboBox* regionMaskMode_{nullptr};
    QWidget* regionControlsBox_{nullptr};
    QWidget* autoMaskRow_{nullptr};
    QDoubleSpinBox* autoMaskThreshold_{nullptr};
    QSlider* autoMaskSlider_{nullptr};
    QWidget* manualMaskRow_{nullptr};
    QToolButton* drawRegionBtn_{nullptr};
    QToolButton* clearRegionBtn_{nullptr};
    QLabel* manualMaskStatus_{nullptr};
    QSpinBox* maskMarginPx_{nullptr};
    QSpinBox* maskFeatherPx_{nullptr};
    QDoubleSpinBox* outerAsinh_{nullptr};
    QSlider* outerAsinhSlider_{nullptr};
    QDoubleSpinBox* outerGain_{nullptr};
    QSlider* outerGainSlider_{nullptr};
    QDoubleSpinBox* outerBlackOffset_{nullptr};
    QSlider* outerBlackSlider_{nullptr};
    QDoubleSpinBox* outerDenoise_{nullptr};
    QCheckBox* removePlanetGlow_{nullptr}; // Planet only.
    QWidget* removePlanetGlowRow_{nullptr};
    QSlider* outerDenoiseSlider_{nullptr};
    QCheckBox* showMaskOverlay_{nullptr};
    QComboBox* brightnessLevel_{nullptr};
    QComboBox* qualityMode_{nullptr};
    QDoubleSpinBox* minQualityPct_{nullptr};
    QDoubleSpinBox* keepBestPct_{nullptr};
    QDoubleSpinBox* minQualityAbs_{nullptr};
    StackQualityPlot* qualityPlot_{nullptr};
    QLabel* qualitySummary_{nullptr};
    QToolButton* prevDroppedBtn_{nullptr};
    QToolButton* nextDroppedBtn_{nullptr};
    QToolButton* inspectStacksBtn_{nullptr};
    QToolButton* resetOverridesBtn_{nullptr};
    QWidget* stackListBox_{nullptr};
    QTableWidget* stackTable_{nullptr};
    bool updatingTable_{false};
    QCheckBox* cropOverlap_{nullptr};
    QToolButton* drawExportCropBtn_{nullptr};
    QToolButton* clearExportCropBtn_{nullptr};
    QWidget* exportCropOptions_{nullptr};
    QLabel* exportCropStatus_{nullptr};
    QComboBox* exportSampling_{nullptr};
    QComboBox* exportCropScope_{nullptr};
    bool exportBusy_{false};
    QSpinBox* fps_{nullptr};
    QComboBox* mp4Quality_{nullptr};
    QCheckBox* writeMp4_{nullptr};
    QCheckBox* writeGif_{nullptr};
    QCheckBox* writeSer_{nullptr};
    QCheckBox* stretchSer_{nullptr};
    QWidget* stretchSerRow_{nullptr};
    QCheckBox* rebuildVideoOnly_{nullptr};

    QToolButton* zoomFitBtn_{nullptr};
    QToolButton* zoom100Btn_{nullptr};
    QToolButton* zoom200Btn_{nullptr};
    QToolButton* zoom400Btn_{nullptr};
    QLabel* zoomReadout_{nullptr};
    // Feature-84: Blink alternates After with Before in the After pane.
    QToolButton* blinkBtn_{nullptr};
    QTimer* blinkTimer_{nullptr};
    bool blinkShowsBefore_{false};
    QImage afterImage_;
    QGroupBox* afterBox_{nullptr};
    PreviewWidget* beforeView_{nullptr};
    PreviewWidget* afterView_{nullptr};
    QGroupBox* afterHistogramBox_{nullptr};
    HistogramPlot* afterHistogram_{nullptr};
    QLabel* afterHistogramStats_{nullptr};
    bool syncingView_{false};
    QProgressBar* progressBar_{nullptr};
    QLabel* statusLabel_{nullptr};
    QPushButton* applyBtn_{nullptr};
    QPushButton* cancelBtn_{nullptr};
    QPushButton* openDirBtn_{nullptr};
    QPushButton* openReportBtn_{nullptr};

    uint64_t probeGeneration_{0};
    bool probeRunning_{false};
    // GUI thread only. Keep the requested settings until the current scan selects a reference.
    std::function<void()> pendingAutoExport_;
    bool userChangedStackSinceOpen_{false};
    bool userChangedRealignRefSinceOpen_{false};
    std::shared_ptr<std::atomic<bool>> probeCancel_;
    std::jthread probeWorker_;

    std::atomic<bool> cancelFlag_{false};
    QPushButton* rebuildRawBtn_{nullptr};
    QPushButton* combineBtn_{nullptr};
    bool canRebuildRaw_{false};
    bool canCombine_{false};
    std::jthread worker_;
};
