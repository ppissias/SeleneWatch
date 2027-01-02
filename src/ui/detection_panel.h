#pragma once

#include "autotune/auto_tune_watch.h"
#include "core/capture_settings.h"
#include "detection/detection_result.h"
#include "display/lunar_atlas.h"
#include "settings/watch_settings.h"

#include <QtCore/QRect>
#include <QtGui/QImage>
#include <QtWidgets/QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QToolButton;
class CollapsibleSection;
class MeterSlider;
class ModeHeaderBadge;
class OverlayLegendBar;
class PeakHistory;

// The observer's trigger controls and a read-only view of source-thread
// measurements. It never calls the detector or accesses its live buffers.
//
// Feature-11: the target, Moon or Sky, is chosen at the top. In Sky mode the
// panel also shows the large-brightening share, the release limit and the
// mask. Its settings carry those only in Sky mode; on the Moon they are off.
// The window owns which settings belong to which target. Feature-31: the
// watch is the Moon's flashes, the Moon's shadows or the sky; the large
// darkening is shown for the shadows, the brightness ceiling for the flashes.
// Feature-45: the controls and readouts at the top are for the change the
// watch looks for. In the shadows' watch, Maximum patch and Maximum box /
// patch are the dark patch limits, and the readouts show falls.
class DetectionPanel : public QWidget
{
    Q_OBJECT
public:
    explicit DetectionPanel(QWidget* parent = nullptr);
    [[nodiscard]] DetectionSettings settings() const;
    void setSettings(const DetectionSettings& settings);
    [[nodiscard]] DetectionOverlay overlay() const;
    void setView(const DetectionView& view);
    // The current capture state can change while no new exposure is ready.
    void setMonitoring(bool monitoring);
    // Feature-44: while a time-lapse runs, lock editing and state
    // clearly whether shadow/transit monitoring is active between bursts.
    void setTimeLapseState(bool active, bool watchingTransits, const QString& statusDetail = {});
    // Feature-93: live status label shown on the Watch together button in Flashes mode.
    void setCollabStatus(const QString& text, bool active);
    // Feature-131: how many preparations are done, on the Get ready button.
    void setReadiness(int done, int of);
    // The same as the panel's own controls, for the buttons of Get ready.
    void turnOnStabilization();
    void showLeftOut(bool on);
    void toggleNoiseMeasurement();
    // Updates the "Determine Lunar Coordinates" button and live status line in Flashes mode.
    // tone: 0=neutral, 1=working, 2=locked, 3=lost/warning.
    void setLunarCoordsState(bool buttonEnabled, const QString& buttonText,
        const QString& statusText, int statusTone);
    void refreshTheme();
    [[nodiscard]] QImage overlayImage() const;

    // The target whose settings the panel holds. The choice box only asks
    // for another one; the window saves these settings, then sets it.
    [[nodiscard]] Target target() const;
    // Feature-31: what is watched, of which the target is the Moon or the sky.
    [[nodiscard]] Watch watch() const;
    // The watch as the choice box names it (Feature-47's status page).
    [[nodiscard]] QString watchTitle() const;
    // Set before the watch's settings. Does not announce it.
    void setWatch(Watch watch);
    // The target changes only while the stream is stopped.
    void setTargetEditable(bool editable);
    // Adds a shape, in frame pixels, to the mask. False when the mask is
    // full, the shape has fewer than three or too many corners, or the
    // target is not the sky.
    bool addMaskShape(const MaskShape& shape);
    bool addMaskRect(QRect rect);
    [[nodiscard]] bool drawingMask() const;
    void setDrawingMask(bool on);

