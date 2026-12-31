#include "ui/timelapse_panel.h"
#include "ui/widgets/workspace_mode.h"

#include <QtCore/QDir>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QPixmap>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace { constexpr double kShortestInterval = 0.5; }

TimelapsePanel::TimelapsePanel(QWidget* parent) : QWidget(parent)
{
    setObjectName("timelapsePanel");
    setMinimumWidth(360);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* headerWrap = new QHBoxLayout;
    headerWrap->setContentsMargins(6, 6, 6, 2);
    modeHeader_ = new ModeHeaderBadge(ModeHeaderBadge::Variant::SidebarBanner, WorkspaceMode::TimeLapse, this);
    modeHeader_->setObjectName("timelapseModeHeader");
    headerWrap->addWidget(modeHeader_);
    outer->addLayout(headerWrap);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* body = new QWidget(scroll);
    auto* root = new QVBoxLayout(body);
    root->setContentsMargins(9, 9, 12, 9);

    form_ = new QFormLayout();
    auto* form = form_;
    preset_ = new QComboBox(body);
    preset_->setObjectName("timelapsePreset");
    preset_->setToolTip("Moon: rigid alignment with field rotation, keeps the best 25 %; select a lunar anchor, or a "
        "passing cloud can rotate a stack wrongly. Planet: keeps the disk where it was in the first stack, by its "
        "brightness-weighted centre, never rotated; keeps the best 15 %. Fixed camera: keeps the camera framing "
        "for sunsets, clouds and other moving scenes.");
    preset_->addItem("Moon", static_cast<int>(TimelapsePreset::Moon));
    preset_->addItem("Planet", static_cast<int>(TimelapsePreset::Planet));
    preset_->addItem("Fixed camera", static_cast<int>(TimelapsePreset::FixedCamera));
    form->addRow("Target preset", preset_);

    interval_ = new QDoubleSpinBox(body);
    interval_->setObjectName("timelapseInterval");
    interval_->setToolTip("Time from the start of one burst to the start of the next. SeleneWatch saves one stack per interval. The interval must be at least as long as the capture window.");
    interval_->setRange(kShortestInterval, 86400.0);
    interval_->setDecimals(1);
    interval_->setSuffix(" s");
    interval_->setValue(60.0);
    form->addRow("Interval", interval_);

    window_ = new QDoubleSpinBox(body);
    window_->setObjectName("timelapseWindow");
    window_->setToolTip("How long each burst collects frames. Keep it short enough that the target does not change during it (for planets, under a minute or so).");
    window_->setRange(0.1, 3600.0);
    window_->setDecimals(1);
    window_->setSuffix(" s");
    window_->setValue(15.0);
    form->addRow("Capture window", window_);

    keepPercent_ = new QDoubleSpinBox(body);
    keepPercent_->setObjectName("timelapseKeepPercent");
    keepPercent_->setToolTip("Share of the burst's sharpest frames that are stacked; the rest are discarded.");
    keepPercent_->setRange(1.0, 100.0);
    keepPercent_->setDecimals(0);
    keepPercent_->setSuffix(" %");
    keepPercent_->setValue(25.0);
    form->addRow("Keep best", keepPercent_);

    maxFrames_ = new QSpinBox(body);
    maxFrames_->setObjectName("timelapseMaxFrames");
    maxFrames_->setRange(1, TimelapseSettings::kMaxFramesCap);
    maxFrames_->setValue(150);
    maxFrames_->setToolTip("Maximum kept frames stacked per period (100-200 recommended; hard limit 200).");
    form->addRow("Max frames/period", maxFrames_);

    longExposure_ = new QDoubleSpinBox(body);
    longExposure_->setObjectName("timelapseLongExposure");
    longExposure_->setRange(0, 1000 * TimelapseSettings::kMaxLongExposureSeconds);
    longExposure_->setDecimals(0);
    longExposure_->setSuffix(" ms");
    longExposure_->setSpecialValueText("Off");
    longExposure_->setKeyboardTracking(false);
    form->addRow("Long exposure", longExposure_);
    findExposures_ = new QPushButton("Find the exposures…", body);
    findExposures_->setObjectName("timelapseFindExposures");
    form->addRow(findExposures_);
    connect(findExposures_, &QPushButton::clicked, this, &TimelapsePanel::findExposuresRequested);

    longWindow_ = new QDoubleSpinBox(body);
    longWindow_->setObjectName("timelapseLongWindow");
    longWindow_->setToolTip("How long the second burst of each interval collects frames with the long exposure. All of them are stacked, at most 200.");
    longWindow_->setRange(0.1, 3600.0);
    longWindow_->setDecimals(1);
    longWindow_->setSuffix(" s");
    longWindow_->setValue(TimelapseSettings{}.longWindowSeconds);
    longWindow_->setKeyboardTracking(false);
    form->addRow("Its capture window", longWindow_);
    longHelp_ = new QLabel(body);
    longHelp_->setObjectName("timelapseLongHelp");
    longHelp_->setWordWrap(true);
    longHelp_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    form->addRow(longHelp_);

    cropToLock_ = new QCheckBox("Crop around locked feature", body);
    cropToLock_->setObjectName("timelapseCropLock");
    cropToLock_->setToolTip("Crops each stack around the feature locked for guiding, instead of keeping the full frame.");
    form->addRow(cropToLock_);

    auto* anchorRow = new QHBoxLayout();
    anchorRow->setSpacing(4);
    selectAnchor_ = new QToolButton(body);
    selectAnchor_->setObjectName("timelapseSelectAnchor");
    selectAnchor_->setCheckable(true);
    selectAnchor_->setText("Select…");
    selectAnchor_->setToolTip("Strongly recommended for the Moon. Drag a box on a sunlit region that keeps steady "
        "shadows for the whole session: each stack's shift and rotation are then fitted inside it only. Without an "
        "anchor they are fitted over the whole frame, sky included, and a passing cloud can rotate a stack wrongly.");
    clearAnchor_ = new QPushButton("Clear", body);
    clearAnchor_->setObjectName("timelapseClearAnchor");
    clearAnchor_->setToolTip("Removes the lunar anchor: shift and rotation are fitted over the whole frame again, "
        "sky included.");
    anchorRow->addWidget(selectAnchor_, 1);
    anchorRow->addWidget(clearAnchor_);
    form->addRow("Lunar anchor", anchorRow);

    anchorLabel_ = new QLabel(body);
    anchorLabel_->setObjectName("timelapseAnchorLabel");
    anchorLabel_->setWordWrap(true);
    anchorLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    form->addRow(anchorLabel_);
    showAnchor();

    stopKind_ = new QComboBox(body);
    stopKind_->setObjectName("timelapseStopKind");
    stopKind_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    stopKind_->setMinimumContentsLength(14);
    stopKind_->setToolTip("When the time-lapse ends: when the session ends (the Ends setting above the preview, or "
        "Stop), or also after a number of stacks.");
    stopKind_->addItem("When the session ends", static_cast<int>(StopConditionKind::Manual));
    stopKind_->addItem("After a number of stacks", static_cast<int>(StopConditionKind::StackCount));
    form->addRow("Stops", stopKind_);

    targetStacks_ = new QSpinBox(body);
    targetStacks_->setObjectName("timelapseTargetStacks");
    targetStacks_->setToolTip("The time-lapse stops after this many stacks.");
    targetStacks_->setRange(1, 10000);
    targetStacks_->setValue(60);
    form->addRow("Stack count", targetStacks_);

    saveRawSer_ = new QCheckBox("Also save raw SER bursts (large files)", body);
    saveRawSer_->setObjectName("timelapseSaveSer");
    saveRawSer_->setToolTip("Writes every stacked frame of every burst to raw/*.ser. This can fill a drive in "
        "one night. Turning it on asks for confirmation, and it is off again each time SeleneWatch starts.");
    form->addRow(saveRawSer_);

    alignTiles_ = new QCheckBox("Multi-point alignment in each burst", body);
    alignTiles_->setObjectName("timelapseAlignTiles");
    alignTiles_->setToolTip("Sharper Moon stacks: the air bends every part of a frame differently, so each part is put in place by "
        "itself before the frames are averaged. Stacking takes longer. When there is not enough time before the next "
        "burst, that burst uses one shift for the whole frame, and the log says so.\n\n"
        "Transit watching pauses during burst capture and stacking. Multi-point alignment can take longer and leave less time to "
        "watch for transits.");
    form->addRow(alignTiles_);

    watchTransits_ = new QCheckBox("Also watch for transits", body);
    watchTransits_->setObjectName("timelapseWatchTransits");
    watchTransits_->setToolTip("Watch for crossings between time-lapse bursts and save triggered clips in native SER. Watching pauses during burst capture and stacking.");
    form->addRow(watchTransits_);
    transitHelp_ = new QLabel(body);
    transitHelp_->setWordWrap(true);
    transitHelp_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    form->addRow(transitHelp_);
    configureTransits_ = new QPushButton("Configure transit detection…", body);
    configureTransits_->setObjectName("timelapseConfigureTransits");
    configureTransits_->setToolTip("Opens the shadows watch in the Detection dock. Use Preview to check the settings on the current stream.");
    form->addRow(configureTransits_);

    estimateLabel_ = new QLabel(body);
    estimateLabel_->setObjectName("timelapseEstimate");
    estimateLabel_->setWordWrap(true);
    estimateLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    form->addRow(estimateLabel_);
    root->addLayout(form);

    auto* btnRow = new QHBoxLayout();
    startStopButton_ = new QPushButton("Start time-lapse", body);
    startStopButton_->setObjectName("timelapseStartButton");
    startStopButton_->setToolTip("Start the time-lapse from Preview or stop the current capture. In Preview, check framing, exposure, and the lunar anchor.");
    processButton_ = new QPushButton("Process time-lapse…", body);
    processButton_->setObjectName("timelapseProcessButton");
    processButton_->setToolTip("Opens the saved stacks for processing and export.");
    btnRow->addWidget(startStopButton_, 1);
    btnRow->addWidget(processButton_);
    root->addLayout(btnRow);
    openTransitsButton_ = new QPushButton("Open transit clips", body);
    openTransitsButton_->setObjectName("timelapseOpenTransits");
    openTransitsButton_->setToolTip("Opens the finished session's transit clips and candidate log.");
    openTransitsButton_->hide();
    root->addWidget(openTransitsButton_);
    connect(openTransitsButton_, &QPushButton::clicked, this, [this] {
        if (!lastTransitFolder_.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(lastTransitFolder_));
    });

    auto* liveBox = new QGroupBox("Session progress", body);
    auto* liveLayout = new QVBoxLayout(liveBox);
    progressBar_ = new QProgressBar(liveBox);
    progressBar_->setObjectName("timelapseProgress");
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    liveLayout->addWidget(progressBar_);

    timingLabel_ = new QLabel("Idle", liveBox);
    timingLabel_->setObjectName("timelapseTiming");
    timingLabel_->setWordWrap(true);
    timingLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    liveLayout->addWidget(timingLabel_);
    transitStatus_ = new QLabel(liveBox);
    transitStatus_->setObjectName("timelapseTransitStatus");
    transitStatus_->setWordWrap(true);
    transitStatus_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    transitStatus_->hide();
    liveLayout->addWidget(transitStatus_);

    statsLabel_ = new QLabel(liveBox);
    statsLabel_->setObjectName("timelapseStats");
    statsLabel_->setWordWrap(true);
    statsLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    liveLayout->addWidget(statsLabel_);

    warningLabel_ = new QLabel(liveBox);
    warningLabel_->setObjectName("timelapseWarning");
    warningLabel_->setWordWrap(true);
    warningLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    warningLabel_->setStyleSheet("color: #b45309; font-weight: bold;");
    warningLabel_->hide();
    liveLayout->addWidget(warningLabel_);

    root->addWidget(liveBox);
    root->addStretch(1);

    scroll->setWidget(body);
    outer->addWidget(scroll);

    loadFromQSettings();
    updateLongExposureControls();

    // Ensure resizing the dock never clips controls behind the vertical scrollbar.
    const int sbExtent = style() ? style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, scroll) : 16;
    setMinimumWidth(std::max(360, body->minimumSizeHint().width() + sbExtent + 8));

    connect(preset_, &QComboBox::currentIndexChanged, this, [this] {
        if (updating_) return;
        const auto preset = selectedPreset();
        if (preset != TimelapsePreset::Moon && selectingAnchor())
        {
            cancelAnchorSelection();
            emit anchorSelectionChanged(false);
        }
        updating_ = true;
        loadBurstSettings(preset, preset != TimelapsePreset::FixedCamera);
        updating_ = false;
        updateFramingControls();
        showAnchor();
        updateLongExposureControls();
        saveToQSettings();
        updateEstimates();
        emit anchorChanged(preset == TimelapsePreset::Moon ? lunarAnchor_ : std::nullopt);
    });
    connect(interval_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (window_->value() > v) window_->setValue(v);
        if (!updating_) { saveToQSettings(); updateEstimates(); }
    });
    connect(window_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (v > interval_->value()) interval_->setValue(v);
        if (!updating_) { updateLongExposureControls(); saveToQSettings(); updateEstimates(); }
    });
    for (QDoubleSpinBox* time : {longExposure_, longWindow_})
        connect(time, &QDoubleSpinBox::valueChanged, this, [this] {
            if (!updating_) { updateLongExposureControls(); saveToQSettings(); updateEstimates(); }
        });
    connect(stopKind_, &QComboBox::currentIndexChanged, this, [this] {
        if (updating_) return;
        saveToQSettings();
        updateEstimates();
    });
    for (QObject* w : std::initializer_list<QObject*>{keepPercent_, maxFrames_, cropToLock_, targetStacks_, saveRawSer_})
    {
        if (auto* sb = qobject_cast<QDoubleSpinBox*>(w))
            connect(sb, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) { saveToQSettings(); updateEstimates(); } });
        else if (auto* sp = qobject_cast<QSpinBox*>(w))
            connect(sp, &QSpinBox::valueChanged, this, [this] { if (!updating_) { saveToQSettings(); updateEstimates(); } });
        else if (auto* ck = qobject_cast<QCheckBox*>(w))
            connect(ck, &QCheckBox::toggled, this, [this] { if (!updating_) { saveToQSettings(); updateEstimates(); } });
    }

    // Only the observer's click asks; setSettings() applies a value without asking.
    connect(saveRawSer_, &QCheckBox::clicked, this, [this](bool checked) {
        if (checked && !confirmRawSer()) saveRawSer_->setChecked(false);
    });
    for (QCheckBox* option : {watchTransits_, alignTiles_})
        connect(option, &QCheckBox::toggled, this, [this] {
            if (!updating_) saveToQSettings();
            updateTransitControls();
        });
    connect(configureTransits_, &QPushButton::clicked, this, &TimelapsePanel::configureTransitsRequested);

    connect(selectAnchor_, &QToolButton::toggled, this, &TimelapsePanel::anchorSelectionChanged);
    connect(clearAnchor_, &QPushButton::clicked, this, [this] {
        setLunarAnchor({});
        emit anchorChanged(std::nullopt);
    });
    connect(startStopButton_, &QPushButton::clicked, this, [this] {
        if (timeLapsing_) emit stopRequested();
        else emit startRequested();
    });
    connect(processButton_, &QPushButton::clicked, this, [this] {
        emit processRequested(lastSessionDir_);
    });

    updateEstimates();
}

