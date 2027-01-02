#include "ui/detection_panel.h"
#include "ui/shadow_option.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"
#include "ui/widgets/theme.h"
#include "ui/widgets/workspace_mode.h"
#include "settings/detection_profiles.h"
#include "display/preview_image.h"
#include "ui/widgets/readout_label.h"
#include "sky/sky_exposure.h"
#include "detection/target_defaults.h"

#include <QtCore/QSignalBlocker>
#include <QtCore/QStringList>
#include <QtGui/QPainter>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
double boxArea(const DetectionSummary& summary)
{
    return static_cast<double>(summary.boxWidth) * summary.boxHeight;
}

const QString kSettlingReading = "Settling after camera change — relearning before threshold feedback.";
const QString kSettlingState = "Preview capture is OFF. Settling is an estimate; Monitoring starts fresh with verified camera settings.";

QString adaptingReading(double remainingSeconds)
{
    return QString("Adapting detector to the scene… (%1 s)").arg(std::max(0.0, remainingSeconds), 0, 'f', 1);
}
const QString kOverlaySkipped = "Overlay skipped: RAM ceiling reached. Detection continues.";

// Feature-45: with darkening, the peak is the deepest fall.
QString peakText(double peak, double threshold, double high, bool falls)
{
    return QString("%1 %2 / K %3 sigma (%4% of threshold). Recent %5 %6.").arg(falls ? "Deepest fall" : "Peak")
        .arg(peak, 0, 'f', 1).arg(threshold, 0, 'f', 1).arg(100 * peak / threshold, 0, 'f', 0)
        .arg(falls ? "deepest" : "high").arg(high, 0, 'f', 1);
}

QString patchText(int pixels, int high, double boxRatio, const DetectionSettings& settings, bool motion = false)
{
    return QString("Patch %1 px (allowed %2–%3 px). Recent high %4.\nBox / patch %5. Maximum %6.")
        .arg(pixels).arg(motion ? DetectionSettings::kMotionMinPixels : settings.minPixels)
        .arg(settings.patchMaxPixels()).arg(high)
        .arg(boxRatio, 0, 'f', 2).arg(settings.patchMaxBoxRatio(), 0, 'f', 2);
}

// Pixels at K in the direction looked for.
QString atKText(const DetectionSettings& settings)
{
    return settings.darkening ? "fell by K or more" : "at or above K";
}

// Feature-27: a continuous recording can run in Preview, so this names the clips only.
QString eventClipsText(bool monitoring)
{
    return monitoring ? "event clips on" : "event clips off";
}

QString decisionText(const DetectionSummary& summary, bool monitoring)
{
    const QString clips = eventClipsText(monitoring);
    if (summary.change == ChangeKind::LargeRise || summary.change == ChangeKind::LargeFall)
        return QString("Large %1, %2% of the frame at K — %3")
            .arg(summary.change == ChangeKind::LargeRise ? "brightening" : "darkening")
            .arg(100 * summary.share, 0, 'f', 1).arg(clips);
    if (summary.motionOnly) return "Moving shadow · enhanced · " + clips;
    if (summary.firing && summary.change == ChangeKind::Fall)
        return (monitoring ? "Darkening candidate — " : "Would trigger on darkening — ") + clips;
    if (summary.firing && summary.flash.width)
        return QString("%1 · score %2 · %3")
            .arg(summary.flash.enhancedOnly ? "Enhanced" : "Standard + enhanced")
            .arg(summary.flash.score, 0, 'f', 1).arg(clips);
    if (summary.firing) return (monitoring ? "Candidate — " : "Would trigger — ") + clips;
    if (summary.passed) return "Passing patch (1 / 2 frames)";
    if (summary.patchSearchLimited) return "Too many pixels at K to measure individual patches";
    if (summary.motionSkipped) return "Shadow motion check skipped · standard detection only";
    if (summary.flash.unsupported) return "Raw Bayer · standard detection only";
    if (summary.flash.limited) return "Enhanced search limited to 128 peaks";
    if (!summary.brightPixels) return "Below K";
    QStringList reasons;
    const int pixels = summary.brightPixels;
    const DetectionSettings& settings = summary.settings;
    if (pixels < settings.minPixels)
        reasons << QString("%1 px, needs %2").arg(pixels).arg(settings.minPixels);
    else if (pixels > settings.patchMaxPixels())
        reasons << QString("%1 px, maximum %2").arg(pixels).arg(settings.patchMaxPixels());
    if (boxArea(summary) > settings.patchMaxBoxRatio() * pixels)
        reasons << QString("Box / patch %1 exceeds %2")
            .arg(boxArea(summary) / pixels, 0, 'f', 2).arg(settings.patchMaxBoxRatio(), 0, 'f', 2);
    return reasons.join(" · ");
}

QString stateText(const DetectionSummary& summary, const QString& decision)
{
    return QString("Noise floor: %1 ADU (minimum %2)\n"
                   "%3 (%4, %5)\n"
                   "%6\n"
                   "Detector: %7 ms/frame\n"
                   "Active patches: %8 · Longest: %9 s\n"
                   "Protected pixels: %10\n"
                   "%11")
        .arg(summary.noiseFloor, 0, 'f', 2).arg(summary.settings.minNoiseAdu, 0, 'f', 2)
        .arg(summary.settings.darkening ? "Deepest fall" : "Peak").arg(summary.peakX).arg(summary.peakY)
        .arg(decision).arg(summary.processingMs, 0, 'f', 2).arg(summary.activePatches).arg(summary.longestActiveSeconds, 0, 'f', 1)
        .arg(summary.protectedPixels)
        .arg(summary.motionOnly ? "Motion confirmed across three aligned frames."
            : summary.settings.oneFrame ? "One passing frame can trigger." : "Two consecutive passing frames required.");
}

QString noiseScaleText(double scale)
{
    return QString("Noise: 0 to ≥ %1 ADU (95th pct). Yellow = least sensitive. Display only.").arg(scale, 0, 'f', 2);
}

// Perceptual non-red ramp for Noise map (deep blue -> teal -> amber -> bright yellow)
// so red stays reserved for above-threshold Sigma pixels and excluded masks.
QColor noiseMapColor(double t)
{
    struct Stop { double pos; int r, g, b; };
    constexpr Stop kStops[] = {
        {0.00,  22,  58, 148},
        {0.35,  18, 168, 168},
        {0.72, 235, 154,  28},
        {1.00, 255, 244,  88},
    };
    const double u = std::clamp(t, 0.0, 1.0);
    for (int i = 0; i < 3; ++i)
    {
        if (u <= kStops[i + 1].pos)
        {
            const double f = (u - kStops[i].pos) / (kStops[i + 1].pos - kStops[i].pos);
            const auto lerp = [f](int a, int b) { return static_cast<int>(std::lround(a + f * (b - a))); };
            return QColor(lerp(kStops[i].r, kStops[i + 1].r),
                          lerp(kStops[i].g, kStops[i + 1].g),
                          lerp(kStops[i].b, kStops[i + 1].b));
        }
    }
    return QColor(255, 244, 88);
}

// Sigma map ramp: blue (calm) through green/yellow to red at or above K.
QColor sigmaMapColor(double t, bool atThreshold)
{
    if (atThreshold) return QColor("#ff3838");
    const double u = std::clamp(t, 0.0, 1.0);
    return QColor::fromHsvF(static_cast<float>((1.0 - u) * 0.65), 0.9f, 1.0f);
}

// The widest values the readouts are expected to show, with both reasons to
// reject a patch, so the readouts can keep room for them.
DetectionSummary widestSummary()
{
    DetectionSummary summary;
    summary.ready = true;
    summary.settings.sigma = 100.0;
    summary.settings.minPixels = 99;
    summary.settings.maxPixels = 9999;
    summary.settings.maxPatchBoxRatio = 9.99;
    summary.settings.minNoiseAdu = 99.99;
    summary.settings.oneFrame = false;
    summary.noiseFloor = 999.99;
    summary.peakSigma = 9999.9;
    summary.peakX = summary.peakY = 9999;
    summary.brightPixels = 99999;
    summary.boxWidth = summary.boxHeight = 9999;
    summary.processingMs = 99.99;
    summary.activePatches = 99;
    summary.longestActiveSeconds = 99.9;
    summary.protectedPixels = 9'999'999;
    return summary;
}

// Feature-45: the same with darkening, whose words and limits differ.
DetectionSummary widestFallSummary()
{
    DetectionSummary summary = widestSummary();
    summary.settings.darkening = true;
    summary.settings.maxDarkPixels = 99999;
    summary.settings.maxDarkBoxRatio = 99.99;
    summary.brightPixels = 999999;
    return summary;
}
}

// The fine bar reaches this far to each side of K. One of its steps is 0.1.
constexpr double kFineReach = 2;
constexpr int kFineStep = static_cast<int>(1000 * 0.1 / (2 * kFineReach));

// Logarithmic travel keeps small thresholds easy to place while a spin box
// provides exact values. Green marks now; amber holds the recent maximum. The
// shaded part is where the noise reaches (Feature-109). The fine bar has even
// travel over a short range that can move.
class MeterSlider : public QSlider
{
public:
    enum class Travel { Logarithmic, Even };
    MeterSlider(double lower, double upper, QWidget* parent, Travel travel = Travel::Logarithmic)
        : QSlider(Qt::Horizontal, parent), lower_(lower), upper_(upper), travel_(travel)
    {
        setRange(0, 1000);
        setMinimumHeight(30);
    }
    void setBounds(double lower, double upper)
    {
        lower_ = lower;
        upper_ = upper;
        showMarks();
    }
    double lower() const { return lower_; }
    double upper() const { return upper_; }
    int position(double value) const
    {
        value = std::clamp(value, lower_, upper_);
        const double share = travel_ == Travel::Even ? (value - lower_) / (upper_ - lower_)
            : std::log(value / lower_) / std::log(upper_ / lower_);
        return static_cast<int>(std::round(1000 * share));
    }
    double number(int position) const
    {
        const double share = position / 1000.0;
        return travel_ == Travel::Even ? lower_ + (upper_ - lower_) * share : lower_ * std::pow(upper_ / lower_, share);
    }
    void markers(double now, double high = 0)
    {
        nowValue_ = now;
        highValue_ = high;
        showMarks();
    }
    // Zero shades nothing.
    void setNoise(double level)
    {
        noise_ = level;
        update();
    }
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QSlider::paintEvent(event);
        QPainter painter(this);
        const auto x = [this](int value) { return 8 + value * (width() - 16) / 1000; };
        const bool nightRed = currentUiTheme() == UiTheme::NightRed;
        if (noise_ > lower_)
        {
            const QColor shade = nightRed ? QColor(160, 40, 40) : QColor(125, 135, 150);
            const QRect reach(QPoint(8, height() / 2 - 7), QPoint(x(position(noise_)), height() / 2 + 7));
            painter.fillRect(reach, QColor(shade.red(), shade.green(), shade.blue(), 90));
            if (noise_ < upper_)
            {
                painter.setPen(QPen(shade, 2));
                painter.drawLine(reach.right(), reach.top(), reach.right(), reach.bottom());
            }
        }
        if (now_ >= 0)
        {
            painter.setPen(QPen(nightRed ? QColor("#e04444") : QColor("#008b83"), 2));
            painter.drawLine(x(now_), height() / 2 - 6, x(now_), height() / 2 + 6);
        }
        if (high_ >= 0)
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(nightRed ? QColor("#ff7777") : QColor("#b37900"));
            painter.drawPolygon(QPolygonF{QPointF(x(high_) - 4, height() - 1),
                QPointF(x(high_) + 4, height() - 1), QPointF(x(high_), height() - 7)});
        }
    }
private:
    // A value outside a short range has no mark on it.
    void showMarks()
    {
        const auto mark = [this](double value) {
            const bool outside = travel_ == Travel::Even && (value < lower_ || value > upper_);
            return value > 0 && !outside ? position(value) : -1;
        };
        now_ = mark(nowValue_);
        high_ = mark(highValue_);
        update();
    }
    double lower_, upper_;
    Travel travel_;
    double nowValue_{0}, highValue_{0}, noise_{0};
    int now_{-1}, high_{-1};
};

