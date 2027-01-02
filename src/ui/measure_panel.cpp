#include "ui/measure_panel.h"
#include "ui/focus_tab.h"
#include "ui/focus_meter_tab.h"
#include "ui/histogram_plot.h"

#include <QtCore/QSignalBlocker>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QLabel* wrapped(QWidget* parent, const QString& objectName = {})
{
    auto* label = new QLabel(parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    if (!objectName.isEmpty()) label->setObjectName(objectName);
    return label;
}

} // namespace

MeasurePanel::MeasurePanel(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    tabs_->setObjectName("measureTabs");
    layout->addWidget(tabs_);

    auto* area = new QWidget(tabs_);
    tabs_->addTab(area, "Area");
    auto* column = new QVBoxLayout(area);
    auto* tools = new QHBoxLayout;
    draw_ = new QToolButton(area);
    draw_->setObjectName("measureDraw");
    draw_->setText("Draw area");
    draw_->setCheckable(true);
    draw_->setToolTip("Drag a rectangle or click corners and double-click to finish a polygon.");
    clear_ = new QPushButton("Clear", area);
    clear_->setObjectName("measureClear");
    clear_->setToolTip("Remove the area and its measurements.");
    tools->addWidget(draw_);
    tools->addWidget(clear_);
    tools->addStretch();
    column->addLayout(tools);
    areaHelp_ = wrapped(area, "measureHelp");
    column->addWidget(areaHelp_);
    areaPlot_ = new HistogramPlot(area);
    areaPlot_->setObjectName("measureHistogram");
    areaPlot_->setMinimumHeight(130);
    areaPlot_->setToolTip("Original pixel values in the outlined area. The band shows the suggested range. "
        "The line marks the median or, for shadows, the 99.9th percentile.");
    column->addWidget(areaPlot_, 1);
    areaStats_ = wrapped(area, "measureStats");
    column->addWidget(areaStats_);
    column->setAlignment(Qt::AlignTop);
    connect(draw_, &QToolButton::toggled, this, &MeasurePanel::drawToggled);
    connect(clear_, &QPushButton::clicked, this, &MeasurePanel::clearRequested);
    connect(tabs_, &QTabWidget::currentChanged, this, &MeasurePanel::tabChanged);
    setAvailable(false, false);
    showArea({}, {});

    auto* sharpnessBox = new QGroupBox("Flash sharpness and size", tabs_);
    tabs_->addTab(sharpnessBox, "Seeing");
    sharpnessBox->setObjectName("measureSharpnessBox");
    auto* sharpColumn = new QVBoxLayout(sharpnessBox);
    sharpColumn->setSpacing(4);
    auto* sharpIntro = wrapped(sharpnessBox, "measureSharpnessIntro");
    sharpIntro->setText("Point width helps the report flag sensor hits. Focus and optics also broaden the lunar edge.");
    sharpColumn->addWidget(sharpIntro);

    widthModeGroup_ = new QButtonGroup(sharpnessBox);
    modeLimb_ = new QRadioButton("Measure on the Moon's limb (recommended)", sharpnessBox);
    modeLimb_->setObjectName("measureModeLimb");
    modeLimb_->setToolTip("Uses the point width measured directly from the blur of the Moon's edge against dark sky. "
        "Captures seeing, optics and focus together, with no focal length or pixel size needed.");
    modeSeeing_ = new QRadioButton("Estimate from typical seeing", sharpnessBox);
    modeSeeing_->setObjectName("measureModeSeeing");
    modeSeeing_->setToolTip("Works out the point width in pixels by dividing your typical seeing in arcseconds by your "
        "telescope and camera's image scale (Settings → Site and instrument).");
    modeOff_ = new QRadioButton("Off (no measured width)", sharpnessBox);
    modeOff_->setObjectName("measureModeOff");
    modeOff_->setToolTip("Leaves tonight's point width unset. Flash clips are still captured normally, and the nightly "
        "report uses its fallback limits.");
    widthModeGroup_->addButton(modeLimb_, static_cast<int>(PointWidthMode::Limb));
    widthModeGroup_->addButton(modeSeeing_, static_cast<int>(PointWidthMode::Seeing));
    widthModeGroup_->addButton(modeOff_, static_cast<int>(PointWidthMode::Off));
    modeOff_->setChecked(true);

    // Method A: measure directly on the Moon's limb.
    sharpColumn->addWidget(modeLimb_);
    auto* limbDetails = new QWidget(sharpnessBox);
    auto* limbLayout = new QVBoxLayout(limbDetails);
    limbLayout->setContentsMargins(20, 0, 0, 4);
    auto* limbButtons = new QHBoxLayout;
    measureLimb_ = new QPushButton("Measure on the limb", limbDetails);
    measureLimb_->setObjectName("measureLimb");
    measureLimb_->setToolTip("Measures how wide a point of light is tonight from the edge between the lit Moon and the "
        "sky, on about 30 mono frames of the live image. Put the limb in view, below full scale. If the bright edge "
        "gives no width, the dim earthlit edge is tried; that needs a mount that tracks. Changes nothing on the camera "
        "or the mount; it also works while watching.");
    drawLimbBox_ = new QToolButton(limbDetails);
    drawLimbBox_->setObjectName("measureLimbBox");
    drawLimbBox_->setText("Draw limb box");
    drawLimbBox_->setCheckable(true);
    drawLimbBox_->setToolTip("While on, drag a box on the preview across a clean stretch of the lit lunar edge against "
        "dark sky, away from the horns and the terminator. Without a box, the whole frame is searched.");
    clearLimbBox_ = new QToolButton(limbDetails);
    clearLimbBox_->setObjectName("measureLimbClearBox");
    clearLimbBox_->setText("Clear limb box");
    clearLimbBox_->setToolTip("Removes the limb box so Measure on the limb searches the whole frame again.");
    clearLimbBox_->setEnabled(false);
    limbButtons->addWidget(measureLimb_);
    limbButtons->addWidget(drawLimbBox_);
    limbButtons->addWidget(clearLimbBox_);
    limbButtons->addStretch(1);
    limbLayout->addLayout(limbButtons);
    limbArea_ = wrapped(limbDetails, "measureLimbArea");
    limbLayout->addWidget(limbArea_);
    limbResult_ = wrapped(limbDetails, "measureLimbResult");
    limbResult_->hide();
    limbLayout->addWidget(limbResult_);
    sharpColumn->addWidget(limbDetails);

    // Method B: estimate from typical seeing + configured optics.
    sharpColumn->addWidget(modeSeeing_);
    auto* seeingDetails = new QWidget(sharpnessBox);
    auto* seeingLayout = new QVBoxLayout(seeingDetails);
    seeingLayout->setContentsMargins(20, 0, 0, 4);
    auto* opticsRow = new QHBoxLayout;
    opticsSummary_ = wrapped(seeingDetails, "measureOptics");
    configureOptics_ = new QPushButton("Set up optics…", seeingDetails);
    configureOptics_->setObjectName("measureConfigureOptics");
    configureOptics_->setToolTip("Opens Settings → Site and instrument to enter or change your telescope's focal length "
        "and camera pixel size.");
    opticsRow->addWidget(opticsSummary_, 1);
    opticsRow->addWidget(configureOptics_);
    seeingLayout->addLayout(opticsRow);
    auto* seeingRow = new QHBoxLayout;
    auto* seeingLabel = new QLabel("Typical seeing", seeingDetails);
    seeing_ = new QDoubleSpinBox(seeingDetails);
    seeing_->setObjectName("measureSeeing");
    seeing_->setRange(0.5, 10);
    seeing_->setDecimals(1);
    seeing_->setSingleStep(0.1);
    seeing_->setValue(2.5);
    seeing_->setSuffix(" ″");
    seeing_->setToolTip("Your typical atmospheric seeing (the FWHM of a star in arcseconds). Divided by the image scale "
        "above (Settings → Site and instrument) to work out the flash width in pixels.");
    seeingLabel->setBuddy(seeing_);
    seeingPixels_ = wrapped(seeingDetails, "measureSeeingPixels");
    seeingRow->addWidget(seeingLabel);
    seeingRow->addWidget(seeing_);
    seeingRow->addWidget(seeingPixels_, 1);
    seeingLayout->addLayout(seeingRow);
    sharpColumn->addWidget(seeingDetails);

    // Method C: off.
    sharpColumn->addWidget(modeOff_);

    // Active summary and instant Minimum patch advisory.
    auto* divider = new QFrame(sharpnessBox);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    sharpColumn->addWidget(divider);
    pointWidthStatus_ = wrapped(sharpnessBox, "measurePointWidthStatus");
    pointWidthStatus_->setStyleSheet("font-weight: 600;");
    sharpColumn->addWidget(pointWidthStatus_);
    minPatchAdvice_ = wrapped(sharpnessBox, "measureMinPatchAdvice");
    minPatchAdvice_->hide();
    sharpColumn->addWidget(minPatchAdvice_);
    connect(widthModeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        emit pointWidthModeChanged(static_cast<PointWidthMode>(id));
    });
    connect(seeing_, &QDoubleSpinBox::valueChanged, this, &MeasurePanel::seeingChanged);
    connect(configureOptics_, &QPushButton::clicked, this, &MeasurePanel::configureOpticsRequested);
    connect(measureLimb_, &QPushButton::clicked, this, &MeasurePanel::measureLimbRequested);
    connect(drawLimbBox_, &QToolButton::toggled, this, &MeasurePanel::drawLimbBoxToggled);
    connect(clearLimbBox_, &QToolButton::clicked, this, &MeasurePanel::clearLimbBoxRequested);
    setSharpnessState({});

    focus_ = new FocusTab(tabs_);
    tabs_->addTab(focus_, "Focus");
    meter_ = new FocusMeterTab(tabs_);
    tabs_->addTab(meter_, "Focus");
    setFocusOffered(false, false);
}