TimelapsePreset TimelapsePanel::selectedPreset() const
{
    return static_cast<TimelapsePreset>(preset_->currentData().toInt());
}

void TimelapsePanel::loadBurstSettings(TimelapsePreset preset, bool resetFrameSelection)
{
    const bool fixedCamera = preset == TimelapsePreset::FixedCamera;
    QSettings saved;
    saved.beginGroup(fixedCamera ? "timelapse/fixedCamera" : "timelapse");
    const TimelapseSettings def = defaultTimelapseSettings(preset);
    interval_->setMinimum(kShortestInterval); // updateLongExposureControls() raises it again.
    interval_->setValue(saved.value("interval", def.intervalSeconds).toDouble());
    window_->setValue(saved.value("window", def.captureWindowSeconds).toDouble());
    keepPercent_->setValue(resetFrameSelection ? def.keepPercent : saved.value("keepPercent", def.keepPercent).toDouble());
    maxFrames_->setValue(resetFrameSelection ? def.maxFramesPerPeriod : saved.value("maxFrames", def.maxFramesPerPeriod).toInt());
}

TimelapseSettings TimelapsePanel::settings() const
{
    const auto preset = selectedPreset();
    const bool fixedCamera = preset == TimelapsePreset::FixedCamera;
    TimelapseSettings s = defaultTimelapseSettings(preset);
    s.intervalSeconds = interval_->value();
    s.captureWindowSeconds = std::min(window_->value(), s.intervalSeconds);
    s.keepPercent = keepPercent_->value();
    s.maxFramesPerPeriod = maxFrames_->value();
    s.cropToLock = !fixedCamera && cropToLock_->isChecked();
    s.lunarAnchor = (s.preset == TimelapsePreset::Moon) ? lunarAnchor_ : std::nullopt;
    s.stopKind = static_cast<StopConditionKind>(stopKind_->currentData().toInt());
    s.targetStacks = targetStacks_->value();
    if (twoExposures()) s.longExposureSeconds = longExposure_->value() / 1000;
    s.longWindowSeconds = longWindow_->value();
    s.saveRawSer = !s.twoExposures() && saveRawSer_->isChecked();
    s.watchTransits = moonWatch_ && !fixedCamera && !s.twoExposures() && watchTransits_->isChecked();
    s.alignTiles = preset == TimelapsePreset::Moon && alignTiles_->isChecked();
    return s;
}