// Plots peak sigma against K over the last ten seconds of source time: the
// deepest fall with darkening (Feature-45).
class PeakHistory : public QWidget
{
public:
    explicit PeakHistory(QWidget* parent) : QWidget(parent)
    {
        setObjectName("peakHistory");
        setMinimumHeight(105);
        setProperty("warmingUp", false);
        setProperty("pointCount", 0);
    }
    void setView(const DetectionView& view)
    {
        points_ = view.history;
        threshold_ = view.summary.settings.sigma;
        falls_ = view.summary.settings.darkening;
        warmingUp_ = view.summary.warmingUp && !view.settling;
        warmupTotal_ = view.summary.warmupTotalSeconds;
        warmupRemaining_ = view.summary.warmupRemainingSeconds;
        setProperty("warmingUp", warmingUp_);
        setProperty("pointCount", static_cast<int>(points_.size()));
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool nightRed = currentUiTheme() == UiTheme::NightRed;
        painter.fillRect(rect(), nightRed ? QColor("#0b0202") : QColor("#151c27"));
        if (warmingUp_)
        {
            const QRectF box = QRectF(rect()).adjusted(12, 14, -12, -14);
            painter.setPen(nightRed ? QColor("#e06666") : QColor("#e3b34a"));
            painter.drawText(QRectF(box.left(), box.top(), box.width(), 24), Qt::AlignCenter,
                adaptingReading(warmupRemaining_));
            const QRectF bar(box.left() + 12, box.top() + 34, std::max(20.0, box.width() - 24), 8);
            painter.setPen(QPen(nightRed ? QColor("#541818") : QColor("#364152"), 1));
            painter.setBrush(nightRed ? QColor("#220707") : QColor("#1d2633"));
            painter.drawRoundedRect(bar, 3, 3);
            const double frac = warmupTotal_ > 0.0
                ? std::clamp(1.0 - warmupRemaining_ / warmupTotal_, 0.0, 1.0) : 0.0;
            if (frac > 0.0)
            {
                painter.setPen(Qt::NoPen);
                painter.setBrush(nightRed ? QColor("#c83737") : QColor("#4d94d4"));
                painter.drawRoundedRect(QRectF(bar.left() + 1, bar.top() + 1,
                    std::max(2.0, (bar.width() - 2) * frac), bar.height() - 2), 2, 2);
            }
            painter.setPen(nightRed ? QColor("#a84848") : QColor("#9aa6b8"));
            painter.drawText(QRectF(box.left(), bar.bottom() + 8, box.width(), 20), Qt::AlignCenter,
                "Learning background and noise before scoring");
            return;
        }
        const QRectF plot = QRectF(rect()).adjusted(8, 8, -8, -22);
        double high = std::max(threshold_ * 1.3, 1.0);
        for (const auto& p : points_) high = std::max(high, p.peakSigma * 1.05);
        const auto y = [&](double v) { return plot.bottom() - std::log1p(std::max(0.0, v)) / std::log1p(high) * plot.height(); };
        painter.setPen(QPen(nightRed ? QColor("#ff6666") : QColor("#e3b34a"), 1, Qt::DashLine));
        painter.drawLine(QPointF(plot.left(), y(threshold_)), QPointF(plot.right(), y(threshold_)));
        painter.drawText(QPointF(plot.left() + 2, y(threshold_) - 2), QString("K %1").arg(threshold_, 0, 'f', 1));
        QPolygonF trace;
        if (!points_.empty())
        {
            const auto end = points_.back().time;
            for (const auto& p : points_)
            {
                const double seconds = std::chrono::duration<double>(end - p.time).count();
                trace << QPointF(plot.right() - std::clamp(seconds / 10, 0.0, 1.0) * plot.width(), y(p.peakSigma));
            }
        }
        painter.setPen(QPen(nightRed ? QColor("#cc3333") : QColor("#65d5bd"), 1));
        painter.drawPolyline(trace);
        painter.setPen(nightRed ? QColor("#d94a4a") : QColor("#c8cfda"));
        painter.drawText(8, height() - 6, QString("Strongest pixel (sigma, %1), last 10 s, log scale")
            .arg(falls_ ? "fall" : "rise"));
    }
private:
    std::vector<DetectionHistoryPoint> points_;
    double threshold_{6};
    bool falls_{false};
    bool warmingUp_{false};
    double warmupTotal_{0};
    double warmupRemaining_{0};
};

// Slim gradient color-bar legend shown beneath Preview overlay for Noise map
// and Sigma map so low-to-high color meanings are visible at a glance.
class OverlayLegendBar final : public QWidget
{
public:
    explicit OverlayLegendBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(28);
        hide();
    }

    void setLegend(DetectionOverlay kind, const QString& leftLabel, const QString& rightLabel)
    {
        const bool active = (kind == DetectionOverlay::Noise || kind == DetectionOverlay::Sigma);
        kind_ = kind;
        leftLabel_ = leftLabel;
        rightLabel_ = rightLabel;
        setVisible(active);
        if (active) update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (kind_ != DetectionOverlay::Noise && kind_ != DetectionOverlay::Sigma) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRect bar(0, 1, std::max(1, width()), 9);
        QLinearGradient grad(bar.left(), 0, bar.right(), 0);
        constexpr int kSamples = 16;
        for (int i = 0; i <= kSamples; ++i)
        {
            const double t = static_cast<double>(i) / kSamples;
            const QColor c = kind_ == DetectionOverlay::Noise
                ? noiseMapColor(t)
                : sigmaMapColor(t, i == kSamples);
            grad.setColorAt(t, c);
        }
        p.setPen(QPen(palette().color(QPalette::Mid), 1.0));
        p.setBrush(grad);
        p.drawRoundedRect(QRectF(bar).adjusted(0.5, 0.5, -0.5, -0.5), 2.5, 2.5);

        QFont f = font();
        f.setPointSizeF(std::max(7.5, f.pointSizeF() - 1.0));
        p.setFont(f);
        p.setPen(palette().color(QPalette::WindowText));
        const QRect textRect(0, bar.bottom() + 2, width(), height() - bar.bottom() - 2);
        const QFontMetrics fm(f);
        const int rightW = fm.horizontalAdvance(rightLabel_);
        const int leftAvail = std::max(0, width() - rightW - 8);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(leftLabel_, Qt::ElideRight, leftAvail));
        p.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, rightLabel_);
    }

private:
    DetectionOverlay kind_{DetectionOverlay::None};
    QString leftLabel_;
    QString rightLabel_;
};

