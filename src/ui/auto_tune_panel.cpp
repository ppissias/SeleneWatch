#include "ui/auto_tune_panel.h"

#include "recording/metadata_text.h"
#include "ui/histogram_plot.h"

#include <QtCore/QSignalBlocker>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QTableWidget>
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

QString aimText(TuneWorkflow workflow)
{
    switch (workflow)
    {
    case TuneWorkflow::MoonFlashes:
        return "Watching the Moon for impact flashes: the earthshine should be at 3-10 % of full scale, with the exposure "
               "between 10 and 40 ms. Draw a box on the earthshine first.";
    case TuneWorkflow::MoonTransits:
        return "Watching the Moon for transits and shadows: the brightest sunlit areas should be at 60-80 % of full "
               "scale with nothing saturated, and the exposure at most 10 ms.";
    case TuneWorkflow::Sky:
        return "Watching the sky: the sky outside the mask should be at 8-30 % of full scale, the band the exposure "
               "follower keeps. Auto-tune is best run in full darkness.";
    }
    return {};
}

} // namespace

AutoTunePanel::AutoTunePanel(QWidget* parent) : QWidget(parent)
{
    setObjectName("autoTunePanel");
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);

    aim_ = wrapped(this, "autoTuneAim");
    column->addWidget(aim_);
    twilight_ = wrapped(this, "autoTuneTwilight");
    twilight_->setStyleSheet("color: #b37900;");
    twilight_->hide();
    column->addWidget(twilight_);

    // Moon flashes: the observer's box on the earthshine, in its own group box.
    boxRow_ = new QGroupBox("Earthshine area", this);
    boxRow_->setObjectName("autoTuneEarthshineBox");
    auto* boxLayout = new QVBoxLayout(boxRow_);
    auto* boxButtons = new QHBoxLayout;
    drawBox_ = new QToolButton(boxRow_);
    drawBox_->setObjectName("autoTuneDrawBox");
    drawBox_->setText("Draw earthshine box");
    drawBox_->setCheckable(true);
    drawBox_->setToolTip("While on, drag a box on the preview over the earthshine, the part of the Moon where flashes are "
        "searched. Auto-tune grows it to the whole earthshine area and outlines that on the preview.");
    boxOnly_ = new QCheckBox("Measure only my box", boxRow_);
    boxOnly_->setObjectName("autoTuneBoxOnly");
    boxOnly_->setToolTip("Measure the box you drew and nothing more, when the outlined area is not the earthshine "
        "(for example a mare taken for the sky beyond the Moon's edge).");
    boxButtons->addWidget(drawBox_);
    boxButtons->addWidget(boxOnly_, 1);
    boxLayout->addLayout(boxButtons);
    area_ = wrapped(boxRow_, "autoTuneArea");
    boxLayout->addWidget(area_);
    // Feature-74: the measured area's histogram, the aim shaded and the
    // median marked, so a second hump (glare, sky) shows at once.
    areaPlot_ = new HistogramPlot(boxRow_);
    areaPlot_->setObjectName("autoTuneAreaHistogram");
    areaPlot_->setToolTip("The samples of the measured area: the outlined earthshine, or your box alone. The shaded band "
        "is the aim, 3-10 % of full scale, and the upright line the median, the level auto-tune reports. One hump inside "
        "the band is the earthshine; a second, brighter hump is glare or sunlit terrain in the area.");
    areaPlot_->setAxisLabel("ADU");
    areaPlot_->hide();
    boxLayout->addWidget(areaPlot_);
    areaStats_ = wrapped(boxRow_, "autoTuneAreaStats");
    areaStats_->hide();
    boxLayout->addWidget(areaStats_);
    column->addWidget(boxRow_);
    connect(drawBox_, &QToolButton::toggled, this, &AutoTunePanel::drawBoxToggled);
    connect(boxOnly_, &QCheckBox::toggled, this, &AutoTunePanel::boxOnlyToggled);

    // Step 1: the camera.
    auto* cameraBox = new QGroupBox("1. Camera", this);
    auto* cameraColumn = new QVBoxLayout(cameraBox);
    // Feature-34: one press tunes the camera live, round by round.
    auto* tuneRow = new QHBoxLayout;
    tuneCamera_ = new QPushButton("Tune camera", cameraBox);
    tuneCamera_->setObjectName("autoTuneCamera");
    restoreCamera_ = new QPushButton("Restore previous settings", cameraBox);
    restoreCamera_->setObjectName("autoTuneRestoreCamera");
    restoreCamera_->setToolTip("Sets the exposure and gain back to what they were before Tune camera changed them.");
    tuneRow->addWidget(tuneCamera_, 1);
    tuneRow->addWidget(restoreCamera_);
    cameraColumn->addLayout(tuneRow);
    skyMaxRow_ = new QWidget(cameraBox);
    auto* skyMaxForm = new QFormLayout(skyMaxRow_);
    skyMaxForm->setContentsMargins(0, 0, 0, 0);
    skyMax_ = new QDoubleSpinBox(skyMaxRow_);
    skyMax_->setObjectName("autoTuneSkyMaxExposure");
    skyMax_->setRange(10, 10'000);
    skyMax_->setDecimals(0);
    skyMax_->setValue(250);
    skyMax_->setSuffix(" ms");
    skyMax_->setToolTip("The longest exposure auto-tune uses for this sky watch, and the follower's longest when its "
        "limits are applied. Each sky watch keeps its own: 40 ms by default for fast events (25 frames a second, as "
        "meteor networks use; a moving meteor leaves no more light in a pixel when exposed longer, only more sky), "
        "2000 ms for slow and faint light.");
    skyMaxForm->addRow("Longest exposure", skyMax_);
    connect(skyMax_, &QDoubleSpinBox::valueChanged, this, &AutoTunePanel::skyMaxExposureChanged);
    cameraColumn->addWidget(skyMaxRow_);
    cameraRounds_ = wrapped(cameraBox, "autoTuneCameraRounds");
    cameraRounds_->hide();
    cameraColumn->addWidget(cameraRounds_);
    cameraVerdict_ = wrapped(cameraBox, "autoTuneCameraVerdict");
    cameraColumn->addWidget(cameraVerdict_);
    cameraRowsLayout_ = new QVBoxLayout;
    cameraColumn->addLayout(cameraRowsLayout_);
    cameraWarnings_ = wrapped(cameraBox, "autoTuneCameraWarnings");
    cameraWarnings_->setStyleSheet("color: #b37900;");
    cameraWarnings_->hide();
    cameraColumn->addWidget(cameraWarnings_);
    applyCamera_ = new QPushButton("Apply", cameraBox);
    applyCamera_->setObjectName("autoTuneApplyCamera");
    applyCamera_->setToolTip("Applies the ticked rows. A new Offset shifts the camera's black level, so the camera is "
        "then tuned again.");
    cameraColumn->addWidget(applyCamera_);
    column->addWidget(cameraBox);
    connect(tuneCamera_, &QPushButton::clicked, this, &AutoTunePanel::tuneCameraRequested);
    connect(restoreCamera_, &QPushButton::clicked, this, &AutoTunePanel::restoreCameraRequested);
    connect(applyCamera_, &QPushButton::clicked, this, &AutoTunePanel::applyCameraRequested);

    // Step 2: K.
    auto* kBox = new QGroupBox("2. Sensitivity (K)", this);
    auto* kColumn = new QVBoxLayout(kBox);
    auto* watchRow = new QHBoxLayout;
    auto* lengthLabel = new QLabel("Watch for", kBox);
    length_ = new QComboBox(kBox);
    length_->setObjectName("autoTuneLength");
    length_->addItem("Quick (15 s)", 15.0);
    length_->addItem("Thorough (60 s)", 60.0);
    length_->setToolTip("How long to watch. A thorough watch sees more of the rare large noise values a night brings.");
    lengthLabel->setBuddy(length_);
    watch_ = new QPushButton("Watch", kBox);
    watch_->setObjectName("autoTuneWatch");
    watch_->setToolTip("Runs complete detectors at the current K and the values around it on the same frames, and counts "
        "what each would have triggered. Use it with the camera settings you will observe with.");
    higher_ = new QPushButton("Test higher K", kBox);
    higher_->setObjectName("autoTuneHigher");
    higher_->setToolTip("Watches again at K values above the highest tested.");
    watchRow->addWidget(lengthLabel);
    watchRow->addWidget(length_, 1);
    watchRow->addWidget(watch_);
    watchRow->addWidget(higher_);
    kColumn->addLayout(watchRow);
    tryRow_ = new QWidget(kBox);
    auto* tryLayout = new QHBoxLayout(tryRow_);
    tryLayout->setContentsMargins(0, 0, 0, 0);
    tryK_ = new QDoubleSpinBox(tryRow_);
    tryK_->setObjectName("autoTuneTryKValue");
    tryK_->setRange(kMinimumK, 30);
    tryK_->setDecimals(1);
    tryK_->setSingleStep(0.5);
    tryK_->setToolTip("The K value to try next.");
    tryButton_ = new QPushButton("Try K", tryRow_);
    tryButton_->setObjectName("autoTuneTryK");
    tryButton_->setToolTip("Sets this K in the Detection panel, as an ordinary change, and watches again with it. Used "
        "when the computer has no room to compare several K values at once.");
    tryLayout->addWidget(tryK_);
    tryLayout->addWidget(tryButton_);
    tryLayout->addStretch(1);
    tryRow_->hide();
    kColumn->addWidget(tryRow_);
    kTable_ = new QTableWidget(0, 4, kBox);
    kTable_->setObjectName("autoTuneKTable");
    kTable_->setHorizontalHeaderLabels({"K", "Events", "Measured", "Per-pixel threshold"});
    kTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    kTable_->horizontalHeader()->setStretchLastSection(true);
    kTable_->verticalHeader()->hide();
    kTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    kTable_->setSelectionMode(QAbstractItemView::NoSelection);
    kTable_->setToolTip("What each K would have done during the watch. Events are the candidates Monitoring would have "
        "recorded. The per-pixel threshold is how far a pixel must rise at that K; a flash must also cover the minimum "
        "patch size to be caught.");
    kTable_->setMaximumHeight(140);
    kColumn->addWidget(kTable_);
    events_ = new QListWidget(kBox);
    events_->setObjectName("autoTuneEvents");
    events_->setToolTip("The events found. Tick one that was real (a meteor, a plane, a satellite) to exclude it from the "
        "noise count; a plane crossing quickly can appear as several.");
    events_->setMaximumHeight(110);
    events_->hide();
    kColumn->addWidget(events_);
    kVerdict_ = wrapped(kBox, "autoTuneKVerdict");
    kColumn->addWidget(kVerdict_);
    applyK_ = new QPushButton("Apply K", kBox);
    applyK_->setObjectName("autoTuneApplyK");
    applyK_->setToolTip("Sets the suggested K in the Detection panel. Refused when a camera or detection setting has "
        "changed since the watch.");
    kColumn->addWidget(applyK_);
    checkFlash_ = new QPushButton("Check with a test flash", kBox);
    checkFlash_->setObjectName("autoTuneCheckFlash");
    checkFlash_->setToolTip("Testing tools: injects one marked test flash, of the size set under Test flash, into the "
        "measured area, and reports whether the detector at the current K finds it at its place and time. Never "
        "during a recording.");
    kColumn->addWidget(checkFlash_);
    checkResult_ = wrapped(kBox, "autoTuneCheckResult");
    checkResult_->hide();
    kColumn->addWidget(checkResult_);
    column->addWidget(kBox);

    // Step 3 (Moon flashes): point-source width for the nightly report's
    // sharpness check, with instant Minimum patch guidance.
    sharpnessBox_ = new QGroupBox("3. Flash sharpness & size (optional)", this);
    sharpnessBox_->setObjectName("autoTuneSharpnessBox");
    auto* sharpColumn = new QVBoxLayout(sharpnessBox_);
    auto* sharpIntro = wrapped(sharpnessBox_, "autoTuneSharpnessIntro");
    sharpIntro->setText("Sets how wide a real point of light is tonight, so the nightly report can flag sharper "
        "single-pixel sensor hits and check whether Minimum patch fits a faint flash.");
    sharpColumn->addWidget(sharpIntro);

    widthModeGroup_ = new QButtonGroup(sharpnessBox_);
    modeLimb_ = new QRadioButton("Measure on the Moon's limb (recommended)", sharpnessBox_);
    modeLimb_->setObjectName("autoTuneModeLimb");
    modeLimb_->setToolTip("Uses the point width measured directly from the blur of the Moon's edge against dark sky. "
        "Captures seeing, optics and focus together, with no focal length or pixel size needed.");
    modeSeeing_ = new QRadioButton("Estimate from typical seeing", sharpnessBox_);
    modeSeeing_->setObjectName("autoTuneModeSeeing");
    modeSeeing_->setToolTip("Works out the point width in pixels by dividing your typical seeing in arcseconds by your "
        "telescope and camera's image scale (Settings → Site and instrument).");
    modeOff_ = new QRadioButton("Off (skip sharpness check)", sharpnessBox_);
    modeOff_->setObjectName("autoTuneModeOff");
    modeOff_->setToolTip("Leaves tonight's point width unset. Flash clips are still captured normally, and the nightly "
        "report skips the sharpness test.");
    widthModeGroup_->addButton(modeLimb_, static_cast<int>(PointWidthMode::Limb));
    widthModeGroup_->addButton(modeSeeing_, static_cast<int>(PointWidthMode::Seeing));
    widthModeGroup_->addButton(modeOff_, static_cast<int>(PointWidthMode::Off));
    modeOff_->setChecked(true);

    // Method A: measure directly on the Moon's limb.
    sharpColumn->addWidget(modeLimb_);
    auto* limbDetails = new QWidget(sharpnessBox_);
    auto* limbLayout = new QVBoxLayout(limbDetails);
    limbLayout->setContentsMargins(20, 0, 0, 4);
    auto* limbButtons = new QHBoxLayout;
    measureLimb_ = new QPushButton("Measure on the limb", limbDetails);
    measureLimb_->setObjectName("autoTuneMeasureLimb");
    measureLimb_->setToolTip("Measures how wide a point of light is tonight from the edge between the lit Moon and the "
        "sky, on about 30 mono frames of the live image. Put the limb in view, below full scale. Changes nothing on the "
        "camera or the mount; it also works while watching.");
    drawLimbBox_ = new QToolButton(limbDetails);
    drawLimbBox_->setObjectName("autoTuneLimbBox");
    drawLimbBox_->setText("Draw limb box");
    drawLimbBox_->setCheckable(true);
    drawLimbBox_->setToolTip("While on, drag a box on the preview across a clean stretch of the lit lunar edge against "
        "dark sky, away from the horns and the terminator. Without a box, the whole frame is searched.");
    clearLimbBox_ = new QToolButton(limbDetails);
    clearLimbBox_->setObjectName("autoTuneLimbClearBox");
    clearLimbBox_->setText("Clear limb box");
    clearLimbBox_->setToolTip("Removes the limb box so Measure on the limb searches the whole frame again.");
    clearLimbBox_->setEnabled(false);
    limbButtons->addWidget(measureLimb_);
    limbButtons->addWidget(drawLimbBox_);
    limbButtons->addWidget(clearLimbBox_);
    limbButtons->addStretch(1);
    limbLayout->addLayout(limbButtons);
    limbArea_ = wrapped(limbDetails, "autoTuneLimbArea");
    limbLayout->addWidget(limbArea_);
    limbResult_ = wrapped(limbDetails, "autoTuneLimbResult");
    limbResult_->hide();
    limbLayout->addWidget(limbResult_);
    sharpColumn->addWidget(limbDetails);

    // Method B: estimate from typical seeing + configured optics.
    sharpColumn->addWidget(modeSeeing_);
    auto* seeingDetails = new QWidget(sharpnessBox_);
    auto* seeingLayout = new QVBoxLayout(seeingDetails);
    seeingLayout->setContentsMargins(20, 0, 0, 4);
    auto* opticsRow = new QHBoxLayout;
    opticsSummary_ = wrapped(seeingDetails, "autoTuneOptics");
    configureOptics_ = new QPushButton("Set up optics…", seeingDetails);
    configureOptics_->setObjectName("autoTuneConfigureOptics");
    configureOptics_->setToolTip("Opens Settings → Site and instrument to enter or change your telescope's focal length "
        "and camera pixel size.");
    opticsRow->addWidget(opticsSummary_, 1);
    opticsRow->addWidget(configureOptics_);
    seeingLayout->addLayout(opticsRow);
    auto* seeingRow = new QHBoxLayout;
    auto* seeingLabel = new QLabel("Typical seeing", seeingDetails);
    seeing_ = new QDoubleSpinBox(seeingDetails);
    seeing_->setObjectName("autoTuneSeeing");
    seeing_->setRange(0.5, 10);
    seeing_->setDecimals(1);
    seeing_->setSingleStep(0.1);
    seeing_->setValue(2.5);
    seeing_->setSuffix(" ″");
    seeing_->setToolTip("Your typical atmospheric seeing (the FWHM of a star in arcseconds). Divided by the image scale "
        "above (Settings → Site and instrument) to work out the flash width in pixels.");
    seeingLabel->setBuddy(seeing_);
    seeingPixels_ = wrapped(seeingDetails, "autoTuneSeeingPixels");
    seeingRow->addWidget(seeingLabel);
    seeingRow->addWidget(seeing_);
    seeingRow->addWidget(seeingPixels_, 1);
    seeingLayout->addLayout(seeingRow);
    sharpColumn->addWidget(seeingDetails);

    // Method C: off.
    sharpColumn->addWidget(modeOff_);

    // Active summary and instant Minimum patch advisory.
    auto* divider = new QFrame(sharpnessBox_);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    sharpColumn->addWidget(divider);
    pointWidthStatus_ = wrapped(sharpnessBox_, "autoTunePointWidthStatus");
    pointWidthStatus_->setStyleSheet("font-weight: 600;");
    sharpColumn->addWidget(pointWidthStatus_);
    minPatchAdvice_ = wrapped(sharpnessBox_, "autoTuneMinPatchAdvice");
    minPatchAdvice_->hide();
    sharpColumn->addWidget(minPatchAdvice_);
    column->addWidget(sharpnessBox_);

    connect(widthModeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        emit pointWidthModeChanged(static_cast<PointWidthMode>(id));
    });
    connect(seeing_, &QDoubleSpinBox::valueChanged, this, &AutoTunePanel::seeingChanged);
    connect(configureOptics_, &QPushButton::clicked, this, &AutoTunePanel::configureOpticsRequested);
    connect(measureLimb_, &QPushButton::clicked, this, &AutoTunePanel::measureLimbRequested);
    connect(drawLimbBox_, &QToolButton::toggled, this, &AutoTunePanel::drawLimbBoxToggled);
    connect(clearLimbBox_, &QToolButton::clicked, this, &AutoTunePanel::clearLimbBoxRequested);
    connect(watch_, &QPushButton::clicked, this, [this] { emit watchRequested(false); });
    connect(higher_, &QPushButton::clicked, this, [this] { emit watchRequested(true); });
    connect(tryButton_, &QPushButton::clicked, this, [this] { emit tryKRequested(tryK_->value()); });
    connect(applyK_, &QPushButton::clicked, this, &AutoTunePanel::applyKRequested);
    connect(checkFlash_, &QPushButton::clicked, this, &AutoTunePanel::checkFlashRequested);
    connect(events_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const int group = item->data(Qt::UserRole).toInt();
        if (group < 0 || group >= static_cast<int>(excluded_.size())) return;
        excluded_[group] = item->checkState() == Qt::Checked;
        choice_ = chooseK(kRows_, groups_, excluded_, kWatchSeconds_);
        showK();
    });

    auto* statusRow = new QHBoxLayout;
    progress_ = new QProgressBar(this);
    progress_->setObjectName("autoTuneProgress");
    progress_->setRange(0, 100);
    progress_->setTextVisible(false);
    progress_->setMaximumHeight(8);
    progress_->hide();
    cancel_ = new QPushButton("Cancel", this);
    cancel_->setObjectName("autoTuneCancel");
    cancel_->setToolTip("Stops the measurement in progress. Nothing has been changed by it.");
    statusRow->addWidget(progress_, 1);
    statusRow->addWidget(cancel_);
    column->addLayout(statusRow);
    status_ = wrapped(this, "autoTuneStatus");
    column->addWidget(status_);
    // In a tall window the spare height goes below everything, not between rows.
    column->addStretch(1);
    connect(cancel_, &QPushButton::clicked, this, &AutoTunePanel::cancelRequested);

    clearCamera({});
    clearK({});
    setSharpnessState({});
    setSituation(situation_);
}