void TimelapsePanel::setSettings(const TimelapseSettings& s)
{
    updating_ = true;
    preset_->setCurrentIndex(std::max(0, preset_->findData(static_cast<int>(s.preset))));
    // settings() leaves out what does not apply now. The observer's own values stay for the next time.
    if (s.preset == TimelapsePreset::Planet && liveCamera_) longExposure_->setValue(1000 * s.longExposureSeconds);
    longWindow_->setValue(s.longWindowSeconds);
    interval_->setMinimum(kShortestInterval);
    interval_->setValue(s.intervalSeconds);
    window_->setValue(s.captureWindowSeconds);
    keepPercent_->setValue(s.keepPercent);
    maxFrames_->setValue(std::clamp(s.maxFramesPerPeriod, 1, TimelapseSettings::kMaxFramesCap));
    cropToLock_->setChecked(s.cropToLock);
    setLunarAnchor(s.lunarAnchor);
    stopKind_->setCurrentIndex(std::max(0, stopKind_->findData(static_cast<int>(s.stopKind))));
    targetStacks_->setValue(s.targetStacks);
    if (!s.twoExposures())
    {
        saveRawSer_->setChecked(s.saveRawSer);
        watchTransits_->setChecked(s.watchTransits);
    }
    alignTiles_->setChecked(s.alignTiles);
    updating_ = false;
    updateLongExposureControls();
    updateEstimates();
    emit anchorChanged(settings().lunarAnchor);
}