DetectionPanel::DetectionPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName("detectionPanel");
    setMinimumWidth(340);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* headerWrap = new QHBoxLayout;
    headerWrap->setContentsMargins(6, 6, 6, 2);
    modeHeader_ = new ModeHeaderBadge(ModeHeaderBadge::Variant::SidebarBanner, WorkspaceMode::Flashes, this);
    modeHeader_->setObjectName("detectionModeHeader");
    headerWrap->addWidget(modeHeader_);
    outer->addLayout(headerWrap);

    // Feature-131: above everything else, because it leads through the rest.
    readyRow_ = new QWidget(this);
    auto* readyLay = new QHBoxLayout(readyRow_);
    readyLay->setContentsMargins(6, 0, 6, 2);
    readyLay->setSpacing(4);
    readyButton_ = new QPushButton("Get ready", readyRow_);
    readyButton_->setObjectName("getReadyButton");
    readyButton_->setToolTip("Opens a list of the preparations for a flash watch, in their order: what is done, what was measured, "
        "and a button for each step. Several are optional, and Start monitoring works at any time.");
    connect(readyButton_, &QPushButton::clicked, this, &DetectionPanel::getReadyRequested);
    readyLay->addWidget(readyButton_, 1);
    readyLay->addWidget(makeHelpIcon(readyButton_, readyRow_));
    outer->addWidget(readyRow_);

    // Feature-93: quick entry to Watch Lunar Flashes Together directly from Flash Monitoring.
    collabRow_ = new QWidget(this);
    collabRow_->setObjectName("detectionCollabRow");
    auto* collabLay = new QHBoxLayout(collabRow_);
    collabLay->setContentsMargins(6, 0, 6, 2);
    collabLay->setSpacing(4);
    collabButton_ = new QPushButton("Watch together (experimental)…", collabRow_);
    collabButton_->setObjectName("watchTogetherButton");
    collabButton_->setToolTip(
        "Experimental: open the Watch Lunar Flashes Together window to host a group server, join an observing group "
        "in Follow/Compare/Recover mode, view confirmed multi-site hits on a live lunar map, or run local test nodes.");
    connect(collabButton_, &QPushButton::clicked, this, &DetectionPanel::watchTogetherRequested);
    collabLay->addWidget(collabButton_, 1);
    collabLay->addWidget(makeHelpIcon(collabButton_, collabRow_));
    outer->addWidget(collabRow_);

    // Pre-solve ("before solve") lunar coordinates directly in Flashes mode.
    lunarCoordsRow_ = new QWidget(this);
    lunarCoordsRow_->setObjectName("detectionLunarCoordsRow");
    auto* lcOuter = new QVBoxLayout(lunarCoordsRow_);
    lcOuter->setContentsMargins(6, 0, 6, 4);
    lcOuter->setSpacing(2);
    auto* lcBtnRow = new QHBoxLayout;
    lcBtnRow->setContentsMargins(0, 0, 0, 0);
    lcBtnRow->setSpacing(4);
    determineLunarCoordsButton_ = new QPushButton("Determine Lunar Coordinates", lunarCoordsRow_);
    determineLunarCoordsButton_->setObjectName("determineLunarCoordsButton");
    determineLunarCoordsButton_->setEnabled(false);
    determineLunarCoordsButton_->setToolTip(
        "Stack ~120 stabilized frames off the frame path and solve them locally against the bundled NASA LRO/LOLA "
        "lunar maps (works on earthshine and sunlit crescent views, in Preview or Monitoring).\n\n"
        "Requires active stabilization (mount guiding is optional — a manually drawn lock box or automatic "
        "stabilization lock both work). While locked, detections and saved Flash Analysis pages receive immediate "
        "drift- and libration-adjusted selenographic coordinates (skipping slow post-clip solving). If "
        "stabilization is lost, you are warned and SeleneWatch falls back to post-clip solving until you re-lock "
        "and click this button again.");
    connect(determineLunarCoordsButton_, &QPushButton::clicked, this, &DetectionPanel::determineLunarCoordsRequested);
    lcBtnRow->addWidget(determineLunarCoordsButton_, 1);
    lcBtnRow->addWidget(makeHelpIcon(determineLunarCoordsButton_, lunarCoordsRow_));
    showLunarCoordsOverlayCheck_ = new QCheckBox("Overlay", lunarCoordsRow_);
    showLunarCoordsOverlayCheck_->setObjectName("showLunarCoordsOverlayCheck");
    showLunarCoordsOverlayCheck_->setChecked(true);
    const QString overlayTip =
        "Show or hide the fitted lunar limb, 15° selenographic grid, and major named craters/maria over the "
        "Flashes preview to visually confirm the locked lunar coordinates. Tracks live drift and stabilized "
        "view automatically without altering raw saved frames.";
    showLunarCoordsOverlayCheck_->setToolTip(overlayTip);
    showLunarCoordsOverlayCheck_->setWhatsThis(overlayTip);
    connect(showLunarCoordsOverlayCheck_, &QCheckBox::toggled, this, &DetectionPanel::showLunarCoordsOverlayChanged);
    lcBtnRow->addWidget(showLunarCoordsOverlayCheck_);
    lcOuter->addLayout(lcBtnRow);
    auto* lcSolverRow = new QHBoxLayout;
    lcSolverRow->setContentsMargins(0, 0, 0, 0);
    lcSolverRow->setSpacing(4);
    auto* solverLbl = new QLabel("Solver:", lunarCoordsRow_);
    lunarCoordsSolverCombo_ = new QComboBox(lunarCoordsRow_);
    lunarCoordsSolverCombo_->setObjectName("flashesLunarSolverCombo");
    lunarCoordsSolverCombo_->addItem("Local only", static_cast<int>(LunarAtlasSolverMode::LocalOffline));
    lunarCoordsSolverCombo_->addItem("Local -> SkySolver fallback", static_cast<int>(LunarAtlasSolverMode::LocalWithSkySolverFallback));
    lunarCoordsSolverCombo_->addItem("SkySolver only", static_cast<int>(LunarAtlasSolverMode::SkySolverOnline));
    const QString solverTip =
        "Choose how Determine Lunar Coordinates solves the stacked frames:\n"
        "- Local only: matches offline against bundled NASA LRO/LOLA maps (default; nothing leaves this computer).\n"
        "- Local -> SkySolver fallback: tries the local offline solver first, then sends only the stretched stacked JPEG to skysolver.app if needed.\n"
        "- SkySolver only: sends only the stretched stacked JPEG directly to skysolver.app/api/v1/solve/moon.\n"
        "Raw video frames are never uploaded.";
    lunarCoordsSolverCombo_->setToolTip(solverTip);
    lunarCoordsSolverCombo_->setWhatsThis(solverTip);
    setLunarCoordsSolverMode(savedFlashesSolver());
    connect(lunarCoordsSolverCombo_, &QComboBox::currentIndexChanged, this, [this](int) { saveFlashesSolver(lunarCoordsSolverMode()); });
    lcSolverRow->addWidget(solverLbl);
    lcSolverRow->addWidget(lunarCoordsSolverCombo_, 1);
    lcSolverRow->addWidget(makeHelpIcon(lunarCoordsSolverCombo_, lunarCoordsRow_));
    lcOuter->addLayout(lcSolverRow);
    lunarCoordsStatus_ = new QLabel("Lunar coordinates: not solved (enable stabilization & lock first)", lunarCoordsRow_);
    lunarCoordsStatus_->setObjectName("lunarCoordsStatusLabel");
    lunarCoordsStatus_->setWordWrap(true);
    lcOuter->addWidget(lunarCoordsStatus_);
    outer->addWidget(lunarCoordsRow_);
    timeLapseBanner_ = new QLabel(this);
    timeLapseBanner_->setObjectName("detectionTimeLapseBanner");
    timeLapseBanner_->setWordWrap(true);
    timeLapseBanner_->hide();
    outer->addWidget(timeLapseBanner_);
    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content_ = new QWidget;
    auto* content = content_;
    auto* column = new QVBoxLayout(content);
    scroll->setWidget(content);
    outer->addWidget(scroll);

    // Feature-11: what is watched, and the settings only the sky needs.
    auto* targetRow = new QHBoxLayout;
    targetRow->addWidget(new QLabel("Watching", content));
    target_ = new QComboBox(content);
    target_->setObjectName("targetChoice");
    target_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    target_->setMinimumContentsLength(16);
    // Feature-31: the Moon's flashes and sunlit shadows/crossings are watched apart.
    target_->addItem("Flashes (Moon, earthlit side)", static_cast<int>(Watch::MoonFlashes));
    target_->addItem("Shadows / crossings (Moon, Sun, planets)", static_cast<int>(Watch::MoonShadows));
    // Feature-35: the sky's fast events and its slow, faint ones are watched apart.
    target_->addItem("Fast sky events (meteors, lightning)", static_cast<int>(Watch::Sky));
    target_->addItem("Slow & faint sky (long exposures)", static_cast<int>(Watch::SkySlow));
    target_->setToolTip("What is watched and where it applies. Each watch keeps its own detection settings and profiles; "
        "Flashes and Shadows / crossings share capture settings, folder and guiding. "
        "Flashes (Moon, earthlit side): sensitive to brief brightenings on the unlit Moon, leaving out the sunlit side "
        "(bright planetary disks are not intended for sub-second flash watching). "
        "Shadows / crossings (Moon, Sun, planets): dark silhouettes such as aircraft, birds or the ISS across a bright "
        "disk (experimental on planets). "
        "Fast sky events: short exposures (up to 40 ms by default) for meteors, lightning and flares. "
        "Slow & faint sky: long exposures (up to 2 s by default) for aurora, airglow and slow glows, with an optional "
        "overnight time-lapse. Changes only while stopped.");
    targetRow->addWidget(target_, 1);
    column->addLayout(targetRow);

    auto* profileRow = new QHBoxLayout;
    profileRow->addWidget(new QLabel("Profile", content));
    profileCombo_ = new QComboBox(content);
    profileCombo_->setObjectName("detectionProfileCombo");
    profileCombo_->setAccessibleName("Profile");
    profileCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    profileCombo_->setMinimumContentsLength(10);
    profileCombo_->setToolTip("Saved detection profiles for the selected watch. The mask is only changed by profiles saved with a mask.");
    saveProfile_ = new QToolButton(content);
    saveProfile_->setObjectName("detectionSaveProfile");
    saveProfile_->setText("Save…");
    saveProfile_->setToolTip("Save the current detection settings as a named profile.");
    deleteProfile_ = new QToolButton(content);
    deleteProfile_->setObjectName("detectionDeleteProfile");
    deleteProfile_->setText("Delete");
    deleteProfile_->setToolTip("Remove the currently selected saved detection profile.");
    deleteProfile_->setEnabled(false);
    profileRow->addWidget(profileCombo_, 1);
    profileRow->addWidget(saveProfile_);
    profileRow->addWidget(deleteProfile_);
    column->addLayout(profileRow);

    // Feature-11, and for every watch since Feature-72: the camera-fixed
    // mask. Its help names what each watch leaves out (showWatchedChange).
    auto* maskRow = new QHBoxLayout;
    maskLabel_ = new QLabel(content);
    maskLabel_->setObjectName("maskSummary");
    drawMask_ = new QToolButton(content);
    drawMask_->setObjectName("drawMask");
    drawMask_->setText("Draw mask");
    drawMask_->setCheckable(true);
    clearMask_ = new QToolButton(content);
    clearMask_->setObjectName("clearMask");
    clearMask_->setText("Clear");
    maskRow->addWidget(maskLabel_, 1);
    maskRow->addWidget(drawMask_);
    maskRow->addWidget(clearMask_);
    column->addLayout(maskRow);

    sky_ = new QWidget(content);
    sky_->setObjectName("skySettings");
    auto* skyForm = new QFormLayout(sky_);
    skyForm->setContentsMargins(0, 0, 0, 0);

    meteorRow_ = new QWidget(sky_);
    auto* meteorLayout = new QHBoxLayout(meteorRow_);
    meteorLayout->setContentsMargins(0, 0, 0, 0);
    meteorOnly_ = new QCheckBox("Only keep meteors", meteorRow_);
    meteorOnly_->setObjectName("onlyKeepMeteors");
    QPixmap meteor(20, 20);
    meteor.fill(Qt::transparent);
    {
        QPainter p(&meteor);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#e59b36"), 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(4, 11, 12, 3);
        p.drawLine(6, 14, 18, 2);
        p.drawLine(9, 16, 16, 9);
        p.setBrush(QColor("#ffdc8a"));
        p.drawEllipse(QPoint(5, 15), 3, 3);
    }
    meteorOnly_->setIcon(QIcon(meteor));
    meteorOnly_->setToolTip("After saving each automatic clip, look for fast motion in at least two consecutive "
        "frames, including faint streaks beside the trigger. Permanently remove the clip's SER when no such motion "
        "is found. Keep likely meteors, finds of the search for faint meteors, clips that could not be checked (such as those "
        "with missing frames), manual saves, previews and logs. Some meteors may be lost.");
    meteorLayout->addWidget(meteorOnly_);
    meteorLayout->addWidget(makeHelpIcon(meteorOnly_, meteorRow_));
    meteorLayout->addStretch();
    skyForm->addRow(meteorRow_);
    connect(meteorOnly_, &QCheckBox::toggled, this, &DetectionPanel::meteorOnlyChanged);

    faintMeteorRow_ = new QWidget(sky_);
    auto* faintMeteorColumn = new QVBoxLayout(faintMeteorRow_);
    faintMeteorColumn->setContentsMargins(0, 0, 0, 0);
    auto* faintMeteorLine = new QHBoxLayout;
    faintMeteors_ = new QCheckBox("Faint meteors (experimental)", faintMeteorRow_);
    faintMeteors_->setObjectName("faintMeteors");
    faintMeteors_->setToolTip("While Monitoring, also searches for meteors that are too faint for the detection above. It looks for a "
        "small light that moves on by the same step on three pictures in a row, and does not use K or the patch size. Each find gets "
        "a clip like every other one. With a camera faster than about 50 frames a second it adds frames together. It works beside the "
        "capture: if the computer is too slow, it leaves frames out and says so. Birds, insects and aircraft can be found too. Set "
        "before Monitoring starts.");
    faintMeteorLine->addWidget(faintMeteors_);
    faintMeteorLine->addWidget(makeHelpIcon(faintMeteors_, faintMeteorRow_));
    faintMeteorLine->addStretch();
    faintMeteorColumn->addLayout(faintMeteorLine);
    faintMeteorReading_ = new QLabel(faintMeteorRow_);
    faintMeteorReading_->setObjectName("faintMeteorReading");
    faintMeteorReading_->setWordWrap(true);
    faintMeteorReading_->hide();
    faintMeteorColumn->addWidget(faintMeteorReading_);
    skyForm->addRow(faintMeteorRow_);
    connect(faintMeteors_, &QCheckBox::toggled, this, [this] { if (!updating_) emit faintMeteorsChanged(); });

    // Feature-15: the exposure follower.
    follow_ = new QCheckBox("Follow the sky's brightness", sky_);
    follow_->setObjectName("followSky");
    // The fixed rules come from the follower itself, so the help cannot disagree with it.
    const SkyExposureRule rule;
    follow_->setToolTip(QString(
        "Automatically adjusts camera exposure (and optionally gain) overnight to keep the sky between %1% and %2% "
        "brightness—bright enough for faint events, dark enough to avoid clipping at dusk or dawn.<br><br>"
        "If the sky stays outside that range for %3 s, it adjusts exposure toward %4% (up to %5× per step) within "
        "your limits, then steps gain; changes are at least %6 s apart. During Monitoring, each change briefly "
        "pauses and restarts capture.")
        .arg(100 * rule.low, 0, 'f', 0).arg(100 * rule.high, 0, 'f', 0).arg(rule.hold.count())
        .arg(100 * rule.aim, 0, 'f', 0).arg(rule.maxFactor, 0, 'g', 3).arg(rule.spacing.count()));
    auto* followRow = new QHBoxLayout;
    followRow->setContentsMargins(0, 0, 0, 0);
    followRow->setSpacing(6);
    auto* followHelp = makeHelpIcon(follow_, sky_);
    followHelp->setObjectName("followSkyHelp");
    followRow->addWidget(follow_);
    followRow->addWidget(followHelp);
    followRow->addStretch(1);
    skyForm->addRow(followRow);

    followControls_ = new QWidget(sky_);
    followControls_->setObjectName("followControls");
    auto* followForm = new QFormLayout(followControls_);
    followForm->setContentsMargins(12, 0, 0, 0);
    minExposure_ = new QDoubleSpinBox(followControls_);
    minExposure_->setObjectName("followMinExposure");
    minExposure_->setToolTip("Shortest exposure the follower may use (for a bright dusk or dawn sky).");
    maxExposure_ = new QDoubleSpinBox(followControls_);
    maxExposure_->setObjectName("followMaxExposure");
    maxExposure_->setToolTip("Longest exposure the follower may use before raising gain. Each sky watch keeps its own limits.");
    for (auto* spin : {minExposure_, maxExposure_}) { spin->setRange(0.01, 60000); spin->setDecimals(2); spin->setSuffix(" ms"); }
    maxGain_ = new QDoubleSpinBox(followControls_);
    maxGain_->setObjectName("followMaxGain");
    maxGain_->setToolTip("Highest gain the follower may use once exposure reaches its longest limit. Set Gain step to Gain fixed (0) to adjust only exposure.");
    gainStep_ = new QDoubleSpinBox(followControls_);
    gainStep_->setObjectName("followGainStep");
    gainStep_->setToolTip("How much the follower changes gain per step (0 = Gain fixed).");
    for (auto* spin : {maxGain_, gainStep_}) { spin->setRange(0, 10000); spin->setDecimals(0); }
    gainStep_->setSpecialValueText("Gain fixed");
    followReading_ = new QLabel(followControls_);
    followReading_->setObjectName("followReading");
    followReading_->setWordWrap(true);
    followReading_->hide();
    // Separate rows keep the dock free of horizontal overflow even with wide
    // native Windows 11 spinbox buttons or high DPI scaling.
    followForm->addRow("Min exposure", minExposure_);
    followForm->addRow("Max exposure", maxExposure_);
    followForm->addRow("Max gain", maxGain_);
    followForm->addRow("Gain step", gainStep_);
    followForm->addRow(followReading_);
    followControls_->hide();
    skyForm->addRow(followControls_);
    // Feature-36: the slow sky's time-lapse.
    timelapseRow_ = new QWidget(sky_);
    auto* timelapseLayout = new QHBoxLayout(timelapseRow_);
    timelapseLayout->setContentsMargins(0, 0, 0, 0);
    timelapse_ = new QCheckBox("Time-lapse while monitoring", timelapseRow_);
    timelapse_->setObjectName("watchTimelapse");
    timelapseInterval_ = new QSpinBox(timelapseRow_);
    timelapseInterval_->setObjectName("watchTimelapseInterval");
    timelapseInterval_->setRange(1, 3600);
    timelapseInterval_->setValue(30);
    timelapseInterval_->setSuffix(" s");
    const QString timelapseHelp = "Alongside detection, keeps one frame every this many seconds of source time while "
        "Monitoring, in the watch's timelapse folder: each as a PNG with the camera's samples unchanged (16-bit for "
        "RAW16), with its time in frames.txt, and in timelapse.mp4 (25 frames a second, stretched for display like the "
        "preview's auto-stretch). The video is written as the night goes, so it is ready when Monitoring stops. 30 s "
        "keeps about 1 GB of PNG per hour for a 2-megapixel 16-bit camera. Set before Monitoring starts.";
    timelapse_->setToolTip(timelapseHelp);
    timelapseInterval_->setToolTip(timelapseHelp);
    timelapseLayout->addWidget(timelapse_);
    timelapseLayout->addWidget(timelapseInterval_);
    timelapseLayout->addStretch(1);
    skyForm->addRow(timelapseRow_);
    timelapseRow_->hide();
    connect(timelapse_, &QCheckBox::toggled, this, [this] { if (!updating_) emit watchTimelapseChanged(); });
    connect(timelapseInterval_, &QSpinBox::valueChanged, this, [this] { if (!updating_) emit watchTimelapseChanged(); });
    column->addWidget(sky_);
    sky_->hide();

    // Feature-51 Phase 2: Essential controls visible immediately, with the live
    // sensitivity trace directly beneath Sensitivity K; secondary geometry,
    // background model, and diagnostics live in persistent collapsible sections.
    auto* essentialGrid = new QWidget(content);
    auto* layout = new QGridLayout(essentialGrid);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setColumnStretch(0, 1);
    column->addWidget(essentialGrid);

    // Feature-45: the help of the controls for the change looked for is set
    // with the watch, in showWatchedChange().
    sigma_ = new QDoubleSpinBox(essentialGrid);
    sigma_->setObjectName("detectionSigma");
    sigma_->setRange(0.1, 1000); sigma_->setDecimals(1); sigma_->setSingleStep(0.1); sigma_->setSuffix(" sigma");
    minimum_ = new QSpinBox(essentialGrid); minimum_->setObjectName("detectionMinPixels");
    maximum_ = new QSpinBox(content); maximum_->setObjectName("detectionMaxPixels");
    for (auto* spin : {minimum_, maximum_}) { spin->setRange(1, 1'000'000); spin->setSuffix(" px"); }
    sigmaSlider_ = new MeterSlider(0.1, 1000, essentialGrid); sigmaSlider_->setObjectName("sigmaSlider");
    // Feature-109: the fine bar, with the K at its ends beside it.
    sigmaFine_ = new MeterSlider(4, 8, essentialGrid, MeterSlider::Travel::Even);
    sigmaFine_->setObjectName("sigmaFineSlider");
    sigmaFine_->setSingleStep(kFineStep);
    sigmaFine_->setPageStep(5 * kFineStep);
    fineLower_ = new QLabel(essentialGrid);
    fineUpper_ = new QLabel(essentialGrid);
    auto* fineRow = new QHBoxLayout;
    fineRow->addWidget(fineLower_);
    fineRow->addWidget(sigmaFine_, 1);
    fineRow->addWidget(fineUpper_);
    measureNoise_ = new QPushButton("Measure noise level", essentialGrid);
    measureNoise_->setObjectName("measureNoise");
    useNoise_ = new QPushButton(essentialGrid);
    useNoise_->setObjectName("useNoiseSettings");
    useNoise_->setToolTip("Sets these values. K then stays just above the noise that was measured.");
    auto* noiseRow = new QHBoxLayout;
    noiseRow->addWidget(measureNoise_);
    noiseRow->addWidget(useNoise_);
    noiseRow->addStretch(1);
    noiseReading_ = new QLabel(essentialGrid);
    noiseReading_->setObjectName("noiseReading");
    noiseReading_->setWordWrap(true);
    minSlider_ = new MeterSlider(1, 1'000'000, essentialGrid); minSlider_->setObjectName("minimumSlider");
    minSlider_->setToolTip("Minimum patch. The marks show the current and recent largest patch.");
    maxSlider_ = new MeterSlider(1, 1'000'000, content); maxSlider_->setObjectName("maximumSlider");
    maxSlider_->setToolTip("Maximum patch. The marks show the current and recent largest patch.");
    compactness_ = new QDoubleSpinBox(content);
    compactness_->setObjectName("detectionMaxBoxRatio");
    compactness_->setRange(1.0, 1000.0);
    compactness_->setDecimals(2);
    compactness_->setSingleStep(0.1);
    compactness_->setSuffix(" ×");
    compactnessSlider_ = new MeterSlider(compactness_->minimum(), compactness_->maximum(), content);
    compactnessSlider_->setObjectName("compactnessSlider");
    // The readouts keep room for their longest texts, so the controls below
    // them stay where they are while the texts change.
    const DetectionSummary widest = widestSummary();
    const DetectionSummary widestFall = widestFallSummary();
    sigmaReading_ = new ReadoutLabel({peakText(widest.peakSigma, widest.settings.sigma, widest.peakSigma, false),
        peakText(widest.peakSigma, widest.settings.sigma, widest.peakSigma, true), kSettlingReading,
        adaptingReading(15.0)}, essentialGrid);
    sigmaReading_->setObjectName("sigmaReading");
    sigmaReading_->setText("Waiting for measurements");
    // A measured patch is at most a few thousand pixels (a shadow some tens
    // of thousands); the recent high counts pixels at K across the frame,
    // which can be most of it.
    sizeReading_ = new ReadoutLabel({patchText(widest.settings.maxPixels, 9'999'999, 99.99, widest.settings),
        patchText(widestFall.settings.maxDarkPixels, 9'999'999, 99.99, widestFall.settings)}, content);
    sizeReading_->setObjectName("patchReading");
    sizeReading_->setText("Patch: --");
    // A label naming its control, so the control's help shows on it (Feature-24).
    const auto named = [](const QString& text, QWidget* control, QWidget* parent) {
        auto* label = new QLabel(text, parent);
        label->setBuddy(control);
        return label;
    };
    history_ = new PeakHistory(essentialGrid); history_->setObjectName("peakHistory");
    layout->addWidget(named("Sensitivity K", sigma_, essentialGrid), 1, 0); layout->addWidget(sigma_, 1, 1);
    layout->addWidget(sigmaSlider_, 2, 0, 1, 2);
    layout->addLayout(fineRow, 3, 0, 1, 2);
    layout->addWidget(sigmaReading_, 4, 0, 1, 2);
    layout->addWidget(history_, 5, 0, 1, 2);
    layout->addLayout(noiseRow, 6, 0, 1, 2);
    layout->addWidget(noiseReading_, 7, 0, 1, 2);
    layout->addWidget(named("Minimum patch", minimum_, essentialGrid), 8, 0); layout->addWidget(minimum_, 8, 1);
    layout->addWidget(minSlider_, 9, 0, 1, 2);
    oneFrame_ = new QCheckBox("Allow a one-frame trigger", essentialGrid); oneFrame_->setObjectName("oneFrameTrigger");
    layout->addWidget(oneFrame_, 10, 0, 1, 2);
    stabilize_ = new QCheckBox("Stabilize detection against drift/shake", essentialGrid);
    stabilize_->setObjectName("stabilizeDetection");
    stabilize_->setToolTip("Aligns each frame to sub-pixel precision inside the detector before checking for flashes or "
        "shadows (raw saved SER frames stay untouched). Uses your active Feature Lock box if set, otherwise tracks the "
        "Moon in nearly the whole picture, and a planet by the middle of its disk. The faint search follows the Moon "
        "in the same way. Falls back cleanly to unstabilized detection if lock is lost. "
        "Adds about 2 ms for a frame of 1280×960, more for a larger one.");
    layout->addWidget(stabilize_, 11, 0, 1, 2);
    compensateStarDrift_ = new QCheckBox("Compensate for star drift", essentialGrid);
    compensateStarDrift_->setObjectName("compensateStarDrift");
    compensateStarDrift_->setToolTip("Follow the common movement of several stars before looking for events. "
        "The horizon mask stays in place. If tracking is lost, ordinary sky detection resumes.");
    layout->addWidget(compensateStarDrift_, 11, 0, 1, 2);
    stabilizeStatus_ = new QLabel(essentialGrid);
    stabilizeStatus_->setObjectName("stabilizeStatus");
    stabilizeStatus_->setWordWrap(true);
    stabilizeStatus_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    stabilizeStatus_->hide();
    layout->addWidget(stabilizeStatus_, 12, 0, 1, 2);

    overlay_ = new QComboBox(essentialGrid);
    overlay_->setObjectName("detectionOverlay");
    overlay_->addItem("None", static_cast<int>(DetectionOverlay::None));
    overlay_->addItem("Sigma map", static_cast<int>(DetectionOverlay::Sigma));
    overlay_->addItem("Noise map", static_cast<int>(DetectionOverlay::Noise));
    overlay_->addItem("Excluded mask", static_cast<int>(DetectionOverlay::Mask));
    layout->addWidget(named("Preview overlay", overlay_, essentialGrid), 17, 0);
    layout->addWidget(overlay_, 17, 1);
    overlayLegend_ = new OverlayLegendBar(essentialGrid);
    overlayLegend_->setObjectName("detectionOverlayLegend");
    layout->addWidget(overlayLegend_, 18, 0, 1, 2);
    mapScale_ = new ReadoutLabel({noiseScaleText(9999.99), kOverlaySkipped,
        "Red hatch: brighter than 100% (100.0% excluded). Clear: watched (100.0%). Display only."}, essentialGrid);
    mapScale_->setText("Overlays affect the display only.");
    layout->addWidget(mapScale_, 19, 0, 1, 2);
    filterLunarArtifacts_ = new QCheckBox("Filter out lunar edge artifacts", essentialGrid);
    filterLunarArtifacts_->setObjectName("filterLunarArtifacts");
    filterLunarArtifacts_->setToolTip("Drop dark patches at the edge of the stabilized view, or that the moving lunar limb or ground "
        "moved by the seeing explains, before they can trigger a clip. Turn this off to save and label them for review.");
    layout->addWidget(filterLunarArtifacts_, 20, 0, 1, 2);

    enhancedShadows_ = new QCheckBox("Enhanced shadow detection (experimental)", essentialGrid);
    layout->addWidget(enhancedShadows_, 16, 0, 1, 2);
    // Feature-112: the three checks of the flashes watch, each with what it is
    // for, and below them what they share.
    const auto explained = [](const QString& title, const QString& text, QWidget* parent) {
        auto* label = new QLabel(title.isEmpty() ? text : "<b>" + title + "</b><br>" + text, parent);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        return label;
    };
    standardCheck_ = explained("Standard detection", "Always on. Finds flashes with several bright pixels, also bright and long "
        "ones. It saves a clip and tells your group at once.", essentialGrid);
    standardCheck_->setObjectName("standardCheckText");
    layout->addWidget(standardCheck_, 0, 0, 1, 2);

    enhancedCheck_ = new QWidget(essentialGrid);
    enhancedCheck_->setObjectName("enhancedCheck");
    auto* enhancedGrid = new QGridLayout(enhancedCheck_);
    enhancedGrid->setContentsMargins(0, 8, 0, 0);
    enhancedGrid->setColumnStretch(0, 1);
    enhancedFlashes_ = new QCheckBox("Enhanced flash detection (experimental)", enhancedCheck_);
    enhancedFlashes_->setObjectName("enhancedFlashes");
    enhancedFlashes_->setToolTip("Also check small patches with a pixel above K for a round flash. "
        "May add false triggers and a little processing time. Raw Bayer frames use standard detection only.");
    enhancedGrid->addWidget(enhancedFlashes_, 0, 0, 1, 2);
    enhancedGrid->addWidget(explained({}, "For small, sharp flashes: fewer bright pixels than Minimum patch, but the shape of a "
        "point of light. Uses K and the stabilization too, and saves a clip at once.", enhancedCheck_), 1, 0, 1, 2);
    flashScore_ = new QDoubleSpinBox(enhancedCheck_);
    flashScore_->setObjectName("minFlashScore");
    flashScore_->setRange(0.01, 1000000);
    flashScore_->setValue(DetectionSettings{}.minFlashScore);
    flashScore_->setToolTip("Minimum fit score for enhanced flashes. Lower scores accept fainter spots "
        "and may add false triggers. K still applies to the brightest pixel.");
    flashScoreLabel_ = named("Minimum flash score", flashScore_, enhancedCheck_);
    enhancedGrid->addWidget(flashScoreLabel_, 2, 0);
    enhancedGrid->addWidget(flashScore_, 2, 1);
    layout->addWidget(enhancedCheck_, 13, 0, 1, 2);

    faintCheck_ = new QWidget(essentialGrid);
    faintCheck_->setObjectName("faintCheck");
    auto* faintColumn = new QVBoxLayout(faintCheck_);
    faintColumn->setContentsMargins(0, 8, 0, 0);
    faintSearch_ = new QCheckBox("Faint search (experimental)", faintCheck_);
    faintSearch_->setObjectName("faintSearch");
    faintSearch_->setToolTip("While Monitoring, searches the whole picture for spots with the shape of a point of light, also those "
        "too faint for the detection above. It treats them like every other flash: it saves a clip of each, sends it to your group "
        "and lists it in the nightly report. It needs more memory than the other checks, for the frames before it has decided. "
        "For mono cameras. Set before Monitoring starts.");
    faintColumn->addWidget(faintSearch_);
    faintColumn->addWidget(explained({}, "Finds the faintest flashes: it adds up the light of a whole spot and does not use K. It "
        "decides about a second later, saves a clip and lists its finds in the report. It uses the width from Measure \u2192 Seeing, otherwise 5.5 px.",
        faintCheck_));
    layout->addWidget(faintCheck_, 14, 0, 1, 2);
    for (QCheckBox* title : {enhancedFlashes_, faintSearch_})
    {
        QFont bold = title->font();
        bold.setBold(true);
        title->setFont(bold);
    }
    connect(faintSearch_, &QCheckBox::toggled, this, [this] { if (!updating_) emit faintSearchChanged(); });

    // Feature-31: the flashes' ceiling. The sunlit side cannot show a flash.
    flashControls_ = new QWidget(essentialGrid);
    auto* flashForm = new QFormLayout(flashControls_);
    flashForm->setContentsMargins(0, 8, 0, 0);
    flashForm->addRow(explained("For all three", "A flash that several checks find is saved once. All follow the Moon when Stabilize "
        "detection is on. None of them looks at the masked part of the picture, or at ground that is too bright:", flashControls_));
    auto* ignoreRow = new QHBoxLayout();
    ignoreRow->setContentsMargins(0, 0, 0, 0);
    ignoreRow->setSpacing(8);
    ignoreAbove_ = new QDoubleSpinBox(flashControls_);
    ignoreAbove_->setObjectName("detectionIgnoreAbove");
    ignoreAbove_->setRange(0, 100); ignoreAbove_->setDecimals(0); ignoreAbove_->setSingleStep(5);
    ignoreAbove_->setSuffix(" %"); ignoreAbove_->setSpecialValueText("Off");
    ignoreAbove_->setToolTip("Pixels whose learned brightness is above this percentage of full scale are not tested: "
        "the sunlit side and the glare by the terminator, where no flash can be seen and seeing only makes false "
        "triggers. It follows the Moon's drift. Off tests every pixel.");
    // Feature-79: grow the left-out area along the limb and the horns.
    ignoreMargin_ = new QSpinBox(flashControls_);
    ignoreMargin_->setObjectName("detectionIgnoreMargin");
    ignoreMargin_->setRange(0, DetectionSettings::kMaxIgnoreMarginPixels);
    ignoreMargin_->setSuffix(" px"); ignoreMargin_->setSpecialValueText("No margin");
    ignoreMargin_->setToolTip("Also leave out this many pixels around the area Ignore brighter than leaves out: "
        "the glare edge along the sunlit limb and the horns, where seeing makes false triggers. "
        "It follows the Moon. Drawn mask shapes are not grown. See it with Show mask.");
    showExcludedMask_ = new QCheckBox("Show mask", flashControls_);
    showExcludedMask_->setObjectName("detectionShowExcludedMask");
    showExcludedMask_->setToolTip("Shades pixels excluded by Ignore brighter than in red hatch directly on the preview. "
        "Clear pixels are actively watched. Available when Ignore brighter than is enabled. Display only.");
    ignoreRow->addWidget(ignoreAbove_, 1);
    ignoreRow->addWidget(showExcludedMask_);
    flashForm->addRow("Ignore brighter than", ignoreRow);
    flashForm->addRow("Margin around it", ignoreMargin_);
    layout->addWidget(flashControls_, 15, 0, 1, 2);

    // Collapsible Advanced detection section (persists open/closed state).
    advancedSection_ = new CollapsibleSection("Advanced detection", "ui/sections/detectionAdvanced", false, content);
    advancedSection_->setObjectName("advancedDetectionSection");
    advancedSection_->toggleButton()->setObjectName("advancedDetectionToggle");
    advancedSection_->toggleButton()->setToolTip("Shows patch geometry limits, watch-specific thresholds, and background/noise learning settings.");
    auto* advHost = advancedSection_->content();
    auto* advGrid = new QGridLayout;
    advGrid->setContentsMargins(0, 0, 0, 0);
    advGrid->setColumnStretch(0, 1);
    maximum_->setParent(advHost);
    maxSlider_->setParent(advHost);
    compactness_->setParent(advHost);
    compactnessSlider_->setParent(advHost);
    sizeReading_->setParent(advHost);
    advGrid->addWidget(named("Maximum patch", maximum_, advHost), 0, 0); advGrid->addWidget(maximum_, 0, 1);
    advGrid->addWidget(maxSlider_, 1, 0, 1, 2);
    advGrid->addWidget(named("Maximum box / patch", compactness_, advHost), 2, 0); advGrid->addWidget(compactness_, 2, 1);
    advGrid->addWidget(compactnessSlider_, 3, 0, 1, 2);
    advGrid->addWidget(sizeReading_, 4, 0, 1, 2);
    advancedSection_->contentLayout()->addLayout(advGrid);

    // Watch-specific limits inside Advanced detection.
    skyAdvanced_ = new QWidget(advHost);
    auto* skyAdvForm = new QFormLayout(skyAdvanced_);
    skyAdvForm->setContentsMargins(0, 0, 0, 0);
    brightening_ = new QDoubleSpinBox(skyAdvanced_);
    brightening_->setObjectName("brighteningShare");
    brightening_->setRange(0, 100); brightening_->setDecimals(1); brightening_->setSingleStep(0.5);
    brightening_->setSuffix(" % of frame"); brightening_->setSpecialValueText("Off");
    brightening_->setToolTip("A frame fires when this share of the unmasked pixels rises by K at once: lightning, a fireball's flare.");
    release_ = new QDoubleSpinBox(skyAdvanced_);
    release_->setObjectName("releaseSeconds");
    release_->setRange(0, 3600); release_->setDecimals(0); release_->setSuffix(" s"); release_->setSpecialValueText("Never");
    release_->setToolTip("A patch that keeps firing this long is learned into the background, so a star drifting past "
        "a fixed camera stops firing. Aircraft and satellites move on faster and keep firing.");
    skyAdvForm->addRow("Large brightening", brightening_);
    skyAdvForm->addRow("Learn a patch after", release_);
    advancedSection_->contentLayout()->addWidget(skyAdvanced_);
    skyAdvanced_->hide();

    // Feature-31: the shadows' large darkening.
    darkControls_ = new QWidget(advHost);
    auto* darkForm = new QFormLayout(darkControls_);
    darkForm->setContentsMargins(0, 0, 0, 0);
    darkShare_ = new QDoubleSpinBox(darkControls_);
    darkShare_->setObjectName("darkeningShare");
    darkShare_->setRange(0, 100); darkShare_->setDecimals(1); darkShare_->setSingleStep(0.5);
    darkShare_->setSuffix(" % of frame"); darkShare_->setSpecialValueText("Off");
    darkShare_->setToolTip("A frame fires when this share of the unmasked pixels falls by K at once: a plane or bird "
        "filling the field. A cloud edge does the same.");
    darkForm->addRow("Large darkening", darkShare_);
    advancedSection_->contentLayout()->addWidget(darkControls_);

    auto* background = new QWidget(advHost);
    auto* model = new QFormLayout(background);
    model->setContentsMargins(0, 4, 0, 0);
    referenceTime_ = new QDoubleSpinBox(background);
    referenceTime_->setObjectName("detectionReferenceTime");
    referenceTime_->setRange(0.05, 300.0);
    referenceTime_->setSuffix(" s");
    referenceTime_->setSingleStep(0.1);
    referenceTime_->setToolTip("Time constant for background learning. Lower values follow brightness changes faster.");
    referenceSlider_ = new MeterSlider(referenceTime_->minimum(), referenceTime_->maximum(), background);
    referenceSlider_->setObjectName("referenceTimeSlider");
    referenceSlider_->setToolTip("Reference time: how quickly the background learns changes in brightness.");
    minimumNoise_ = new QDoubleSpinBox(background);
    minimumNoise_->setObjectName("detectionMinNoise");
    minimumNoise_->setRange(0.01, 65535.0);
    minimumNoise_->setSuffix(" ADU");
    minimumNoise_->setSingleStep(0.1);
    minimumNoise_->setToolTip(
        "Safety floor for estimated pixel noise (in native ADU). Normally leave this below your camera's real noise "
        "(e.g. 0.5 ADU for 8-bit) so it only prevents dead-quiet pixels from dividing by ~0. Raising it above the "
        "camera's measured noise clamps every pixel's noise up to this value, lowering sensitivity across the frame "
        "(and making the Noise map uniform red because every pixel sits at the same clamped value).");
    noiseSlider_ = new MeterSlider(minimumNoise_->minimum(), minimumNoise_->maximum(), background);
    noiseSlider_->setObjectName("minimumNoiseSlider");
    noiseSlider_->setToolTip("Minimum noise: lower bound (safety floor) for estimated pixel noise in native ADU.");
    model->addRow("Reference time", referenceTime_);
    model->addRow(referenceSlider_);
    model->addRow("Minimum noise", minimumNoise_);
    model->addRow(noiseSlider_);
    advancedSection_->contentLayout()->addWidget(background);
    column->addWidget(advancedSection_);

    // Collapsible Diagnostics section (persists open/closed state).
    diagnosticsSection_ = new CollapsibleSection("Diagnostics", "ui/sections/detectionDiagnostics", false, content);
    diagnosticsSection_->setObjectName("diagnosticsDetectionSection");
    diagnosticsSection_->toggleButton()->setObjectName("diagnosticsDetectionToggle");
    diagnosticsSection_->toggleButton()->setToolTip("Shows live detector noise floor, peak position, timing, and patch diagnostics.");
    auto* diagHost = diagnosticsSection_->content();
    state_ = new ReadoutLabel({stateText(widest, decisionText(widest, false)),
        stateText(widestFall, decisionText(widestFall, false)), kSettlingState}, diagHost);
    state_->setObjectName("detectionState");
    state_->setText("Start a source to measure its noise.");
    diagnosticsSection_->contentLayout()->addWidget(state_);
    column->addWidget(diagnosticsSection_);
    column->addStretch(1);

    connect(sigma_, &QDoubleSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(minimum_, &QSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(maximum_, &QSpinBox::valueChanged, this, [this] { controlsChanged(true); });
    for (auto* spin : {compactness_, referenceTime_, minimumNoise_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(enhancedFlashes_, &QCheckBox::toggled, this, [this](bool on) {
        flashScoreLabel_->setVisible(on && watch_ == Watch::MoonFlashes);
        flashScore_->setVisible(on && watch_ == Watch::MoonFlashes);
        controlsChanged();
    });
    connect(flashScore_, &QDoubleSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(oneFrame_, &QCheckBox::toggled, this, [this] { controlsChanged(); });
    linkShadowOption(enhancedShadows_, stabilize_);
    connect(enhancedShadows_, &QCheckBox::toggled, this, [this] { controlsChanged(); });
    connect(stabilize_, &QCheckBox::toggled, this, [this] { controlsChanged(); });
    connect(filterLunarArtifacts_, &QCheckBox::toggled, this, [this] { controlsChanged(); });
    connect(compensateStarDrift_, &QCheckBox::toggled, this, [this] { controlsChanged(); });
    connect(sigmaFine_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) sigma_->setValue(sigmaFine_->number(p)); });
    connect(sigmaFine_, &QSlider::sliderReleased, this, [this] { showFineRange(); });
    connect(measureNoise_, &QPushButton::clicked, this, &DetectionPanel::toggleNoiseMeasurement);
    connect(useNoise_, &QPushButton::clicked, this, [this] {
        const auto suggested = noiseSuggestion();
        if (!suggested) return;
        DetectionSettings changed = settings();
        changed.sigma = suggested->sigma;
        changed.minPixels = suggested->minPixels;
        setSettings(changed);
        settingsEdited();
        emit noiseSettingsUsed(*suggested);
    });
    connect(sigmaSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) sigma_->setValue(sigmaSlider_->number(p)); });
    connect(minSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) minimum_->setValue(static_cast<int>(std::round(minSlider_->number(p)))); });
    connect(maxSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) maximum_->setValue(static_cast<int>(std::round(maxSlider_->number(p)))); });
    connect(compactnessSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) compactness_->setValue(compactnessSlider_->number(p)); });
    connect(referenceSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) referenceTime_->setValue(referenceSlider_->number(p)); });
    connect(noiseSlider_, &QSlider::valueChanged, this, [this](int p) { if (!updating_) minimumNoise_->setValue(noiseSlider_->number(p)); });
    connect(overlay_, &QComboBox::currentIndexChanged, this, [this] {
        if (showExcludedMask_)
        {
            const QSignalBlocker blocked(showExcludedMask_);
            showExcludedMask_->setChecked(overlay() == DetectionOverlay::Mask);
        }
        if (overlay() == DetectionOverlay::None || overlay() == DetectionOverlay::Mask)
            overlayLegend_->setLegend(DetectionOverlay::None, {}, {});
        emit displayChanged();
    });
    connect(showExcludedMask_, &QCheckBox::toggled, this, [this](bool on) {
        const int maskIdx = overlay_->findData(static_cast<int>(DetectionOverlay::Mask));
        if (on && maskIdx >= 0)
            overlay_->setCurrentIndex(maskIdx);
        else if (!on && overlay() == DetectionOverlay::Mask)
            overlay_->setCurrentIndex(0);
    });
    connect(target_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!updating_) emit watchRequested(static_cast<Watch>(target_->itemData(index).toInt()));
    });
    for (auto* spin : {brightening_, release_, darkShare_, ignoreAbove_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(ignoreMargin_, &QSpinBox::valueChanged, this, [this] { controlsChanged(); });
    connect(drawMask_, &QToolButton::toggled, this, [this](bool on) { emit maskDrawingChanged(on); });
    connect(follow_, &QCheckBox::toggled, this, [this](bool on) {
        followControls_->setVisible(on);
        if (!updating_) emit skyExtrasChanged();
    });
    for (auto* spin : {minExposure_, maxExposure_, maxGain_, gainStep_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) emit skyExtrasChanged(); });
    connect(clearMask_, &QToolButton::clicked, this, [this] {
        mask_ = {};
        showMask();
        emit settingsChanged();
    });
    connect(profileCombo_, &QComboBox::currentIndexChanged, this, &DetectionPanel::onProfileComboChanged);
    connect(saveProfile_, &QToolButton::clicked, this, &DetectionPanel::onSaveProfileClicked);
    connect(deleteProfile_, &QToolButton::clicked, this, &DetectionPanel::onDeleteProfileClicked);
    reloadProfiles();
    showWatchedChange();
    setSettings({});
}