void AutoTunePanel::setSituation(const Situation& situation)
{
    const bool workflowChanged = situation.workflow != situation_.workflow;
    situation_ = situation;
    aim_->setText(aimText(situation.workflow));
    twilight_->setText(situation.twilight);
    twilight_->setVisible(!situation.twilight.isEmpty());
    boxRow_->setVisible(situation.workflow == TuneWorkflow::MoonFlashes);
    skyMaxRow_->setVisible(situation.workflow == TuneWorkflow::Sky);
    sharpnessBox_->setVisible(situation.workflow == TuneWorkflow::MoonFlashes);
    // A result for another target or workflow no longer applies.
    if (workflowChanged)
    {
        clearCamera(camera_ ? "The target changed: measure again." : QString());
        clearK(kRows_.empty() ? QString() : "The target changed: watch again.");
    }
    if (!camera_ && situation.preview && !situation.camera)
        cameraVerdict_->setText("Not a camera: only the sensitivity (K) can be tuned.");
    else if (!camera_ && cameraVerdict_->text().startsWith("Not a camera")) cameraVerdict_->clear();
    updateButtons();
}

void AutoTunePanel::updateButtons()
{
    const Situation& s = situation_;
    const bool needBox = s.workflow == TuneWorkflow::MoonFlashes && !s.haveBox;
    const bool idle = s.preview && !s.busy;
    tuneCamera_->setEnabled(idle && s.camera && !needBox && !s.recording);
    restoreCamera_->setEnabled(idle && s.camera && !s.recording && s.canRestore);
    const bool anyTicked = std::any_of(cameraRows_.begin(), cameraRows_.end(), [](const auto& row) { return row.first->isChecked(); });
    applyCamera_->setEnabled(idle && s.camera && !s.recording && camera_.has_value() && anyTicked);
    applyCamera_->setVisible(!cameraRows_.empty());
    const bool detectorReady = idle && !s.adapting;
    watch_->setEnabled(detectorReady && !needBox);
    higher_->setEnabled(detectorReady && !needBox && !kRows_.empty());
    tryButton_->setEnabled(detectorReady && !needBox);
    applyK_->setEnabled(!s.busy && choice_.k.has_value());
    // Feature-45: the shadows' watch looks only for falls, so a test flash
    // there would always be missed.
    const bool flashes = s.testingTools && s.workflow != TuneWorkflow::MoonTransits;
    checkFlash_->setEnabled(detectorReady && flashes && !s.recording);
    checkFlash_->setVisible(flashes);
    cancel_->setVisible(s.busy);
    drawBox_->setEnabled(s.preview);
    QString why;
    if (!s.preview) why = "Auto-tune measures in Preview, once frames arrive.";
    else if (s.adapting) why = "Adapting detector to the scene… measurement buttons unlock once background noise is learned.";
    else if (needBox) why = "Draw a box on the earthshine first.";
    else if (!s.camera) why = "A recording is playing: only the sensitivity (K) can be tuned.";
    else if (s.recording) why = "A recording is running: camera changes and the test flash wait until it ends.";
    tuneCamera_->setToolTip(why.isEmpty() ? "Sets exposure and gain live until the measured area is in the aim above: "
        "each round measures for two seconds, changes one setting, and waits for the camera to settle. Changing a camera "
        "setting yourself, or Cancel, stops it; Restore previous settings sets the earlier values back." : why);
    // A hint about what is missing, unless a measurement's result is shown.
    if (!s.busy && (status_->text().isEmpty() || status_->property("hint").toBool()))
    {
        status_->setText(why);
        status_->setProperty("hint", true);
    }
}