void TimelapsePanel::applySettings(const TimelapseSettings& settings)
{
    setSettings(settings);
    saveToQSettings();
}

void TimelapsePanel::setTransitOptions(bool moonWatch, bool hasSavedSettings, bool editable, bool stabilized)
{
    moonWatch_ = moonWatch;
    transitSettingsSaved_ = hasSavedSettings;
    transitStabilized_ = stabilized;
    transitEditable_ = editable;
    updateTransitControls();
}

void TimelapsePanel::setLiveCamera(bool live)
{
    if (liveCamera_ == live) return;
    liveCamera_ = live;
    updateLongExposureControls();
    updateEstimates();
}

void TimelapsePanel::setLongExposure(double seconds)
{
    longExposure_->setValue(1000 * seconds);
}

bool TimelapsePanel::twoExposures() const
{
    return liveCamera_ && selectedPreset() == TimelapsePreset::Planet && longExposure_->value() > 0;
}

void TimelapsePanel::updateLongExposureControls()
{
    const bool planet = selectedPreset() == TimelapsePreset::Planet;
    const bool two = twoExposures();
    const bool editable = !timeLapsing_ && !finalizing_;
    form_->setRowVisible(longExposure_, planet);
    form_->setRowVisible(findExposures_, planet);
    form_->setRowVisible(longWindow_, two);
    form_->setRowVisible(longHelp_, two);
    longExposure_->setEnabled(editable && liveCamera_);
    longWindow_->setEnabled(editable);
    findExposures_->setEnabled(running_ && liveCamera_ && !monitoring_ && !recording_ && editable);
    findExposures_->setToolTip("Measures how well the planet is exposed, and helps to find the long exposure for its moons. "
        "Works in Preview with a live camera.");
    longExposure_->setToolTip(liveCamera_
        ? "For the faint moons of the planet: a second burst in each interval, with this exposure and the same gain. The planet burns out in it. "
          "Its stacks are saved separately. Off: one exposure."
        : "Not possible with a recording: only a live camera can change its exposure.");
    TimelapseSettings times;
    times.captureWindowSeconds = window_->value();
    times.longWindowSeconds = longWindow_->value();
    times.longExposureSeconds = two ? longExposure_->value() / 1000 : 0;
    longHelp_->setText(QString("The two bursts and the changes between them need an interval of at least %1 s. During the long bursts the preview is brighter. "
        "A transit watch and raw SER bursts are not possible with two exposures.").arg(times.shortestInterval(), 0, 'f', 1));
    // Up to the next tenth, which is what the control shows.
    interval_->setMinimum(two ? std::ceil(times.shortestInterval() * 10 - 1e-6) / 10 : kShortestInterval);
    saveRawSer_->setVisible(!two);
    updateTransitControls();
}