// Feature-45: the controls at the top are for the change the watch looks
// for, a rise or, in the shadows' watch, a fall. Their help says which.
void DetectionPanel::showWatchedChange()
{
    const bool falls = looksForFalls(watch_);
    sigma_->setToolTip(falls
        ? "Sensitivity K: a pixel fires when it falls K times its own noise below the learned background. On sunlit "
          "terrain K 12 or more keeps seeing from triggering. Lower is more sensitive and gives more false triggers."
        : "Sensitivity K: a pixel fires when it rises K times its own noise above the learned background. Lower is more "
          "sensitive and gives more false triggers.");
    // Feature-27: the marks and the graph show one pixel, not the detector's decision.
    const QString onePixel = QString("One pixel beyond K is not an event yet: its patch must also pass the size, shape and "
        "confirmation checks. <b>Would trigger</b> in the readout is the detector's decision. To check that a real %1 would "
        "be found, add a marked test signal (<b>View &rarr; Testing tools</b>).").arg(falls ? "shadow" : "flash");
    sigmaSlider_->setToolTip(QString("Sensitivity K. The teal mark is the strongest %1 of any pixel in this frame, in units "
        "of that pixel's noise. The amber mark is the strongest of the last seconds. ").arg(falls ? "fall" : "rise") + onePixel);
    sigmaFine_->setToolTip("Fine adjustment of K in steps of 0.1, over a short range around it. The numbers are the K at its ends. "
        "The shaded part is where the noise reaches, once you have measured it. Keep K about 1 above that.");
    measureNoise_->setToolTip(QString("Measures for about 20 seconds how high the noise reaches, in Preview. Single %1 in that time do not "
        "change the result. Then it offers a K just above the noise%2. Measure again when the exposure, the gain or the seeing changes.")
        .arg(falls ? "shadows" : watchTarget(watch_) == Target::Sky ? "meteors or aircraft" : "flashes or satellites",
            watch_ == Watch::MoonFlashes ? " and the minimum patch for the faintest flash" : ""));
    history_->setToolTip(QString("The strongest %1 of any pixel in each frame of the last 10 seconds, in units of that pixel's "
        "noise. The dashed line is K. ").arg(falls ? "fall" : "rise") + onePixel);
    minimum_->setToolTip(falls
        ? "The fewest connected darkened pixels that count as a shadow. Raise it to ignore noise and small seeing ripples."
        : watch_ == Watch::MoonFlashes
            ? "Minimum connected pixels at K for a standard trigger. Enhanced flashes may pass with fewer pixels."
            : "The fewest connected firing pixels that count as an event. Raise it to ignore single hot pixels and noise.");
    maximum_->setToolTip(falls
        ? "The most connected darkened pixels a shadow may have: a plane or the ISS covers many. Larger patches (a cloud "
          "edge) are ignored."
        : "The most connected firing pixels an event may have. Larger patches (a seeing ripple across a crater rim, a "
          "cloud) are ignored.");
    minSlider_->setToolTip(QString("Minimum patch. The marks show the current and recent largest %1.").arg(falls ? "shadow" : "patch"));
    maxSlider_->setToolTip(QString("Maximum patch. The marks show the current and recent largest %1.").arg(falls ? "shadow" : "patch"));
    compactness_->setToolTip(QString("Largest allowed bounding-box area divided by the number of pixels in the %1.")
        .arg(falls ? "shadow" : "patch"));
    compactnessSlider_->setToolTip(falls
        ? "Maximum box / patch: how spread out a shadow may be. A plane's or the ISS's silhouette is near 1-2; a seeing "
          "ripple along a crater rim is much higher."
        : "Maximum box / patch: how spread out a patch may be. A compact flash is near 1-2; a long thin edge is much higher.");
    oneFrame_->setToolTip(QString("Off requires two consecutive passing frames. %1 can then be missed.")
        .arg(falls ? "A shadow seen on one frame only" : "A single-frame flash"));
    // Feature-72: the mask is fixed to the camera in every watch. In the sky
    // it covers the horizon; on the Moon, defects of the sensor or optics.
    const bool sky = watchTarget(watch_) == Target::Sky;
    drawMask_->setToolTip(QString("While on, shapes drawn on the preview are left out of detection: %1. "
        "The mask stays on the same camera pixels%2. Drag for a rectangle, or click the corners of a shape and "
        "double-click to close it.")
        .arg(sky ? "the ground, trees, roofs, lights"
                 : "sensor defects such as a flickering pixel cluster, a dust shadow or a reflection",
             sky ? "" : ", even when the Moon drifts or Stabilize detection follows it"));
    clearMask_->setToolTip("Removes every shape of this watch's mask: the whole frame is watched again.");
    updateExcludedMaskAvailability();
}