void AutoTunePanel::setAreaText(const QString& text) { area_->setText(text); }

void AutoTunePanel::setAreaHistogram(const std::optional<AreaHistogram>& histogram, const TuneAim& aim,
    const QString& what)
{
    const bool shown = histogram.has_value() && histogram->samples > 0;
    areaPlot_->setVisible(shown);
    areaStats_->setVisible(shown);
    if (!shown) return;
    const AreaHistogram& h = *histogram;
    PreviewHistogram plot;
    plot.binCount = std::min(static_cast<int>(h.bins.size()), PreviewHistogram::maxBins);
    for (int i = 0; i < plot.binCount; ++i) plot.bins[static_cast<size_t>(i)] = h.bins[static_cast<size_t>(i)];
    plot.rangeMinimum = 0;
    plot.rangeMaximum = static_cast<int>(std::lround(h.top * h.maxCode));
    plot.maximumCode = static_cast<int>(h.maxCode);
    plot.sampleCount = h.samples;
    areaPlot_->setHistogram(plot);
    areaPlot_->setBand(std::make_pair(aim.low * h.maxCode, aim.high * h.maxCode));
    areaPlot_->setMarker(h.median * h.maxCode);
    const auto percent = [](double share) { return QString::number(100 * share, 'f', 1) + " %"; };
    const QString verdict = h.median < aim.low ? "below the aim" : h.median > aim.high ? "above the aim" : "in the aim";
    areaStats_->setText(QString("%1: median %2 of full scale, %3 (%4-%5 %). Middle 90 %: %6 to %7. At 0: %8. "
        "Saturated: %9. %10 samples.")
            .arg(what, percent(h.median), verdict)
            .arg(100 * aim.low, 0, 'f', 0).arg(100 * aim.high, 0, 'f', 0)
            .arg(percent(h.low), percent(h.high), percent(h.atZero), percent(h.atMax))
            .arg(h.samples)
        + (h.atZero > 0.001 ? " Pixels at 0 hide the noise: raise the Offset." : QString()));
}