void TimelapsePanel::updateTransitControls()
{
    const bool available = moonWatch_ && selectedPreset() != TimelapsePreset::FixedCamera && !twoExposures();
    const bool selected = available && watchTransits_->isChecked();
    const bool planet = selectedPreset() == TimelapsePreset::Planet;
    watchTransits_->setVisible(available);
    watchTransits_->setEnabled(transitEditable_);
    transitHelp_->setVisible(selected);
    const QString stackingText = planet ? "Stacking: Planet (disk-centred)." : "Stacking: Moon (shift & rotation).";
    const QString watchText = transitSettingsSaved_
        ? QString("Between bursts: saved shadows watch (%1).").arg(transitStabilized_ ? "stabilized" : "unstabilized")
        : QString("Between bursts: default shadows watch (%1).").arg(transitStabilized_ ? "stabilized" : "unstabilized");
    const bool moon = selectedPreset() == TimelapsePreset::Moon;
    alignTiles_->setVisible(moon);
    transitHelp_->setText(stackingText + " " + watchText + (moon && alignTiles_->isChecked()
        ? " Transit watching pauses during burst capture and stacking. Multi-point alignment can take longer and leave less time to watch for transits."
        : " Watching pauses during bursts and stacking."));
    configureTransits_->setVisible(selected);
    configureTransits_->setEnabled(transitEditable_);
}

void TimelapsePanel::setStreamInfo(bool running, bool monitoring, bool recording, bool timeLapsing,
    double estimatedFps, int frameWidth, int frameHeight, int bytesPerPixel, int stackChannels, bool hasLock,
    bool finalizing)
{
    running_ = running;
    monitoring_ = monitoring;
    recording_ = recording;
    timeLapsing_ = timeLapsing;
    finalizing_ = finalizing;
    // The estimate is about the short bursts; the rate during a long one says nothing about them.
    if (estimatedFps > 0.5 && !(timeLapsing && twoExposures())) estimatedFps_ = estimatedFps;
    if (frameWidth > 0) frameWidth_ = frameWidth;
    if (frameHeight > 0) frameHeight_ = frameHeight;
    if (bytesPerPixel > 0) bytesPerPixel_ = bytesPerPixel;
    stackChannels_ = stackChannels;
    hasLock_ = hasLock;

    const bool busy = timeLapsing_ || finalizing;
    const bool editable = !busy;
    for (QWidget* w : std::initializer_list<QWidget*>{preset_, interval_, window_, keepPercent_, maxFrames_,
             stopKind_, targetStacks_, saveRawSer_, alignTiles_})
    {
        w->setEnabled(editable);
    }
    updateFramingControls();
    updateLongExposureControls();

    if (finalizing)
    {
        startStopButton_->setText("Finalizing…");
        startStopButton_->setEnabled(false);
    }
    else
    {
        startStopButton_->setText(timeLapsing_ ? "Stop time-lapse" : "Start time-lapse");
        startStopButton_->setEnabled(timeLapsing_ || (running_ && !monitoring_ && !recording_));
    }
    processButton_->setEnabled(!busy);
    updateEstimates();
}