MeasurePanel::Tab MeasurePanel::tab() const { return static_cast<Tab>(tabs_->currentIndex()); }

void MeasurePanel::openTab(Tab tab) { tabs_->setCurrentIndex(static_cast<int>(tab)); }

void MeasurePanel::setFocusOffered(bool lens, bool telescope)
{
    if (!lens) tabs_->setTabVisible(static_cast<int>(Tab::Focus), false);
    tabs_->setTabVisible(static_cast<int>(Tab::Telescope), telescope);
    if (lens) tabs_->setTabVisible(static_cast<int>(Tab::Focus), true);
}

void MeasurePanel::setDrawing(bool on)
{
    const QSignalBlocker blocked(draw_);
    draw_->setChecked(on);
}

void MeasurePanel::setAvailable(bool available, bool selected)
{
    draw_->setEnabled(available);
    clear_->setEnabled(selected);
    areaHelp_->setText(!available ? "Start Preview or select the live camera view to measure a frame."
        : "Drag a rectangle or click corners and double-click to close a polygon. "
          "The area stays fixed on the sensor as the image drifts.");
}

void MeasurePanel::showArea(const std::optional<AreaHistogram>& histogram, const std::optional<TuneAim>& aim)
{
    const bool shown = histogram.has_value() && histogram->samples > 0;
    areaPlot_->setVisible(shown);
    areaStats_->setVisible(shown);
    if (!shown)
    {
        areaStats_->clear();
        return;
    }
    const AreaHistogram& h = *histogram;
    PreviewHistogram plot;
    plot.binCount = std::min(static_cast<int>(h.bins.size()), PreviewHistogram::maxBins);
    for (int i = 0; i < plot.binCount; ++i) plot.bins[static_cast<size_t>(i)] = h.bins[static_cast<size_t>(i)];
    plot.rangeMinimum = 0;
    plot.rangeMaximum = static_cast<int>(std::lround(h.top * h.maxCode));
    plot.maximumCode = static_cast<int>(h.maxCode);
    plot.sampleCount = h.samples;
    areaPlot_->setHistogram(plot);
    if (aim) areaPlot_->setBand(std::make_pair(aim->low * h.maxCode, aim->high * h.maxCode));
    else areaPlot_->setBand(std::nullopt);
    const bool bright = aim && aim->brightest;
    const double level = bright ? h.bright : h.median;
    areaPlot_->setMarker(level * h.maxCode);
    const auto percent = [](double share) { return QString::number(100 * share, 'f', 2) + "%"; };
    QString text = QString("Median   %1 ADU  ·  %2 of full scale\nMiddle 90%   %3 to %4\n"
                           "At zero   %5     Saturated   %6\n%7 samples")
        .arg(h.median * h.maxCode, 0, 'f', 1)
        .arg(percent(h.median), percent(h.low), percent(h.high), percent(h.atZero), percent(h.atMax))
        .arg(h.samples);
    if (aim)
        text += QString("\n\n%1 is %2 the %3–%4% guide.")
            .arg(bright ? "99.9th percentile (" + percent(level) + ")" : QString("Median"))
            .arg(level < aim->low ? "below" : level > aim->high ? "above" : "within")
            .arg(100 * aim->low, 0, 'f', 0).arg(100 * aim->high, 0, 'f', 0);
    else if (h.atMax > 0) text += "\n\nThe selection includes saturated pixels.";
    areaStats_->setText(text);
}