void DetectionPanel::updateExcludedMaskAvailability()
{
    const bool available = (watch_ == Watch::MoonFlashes) && (ignoreAbove_->value() > 0.0);
    const int maskIdx = overlay_->findData(static_cast<int>(DetectionOverlay::Mask));
    if (available && maskIdx < 0)
    {
        overlay_->addItem("Excluded mask", static_cast<int>(DetectionOverlay::Mask));
    }
    else if (!available && maskIdx >= 0)
    {
        if (overlay_->currentIndex() == maskIdx) overlay_->setCurrentIndex(0);
        overlay_->removeItem(maskIdx);
    }
    if (showExcludedMask_)
    {
        showExcludedMask_->setEnabled(available);
        ignoreMargin_->setEnabled(available);
        if (!available && showExcludedMask_->isChecked())
        {
            const QSignalBlocker blocked(showExcludedMask_);
            showExcludedMask_->setChecked(false);
        }
    }
    const bool falls = looksForFalls(watch_);
    QString tip = QString(
        "Diagnostic map drawn on the preview (display only — saved frames are never altered):\n"
        "• Sigma map: how close each pixel is to K (blue = calm, red = %1).\n"
        "• Noise map: per-pixel frame-to-frame fluctuation (deep blue = quiet and most sensitive; "
        "teal = moderate; amber to bright yellow = noisiest 5% of pixels, where the detector is least sensitive).")
        .arg(falls ? "fell by K or more" : "at or above K");
    if (available)
    {
        tip += "\n• Excluded mask: red hatch marks pixels brighter than Ignore brighter than or under the drawn mask; "
            "clear pixels are watched.";
    }
    overlay_->setToolTip(tip);
    overlay_->setWhatsThis(tip);
}