void TimelapsePanel::setLunarAnchor(const std::optional<QRect>& rect)
{
    lunarAnchor_ = rect;
    {
        const QSignalBlocker b(selectAnchor_);
        selectAnchor_->setChecked(false);
    }
    updateFramingControls();
    showAnchor();
}

void TimelapsePanel::updateFramingControls()
{
    const auto preset = selectedPreset();
    const bool editable = !timeLapsing_ && !finalizing_;
    const bool moon = preset == TimelapsePreset::Moon;
    selectAnchor_->setEnabled(editable && running_ && moon);
    clearAnchor_->setEnabled(editable && moon && lunarAnchor_.has_value());
    cropToLock_->setEnabled(editable && hasLock_ && preset != TimelapsePreset::FixedCamera);
}

// What the alignment between stacks is fitted on. Without an anchor, a Moon
// time-lapse fits shift and rotation over the whole frame, sky included, and
// a passing cloud can rotate a stack wrongly, so the row warns.
void TimelapsePanel::showAnchor()
{
    const auto preset = selectedPreset();
    const bool anchored = lunarAnchor_ && lunarAnchor_->isValid();
    if (preset == TimelapsePreset::FixedCamera)
        anchorLabel_->setText("Original camera framing throughout the time-lapse.");
    else if (preset == TimelapsePreset::Planet)
        anchorLabel_->setText("Not used: a planet is aligned on its disk, without rotation.");
    else if (anchored)
        anchorLabel_->setText(QString("Anchor (%1, %2) %3 × %4 px").arg(lunarAnchor_->x()).arg(lunarAnchor_->y())
            .arg(lunarAnchor_->width()).arg(lunarAnchor_->height()));
    else
        anchorLabel_->setText("No anchor: shift and rotation are fitted over the whole frame, sky included, so a "
            "passing cloud can rotate a stack wrongly. Select a steady sunlit area.");
    // The same amber as the time-lapse warnings below.
    anchorLabel_->setStyleSheet(preset == TimelapsePreset::Moon && !anchored ? "color: #b45309; font-weight: bold;" : QString());
}

bool TimelapsePanel::selectingAnchor() const
{
    return selectAnchor_->isChecked();
}

void TimelapsePanel::setSelectingAnchor(bool active)
{
    const QSignalBlocker b(selectAnchor_);
    selectAnchor_->setChecked(active);
}

void TimelapsePanel::cancelAnchorSelection()
{
    const QSignalBlocker b(selectAnchor_);
    selectAnchor_->setChecked(false);
}

void TimelapsePanel::updateEstimates()
{
    const auto stop = static_cast<StopConditionKind>(stopKind_->currentData().toInt());
    form_->setRowVisible(targetStacks_, stop == StopConditionKind::StackCount);

    const double estCaptured = std::max(1.0, window_->value() * estimatedFps_);
    const int estKept = estimatedKeptFrames();
    const double stacksPerHour = 3600.0 / std::max(0.5, interval_->value());
    const double fitsBytesPerStack = static_cast<double>(frameWidth_) * frameHeight_ * stackChannels_ * sizeof(float);
    const bool two = twoExposures(), rawSer = saveRawSer_->isChecked() && !two;
    double captureGiBPerHour = (two ? 2 : 1) * (stacksPerHour * fitsBytesPerStack) / (1024.0 * 1024.0 * 1024.0);
    if (rawSer) captureGiBPerHour += rawSerGiBPerHour();

    QString note = QString("~%1 frames/window at %2 fps → stacking up to %3 best. Est. capture storage %4 GiB/hr.")
        .arg(static_cast<int>(std::round(estCaptured))).arg(estimatedFps_, 0, 'f', 0)
        .arg(estKept).arg(captureGiBPerHour, 0, 'f', 2);
    if (two)
    {
        const double longFps = std::min(estimatedFps_, 1000 / longExposure_->value());
        note += QString("\nLong exposure: ~%1 frames/window, all stacked (at most %2).")
            .arg(std::max(1, static_cast<int>(longWindow_->value() * longFps))).arg(TimelapseSettings::kMaxFramesCap);
    }
    if (rawSer)
        note += QString("\nRaw SER bursts are ON: about %1 GiB/hr of that.").arg(rawSerGiBPerHour(), 0, 'f', 1);

    const auto preset = selectedPreset();
    if (preset == TimelapsePreset::Planet && window_->value() > 90.0)
        note += "\nWarning: >90 s window can smear detail from planet rotation.";
    if (estKept < 10 && preset != TimelapsePreset::FixedCamera)
        note += "\nNote: fewer than 10 frames kept per stack at this FPS/window.";
    estimateLabel_->setText(note);
}