    [[nodiscard]] SkyExtras skyExtras() const;
    void setSkyExtras(const SkyExtras& extras);
    // What the exposure follower found; empty hides it.
    void showFollow(const QString& text);
    // Feature-36: shown for the slow sky watch; changed only outside Monitoring.
    [[nodiscard]] WatchTimelapse watchTimelapse() const;
    void setWatchTimelapse(const WatchTimelapse& timelapse);
    void setWatchTimelapseEditable(bool editable);
    // Feature-100: the search for faint flashes, with the flashes watch only.
    [[nodiscard]] bool faintSearch() const;
    void setFaintSearch(bool on);
    // Feature-148: the search for faint meteors, with the fast sky watch only, and its line.
    [[nodiscard]] bool faintMeteors() const;
    void setFaintMeteors(bool on);
    void showFaintMeteors(const QString& text);
    void setFaintSearchEditable(bool editable); // Both.
    // Feature-109: the noise measurement as far as it is, or its result. The
    // window starts it and passes it on; an empty status clears it.
    void setNoiseMeasurement(const TuneWatchStatus& status);
    // Tonight's width of a point of light in pixels, 0 when it is not known.
    void setPointWidth(double pixels);
    // Whether a measurement can start now: a stream runs in Preview.
    void setNoiseMeasurable(bool possible);
    [[nodiscard]] bool showLunarCoordsOverlay() const;
    [[nodiscard]] LunarAtlasSolverMode lunarCoordsSolverMode() const;
    void setLunarCoordsSolverMode(LunarAtlasSolverMode mode);

    // Named detection profiles (saved per target; Sky horizon mask is optional).
    void reloadProfiles();
    bool saveCurrentProfile(const QString& name, bool includeMask = false);
    bool applyProfile(const QString& name);
    bool deleteProfile(const QString& name);

signals:
    void meteorOnlyChanged(bool enabled);
    void skyExtrasChanged();
    void watchTimelapseChanged();
    void faintSearchChanged();
    void faintMeteorsChanged();
    void settingsChanged();
    // Feature-109.
    void noiseMeasurementRequested();
    void noiseMeasurementCancelled();
    void noiseSettingsUsed(const NoiseSuggestion& used);
    void displayChanged();
    // The observer chose another watch in the choice box.
    void watchRequested(Watch watch);
    void maskDrawingChanged(bool drawing);
    // Feature-131: open the list of preparations.
    void getReadyRequested();
    // Feature-93: open the collaborative lunar flash watching window from Flash Monitoring.
    void watchTogetherRequested();
    // Request a deep stabilized offline lunar plate solve ("before solve") in Flashes mode.
    void determineLunarCoordsRequested();
    // Toggle the visual-confirmation lunar coordinate overlay on the Flashes preview.
    void showLunarCoordsOverlayChanged(bool visible);

private:
    void showWatchedChange();
    void updateExcludedMaskAvailability();
    void controlsChanged(bool maximumChanged = false);
    void settingsEdited();
    void showFineRange();
    void showNoise();
    [[nodiscard]] std::optional<NoiseSuggestion> noiseSuggestion() const;
    void updateDecision();
    void showMask();
    void onSaveProfileClicked();
    void onDeleteProfileClicked();
    void onProfileComboChanged(int index);