DetectionSettings DetectionPanel::settings() const
{
    // shown_ holds what has no control here: the limits of the change the
    // watch does not look for keep the values last set (Feature-45).
    DetectionSettings values = shown_;
    values.sigma = sigma_->value();
    values.minPixels = minimum_->value();
    values.oneFrame = oneFrame_->isChecked();
    values.enhancedShadows = enhancedShadows_->isChecked();
    values.enhancedFlashes = enhancedFlashes_->isChecked();
    values.minFlashScore = flashScore_->value();
    values.stabilizeDetection = stabilize_->isChecked();
    values.compensateStarDrift = compensateStarDrift_->isChecked();
    values.referenceTimeConstantSeconds = referenceTime_->value();
    values.minNoiseAdu = minimumNoise_->value();
    // Feature-45: Maximum patch and Maximum box / patch are the limits of
    // the change looked for.
    if (looksForFalls(watch_))
    {
        values.maxDarkPixels = maximum_->value();
        values.maxDarkBoxRatio = compactness_->value();
    }
    else
    {
        values.maxPixels = maximum_->value();
        values.maxPatchBoxRatio = compactness_->value();
    }
    // Feature-31: darkening is the shadows' watch, the ceiling the flashes'.
    values.darkeningShare = darkShare_->value() / 100;
    values.filterLunarArtifacts = filterLunarArtifacts_->isChecked();
    values.ignoreAboveShare = ignoreAbove_->value() / 100;
    values.ignoreMarginPixels = ignoreMargin_->value();
    values.brighteningShare = brightening_->value() / 100;
    values.releaseSeconds = release_->value();
    values.mask = mask_;
    return settingsForWatch(values, watch_);
}

Target DetectionPanel::target() const
{
    return watchTarget(watch_);
}

Watch DetectionPanel::watch() const
{
    return watch_;
}

QString DetectionPanel::watchTitle() const
{
    const int index = target_->findData(static_cast<int>(watch_));
    return index >= 0 ? target_->itemText(index) : QString();
}

void DetectionPanel::setWatch(Watch watch)
{
    const DetectionSettings current = settings();
    watch_ = watch;
    const bool updating = updating_;
    updating_ = true;
    target_->setCurrentIndex(std::max(0, target_->findData(static_cast<int>(watch))));
    updating_ = updating;
    const bool isSky = watchTarget(watch) == Target::Sky;
    if (modeHeader_)
    {
        const WorkspaceMode ws = watch == Watch::MoonShadows ? WorkspaceMode::Shadows
            : (isSky ? WorkspaceMode::Sky : WorkspaceMode::Flashes);
        modeHeader_->setMode(ws);
    }
    sky_->setVisible(isSky);
    meteorRow_->setVisible(watch == Watch::Sky);
    faintMeteorRow_->setVisible(watch == Watch::Sky);
    if (watch != Watch::Sky) meteorOnly_->setChecked(false);
    skyAdvanced_->setVisible(isSky);
    timelapseRow_->setVisible(watch == Watch::SkySlow);
    flashControls_->setVisible(watch == Watch::MoonFlashes);
    if (readyRow_) readyRow_->setVisible(watch == Watch::MoonFlashes);
    if (collabRow_) collabRow_->setVisible(watch == Watch::MoonFlashes);
    if (lunarCoordsRow_) lunarCoordsRow_->setVisible(watch == Watch::MoonFlashes);
    darkControls_->setVisible(watch == Watch::MoonShadows);
    filterLunarArtifacts_->setVisible(watch == Watch::MoonShadows);
    stabilize_->setVisible(!isSky);
    compensateStarDrift_->setVisible(isSky);
    if (isSky) stabilizeStatus_->hide();
    drawMask_->setChecked(false);
    // Feature-45: until the window sets the watch's own settings, the
    // controls show these ones' limits for the change this watch looks for.
    showWatchedChange();
    setSettings(current);
    reloadProfiles();
}

void DetectionPanel::setTargetEditable(bool editable)
{
    target_->setEnabled(editable);
    meteorOnly_->setEnabled(editable);
}

bool DetectionPanel::addMaskShape(const MaskShape& shape)
{
    const DetectionMask grown = mask_.with(shape);
    if (grown.count() == mask_.count()) return false;
    mask_ = grown;
    showMask();
    emit settingsChanged();
    return true;
}

bool DetectionPanel::addMaskRect(QRect rect)
{
    return !rect.isEmpty() && addMaskShape(DetectionMask::rectangle(rect.x(), rect.y(), rect.width(), rect.height()));
}

bool DetectionPanel::drawingMask() const
{
    return drawMask_->isChecked();
}

void DetectionPanel::setDrawingMask(bool on)
{
    const QSignalBlocker blocked(drawMask_);
    drawMask_->setChecked(on);
}

SkyExtras DetectionPanel::skyExtras() const
{
    return {follow_->isChecked(), minExposure_->value(), maxExposure_->value(), maxGain_->value(), gainStep_->value()};
}

void DetectionPanel::setSkyExtras(const SkyExtras& extras)
{
    const bool updating = updating_;
    updating_ = true;
    follow_->setChecked(extras.follow);
    followControls_->setVisible(extras.follow);
    minExposure_->setValue(extras.minExposureMs);
    maxExposure_->setValue(extras.maxExposureMs);
    maxGain_->setValue(extras.maxGain);
    gainStep_->setValue(extras.gainStep);
    updating_ = updating;
}


WatchTimelapse DetectionPanel::watchTimelapse() const
{
    return {timelapse_->isChecked(), timelapseInterval_->value()};
}

void DetectionPanel::setWatchTimelapse(const WatchTimelapse& timelapse)
{
    const bool updating = updating_;
    updating_ = true;
    timelapse_->setChecked(timelapse.on);
    timelapseInterval_->setValue(timelapse.intervalSeconds);
    updating_ = updating;
}

void DetectionPanel::setWatchTimelapseEditable(bool editable)
{
    timelapse_->setEnabled(editable);
    timelapseInterval_->setEnabled(editable);
}

bool DetectionPanel::faintSearch() const { return faintSearch_->isChecked(); }

void DetectionPanel::setFaintSearch(bool on)
{
    const bool updating = updating_;
    updating_ = true;
    faintSearch_->setChecked(on);
    updating_ = updating;
}

bool DetectionPanel::faintMeteors() const { return faintMeteors_->isChecked(); }

void DetectionPanel::setFaintMeteors(bool on)
{
    const bool updating = updating_;
    updating_ = true;
    faintMeteors_->setChecked(on);
    updating_ = updating;
}

void DetectionPanel::showFaintMeteors(const QString& text)
{
    faintMeteorReading_->setText(text);
    faintMeteorReading_->setVisible(!text.isEmpty());
}

void DetectionPanel::setFaintSearchEditable(bool editable)
{
    faintSearch_->setEnabled(editable);
    faintMeteors_->setEnabled(editable);
}

void DetectionPanel::showFollow(const QString& text)
{
    followReading_->setText(text);
    followReading_->setVisible(!text.isEmpty());
}

void DetectionPanel::showMask()
{
    maskLabel_->setText(mask_.empty() ? QString("No mask")
        : QString("Mask: %1 of %2 shapes").arg(mask_.count()).arg(DetectionMask::kMaxShapes));
    clearMask_->setEnabled(!mask_.empty());
}