int TimelapsePanel::estimatedKeptFrames() const
{
    const double estCaptured = std::max(1.0, window_->value() * estimatedFps_);
    return std::clamp(static_cast<int>(std::ceil(estCaptured * keepPercent_->value() / 100.0)),
        1, maxFrames_->value());
}

// Only the kept (stacked) frames of each burst are written to raw SER.
double TimelapsePanel::rawSerGiBPerHour() const
{
    const double stacksPerHour = 3600.0 / std::max(0.5, interval_->value());
    const double burstBytes = static_cast<double>(estimatedKeptFrames()) * frameWidth_ * frameHeight_
        * std::max(1, bytesPerPixel_);
    return stacksPerHour * burstBytes / (1024.0 * 1024.0 * 1024.0);
}

bool TimelapsePanel::confirmRawSer()
{
    const double burstMiB = static_cast<double>(estimatedKeptFrames()) * frameWidth_ * frameHeight_
        * std::max(1, bytesPerPixel_) / (1024.0 * 1024.0);
    QMessageBox box(this);
    box.setObjectName("timelapseRawSerConfirm");
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle("Save raw SER bursts?");
    box.setText("Raw SER bursts use a lot of disk space and can fill a drive in one night.");
    box.setInformativeText(QString(
        "With the current settings each burst keeps about %1 frames of %2 × %3 (%4 MiB), "
        "about %5 GiB per hour.\n\n"
        "The time-lapse stops only when free space falls below the disk reserve in the Display panel. "
        "With the reserve set to None it continues until the drive is full.\n\n"
        "This option is off again each time SeleneWatch starts.")
        .arg(estimatedKeptFrames()).arg(frameWidth_).arg(frameHeight_)
        .arg(burstMiB, 0, 'f', 0).arg(rawSerGiBPerHour(), 0, 'f', 1));
    QPushButton* enable = box.addButton("Save raw SER bursts", QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == enable;
}

void TimelapsePanel::updateStatus(const TimelapseStatus& s)
{
    QString transit;
    switch (s.transitWatch)
    {
    case TransitWatchState::Off: break;
    case TransitWatchState::Watching: transit = "Watching for transits"; break;
    case TransitWatchState::Saving: transit = "Saving transit clip"; break;
    case TransitWatchState::Capturing: transit = "Transit watch paused · capturing burst"; break;
    case TransitWatchState::Stacking: transit = "Transit watch paused · stacking"; break;
    case TransitWatchState::Finished: transit = "Transit watch ended"; break;
    }
    transitStatus_->setText(transit);
    transitStatus_->setVisible(!transit.isEmpty());

    if (s.finalizing)
    {
        progressBar_->setRange(0, 0);
        timingLabel_->setText("Finishing the time-lapse capture…");
    }
    else if (s.active)
    {
        if (static_cast<StopConditionKind>(stopKind_->currentData().toInt()) == StopConditionKind::StackCount)
        {
            progressBar_->setRange(0, targetStacks_->value());
            progressBar_->setValue(std::min(s.stacksCompleted, targetStacks_->value()));
            timingLabel_->setText(QString("Elapsed %1 s · %2 / %3 stacks · Next burst in %4 s")
                .arg(s.elapsedSeconds, 0, 'f', 0).arg(s.stacksCompleted).arg(targetStacks_->value()).arg(s.nextBurstInSeconds, 0, 'f', 1));
        }
        else
        {
            progressBar_->setRange(0, 0);
            timingLabel_->setText(QString("Elapsed %1 s · %2 stacks · Next burst in %3 s")
                .arg(s.elapsedSeconds, 0, 'f', 0).arg(s.stacksCompleted).arg(s.nextBurstInSeconds, 0, 'f', 1));
        }
    }

    if (s.stacksCompleted > 0)
    {
        statsLabel_->setText(QString("Stacks: %1 (skipped: %2) · Last: %3/%4 frames · Q=%5 · Shift (%6, %7) px, %8° · %9 s")
            .arg(s.stacksCompleted).arg(s.periodsSkipped).arg(s.lastKeptFrames).arg(s.lastCapturedFrames)
            .arg(s.lastQuality, 0, 'g', 3).arg(s.lastShiftX, 0, 'f', 1).arg(s.lastShiftY, 0, 'f', 1)
            .arg(s.lastRotationDeg, 0, 'f', 2).arg(s.lastProcessingSeconds, 0, 'f', 1)
            + (s.lastBurstAlignment.isEmpty() ? QString() : " · Burst: " + s.lastBurstAlignment)
            + (s.longStacksCompleted == 0 ? QString() : QString(" · Long exposure: %1 %2, last with %3 frames")
                .arg(s.longStacksCompleted).arg(s.longStacksCompleted == 1 ? "stack" : "stacks").arg(s.lastLongFrames)));
    }

    if (!s.warningText.isEmpty())
    {
        warningLabel_->setText(s.warningText);
        warningLabel_->show();
    }
    else
    {
        warningLabel_->hide();
    }

    if (s.stacksCompleted > lastSeenStacks_ && !s.latestThumbnail.isNull())
    {
        lastSeenStacks_ = s.stacksCompleted;
        const QString summary = QString("Stack #%1 · %2/%3 frames · Q=%4 · Shift (%5, %6) px, %7°")
            .arg(s.stacksCompleted).arg(s.lastKeptFrames).arg(s.lastCapturedFrames)
            .arg(s.lastQuality, 0, 'g', 3).arg(s.lastShiftX, 0, 'f', 1).arg(s.lastShiftY, 0, 'f', 1)
            .arg(s.lastRotationDeg, 0, 'f', 2);
        emit stackCompleted(s.stacksCompleted, s.latestThumbnail, summary);
    }
}

void TimelapsePanel::onSessionFinished(const TimelapseFinishResult& result)
{
    if (result.stacksCompleted > 0) lastSessionDir_ = result.sessionDir;
    lastTransitFolder_ = result.transitFolder;
    openTransitsButton_->setVisible(!lastTransitFolder_.isEmpty());
    transitStatus_->hide();
    progressBar_->setRange(0, 100);
    progressBar_->setValue(result.stacksCompleted > 0 ? 100 : 0);
    timingLabel_->setText(QString("Finished (%1). %2 stacks, %3 skipped.")
        .arg(result.stopReason).arg(result.stacksCompleted).arg(result.periodsSkipped));
    if (result.stacksCompleted > 0) timingLabel_->setText(timingLabel_->text() + " Ready to process.");
    if (!result.error.isEmpty())
    {
        warningLabel_->setText(result.error);
        warningLabel_->show();
    }
}

void TimelapsePanel::clearRunVisuals()
{
    lastSeenStacks_ = 0;
    warningLabel_->hide();
    transitStatus_->hide();
    lastTransitFolder_.clear();
    openTransitsButton_->hide();
    statsLabel_->clear();
    timingLabel_->setText("Running…");
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    emit runVisualsCleared();
}

void TimelapsePanel::loadFromQSettings()
{
    QSettings saved;
    saved.beginGroup("timelapse");
    updating_ = true;
    const int p = saved.value("preset", 0).toInt();
    preset_->setCurrentIndex(std::max(0, preset_->findData(p)));
    loadBurstSettings(selectedPreset(), false);
    cropToLock_->setChecked(saved.value("cropToLock", false).toBool());
    // Feature-32: a saved duration or UTC end time is now part of Ends; it reads as "when the session ends".
    stopKind_->setCurrentIndex(std::max(0, stopKind_->findData(saved.value("stopKind", 0).toInt())));
    saved.remove("durationMin");
    targetStacks_->setValue(saved.value("targetStacks", 60).toInt());
    // Raw SER bursts are never remembered: each run asks again (and an older
    // saved choice is dropped).
    saveRawSer_->setChecked(false);
    watchTransits_->setChecked(saved.value("watchTransits", false).toBool());
    alignTiles_->setChecked(saved.value("alignTiles", false).toBool());
    longExposure_->setValue(saved.value("longExposureMs", 0).toDouble());
    longWindow_->setValue(saved.value("longWindow", TimelapseSettings{}.longWindowSeconds).toDouble());
    saved.remove("saveRawSer");
    saved.endGroup();
    updating_ = false;
    updateFramingControls();
    showAnchor();
}

void TimelapsePanel::saveToQSettings() const
{
    QSettings saved;
    saved.beginGroup("timelapse");
    saved.setValue("preset", preset_->currentData().toInt());
    saved.setValue("cropToLock", cropToLock_->isChecked());
    saved.setValue("stopKind", stopKind_->currentData().toInt());
    saved.setValue("targetStacks", targetStacks_->value());
    saved.setValue("watchTransits", watchTransits_->isChecked());
    saved.setValue("alignTiles", alignTiles_->isChecked());
    saved.setValue("longExposureMs", longExposure_->value());
    saved.setValue("longWindow", longWindow_->value());
    if (selectedPreset() == TimelapsePreset::FixedCamera) saved.beginGroup("fixedCamera");
    saved.setValue("interval", interval_->value());
    saved.setValue("window", window_->value());
    saved.setValue("keepPercent", keepPercent_->value());
    saved.setValue("maxFrames", maxFrames_->value());
    if (selectedPreset() == TimelapsePreset::FixedCamera) saved.endGroup();
    saved.endGroup();
}

void TimelapsePanel::refreshTheme()
{
    if (modeHeader_) modeHeader_->refreshTheme();
}