    ModeHeaderBadge* modeHeader_;
    QWidget* readyRow_{nullptr};
    QPushButton* readyButton_{nullptr};
    QWidget* collabRow_{nullptr};
    QPushButton* collabButton_{nullptr};
    bool collabActive_{false};
    QWidget* lunarCoordsRow_{nullptr};
    QPushButton* determineLunarCoordsButton_{nullptr};
    QCheckBox* showLunarCoordsOverlayCheck_{nullptr};
    QComboBox* lunarCoordsSolverCombo_{nullptr};
    QLabel* lunarCoordsStatus_{nullptr};
    int lunarCoordsTone_{0};
    bool lunarCoordsBtnEnabled_{false};
    QString lunarCoordsBtnText_;
    QString lunarCoordsStatusText_;
    QLabel* timeLapseBanner_;
    QWidget* content_;
    MeterSlider* sigmaSlider_;
    // Feature-109: the fine bar, and the noise level measured for the settings below.
    MeterSlider* sigmaFine_;
    QLabel* fineLower_;
    QLabel* fineUpper_;
    QPushButton* measureNoise_;
    QPushButton* useNoise_;
    QLabel* noiseReading_;
    TuneWatchStatus noise_;
    DetectionSettings noiseSettings_;
    double pointWidth_{0};
    bool noiseMeasurable_{false}, measuringNoise_{false};
    MeterSlider* minSlider_;
    MeterSlider* maxSlider_;
    MeterSlider* compactnessSlider_;
    MeterSlider* referenceSlider_;
    MeterSlider* noiseSlider_;
    QDoubleSpinBox* sigma_;
    QSpinBox* minimum_;
    QSpinBox* maximum_;
    QDoubleSpinBox* compactness_;
    QDoubleSpinBox* referenceTime_;
    QDoubleSpinBox* minimumNoise_;
    QCheckBox* oneFrame_;
    QCheckBox* enhancedFlashes_;
    QCheckBox* faintSearch_;
    QCheckBox* enhancedShadows_;
    QLabel* flashScoreLabel_;
    QDoubleSpinBox* flashScore_;
    QCheckBox* stabilize_;
    QCheckBox* filterLunarArtifacts_;
    QCheckBox* compensateStarDrift_;
    QLabel* stabilizeStatus_;
    QComboBox* overlay_;
    QComboBox* target_;
    QComboBox* profileCombo_;
    QToolButton* saveProfile_;
    QToolButton* deleteProfile_;
    Watch watch_{Watch::MoonFlashes};
    QWidget* sky_;
    QWidget* skyAdvanced_;
    CollapsibleSection* advancedSection_;
    CollapsibleSection* diagnosticsSection_;
    QDoubleSpinBox* brightening_;
    QDoubleSpinBox* release_;
    QLabel* maskLabel_;
    QToolButton* drawMask_;
    QToolButton* clearMask_;
    DetectionMask mask_;
    // Feature-15: the exposure follower.
    QWidget* meteorRow_;
    QCheckBox* meteorOnly_;
    QWidget* faintMeteorRow_;
    QCheckBox* faintMeteors_;
    QLabel* faintMeteorReading_;
    QCheckBox* follow_;
    QWidget* followControls_;
    QDoubleSpinBox* minExposure_;
    QDoubleSpinBox* maxExposure_;
    QDoubleSpinBox* maxGain_;
    QDoubleSpinBox* gainStep_;
    QLabel* followReading_;
    // Feature-36.
    QWidget* timelapseRow_;
    QCheckBox* timelapse_;
    QSpinBox* timelapseInterval_;
    // Feature-112: the three checks of the flashes watch, shown only there:
    // the text above K, and the controls of the other two.
    QLabel* standardCheck_;
    QWidget* enhancedCheck_;
    QWidget* faintCheck_;
    // Feature-31: what the three have in common, also the flashes' ceiling.
    QWidget* flashControls_;
    QDoubleSpinBox* ignoreAbove_;
    QSpinBox* ignoreMargin_; // Feature-79
    QCheckBox* showExcludedMask_;
    // The large darkening, shown only for the shadows (Feature-31).
    QWidget* darkControls_;
    QDoubleSpinBox* darkShare_;
    // The settings last set, for this watch. What has no control here, the
    // limits of the change the watch does not look for, keeps its value from
    // here (Feature-45).
    DetectionSettings shown_;
    QLabel* sigmaReading_;
    QLabel* sizeReading_;
    QLabel* state_;
    QLabel* mapScale_;
    OverlayLegendBar* overlayLegend_;
    PeakHistory* history_;
    QImage overlayImage_;
    DetectionSummary latest_;
    bool monitoring_{false}, settling_{false}, warmingUp_{false};
    bool timeLapseActive_{false}, timeLapseTransits_{false};
    QString timeLapseDetail_;
    bool updating_{false};
};