void DetectionPanel::setSettings(const DetectionSettings& given)
{
    const DetectionSettings settings = settingsForWatch(given, watch_);
    if (!settings.valid()) return;
    shown_ = settings;
    updating_ = true;
    brightening_->setValue(100 * settings.brighteningShare);
    release_->setValue(settings.releaseSeconds);
    mask_ = settings.mask;
    showMask();
    ignoreAbove_->setValue(100 * settings.ignoreAboveShare);
    ignoreMargin_->setValue(settings.ignoreMarginPixels);
    darkShare_->setValue(100 * settings.darkeningShare);
    filterLunarArtifacts_->setChecked(settings.filterLunarArtifacts);
    // Feature-45: the maximum patch and box are those of the change looked for.
    sigma_->setValue(settings.sigma); minimum_->setValue(settings.minPixels); maximum_->setValue(settings.patchMaxPixels());
    oneFrame_->setChecked(settings.oneFrame);
    enhancedShadows_->setVisible(watch_ == Watch::MoonShadows);
    enhancedShadows_->setChecked(settings.enhancedShadows);
    for (QWidget* part : {static_cast<QWidget*>(standardCheck_), enhancedCheck_, faintCheck_})
        part->setVisible(watch_ == Watch::MoonFlashes);
    enhancedFlashes_->setChecked(settings.enhancedFlashes);
    flashScore_->setValue(settings.minFlashScore);
    flashScoreLabel_->setVisible(settings.enhancedFlashes);
    flashScore_->setVisible(settings.enhancedFlashes);
    stabilize_->setChecked(settings.stabilizeDetection);
    compensateStarDrift_->setChecked(settings.compensateStarDrift);
    const bool showStab = settings.stabilizeDetection || settings.compensateStarDrift;
    stabilizeStatus_->setVisible(showStab);
    // Until the next frame's summary, show the waiting text of the kind in
    // use, not the last text of the other kind.
    if (showStab && !stabilizeStatus_->text().startsWith(settings.compensateStarDrift ? "Star drift:" : "Stabilization:"))
        stabilizeStatus_->setText(settings.compensateStarDrift
            ? "Star drift: looking for stars" : "Stabilization: waiting for frames");
    compactness_->setValue(settings.patchMaxBoxRatio());
    referenceTime_->setValue(settings.referenceTimeConstantSeconds);
    minimumNoise_->setValue(settings.minNoiseAdu);
    sigmaSlider_->setValue(sigmaSlider_->position(sigma_->value()));
    showFineRange();
    minSlider_->setValue(minSlider_->position(minimum_->value()));
    maxSlider_->setValue(maxSlider_->position(maximum_->value()));
    compactnessSlider_->setValue(compactnessSlider_->position(compactness_->value()));
    referenceSlider_->setValue(referenceSlider_->position(referenceTime_->value()));
    noiseSlider_->setValue(noiseSlider_->position(minimumNoise_->value()));
    updating_ = false;
    updateExcludedMaskAvailability();
    showNoise();
}

void DetectionPanel::controlsChanged(bool maximumChanged)
{
    if (updating_) return;
    // The minimum and maximum patch shown are the limits of the change the
    // watch looks for (Feature-45); the one not just changed follows.
    if (minimum_->value() > maximum_->value())
    {
        const QSignalBlocker blockMinimum(minimum_), blockMaximum(maximum_);
        if (maximumChanged) minimum_->setValue(maximum_->value());
        else maximum_->setValue(minimum_->value());
    }
    setSettings(settings());
    settingsEdited();
}

// The observer changed something: the settings are no longer those of the chosen profile.
void DetectionPanel::settingsEdited()
{
    if (profileCombo_->currentIndex() != 0)
    {
        const QSignalBlocker blocked(profileCombo_);
        profileCombo_->setCurrentIndex(0);
        deleteProfile_->setEnabled(false);
    }
    emit settingsChanged();
}

void DetectionPanel::reloadProfiles()
{
    const QString selectedName = profileCombo_->currentData().toString();
    const QSignalBlocker blocked(profileCombo_);
    profileCombo_->clear();
    profileCombo_->addItem("Custom / current", QString());
    const auto profiles = loadSavedDetectionProfiles(watch_);
    for (const SavedDetectionProfile& p : profiles)
    {
        const QString label = p.hasMask ? QString("%1 (+mask)").arg(p.name) : p.name;
        profileCombo_->addItem(label, p.name);
    }
    const int idx = selectedName.isEmpty() ? 0 : profileCombo_->findData(selectedName);
    profileCombo_->setCurrentIndex(std::max(0, idx));
    deleteProfile_->setEnabled(profileCombo_->currentIndex() > 0);
}

bool DetectionPanel::saveCurrentProfile(const QString& name, bool includeMask)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return false;
    SavedDetectionProfile profile;
    profile.name = trimmed;
    profile.watch = watch_;
    profile.settings = settings();
    profile.hasMask = includeMask;
    if (profile.hasMask)
        profile.mask = mask_;
    else
        profile.settings.mask = {};
    saveNamedDetectionProfile(profile);
    reloadProfiles();
    const int idx = profileCombo_->findData(trimmed);
    if (idx > 0)
    {
        const QSignalBlocker blocked(profileCombo_);
        profileCombo_->setCurrentIndex(idx);
        deleteProfile_->setEnabled(true);
    }
    return true;
}

bool DetectionPanel::applyProfile(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return false;
    const auto profiles = loadSavedDetectionProfiles(watch_);
    for (const SavedDetectionProfile& p : profiles)
    {
        if (p.name.compare(trimmed, Qt::CaseInsensitive) != 0) continue;
        DetectionSettings next = p.settings;
        next.mask = p.hasMask ? p.mask : mask_;
        setSettings(next);
        const int idx = profileCombo_->findData(p.name);
        if (idx > 0)
        {
            const QSignalBlocker blocked(profileCombo_);
            profileCombo_->setCurrentIndex(idx);
            deleteProfile_->setEnabled(true);
        }
        emit settingsChanged();
        return true;
    }
    return false;
}

bool DetectionPanel::deleteProfile(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return false;
    removeNamedDetectionProfile(watch_, trimmed);
    reloadProfiles();
    return true;
}

void DetectionPanel::onProfileComboChanged(int index)
{
    deleteProfile_->setEnabled(index > 0);
    if (index <= 0) return;
    const QString name = profileCombo_->itemData(index).toString();
    applyProfile(name);
}

void DetectionPanel::onSaveProfileClicked()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Save detection profile");
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    auto* nameEdit = new QLineEdit(&dialog);
    nameEdit->setObjectName("detectionProfileNameEdit");
    nameEdit->setPlaceholderText(watchTarget(watch_) == Target::Sky
        ? "e.g. Backyard meteors, Dark site sky"
        : "e.g. Moon dark side, Lunar transit");
    if (profileCombo_->currentIndex() > 0)
        nameEdit->setText(profileCombo_->currentData().toString());
    form->addRow("Profile name", nameEdit);
    layout->addLayout(form);

    auto* includeMaskBox = new QCheckBox(
        mask_.empty()
            ? QString("Include mask (currently empty)")
            : QString("Include mask (%1 shape(s))").arg(mask_.count()),
        &dialog);
    includeMaskBox->setObjectName("detectionProfileIncludeMask");
    includeMaskBox->setChecked(false);
    includeMaskBox->setToolTip("Off (default): loading this profile keeps whatever mask you already have. "
        "On: loading this profile replaces the mask with the saved one.");
    layout->addWidget(includeMaskBox);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    nameEdit->setFocus();
    if (dialog.exec() != QDialog::Accepted) return;

    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty())
    {
        QMessageBox::warning(this, "Save detection profile", "Enter a name for the detection profile.");
        return;
    }
    saveCurrentProfile(name, includeMaskBox->isChecked());
}

void DetectionPanel::onDeleteProfileClicked()
{
    if (profileCombo_->currentIndex() <= 0) return;
    const QString name = profileCombo_->currentData().toString();
    deleteProfile(name);
}

DetectionOverlay DetectionPanel::overlay() const
{
    const QVariant chosen = overlay_->currentData();
    return chosen.isValid() ? static_cast<DetectionOverlay>(chosen.toInt()) : DetectionOverlay::None;
}
QImage DetectionPanel::overlayImage() const { return overlayImage_; }

// The range stays where it is while K moves inside it, and follows when K
// leaves it or was put at its end.
void DetectionPanel::showFineRange()
{
    const double k = sigma_->value(), margin = kFineReach / 10;
    if (!sigmaFine_->isSliderDown() && (k < sigmaFine_->lower() + margin || k > sigmaFine_->upper() - margin))
    {
        const double lower = std::max(sigma_->minimum(), k - kFineReach);
        sigmaFine_->setBounds(lower, lower + 2 * kFineReach);
    }
    fineLower_->setText(QString::number(sigmaFine_->lower(), 'f', 1));
    fineUpper_->setText(QString::number(sigmaFine_->upper(), 'f', 1));
    const QSignalBlocker blocked(sigmaFine_);
    sigmaFine_->setValue(sigmaFine_->position(k));
}

std::optional<NoiseSuggestion> DetectionPanel::noiseSuggestion() const
{
    return watch_ == Watch::MoonFlashes ? suggestSigmaAndPatch(noise_.noiseLevels, pointWidth_)
        : suggestSigma(noise_.noiseLevels, minimum_->value());
}

void DetectionPanel::setNoiseMeasurement(const TuneWatchStatus& status)
{
    noise_ = status;
    noiseSettings_ = settings();
    showNoise();
}

void DetectionPanel::setPointWidth(double pixels)
{
    pointWidth_ = pixels;
    showNoise();
}

void DetectionPanel::setNoiseMeasurable(bool possible)
{
    noiseMeasurable_ = possible;
    showNoise();
}

void DetectionPanel::showNoise()
{
    // A result holds for any K and minimum patch, but not for other changes of the settings.
    DetectionSettings now = settings();
    now.sigma = noiseSettings_.sigma;
    now.minPixels = noiseSettings_.minPixels;
    if (!noise_.noiseLevels.empty() && now != noiseSettings_) noise_ = {};

    using State = TuneWatchStatus::State;
    measuringNoise_ = noise_.state == State::Waiting || noise_.state == State::Measuring;
    measureNoise_->setText(noise_.state == State::Measuring ? QString("Measuring… %1% (stop)").arg(std::lround(100 * noise_.progress))
        : measuringNoise_ ? QString("Waiting… (stop)") : QString("Measure noise level"));
    measureNoise_->setEnabled(measuringNoise_ || noiseMeasurable_);

    const auto atPatch = suggestSigma(noise_.noiseLevels, minimum_->value());
    for (auto* slider : {sigmaSlider_, sigmaFine_}) slider->setNoise(atPatch ? atPatch->noiseSigma : 0);
    const auto suggested = noiseSuggestion();
    useNoise_->setVisible(suggested.has_value());
    if (suggested)
    {
        const QString k = QString::number(suggested->sigma, 'f', 1);
        useNoise_->setText(watch_ == Watch::MoonFlashes ? QString("Use K %1, %2 px").arg(k).arg(suggested->minPixels) : QString("Use K %1").arg(k));
        useNoise_->setEnabled(suggested->sigma != sigma_->value() || suggested->minPixels != minimum_->value());
        noiseReading_->setText(QString("The noise reaches about K %2 with patches of %1 px. %3")
            .arg(suggested->minPixels).arg(suggested->noiseSigma, 0, 'f', 1).arg(QString::fromStdString(noise_.note)).trimmed());
    }
    else noiseReading_->setText(noise_.noiseLevels.empty() ? QString::fromStdString(noise_.note)
        : QString("The noise was not measured for this minimum patch. Measure again."));
    noiseReading_->setVisible(!noiseReading_->text().isEmpty());
}