double MeasurePanel::seeingArcsec() const { return seeing_->value(); }

void MeasurePanel::setSeeingArcsec(double arcsec)
{
    const QSignalBlocker blocked(seeing_);
    seeing_->setValue(arcsec);
}

void MeasurePanel::setSharpnessState(const SharpnessState& state)
{
    {
        const QSignalBlocker blocked(widthModeGroup_);
        if (state.mode == PointWidthMode::Limb) modeLimb_->setChecked(true);
        else if (state.mode == PointWidthMode::Seeing) modeSeeing_->setChecked(true);
        else modeOff_->setChecked(true);
    }
    modeLimb_->setEnabled(state.monoStream && !state.limbMeasuring);
    modeOff_->setEnabled(!state.limbMeasuring);
    measureLimb_->setEnabled(state.monoStream && state.limbAvailable && !state.limbMeasuring && state.limbBoxWarning.isEmpty());
    measureLimb_->setText(state.limbMeasuring ? "Measuring the limb…" : "Measure on the limb");
    {
        const QSignalBlocker blocked(drawLimbBox_);
        drawLimbBox_->setChecked(state.drawingLimbBox);
        drawLimbBox_->setEnabled(state.monoStream && state.limbAvailable && !state.limbMeasuring);
    }
    clearLimbBox_->setEnabled(state.limbBox.has_value() && !state.limbMeasuring);
    if (!state.monoStream)
        limbArea_->setText("Limb measurement requires a mono camera (raw colour frames are not supported).");
    else if (!state.limbBoxWarning.isEmpty())
        limbArea_->setText(state.limbBoxWarning);
    else if (state.limbBox)
        limbArea_->setText(QString("Limb box (%1 × %2 px at %3, %4). Keep the lit edge below saturation.")
            .arg(state.limbBox->width()).arg(state.limbBox->height()).arg(state.limbBox->x()).arg(state.limbBox->y()));
    else
        limbArea_->setText("Whole frame. For best results, draw a box across a clean, unsaturated lit limb against dark sky.");
    limbArea_->setStyleSheet(!state.limbBoxWarning.isEmpty() ? "font-weight: 600;" : QString());
    limbResult_->setText(state.limbResult);
    limbResult_->setVisible(!state.limbResult.isEmpty());

    modeSeeing_->setEnabled(state.hasImageScale && !state.limbMeasuring);
    seeing_->setEnabled(state.hasImageScale && !state.limbMeasuring);
    opticsSummary_->setText(state.opticsSummary);
    configureOptics_->setText(state.hasImageScale ? "Edit…" : "Set up optics…");
    seeingPixels_->setText(state.seeingPixelsText);

    pointWidthStatus_->setText(state.activeSummary);
    minPatchAdvice_->setText(state.minPatchAdvice);
    minPatchAdvice_->setStyleSheet(state.minPatchWarning ? "font-weight: 600;" : QString());
    minPatchAdvice_->setVisible(!state.minPatchAdvice.isEmpty());
}
