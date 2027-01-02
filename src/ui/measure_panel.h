#pragma once

#include "autotune/auto_tune.h"

#include <QtCore/QRect>
#include <QtWidgets/QWidget>

class FocusTab;
class FocusMeterTab;
class HistogramPlot;
class QButtonGroup;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QTabWidget;
class QToolButton;

// Displays read-only area measurements and the observer's point-width
// choice. MainWindow owns frame access, drawing and the limb measurement.
class MeasurePanel final : public QWidget
{
    Q_OBJECT
public:
    explicit MeasurePanel(QWidget* parent = nullptr);
    void showArea(const std::optional<AreaHistogram>& histogram, const std::optional<TuneAim>& aim);
    void setDrawing(bool on);
    void setAvailable(bool available, bool selected);
    enum class Tab { Area, Seeing, Focus, Telescope }; // As they are ordered.
    [[nodiscard]] Tab tab() const;
    void openTab(Tab tab);
    // At most one Focus tab at a time. Neither is offered in Lunar Atlas.
    void setFocusOffered(bool lens, bool telescope);
    [[nodiscard]] FocusTab* focusTab() const { return focus_; }
    [[nodiscard]] FocusMeterTab* meterTab() const { return meter_; }

    enum class PointWidthMode { Off, Limb, Seeing };

    // Snapshot of the sharpness panel's display and enablement state pushed by MainWindow.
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
        QString limbBoxWarning;      // Set when a saved limb box does not fit the active frame.
        bool drawingLimbBox{false};
        QString activeSummary;       // What the nightly report uses right now.
        QString minPatchAdvice;      // Instant faint-flash footprint vs Minimum patch note.
        bool minPatchWarning{false}; // Emphasize when Minimum patch exceeds footprint.
    };

    [[nodiscard]] double seeingArcsec() const;
    void setSeeingArcsec(double arcsec);
    void setSharpnessState(const SharpnessState& state);

signals:
    void drawToggled(bool on);
    void clearRequested();
    void tabChanged();
    void pointWidthModeChanged(MeasurePanel::PointWidthMode mode);
    void seeingChanged(double arcsec);
    void configureOpticsRequested();
    void measureLimbRequested();
    void drawLimbBoxToggled(bool on);
    void clearLimbBoxRequested();

private:
    QTabWidget* tabs_;
    FocusTab* focus_;
    FocusMeterTab* meter_;
    QToolButton* draw_;
    QPushButton* clear_;
    HistogramPlot* areaPlot_;
    QLabel* areaStats_;
    QLabel* areaHelp_;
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
};