void AutoTunePanel::setDrawingBox(bool on)
{
    const QSignalBlocker blocked(drawBox_);
    drawBox_->setChecked(on);
}

bool AutoTunePanel::boxOnly() const { return boxOnly_->isChecked(); }
double AutoTunePanel::skyMaxExposureUs() const { return skyMax_->value() * 1000; }

void AutoTunePanel::setSkyMaxExposureMs(double milliseconds)
{
    const QSignalBlocker blocked(skyMax_);
    skyMax_->setValue(milliseconds);
}
double AutoTunePanel::watchSeconds() const { return length_->currentData().toDouble(); }

void AutoTunePanel::setProgress(const QString& text, double progress, bool running)
{
    status_->setText(text);
    status_->setProperty("hint", false);
    progress_->setVisible(running);
    progress_->setValue(static_cast<int>(std::lround(100 * std::clamp(progress, 0.0, 1.0))));
}

void AutoTunePanel::clearCameraRounds()
{
    cameraRounds_->clear();
    cameraRounds_->hide();
}

void AutoTunePanel::addCameraRound(const QString& text)
{
    const QString lines = cameraRounds_->text();
    cameraRounds_->setText(lines.isEmpty() ? text : lines + "\n" + text);
    cameraRounds_->show();
}

void AutoTunePanel::setCameraSuggestion(const CameraSuggestion& suggestion)
{
    clearCamera({});
    camera_ = suggestion;
    cameraVerdict_->setText(QString::fromStdString(suggestion.verdict));
    for (const TuneRow& row : suggestion.rows)
    {
        auto* box = new QCheckBox(QString("%1: %2 → %3").arg(QString::fromStdString(row.name),
            QString::fromStdString(row.now), QString::fromStdString(row.suggested)), this);
        box->setObjectName(QString("autoTuneRow%1").arg(static_cast<int>(row.kind)));
        box->setChecked(row.ticked);
        box->setEnabled(row.now != row.suggested);
        box->setToolTip(QString::fromStdString(row.why));
        box->setWhatsThis(box->toolTip());
        auto* why = wrapped(this);
        why->setText(QString::fromStdString(row.why));
        why->setStyleSheet("color: palette(mid); margin-left: 22px;");
        cameraRowsLayout_->addWidget(box);
        cameraRowsLayout_->addWidget(why);
        cameraRows_.emplace_back(box, row);
        connect(box, &QCheckBox::toggled, this, &AutoTunePanel::updateButtons);
    }
    QStringList warnings;
    for (const std::string& warning : suggestion.warnings) warnings << QString::fromStdString(warning);
    cameraWarnings_->setText(warnings.join("\n"));
    cameraWarnings_->setVisible(!warnings.isEmpty());
    updateButtons();
}