void DetectionPanel::setView(const DetectionView& view)
{
    const auto& summary = view.summary;
    latest_ = summary;
    settling_ = view.settling;
    warmingUp_ = summary.warmingUp && !view.settling;
    const bool measuring = summary.ready && !view.settling && !summary.warmingUp;
    const bool hasPatch = measuring && summary.brightPixels > 0 && !summary.patchSearchLimited;
    double high = 0;
    int big = 0;
    for (const auto& point : view.history) { high = std::max(high, point.peakSigma); big = std::max(big, point.brightPixels); }
    const int patchPixels = hasPatch ? summary.brightPixels : 0;
    const double compactness = hasPatch ? boxArea(summary) / patchPixels : 0;
    for (auto* slider : {sigmaSlider_, sigmaFine_}) slider->markers(measuring ? summary.peakSigma : 0, measuring ? high : 0);
    minSlider_->markers(patchPixels, measuring ? big : 0);
    maxSlider_->markers(patchPixels, measuring ? big : 0);
    compactnessSlider_->markers(compactness);
    noiseSlider_->markers(measuring ? summary.noiseFloor : 0);
    if (measuring)
    {
        // Feature-45: with darkening every measurement is of falls.
        const double threshold = summary.motionOnly ? DetectionSettings::kMotionSigma : summary.settings.sigma;
        sigmaReading_->setText(peakText(summary.peakSigma, threshold, high, summary.settings.darkening));
        if (hasPatch)
            sizeReading_->setText(patchText(patchPixels, big, compactness, summary.settings, summary.motionOnly));
        else if (summary.patchSearchLimited)
            sizeReading_->setText(QString("%1 px %2 across the frame.").arg(summary.brightPixels).arg(atKText(summary.settings)));
        else
            sizeReading_->setText("Patch size and shape appear when pixels reach K.");
    }
    else
    {
        sigmaReading_->setText(view.settling ? kSettlingReading
            : summary.warmingUp ? adaptingReading(summary.warmupRemainingSeconds)
            : "Learning the reference — waiting for measurements.");
        const DetectionSettings shown = settings();
        sizeReading_->setText(summary.warmingUp
            ? QString("Learning background and noise before scoring.")
            : QString("Allowed patch size %1–%2 px.").arg(shown.minPixels).arg(shown.patchMaxPixels()));
    }
    updateDecision();
    const bool showStarDrift = watchTarget(watch_) == Target::Sky && compensateStarDrift_->isChecked();
    const bool showStab = showStarDrift || (watchTarget(watch_) != Target::Sky && stabilize_->isChecked());
    stabilizeStatus_->setVisible(showStab);
    if (showStarDrift)
    {
        switch (summary.stabilizationState)
        {
        case StabilizationState::Locked:
            stabilizeStatus_->setText(QString("Star drift: tracking · %1 px/s").arg(summary.starDriftSpeed, 0, 'f', 1));
            break;
        case StabilizationState::GraceHold:
            stabilizeStatus_->setText("Star drift: stars lost for a moment · following at the measured speed");
            break;
        case StabilizationState::LostFallback:
            stabilizeStatus_->setText("Star drift: lost · ordinary sky detection");
            break;
        case StabilizationState::Off:
            stabilizeStatus_->setText("Star drift: looking for stars");
            break;
        }
    }
    else if (showStab)
    {
        const QString methodLabel = summary.stabilizationMethod == StabilizationMethod::DiskCentroid
            ? "Disk centroid (isolated disk)"
            : summary.stabilizationMethod == StabilizationMethod::FeatureLock
                ? (summary.stabilizationSource == StabilizationSource::GuidingBox
                    ? "Feature Lock (using guiding box)"
                    : "Feature Lock (automatic box)")
                : "auto";
        switch (summary.stabilizationState)
        {
        case StabilizationState::Locked:
            stabilizeStatus_->setText(QString("Stabilization: %1 · shift %2, %3 px")
                .arg(methodLabel)
                .arg(summary.stabilizationDx >= 0 ? QString("+%1").arg(summary.stabilizationDx, 0, 'f', 1) : QString::number(summary.stabilizationDx, 'f', 1))
                .arg(summary.stabilizationDy >= 0 ? QString("+%1").arg(summary.stabilizationDy, 0, 'f', 1) : QString::number(summary.stabilizationDy, 'f', 1)));
            break;
        case StabilizationState::GraceHold:
            stabilizeStatus_->setText("Stabilization: holding last shift (brief dip)");
            break;
        case StabilizationState::LostFallback:
            stabilizeStatus_->setText("Stabilization: lost — running unstabilized");
            break;
        case StabilizationState::Off:
            stabilizeStatus_->setText("Stabilization: waiting for frames");
            break;
        }
    }
    history_->setView(view);
    overlayImage_ = {};
    if (!view.map || overlay() == DetectionOverlay::None)
    {
        overlayLegend_->setLegend(DetectionOverlay::None, {}, {});
        mapScale_->setText(summary.overlaySkipped ? kOverlaySkipped : "Overlays affect the display only.");
        return;
    }
    const auto& map = *view.map;
    if (map.kind != overlay() || map.values.empty()) return;
    if (map.kind == DetectionOverlay::Mask)
    {
        overlayLegend_->setLegend(DetectionOverlay::None, {}, {});
        overlayImage_ = makeBudgetImage(map.width, map.height, QImage::Format_ARGB32, map.values.get_allocator().budget);
        size_t excluded = 0;
        for (int y = 0; y < map.height; ++y)
        {
            auto* row = reinterpret_cast<QRgb*>(overlayImage_.scanLine(y));
            const size_t rowOff = static_cast<size_t>(y) * static_cast<size_t>(map.width);
            for (int x = 0; x < map.width; ++x)
            {
                const float value = map.values[rowOff + static_cast<size_t>(x)];
                if (value >= 0.75f)
                {
                    const bool hatch = ((x + y) % 10) < 2;
                    row[x] = hatch ? qRgba(255, 95, 75, 165) : qRgba(220, 55, 45, 85);
                    ++excluded;
                }
                else
                {
                    row[x] = qRgba(0, 0, 0, 0);
                }
            }
        }
        const size_t total = static_cast<size_t>(map.width) * static_cast<size_t>(map.height);
        const int ceilingPct = static_cast<int>(std::lround(100.0 * summary.settings.ignoreAboveShare));
        if (excluded == 0)
        {
            mapScale_->setText("All pixels watched (0% excluded). Display only.");
        }
        else
        {
            const double excludedPct = total > 0 ? 100.0 * static_cast<double>(excluded) / static_cast<double>(total) : 0.0;
            mapScale_->setText(QString("Red hatch: brighter than %1% (%2% excluded). Clear: watched (%3%). Display only.")
                .arg(ceilingPct).arg(excludedPct, 0, 'f', 1).arg(100.0 - excludedPct, 0, 'f', 1));
        }
        return;
    }
    double scale = summary.settings.sigma;
    if (map.kind == DetectionOverlay::Noise)
    {
        BudgetVector<float> sorted{BudgetAllocator<float>(map.values.get_allocator().budget)};
        const size_t step = std::max(size_t{1}, (map.values.size() + 4095) / 4096);
        for (size_t i = 0; i < map.values.size(); i += step) sorted.push_back(map.values[i]);
        auto at = sorted.begin() + static_cast<ptrdiff_t>(sorted.size() * 95 / 100);
        std::nth_element(sorted.begin(), at, sorted.end());
        scale = std::max(0.5, static_cast<double>(*at));
    }
    overlayImage_ = makeBudgetImage(map.width, map.height, QImage::Format_ARGB32, map.values.get_allocator().budget);
    QRgb palette[256];
    for (int level = 0; level < 256; ++level)
    {
        const double t = level / 255.0;
        const QColor color = map.kind == DetectionOverlay::Noise
            ? noiseMapColor(t)
            : sigmaMapColor(t, level == 255);
        palette[level] = qRgba(color.red(), color.green(), color.blue(), 50 + level * 140 / 255);
    }
    for (int y = 0; y < map.height; ++y)
    {
        auto* row = reinterpret_cast<QRgb*>(overlayImage_.scanLine(y));
        for (int x = 0; x < map.width; ++x)
        {
            const double value = map.values[static_cast<size_t>(y) * map.width + x];
            row[x] = palette[static_cast<int>(std::clamp(value / scale, 0.0, 1.0) * 255)];
        }
    }
    if (map.kind == DetectionOverlay::Sigma)
    {
        overlayLegend_->setLegend(DetectionOverlay::Sigma,
            QStringLiteral("0 σ (calm)"),
            QString("≥ K %1 σ (passes)").arg(scale, 0, 'f', 1));
        mapScale_->setText(QString("Red: %1 (K %2 sigma). Display only.").arg(atKText(summary.settings)).arg(scale, 0, 'f', 1));
    }
    else
    {
        overlayLegend_->setLegend(DetectionOverlay::Noise,
            QStringLiteral("0 ADU (quiet)"),
            QString("≥ %1 ADU (noisiest 5%)").arg(scale, 0, 'f', 2));
        mapScale_->setText(noiseScaleText(scale));
    }
}

void DetectionPanel::setMonitoring(bool monitoring)
{
    if (monitoring_==monitoring) return;
    monitoring_=monitoring;
    updateDecision();
}

void DetectionPanel::setTimeLapseState(bool active, bool watchingTransits, const QString& statusDetail)
{
    timeLapseActive_ = active;
    timeLapseTransits_ = active && watchingTransits;
    timeLapseDetail_ = active ? statusDetail : QString();
    content_->setEnabled(!active);
    if (!active)
    {
        timeLapseBanner_->hide();
    }
    else if (watchingTransits)
    {
        timeLapseBanner_->setStyleSheet(timeLapseBannerStyle(true));
        QString text = "Active monitoring for shadows / transits between time-lapse bursts";
        if (!statusDetail.isEmpty()) text += " (" + statusDetail + ")";
        text += ". Settings are locked during time-lapse.";
        timeLapseBanner_->setText(text);
        timeLapseBanner_->show();
    }
    else
    {
        timeLapseBanner_->setStyleSheet(timeLapseBannerStyle(false));
        timeLapseBanner_->setText("Time-lapse running — detection is OFF. Settings are locked during time-lapse.");
        timeLapseBanner_->show();
    }
    updateDecision();
}

void DetectionPanel::setCollabStatus(const QString& text, bool active)
{
    collabActive_ = active;
    if (collabButton_)
    {
        collabButton_->setText(text.isEmpty() ? QStringLiteral("Watch together (experimental)…") : text);
        refreshTheme();
    }
}

void DetectionPanel::setReadiness(int done, int of)
{
    const QString text = QString("Get ready · %1 of %2").arg(done).arg(of);
    if (readyButton_->text() != text) readyButton_->setText(text);
}

void DetectionPanel::turnOnStabilization() { stabilize_->setChecked(true); }

void DetectionPanel::showLeftOut(bool on) { showExcludedMask_->setChecked(on); }

void DetectionPanel::toggleNoiseMeasurement()
{
    if (measuringNoise_) emit noiseMeasurementCancelled();
    else emit noiseMeasurementRequested();
}

bool DetectionPanel::showLunarCoordsOverlay() const
{
    return showLunarCoordsOverlayCheck_ && showLunarCoordsOverlayCheck_->isChecked();
}

LunarAtlasSolverMode DetectionPanel::lunarCoordsSolverMode() const
{
    if (!lunarCoordsSolverCombo_)
        return LunarAtlasSolverMode::LocalOffline;
    return static_cast<LunarAtlasSolverMode>(lunarCoordsSolverCombo_->currentData().toInt());
}

void DetectionPanel::setLunarCoordsSolverMode(LunarAtlasSolverMode mode)
{
    if (!lunarCoordsSolverCombo_)
        return;
    const int idx = lunarCoordsSolverCombo_->findData(static_cast<int>(mode));
    if (idx >= 0)
        lunarCoordsSolverCombo_->setCurrentIndex(idx);
}

void DetectionPanel::setLunarCoordsState(bool buttonEnabled, const QString& buttonText,
    const QString& statusText, int statusTone)
{
    if (buttonEnabled == lunarCoordsBtnEnabled_ && statusTone == lunarCoordsTone_
        && buttonText == lunarCoordsBtnText_ && statusText == lunarCoordsStatusText_)
        return;
    lunarCoordsBtnEnabled_ = buttonEnabled;
    lunarCoordsTone_ = statusTone;
    lunarCoordsBtnText_ = buttonText;
    lunarCoordsStatusText_ = statusText;
    if (determineLunarCoordsButton_)
    {
        determineLunarCoordsButton_->setEnabled(buttonEnabled);
        if (!buttonText.isEmpty())
            determineLunarCoordsButton_->setText(buttonText);
    }
    if (lunarCoordsStatus_)
        lunarCoordsStatus_->setText(statusText);
    refreshTheme();
}

void DetectionPanel::refreshTheme()
{
    if (modeHeader_) modeHeader_->refreshTheme();
    if (overlayLegend_) overlayLegend_->update();
    if (collabButton_)
    {
        const UiTheme t = currentUiTheme();
        if (collabActive_)
        {
            collabButton_->setStyleSheet(t == UiTheme::NightRed
                ? QStringLiteral("QPushButton { background:#4a1212; border:1px solid #c94444; color:#ff9e9e; font-weight:600; padding:4px 10px; border-radius:4px; }")
                : QStringLiteral("QPushButton { background:#114232; border:1px solid #2be084; color:#c8ffe0; font-weight:600; padding:4px 10px; border-radius:4px; }"));
        }
        else
        {
            collabButton_->setStyleSheet({});
        }
    }
    if (lunarCoordsStatus_)
    {
        const UiTheme t = currentUiTheme();
        if (t == UiTheme::NightRed)
        {
            switch (lunarCoordsTone_)
            {
            case 2: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#ff9e9e; font-weight:600; font-size:11px;")); break;
            case 3: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#ff7b5c; font-weight:600; font-size:11px;")); break;
            case 1: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#e07878; font-size:11px;")); break;
            default: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#a35252; font-size:11px;")); break;
            }
        }
        else if (t == UiTheme::System)
        {
            switch (lunarCoordsTone_)
            {
            case 2: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#0a7f49; font-weight:600; font-size:11px;")); break;
            case 3: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#b45309; font-weight:600; font-size:11px;")); break;
            case 1: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#0369a1; font-size:11px;")); break;
            default: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#5b6b7d; font-size:11px;")); break;
            }
        }
        else
        {
            switch (lunarCoordsTone_)
            {
            case 2: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#34d399; font-weight:600; font-size:11px;")); break;
            case 3: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#fbbf24; font-weight:600; font-size:11px;")); break;
            case 1: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#38bdf8; font-size:11px;")); break;
            default: lunarCoordsStatus_->setStyleSheet(QStringLiteral("color:#93a4b8; font-size:11px;")); break;
            }
        }
    }
    if (timeLapseActive_ && timeLapseBanner_)
        timeLapseBanner_->setStyleSheet(timeLapseBannerStyle(timeLapseTransits_));
    update();
}

void DetectionPanel::updateDecision()
{
    if (timeLapseActive_)
    {
        if (timeLapseTransits_)
            state_->setText(timeLapseDetail_.isEmpty()
                ? QString("Active monitoring for shadows / transits between bursts.")
                : QString("Active shadow / transit monitoring — %1.").arg(timeLapseDetail_));
        else
            state_->setText("Time-lapse running — detection OFF.");
        return;
    }
    const auto& summary=latest_;
    if (settling_)
        state_->setText(kSettlingState);
    else if (warmingUp_)
        state_->setText(monitoring_
            ? QString("Monitoring — adapting detector to the scene (%1 s remaining).").arg(summary.warmupRemainingSeconds, 0, 'f', 1)
            : QString("Adapting detector to the scene (%1 s remaining). Event clips off.").arg(summary.warmupRemainingSeconds, 0, 'f', 1));
    else if (!summary.ready)
        state_->setText(QString("Learning reference (%1 frame(s)), %2.").arg(summary.learningFrames).arg(eventClipsText(monitoring_)));
    else
        state_->setText(stateText(summary, decisionText(summary, monitoring_)));
}