void AutoTunePanel::clearCamera(const QString& why)
{
    camera_.reset();
    while (QLayoutItem* item = cameraRowsLayout_->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    cameraRows_.clear();
    cameraVerdict_->setText(why);
    cameraWarnings_->clear();
    cameraWarnings_->hide();
    updateButtons();
}

std::vector<TuneRow> AutoTunePanel::tickedCameraRows() const
{
    std::vector<TuneRow> rows;
    for (const auto& [box, row] : cameraRows_)
        if (box->isChecked() && box->isEnabled()) rows.push_back(row);
    return rows;
}

void AutoTunePanel::setKResults(const TuneWatchStatus& status)
{
    // With only the live detector, each watch adds its K to the earlier ones.
    if (!(status.liveOnly && liveOnly_)) kRows_.clear();
    for (const KRowResult& row : status.rows)
    {
        std::erase_if(kRows_, [&](const KRowResult& old) { return old.k == row.k; });
        kRows_.push_back(row);
    }
    std::sort(kRows_.begin(), kRows_.end(), [](const KRowResult& a, const KRowResult& b) { return a.k < b.k; });
    liveOnly_ = status.liveOnly;
    kWatchSeconds_ = status.requestedSeconds;
    areaNoise_ = status.areaNoiseAdu;
    format_ = status.format;
    groups_ = groupEvents(kRows_);
    excluded_.assign(groups_.size(), false);
    choice_ = chooseK(kRows_, groups_, excluded_, kWatchSeconds_);
    tryRow_->setVisible(liveOnly_);
    tryK_->setValue(highestTestedK() + 1);

    const QSignalBlocker blocked(events_);
    events_->clear();
    for (size_t g = 0; g < groups_.size(); ++g)
    {
        const TuneEvent& e = groups_[g].first;
        QStringList ks;
        for (const auto& [row, index] : groups_[g].members) ks << QString::number(kRows_[row].k, 'f', 1);
        auto* item = new QListWidgetItem(QString("Exclude: %1, at (%2, %3), %4 px, found at K %5")
            .arg(utcDateTime(e.time).toLocalTime().toString("HH:mm:ss.zzz")).arg(e.x + e.width / 2).arg(e.y + e.height / 2)
            .arg(e.pixels).arg(ks.join(", ")), events_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
        item->setData(Qt::UserRole, static_cast<int>(g));
    }
    events_->setVisible(!groups_.empty());
    QString note = QString::fromStdString(status.note);
    if (format_ == PixelFormat::Mono8 && areaNoise_ > 0 && areaNoise_ < 1)
        note += (note.isEmpty() ? "" : "\n") + QString("The noise is below 1 ADU on this 8-bit stream: each ADU is a coarse "
            "step for faint flashes. Raise the gain or use RAW16.");
    kTable_->setProperty("note", note);
    showK();
}

void AutoTunePanel::showK()
{
    kTable_->setRowCount(static_cast<int>(kRows_.size()));
    for (size_t i = 0; i < kRows_.size(); ++i)
    {
        const KRowResult& row = kRows_[i];
        const uint64_t remaining = remainingEvents(kRows_, i, groups_, excluded_);
        QString measured = QString("%1 s").arg(row.seconds, 0, 'f', 1);
        if (!row.stopped.empty()) measured = QString::fromStdString(row.stopped);
        else if (row.limitedFrames) measured += QString(", search skipped on %1 frame(s)").arg(row.limitedFrames);
        const QString events = remaining == row.events ? QString::number(row.events)
            : QString("%1 (%2 found)").arg(remaining).arg(row.events);
        const QString threshold = areaNoise_ > 0 ? QString("%1 ADU").arg(row.k * areaNoise_, 0, 'f', areaNoise_ < 10 ? 1 : 0) : "-";
        const QStringList cells{QString::number(row.k, 'f', 1) + (choice_.k && *choice_.k == row.k ? " ✓" : ""),
            events, measured, threshold};
        for (int c = 0; c < cells.size(); ++c) kTable_->setItem(static_cast<int>(i), c, new QTableWidgetItem(cells[c]));
    }
    QString verdict;
    if (kRows_.empty()) verdict = kVerdict_->property("why").toString();
    else if (choice_.k)
        verdict = QString("Suggested K %1: no events left in %2 s, with the patch search never skipped. Per-pixel "
            "threshold in the measured area: %3.").arg(*choice_.k, 0, 'f', 1).arg(kWatchSeconds_, 0, 'f', 0)
            .arg(areaNoise_ > 0 ? QString("%1 ADU").arg(*choice_.k * areaNoise_, 0, 'f', 1) : QString("not measured"));
    else verdict = QString::fromStdString(choice_.reason);
    const QString note = kTable_->property("note").toString();
    kVerdict_->setText(note.isEmpty() ? verdict : verdict + "\n" + note);
    updateButtons();
}

void AutoTunePanel::clearK(const QString& why)
{
    kRows_.clear();
    groups_.clear();
    excluded_.clear();
    choice_ = {};
    liveOnly_ = false;
    events_->clear();
    events_->hide();
    tryRow_->hide();
    kTable_->setProperty("note", QString());
    kVerdict_->setProperty("why", why);
    showK();
}

std::optional<double> AutoTunePanel::suggestedK() const { return choice_.k; }

double AutoTunePanel::highestTestedK() const
{
    double highest = 0;
    for (const KRowResult& row : kRows_) highest = std::max(highest, row.k);
    return highest;
}

QString AutoTunePanel::kRecord() const
{
    QStringList rows;
    for (size_t i = 0; i < kRows_.size(); ++i)
        rows << QString("%1:%2/%3:%4s:%5skipped").arg(kRows_[i].k, 0, 'f', 1).arg(remainingEvents(kRows_, i, groups_, excluded_))
            .arg(kRows_[i].events).arg(kRows_[i].seconds, 0, 'f', 1).arg(kRows_[i].limitedFrames);
    return QString("k_tested=\"%1\" excluded_events=%2 watch_s=%3 noise_adu=%4")
        .arg(rows.join(' ')).arg(std::count(excluded_.begin(), excluded_.end(), true)).arg(kWatchSeconds_, 0, 'f', 0)
        .arg(areaNoise_, 0, 'g', 4);
}

void AutoTunePanel::setCheckResult(const QString& text, std::optional<bool> caught)
{
    checkResult_->setText(text);
    checkResult_->setStyleSheet(!caught ? QString() : *caught ? "color: #2e8b57;" : "color: #c0392b;");
    checkResult_->setVisible(!text.isEmpty());
}

AutoTunePanel::PointWidthMode AutoTunePanel::pointWidthMode() const
{
    const int id = widthModeGroup_->checkedId();
    return id < 0 ? PointWidthMode::Off : static_cast<PointWidthMode>(id);
}

double AutoTunePanel::seeingArcsec() const { return seeing_->value(); }

void AutoTunePanel::setSeeingArcsec(double arcsec)
{
    const QSignalBlocker blocked(seeing_);
    seeing_->setValue(arcsec);
}

void AutoTunePanel::setSharpnessState(const SharpnessState& state)
{
    {
        const QSignalBlocker blocked(widthModeGroup_);
        if (state.mode == PointWidthMode::Limb) modeLimb_->setChecked(true);
        else if (state.mode == PointWidthMode::Seeing) modeSeeing_->setChecked(true);
        else modeOff_->setChecked(true);
    }
    modeLimb_->setEnabled(state.monoStream);
    measureLimb_->setEnabled(state.monoStream && state.limbAvailable && !state.limbMeasuring);
    measureLimb_->setText(state.limbMeasuring ? "Measuring the limb…" : "Measure on the limb");
    {
        const QSignalBlocker blocked(drawLimbBox_);
        drawLimbBox_->setChecked(state.drawingLimbBox);
        drawLimbBox_->setEnabled(state.monoStream && state.limbAvailable && !state.limbMeasuring);
    }
    clearLimbBox_->setEnabled(state.limbBox.has_value() && !state.limbMeasuring);
    if (!state.monoStream)
        limbArea_->setText("Limb measurement requires a mono camera (raw colour frames are not supported).");
    else if (state.limbBox)
        limbArea_->setText(QString("Search area: Limb box (%1 × %2 px at %3, %4), shown in green on the preview. "
            "Click Clear limb box to search the whole frame instead.")
            .arg(state.limbBox->width()).arg(state.limbBox->height()).arg(state.limbBox->x()).arg(state.limbBox->y()));
    else
        limbArea_->setText("Search area: Whole frame. For best results, click Draw limb box and drag across a clean "
            "stretch of the lit lunar edge against dark sky, away from the horns and terminator. Keep the lit edge "
            "below saturation (measure before Step 1, or briefly lower exposure and restore).");
    limbResult_->setText(state.limbResult);
    limbResult_->setVisible(!state.limbResult.isEmpty());

    modeSeeing_->setEnabled(state.hasImageScale);
    seeing_->setEnabled(state.hasImageScale);
    opticsSummary_->setText(state.opticsSummary);
    configureOptics_->setText(state.hasImageScale ? "Edit…" : "Set up optics…");
    seeingPixels_->setText(state.seeingPixelsText);

    pointWidthStatus_->setText(state.activeSummary);
    minPatchAdvice_->setText(state.minPatchAdvice);
    minPatchAdvice_->setStyleSheet(state.minPatchWarning ? "color: #b37900;" : QString());
    minPatchAdvice_->setVisible(!state.minPatchAdvice.isEmpty());
}
