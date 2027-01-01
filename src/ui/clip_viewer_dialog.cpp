#include "ui/clip_viewer_dialog.h"

#include "recording/ser_reader.h"
#include "sources/fine_sleep.h"
#include "timelapse/clip_gif.h"
#include "timelapse/stack_processor.h"
#include "ui/preview_widget.h"
#include "ui/widgets/clip_timeline.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QEventLoop>
#include <QtCore/QFileInfo>
#include <QtCore/QSignalBlocker>
#include <QtCore/QTimer>
#include <QtGui/QCloseEvent>
#include <QtGui/QColor>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <thread>

namespace {

QWidget* makeSliderRow(QWidget* parent, QDoubleSpinBox* spin, QSlider*& outSlider,
    const QString& sliderObjectName, double sliderMin, double sliderMax, double scale)
{
    auto* row = new QWidget(parent);
    auto* lay = new QHBoxLayout(row);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);
    outSlider = new QSlider(Qt::Horizontal, row);
    outSlider->setObjectName(sliderObjectName);
    outSlider->setToolTip(spin->toolTip());
    outSlider->setRange(static_cast<int>(std::lround(sliderMin * scale)),
        static_cast<int>(std::lround(sliderMax * scale)));
    outSlider->setValue(std::clamp(static_cast<int>(std::lround(spin->value() * scale)),
        outSlider->minimum(), outSlider->maximum()));
    spin->setMinimumWidth(84);
    lay->addWidget(outSlider, 1);
    lay->addWidget(spin);
    QObject::connect(outSlider, &QSlider::valueChanged, spin, [spin, scale](int v) {
        spin->setValue(static_cast<double>(v) / scale);
    });
    QObject::connect(spin, &QDoubleSpinBox::valueChanged, outSlider, [outSlider, scale](double v) {
        const QSignalBlocker block(outSlider);
        outSlider->setValue(std::clamp(static_cast<int>(std::lround(v * scale)),
            outSlider->minimum(), outSlider->maximum()));
    });
    return row;
}

QToolButton* makeZoomButton(QWidget* parent, const QString& text, const QString& objectName,
    const QString& tip)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(objectName);
    button->setText(text);
    button->setCheckable(true);
    button->setToolTip(tip);
    return button;
}

} // namespace

void ClipPlaybackPacer::reset(std::chrono::steady_clock::time_point now)
{
    samples_.clear();
    samples_.push_back({now, 0.0});
    nextFrameAt_ = now;
    slow_ = false;
    actualFps_ = 0.0;
    recordedFps_ = 0.0;
}

std::chrono::nanoseconds ClipPlaybackPacer::startWait(std::chrono::steady_clock::time_point now,
    double nextExpectedSeconds)
{
    reset(now);
    const auto nextDur = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::duration<double>(std::max(0.0, nextExpectedSeconds)));
    nextFrameAt_ = now + nextDur;
    return nextDur;
}

std::chrono::nanoseconds ClipPlaybackPacer::recordStep(std::chrono::steady_clock::time_point now,
    double expectedSeconds, double nextExpectedSeconds)
{
    if (samples_.empty()) samples_.push_back({now, 0.0});
    samples_.push_back({now, std::max(0.0, expectedSeconds)});
    while (samples_.size() > static_cast<size_t>(kMinSamples + 1)
        && std::chrono::duration<double>(now - samples_[1].wall).count() >= kWindowSeconds)
    {
        samples_.pop_front();
    }
    const int steps = static_cast<int>(samples_.size()) - 1;
    const double wallSeconds = std::chrono::duration<double>(now - samples_.front().wall).count();
    if (steps >= kMinSamples && wallSeconds >= kMinMeasureSeconds)
    {
        double recordedSeconds = 0.0;
        for (size_t i = 1; i < samples_.size(); ++i)
            recordedSeconds += samples_[i].expectedSeconds;
        if (recordedSeconds > 0.0)
        {
            actualFps_ = static_cast<double>(steps) / wallSeconds;
            recordedFps_ = static_cast<double>(steps) / recordedSeconds;
            const double ratio = recordedSeconds / wallSeconds;
            if (!slow_ && ratio < kSlowThreshold) slow_ = true;
            else if (slow_ && ratio >= kRecoverThreshold) slow_ = false;
        }
    }
    const auto nextDur = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::duration<double>(std::max(0.0, nextExpectedSeconds)));
    nextFrameAt_ = std::max(nextFrameAt_ + nextDur, now);
    return nextFrameAt_ - now;
}

ClipViewerDialog::ClipViewerDialog(const QString& serPath, QWidget* parent)
    : QDialog(parent), serPath_(QFileInfo(serPath).absoluteFilePath()), playTimer_(new QTimer(this))
{
    setWindowTitle(QString("Recording viewer — %1").arg(QFileInfo(serPath_).fileName()));
    setSizeGripEnabled(true);
    resize(1180, 780);
    playTimer_->setSingleShot(true);
    playTimer_->setTimerType(Qt::PreciseTimer);
    buildUi();
    connect(playTimer_, &QTimer::timeout, this, &ClipViewerDialog::advancePlayback);
    openRecording();
}

ClipViewerDialog::~ClipViewerDialog() = default;

void ClipViewerDialog::closeEvent(QCloseEvent* event)
{
    // The progress dialog's Cancel ends an AVI export first.
    if (exporting_)
    {
        event->ignore();
        return;
    }
    stopPlayback();
    QDialog::closeEvent(event);
}

void ClipViewerDialog::reject()
{
    if (!exporting_) QDialog::reject();
}

void ClipViewerDialog::buildUi()
{
    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(10, 10, 10, 10);
    outer->setSpacing(10);

    auto* leftWidget = new QWidget(this);
    auto* left = new QVBoxLayout(leftWidget);
    left->setContentsMargins(0, 0, 0, 0);
    left->setSpacing(6);

    auto* zoomRow = new QHBoxLayout();
    zoomRow->setContentsMargins(0, 0, 0, 0);
    zoomRow->setSpacing(6);
    fitBtn_ = makeZoomButton(leftWidget, "Fit", "clipViewerFit", "Fit the recording to the preview.");
    zoom100Btn_ = makeZoomButton(leftWidget, "100%", "clipViewerZoom100", "Show the recording at 100% (one image pixel per screen pixel).");
    zoom200Btn_ = makeZoomButton(leftWidget, "200%", "clipViewerZoom200", "Show the recording at 200%.");
    zoom400Btn_ = makeZoomButton(leftWidget, "400%", "clipViewerZoom400", "Show the recording at 400%.");
    zoomLabel_ = new QLabel("Zoom: Fit", leftWidget);
    zoomLabel_->setObjectName("clipViewerZoomLabel");
    zoomRow->addWidget(fitBtn_);
    zoomRow->addWidget(zoom100Btn_);
    zoomRow->addWidget(zoom200Btn_);
    zoomRow->addWidget(zoom400Btn_);
    zoomRow->addWidget(zoomLabel_);
    auto* panHint = new QLabel("Mouse wheel: zoom · Drag: pan", leftWidget);
    panHint->setStyleSheet("color: #888888; font-size: 11px;");
    zoomRow->addWidget(panHint);
    zoomRow->addStretch(1);
    left->addLayout(zoomRow);

    preview_ = new PreviewWidget(leftWidget);
    preview_->setObjectName("clipViewerPreview");
    preview_->setMinimumSize(420, 300);
    preview_->setPixelSelectionEnabled(false);
    preview_->setShowGuidingLock(false);
    preview_->setDragMode(PreviewWidget::DragMode::Pan);
    preview_->setEmptyText("No SER recording loaded");
    left->addWidget(preview_, 1);

    auto* playRow = new QHBoxLayout();
    playRow->setContentsMargins(0, 0, 0, 0);
    playRow->setSpacing(6);
    playBtn_ = new QPushButton("▶ Play", leftWidget);
    playBtn_->setObjectName("clipViewerPlay");
    playBtn_->setToolTip("Play or pause the recording. Playback loops inside the selected frame range when Loop selected frames is ticked.");
    prevBtn_ = new QToolButton(leftWidget);
    prevBtn_->setObjectName("clipViewerPrev");
    prevBtn_->setText("◀");
    prevBtn_->setToolTip("Step back one frame.");
    nextBtn_ = new QToolButton(leftWidget);
    nextBtn_->setObjectName("clipViewerNext");
    nextBtn_->setText("▶");
    nextBtn_->setToolTip("Step forward one frame.");
    loopRange_ = new QCheckBox("Loop selected frames", leftWidget);
    loopRange_->setObjectName("clipViewerLoopRange");
    loopRange_->setChecked(true);
    loopRange_->setToolTip("While playing, repeat the selected Start frame to End frame range.");
    frameLabel_ = new QLabel("Frame —", leftWidget);
    frameLabel_->setObjectName("clipViewerFrameLabel");
    playRow->addWidget(playBtn_);
    playRow->addWidget(prevBtn_);
    playRow->addWidget(nextBtn_);
    playRow->addWidget(loopRange_);
    playRow->addStretch(1);
    playRow->addWidget(frameLabel_);
    left->addLayout(playRow);

    timeline_ = new ClipTimeline(leftWidget);
    timeline_->setObjectName("clipViewerTimeline");
    left->addWidget(timeline_);

    auto* rangeRow = new QHBoxLayout();
    rangeRow->setContentsMargins(0, 0, 0, 0);
    rangeRow->setSpacing(6);
    rangeRow->addWidget(new QLabel("Start frame", leftWidget));
    startSpin_ = new QSpinBox(leftWidget);
    startSpin_->setObjectName("clipViewerStartSpin");
    startSpin_->setToolTip("First frame included in the GIF export (1-based position in the recording).");
    startSpin_->setRange(1, 1);
    rangeRow->addWidget(startSpin_);
    setStartBtn_ = new QToolButton(leftWidget);
    setStartBtn_->setObjectName("clipViewerSetStart");
    setStartBtn_->setText("Set start");
    setStartBtn_->setToolTip("Set the GIF start frame to the frame shown.");
    rangeRow->addWidget(setStartBtn_);
    rangeRow->addSpacing(12);
    rangeRow->addWidget(new QLabel("End frame", leftWidget));
    endSpin_ = new QSpinBox(leftWidget);
    endSpin_->setObjectName("clipViewerEndSpin");
    endSpin_->setToolTip("Last frame included in the GIF export (1-based position in the recording).");
    endSpin_->setRange(1, 1);
    rangeRow->addWidget(endSpin_);
    setEndBtn_ = new QToolButton(leftWidget);
    setEndBtn_->setObjectName("clipViewerSetEnd");
    setEndBtn_->setText("Set end");
    setEndBtn_->setToolTip("Set the GIF end frame to the frame shown.");
    rangeRow->addWidget(setEndBtn_);
    rangeRow->addStretch(1);
    left->addLayout(rangeRow);

    auto* statusRow = new QHBoxLayout();
    statusRow->setContentsMargins(0, 0, 0, 0);
    statusRow->setSpacing(0);
    statusLabel_ = new QLabel("", leftWidget);
    statusLabel_->setObjectName("clipViewerStatus");
    statusLabel_->setWordWrap(true);
    playbackWarning_ = new QLabel("", leftWidget);
    playbackWarning_->setObjectName("clipViewerPlaybackWarning");
    playbackWarning_->setWordWrap(true);
    playbackWarning_->setStyleSheet("color: #d99326;");
    playbackWarning_->hide();
    statusRow->addWidget(statusLabel_, 1);
    statusRow->addWidget(playbackWarning_, 1);
    left->addLayout(statusRow);

    outer->addWidget(leftWidget, 1);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumWidth(340);
    scroll->setMaximumWidth(390);
    auto* panel = new QWidget(scroll);
    auto* controls = new QVBoxLayout(panel);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(8);

    infoLabel_ = new QLabel(panel);
    infoLabel_->setObjectName("clipViewerInfo");
    infoLabel_->setWordWrap(true);
    controls->addWidget(infoLabel_);

    auto* stretchBox = new QGroupBox("Stretch && brightness", panel);
    auto* stretchForm = new QFormLayout(stretchBox);
    stretchForm->setContentsMargins(8, 8, 8, 8);
    stretchForm->setSpacing(5);
    autoStretch_ = new QCheckBox("Auto stretch black/white", stretchBox);
    autoStretch_->setObjectName("clipViewerAutoStretch");
    autoStretch_->setChecked(true);
    autoStretch_->setToolTip("Choose black and white levels automatically from the first frame's 0.1–99.9% sample range. Untick to set them yourself.");
    stretchForm->addRow(autoStretch_);
    blackLevel_ = new QDoubleSpinBox(stretchBox);
    blackLevel_->setObjectName("clipViewerBlack");
    blackLevel_->setToolTip("Normalized pixel brightness mapped to pure black (0 = black, 1 = full scale).");
    blackLevel_->setRange(0.0, 0.98);
    blackLevel_->setDecimals(4);
    blackLevel_->setSingleStep(0.005);
    blackLevel_->setValue(0.0);
    stretchForm->addRow("Black level", makeSliderRow(stretchBox, blackLevel_, blackSlider_, "clipViewerBlackSlider", 0.0, 0.98, 1000.0));
    whiteLevel_ = new QDoubleSpinBox(stretchBox);
    whiteLevel_->setObjectName("clipViewerWhite");
    whiteLevel_->setToolTip("Normalized pixel brightness mapped to pure white (0 = black, 1 = full scale).");
    whiteLevel_->setRange(0.001, 1.0);
    whiteLevel_->setDecimals(4);
    whiteLevel_->setSingleStep(0.005);
    whiteLevel_->setValue(1.0);
    stretchForm->addRow("White level", makeSliderRow(stretchBox, whiteLevel_, whiteSlider_, "clipViewerWhiteSlider", 0.001, 1.0, 1000.0));
    stretchCurve_ = new QComboBox(stretchBox);
    stretchCurve_->setObjectName("clipViewerCurve");
    stretchCurve_->addItem("Gamma", static_cast<int>(StretchCurve::Gamma));
    stretchCurve_->addItem("Asinh (colour-preserving)", static_cast<int>(StretchCurve::Asinh));
    stretchCurve_->setToolTip("Gamma darkens or brightens midtones around a linear curve. Asinh lifts faint detail smoothly while preserving colour ratios.");
    stretchForm->addRow("Stretch curve", stretchCurve_);
    gamma_ = new QDoubleSpinBox(stretchBox);
    gamma_->setObjectName("clipViewerGamma");
    gamma_->setToolTip("Midtone curve (1.0 = linear; above 1.0 brightens shadows and midtones, below 1.0 darkens them).");
    gamma_->setRange(0.2, 3.5);
    gamma_->setDecimals(2);
    gamma_->setSingleStep(0.05);
    gamma_->setValue(1.0);
    gammaRow_ = makeSliderRow(stretchBox, gamma_, gammaSlider_, "clipViewerGammaSlider", 0.20, 2.50, 100.0);
    stretchForm->addRow("Gamma", gammaRow_);
    asinhStretch_ = new QDoubleSpinBox(stretchBox);
    asinhStretch_->setObjectName("clipViewerAsinh");
    asinhStretch_->setToolTip("Colour-preserving Lupton asinh stretch factor (0 = linear; higher values lift faint midtones and shadow detail without blowing out bright highlights).");
    asinhStretch_->setRange(0.0, 1000.0);
    asinhStretch_->setDecimals(1);
    asinhStretch_->setSingleStep(1.0);
    asinhStretch_->setValue(10.0);
    asinhRow_ = makeSliderRow(stretchBox, asinhStretch_, asinhSlider_, "clipViewerAsinhSlider", 0.0, 300.0, 10.0);
    stretchForm->addRow("Asinh stretch", asinhRow_);
    controls->addWidget(stretchBox);

    auto* cropBox = new QGroupBox("Crop for GIF and SER", panel);
    auto* cropForm = new QVBoxLayout(cropBox);
    cropForm->setContentsMargins(8, 8, 8, 8);
    cropForm->setSpacing(5);
    auto* cropRow = new QWidget(cropBox);
    auto* cropLay = new QHBoxLayout(cropRow);
    cropLay->setContentsMargins(0, 0, 0, 0);
    cropLay->setSpacing(6);
    drawCropBtn_ = new QToolButton(cropRow);
    drawCropBtn_->setObjectName("clipViewerDrawCrop");
    drawCropBtn_->setText("Draw crop");
    drawCropBtn_->setCheckable(true);
    drawCropBtn_->setToolTip("Click, then drag a rectangle on the preview. The GIF keeps the rectangle's size on screen at the zoom you draw it. The SER keeps the recording's own pixels.");
    clearCropBtn_ = new QToolButton(cropRow);
    clearCropBtn_->setObjectName("clipViewerClearCrop");
    clearCropBtn_->setText("Clear");
    clearCropBtn_->setEnabled(false);
    clearCropBtn_->setToolTip("Clear the crop and export the whole frame.");
    cropLay->addWidget(drawCropBtn_);
    cropLay->addWidget(clearCropBtn_);
    cropLay->addStretch(1);
    cropForm->addWidget(cropRow);
    cropStatus_ = new QLabel("No crop: the GIF uses the whole frame (up to 800 px wide).", cropBox);
    cropStatus_->setObjectName("clipViewerCropStatus");
    cropStatus_->setWordWrap(true);
    cropStatus_->setStyleSheet("color: #888888; font-size: 11px;");
    cropForm->addWidget(cropStatus_);
    controls->addWidget(cropBox);

    auto* gifBox = new QGroupBox("Animated GIF", panel);
    auto* gifForm = new QFormLayout(gifBox);
    gifForm->setContentsMargins(8, 8, 8, 8);
    gifForm->setSpacing(5);
    gifFps_ = new QSpinBox(gifBox);
    gifFps_->setObjectName("clipViewerGifFps");
    gifFps_->setRange(1, 60);
    gifFps_->setValue(10);
    gifFps_->setSuffix(" fps");
    gifFps_->setToolTip("Playback rate of the exported GIF.");
    gifForm->addRow("GIF frame rate", gifFps_);
    exportBtn_ = new QPushButton("Export GIF…", gifBox);
    exportBtn_->setObjectName("clipViewerExportGif");
    exportBtn_->setToolTip("Export the selected Start frame to End frame range with the current stretch and crop to a new GIF file.");
    gifForm->addRow(exportBtn_);
    auto* gifHint = new QLabel("Exports the selected frame range with the current stretch and crop. The SER recording is never changed.", gifBox);
    gifHint->setWordWrap(true);
    gifHint->setStyleSheet("color: #888888; font-size: 11px;");
    gifForm->addRow(gifHint);
    controls->addWidget(gifBox);

    auto* serBox = new QGroupBox("Unprocessed SER", panel);
    auto* serForm = new QVBoxLayout(serBox);
    serForm->setContentsMargins(8, 8, 8, 8);
    serForm->setSpacing(5);
    serSummary_ = new QLabel(serBox);
    serSummary_->setObjectName("clipViewerSerSummary");
    serSummary_->setWordWrap(true);
    serSummary_->setStyleSheet("color: #888888; font-size: 11px;");
    serForm->addWidget(serSummary_);
    serExportBtn_ = new QPushButton("Export SER…", serBox);
    serExportBtn_->setObjectName("clipViewerExportSer");
    serExportBtn_->setToolTip("Copy the crop of the selected Start frame to End frame range to a new SER file, with the recording's own pixel values and frame times. Black and White levels, Gamma, Asinh and zoom do not change it.");
    serForm->addWidget(serExportBtn_);
    controls->addWidget(serBox);

    auto* aviBox = new QGroupBox("Uncompressed AVI", panel);
    auto* aviForm = new QFormLayout(aviBox);
    aviForm->setContentsMargins(8, 8, 8, 8);
    aviForm->setSpacing(5);
    aviColour_ = new QComboBox(aviBox);
    aviColour_->setObjectName("clipViewerAviColour");
    aviColour_->addItem("Colour", false);
    aviColour_->addItem("Raw mosaic (grey)", true);
    aviColour_->setToolTip("Colour calculates a colour picture from the camera's Bayer mosaic. Raw mosaic keeps the camera's own grid as a grey picture, for programs that read only monochrome AVI.");
    aviForm->addRow("Colour camera", aviColour_);
    aviFormat_ = new QComboBox(aviBox);
    aviFormat_->setObjectName("clipViewerAviFormat");
    aviFormat_->addItem("24-bit (most players)", false);
    aviFormat_->addItem("8-bit grey (smaller)", true);
    aviFormat_->setToolTip("Both hold the same grey values. 24-bit plays in Windows Media Player. 8-bit grey is a third of the size and is what planetary capture programs write; Windows Media Player does not show it.");
    aviForm->addRow("Grey format", aviFormat_);
    aviLevels_ = new QCheckBox("Use Black and White levels", aviBox);
    aviLevels_->setObjectName("clipViewerAviLevels");
    aviLevels_->setToolTip("AVI holds 8 bits. Off: the camera's full range is reduced to 8 bits. On: only the range between Black level and White level is, which keeps more steps in faint detail and clips everything outside.");
    aviForm->addRow(aviLevels_);
    aviSummary_ = new QLabel(aviBox);
    aviSummary_->setObjectName("clipViewerAviSummary");
    aviSummary_->setWordWrap(true);
    aviSummary_->setStyleSheet("color: #888888; font-size: 11px;");
    aviForm->addRow(aviSummary_);
    aviExportBtn_ = new QPushButton("Export AVI…", aviBox);
    aviExportBtn_->setObjectName("clipViewerExportAvi");
    aviExportBtn_->setToolTip("Export the selected Start frame to End frame range at full size, without the crop, Gamma or Asinh, to one AVI file. A CSV beside it lists the time of each frame.");
    aviForm->addRow(aviExportBtn_);
    controls->addWidget(aviBox);
    controls->addStretch(1);
    scroll->setWidget(panel);
    outer->addWidget(scroll);

    connect(fitBtn_, &QToolButton::clicked, this, [this] { if (preview_) preview_->setFitToWindow(); });
    connect(zoom100Btn_, &QToolButton::clicked, this, [this] { if (preview_) preview_->setZoom(1.0); });
    connect(zoom200Btn_, &QToolButton::clicked, this, [this] { if (preview_) preview_->setZoom(2.0); });
    connect(zoom400Btn_, &QToolButton::clicked, this, [this] { if (preview_) preview_->setZoom(4.0); });
    connect(preview_, &PreviewWidget::zoomChanged, this, [this](double zoom, bool fit) {
        updateZoomControls(zoom, fit);
        updateCropStatus();
    });
    connect(preview_, &PreviewWidget::regionSelected, this, &ClipViewerDialog::onRegionSelected);
    connect(playBtn_, &QPushButton::clicked, this, &ClipViewerDialog::playPause);
    connect(prevBtn_, &QToolButton::clicked, this, [this] { stepFrame(-1); });
    connect(nextBtn_, &QToolButton::clicked, this, [this] { stepFrame(1); });
    connect(timeline_, &ClipTimeline::currentChanged, this, [this](int frame) {
        if (!valid_) return;
        if (frame != currentIndex_) showFrame(frame);
    });
    connect(timeline_, &ClipTimeline::rangeChanged, this, [this](int first, int last) {
        rangeFirst_ = first;
        rangeLast_ = last;
        updateRangeControls();
    });
    connect(startSpin_, &QSpinBox::valueChanged, this, [this](int value) {
        if (updatingRange_ || !timeline_ || !valid_) return;
        const int first = std::max(0, value - 1);
        const int last = std::max(rangeLast_, first);
        timeline_->setRange(first, last);
    });
    connect(endSpin_, &QSpinBox::valueChanged, this, [this](int value) {
        if (updatingRange_ || !timeline_ || !valid_) return;
        const int last = std::max(0, value - 1);
        const int first = std::min(rangeFirst_, last);
        timeline_->setRange(first, last);
    });
    connect(setStartBtn_, &QToolButton::clicked, this, [this] {
        if (!timeline_ || !valid_) return;
        timeline_->setRange(currentIndex_, std::max(rangeLast_, currentIndex_));
    });
    connect(setEndBtn_, &QToolButton::clicked, this, [this] {
        if (!timeline_ || !valid_) return;
        timeline_->setRange(std::min(rangeFirst_, currentIndex_), currentIndex_);
    });
    for (QDoubleSpinBox* spin : {blackLevel_, whiteLevel_, gamma_, asinhStretch_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this] {
            if (!updatingTone_) refreshToneImage();
        });
    connect(stretchCurve_, &QComboBox::currentIndexChanged, this, [this] {
        if (updatingTone_) return;
        updateToneControls();
        refreshToneImage();
    });
    connect(autoStretch_, &QCheckBox::toggled, this, [this] {
        if (updatingTone_) return;
        updateToneControls();
        refreshToneImage();
    });
    connect(drawCropBtn_, &QToolButton::toggled, this, [this] { updateDragTools(); });
    connect(clearCropBtn_, &QToolButton::clicked, this, &ClipViewerDialog::clearCrop);
    connect(exportBtn_, &QPushButton::clicked, this, &ClipViewerDialog::chooseGifOutput);
    connect(aviColour_, &QComboBox::currentIndexChanged, this, &ClipViewerDialog::updateAviSummary);
    connect(aviFormat_, &QComboBox::currentIndexChanged, this, &ClipViewerDialog::updateAviSummary);
    connect(aviLevels_, &QCheckBox::toggled, this, &ClipViewerDialog::updateAviSummary);
    for (QDoubleSpinBox* spin : {blackLevel_, whiteLevel_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, &ClipViewerDialog::updateAviSummary);
    connect(aviExportBtn_, &QPushButton::clicked, this, &ClipViewerDialog::chooseAviOutput);
    connect(serExportBtn_, &QPushButton::clicked, this, &ClipViewerDialog::chooseSerOutput);
}

void ClipViewerDialog::setControlsEnabled(bool enabled)
{
    for (QWidget* w : {static_cast<QWidget*>(preview_), static_cast<QWidget*>(timeline_),
             static_cast<QWidget*>(playBtn_), static_cast<QWidget*>(prevBtn_), static_cast<QWidget*>(nextBtn_),
             static_cast<QWidget*>(loopRange_), static_cast<QWidget*>(startSpin_), static_cast<QWidget*>(endSpin_),
             static_cast<QWidget*>(setStartBtn_), static_cast<QWidget*>(setEndBtn_),
             static_cast<QWidget*>(fitBtn_), static_cast<QWidget*>(zoom100Btn_), static_cast<QWidget*>(zoom200Btn_),
             static_cast<QWidget*>(zoom400Btn_), static_cast<QWidget*>(drawCropBtn_), static_cast<QWidget*>(clearCropBtn_),
             static_cast<QWidget*>(autoStretch_), static_cast<QWidget*>(blackLevel_), static_cast<QWidget*>(whiteLevel_),
             static_cast<QWidget*>(blackSlider_), static_cast<QWidget*>(whiteSlider_), static_cast<QWidget*>(stretchCurve_),
             static_cast<QWidget*>(gamma_), static_cast<QWidget*>(asinhStretch_), static_cast<QWidget*>(gammaSlider_),
             static_cast<QWidget*>(asinhSlider_), static_cast<QWidget*>(gifFps_), static_cast<QWidget*>(exportBtn_),
             static_cast<QWidget*>(aviColour_), static_cast<QWidget*>(aviFormat_), static_cast<QWidget*>(aviLevels_), static_cast<QWidget*>(aviExportBtn_),
             static_cast<QWidget*>(serExportBtn_)})
        if (w) w->setEnabled(enabled);
    if (enabled)
    {
        updateToneControls();
        updateCropStatus();
    }
}

bool ClipViewerDialog::openRecording()
{
    const auto fail = [this](const QString& message) {
        errorText_ = message;
        valid_ = false;
        if (preview_)
        {
            preview_->setEmptyText(message);
            preview_->clear();
        }
        if (infoLabel_) infoLabel_->setText("Could not open " + QFileInfo(serPath_).fileName());
        if (statusLabel_) statusLabel_->setText(message);
        setControlsEnabled(false);
        return false;
    };
    if (!QFileInfo(serPath_).isFile()) return fail("The SER recording was not found: " + QDir::toNativeSeparators(serPath_));
    if (QFileInfo(serPath_).suffix().compare(QStringLiteral("ser"), Qt::CaseInsensitive) != 0)
        return fail("The recording viewer opens only SER files.");
    reader_ = std::make_unique<SerReader>();
    std::string readError;
    if (!reader_->open(std::filesystem::path(serPath_.toStdWString()), 30.0, readError))
        return fail(QString::fromStdString(readError));
    frameCount_ = reader_->frameCount();
    if (frameCount_ <= 0) return fail("The SER recording has no frames.");
    frame_.data.resize(reader_->frameBytes());
    if (!readFrame(0)) return fail(QString("Could not read frame 1: %1").arg(errorText_));
    resolveFrameAutoStretchLevels(frame_, autoBlack_, autoWhite_);
    if (!(autoWhite_ > autoBlack_)) { autoBlack_ = 0.0; autoWhite_ = 1.0; }
    sourceFps_ = 10.0;
    if (frameCount_ > 1)
    {
        const double seconds = std::chrono::duration<double>(reader_->frameTime(frameCount_ - 1)
            - reader_->frameTime(0)).count();
        if (std::isfinite(seconds) && seconds > 0.0)
            sourceFps_ = static_cast<double>(frameCount_ - 1) / seconds;
    }
    if (!std::isfinite(sourceFps_) || sourceFps_ <= 0.0) sourceFps_ = 10.0;
    sourceFps_ = std::clamp(sourceFps_, 0.1, 1000.0);
    rangeFirst_ = 0;
    rangeLast_ = frameCount_ - 1;
    currentIndex_ = 0;
    {
        const QSignalBlocker timelineBlock(timeline_);
        const QSignalBlocker startBlock(startSpin_);
        const QSignalBlocker endBlock(endSpin_);
        const QSignalBlocker fpsBlock(gifFps_);
        timeline_->setFrameCount(frameCount_);
        timeline_->setRange(rangeFirst_, rangeLast_);
        timeline_->setCurrent(0);
        startSpin_->setRange(1, frameCount_);
        startSpin_->setValue(1);
        endSpin_->setRange(1, frameCount_);
        endSpin_->setValue(frameCount_);
        gifFps_->setValue(std::clamp(static_cast<int>(std::lround(sourceFps_)), 1, 30));
    }
    updatingTone_ = true;
    autoStretch_->setChecked(true);
    blackLevel_->setValue(autoBlack_);
    whiteLevel_->setValue(autoWhite_);
    stretchCurve_->setCurrentIndex(0);
    gamma_->setValue(1.0);
    asinhStretch_->setValue(10.0);
    updatingTone_ = false;
    valid_ = true;
    auto* aviForm = qobject_cast<QFormLayout*>(aviColour_->parentWidget()->layout());
    aviForm->setRowVisible(aviColour_, isRawBayer(frame_));
    aviForm->setRowVisible(aviLevels_, frame_.format == PixelFormat::Mono16);
    setControlsEnabled(true);
    infoLabel_->setToolTip(QDir::toNativeSeparators(serPath_));
    const QString bayer = frame_.bayer != BayerPattern::None ? " " + QString(bayerPatternName(frame_.bayer)) : QString();
    infoLabel_->setText(QString("<b>%1</b><br>%2 × %3 px · %4 frames · %5%6 · %7 fps")
        .arg(QFileInfo(serPath_).fileName().toHtmlEscaped()).arg(frame_.width).arg(frame_.height)
        .arg(frameCount_).arg(pixelFormatName(frame_.format)).arg(bayer)
        .arg(sourceFps_, 0, 'f', 1));
    statusLabel_->setText("Loaded " + QFileInfo(serPath_).fileName());
    showFrame(0);
    updateRangeControls();
    updateToneControls();
    updateZoomControls(preview_->zoom(), preview_->isFitToWindow());
    updateCropStatus();
    return true;
}

bool ClipViewerDialog::readFrame(int index)
{
    if (!reader_ || index < 0 || index >= frameCount_) return false;
    std::string readError;
    if (!reader_->readFrame(index, frame_, readError))
    {
        errorText_ = QString::fromStdString(readError);
        if (statusLabel_) statusLabel_->setText(errorText_);
        return false;
    }
    frame_.frameIndex = reader_->frameNumber(index);
    frame_.timestampKnown = reader_->hasAbsoluteTime();
    if (frame_.timestampKnown) frame_.timestamp = reader_->frameTime(index);
    return true;
}

bool ClipViewerDialog::showFrame(int index, bool fromPlayback)
{
    if (!valid_) return false;
    const int clamped = std::clamp(index, 0, frameCount_ - 1);
    if (!readFrame(clamped)) return false;
    currentIndex_ = clamped;
    if (timeline_)
    {
        const QSignalBlocker block(timeline_);
        timeline_->setCurrent(clamped);
    }
    updateFrameLabel();
    refreshToneImage();
    if (preview_) preview_->setExportCropBox(exportCrop_ ? std::optional<QRect>(exportCrop_->region) : std::nullopt);
    if (!fromPlayback && playing_)
    {
        const auto next = nextPlaybackIndex();
        const double nextSec = next ? stepDurationSeconds(currentIndex_, *next) : (1.0 / sourceFps_);
        schedulePlaybackWait(playbackPacer_.startWait(std::chrono::steady_clock::now(), nextSec));
        updatePlaybackWarning();
    }
    return true;
}

void ClipViewerDialog::refreshToneImage()
{
    if (!valid_ || !preview_) return;
    const QImage image = toneMapFrameToImage(frame_, currentTone(), {}, {});
    if (image.isNull())
    {
        statusLabel_->setText("This frame could not be rendered.");
        return;
    }
    preview_->setImage(image);
}

VideoToneSettings ClipViewerDialog::currentTone() const
{
    VideoToneSettings tone;
    tone.autoStretch = false;
    tone.stretchCurve = static_cast<StretchCurve>(stretchCurve_->currentData().toInt());
    tone.gamma = gamma_->value();
    tone.asinhStretch = asinhStretch_->value();
    tone.blackLevel = autoStretch_->isChecked() ? autoBlack_ : blackLevel_->value();
    tone.whiteLevel = autoStretch_->isChecked() ? autoWhite_ : whiteLevel_->value();
    tone.regionMaskMode = RegionMaskMode::Off;
    return tone;
}

void ClipViewerDialog::updateFrameLabel()
{
    if (!frameLabel_) return;
    QString text = QString("Frame %1 of %2").arg(currentIndex_ + 1).arg(frameCount_);
    if (frame_.timestampKnown)
    {
        const qint64 millis = std::chrono::duration_cast<std::chrono::milliseconds>(
            frame_.timestamp.time_since_epoch()).count();
        const QDateTime when = QDateTime::fromMSecsSinceEpoch(millis);
        if (when.isValid()) text += " · " + when.toUTC().toString("HH:mm:ss.zzz") + " UTC";
    }
    frameLabel_->setText(text);
}

void ClipViewerDialog::updateRangeControls()
{
    if (!startSpin_ || !endSpin_) return;
    updatingRange_ = true;
    const QSignalBlocker startBlock(startSpin_);
    const QSignalBlocker endBlock(endSpin_);
    startSpin_->setValue(rangeFirst_ + 1);
    endSpin_->setValue(rangeLast_ + 1);
    updatingRange_ = false;
    if (timeline_)
    {
        const QSignalBlocker block(timeline_);
        timeline_->setRange(rangeFirst_, rangeLast_);
    }
    updateCropStatus();
    updateAviSummary();
}

void ClipViewerDialog::updateToneControls()
{
    if (!autoStretch_ || !blackLevel_ || !whiteLevel_) return;
    const bool autoOn = autoStretch_->isChecked();
    if (autoOn)
    {
        updatingTone_ = true;
        blackLevel_->setValue(autoBlack_);
        whiteLevel_->setValue(autoWhite_);
        updatingTone_ = false;
    }
    blackLevel_->setEnabled(valid_ && !autoOn);
    whiteLevel_->setEnabled(valid_ && !autoOn);
    if (blackSlider_) blackSlider_->setEnabled(valid_ && !autoOn);
    if (whiteSlider_) whiteSlider_->setEnabled(valid_ && !autoOn);
    const auto curve = static_cast<StretchCurve>(stretchCurve_->currentData().toInt());
    const bool isAsinh = curve == StretchCurve::Asinh;
    if (gammaRow_) gammaRow_->setVisible(!isAsinh);
    if (asinhRow_) asinhRow_->setVisible(isAsinh);
}

void ClipViewerDialog::updateZoomControls(double zoom, bool fitToWindow)
{
    if (!zoomLabel_) return;
    const int percent = static_cast<int>(std::lround(zoom * 100.0));
    zoomLabel_->setText(fitToWindow ? QString("Zoom: Fit (%1%)").arg(percent) : QString("Zoom: %1%").arg(percent));
    const QSignalBlocker fitBlock(fitBtn_);
    const QSignalBlocker z100Block(zoom100Btn_);
    const QSignalBlocker z200Block(zoom200Btn_);
    const QSignalBlocker z400Block(zoom400Btn_);
    fitBtn_->setChecked(fitToWindow);
    zoom100Btn_->setChecked(!fitToWindow && std::abs(zoom - 1.0) < 0.01);
    zoom200Btn_->setChecked(!fitToWindow && std::abs(zoom - 2.0) < 0.01);
    zoom400Btn_->setChecked(!fitToWindow && std::abs(zoom - 4.0) < 0.01);
    updateCropStatus();
}

void ClipViewerDialog::updateCropStatus()
{
    updateSerSummary();
    if (!cropStatus_ || !clearCropBtn_) return;
    clearCropBtn_->setEnabled(valid_ && exportCrop_.has_value());
    if (!valid_)
    {
        cropStatus_->setText("No recording loaded.");
        return;
    }
    if (!exportCrop_)
    {
        cropStatus_->setText("No crop: the GIF uses the whole frame (up to 800 px wide).");
        return;
    }
    const QRect region = exportCrop_->region;
    const QSize outputSize = exportCrop_->displaySize;
    const double magnification = region.width() > 0 ? outputSize.width() / static_cast<double>(region.width()) : 1.0;
    const int percent = static_cast<int>(std::lround(magnification * 100.0));
    QString text = QString("%1 × %2 px crop → GIF %3 × %4 px, at %5% of the recording's pixels, as drawn.")
        .arg(region.width()).arg(region.height()).arg(outputSize.width()).arg(outputSize.height()).arg(percent);
    if (percent < 100)
        text += " Smaller than the recording, so detail is lost: zoom to 100% and draw the crop again for full resolution.";
    const int viewPercent = static_cast<int>(std::lround(preview_->zoom() * 100.0));
    if (std::abs(viewPercent - percent) > 1)
        text += QString(" The view is now at %1%; draw the crop again to export at that zoom.").arg(viewPercent);
    cropStatus_->setText(text);
}

void ClipViewerDialog::updateDragTools()
{
    if (!preview_) return;
    const bool draw = drawCropBtn_ && drawCropBtn_->isChecked() && valid_;
    preview_->setDragMode(draw ? PreviewWidget::DragMode::Region : PreviewWidget::DragMode::Pan);
    preview_->setDragColour(QColor(PreviewWidget::kExportCropColour));
}

void ClipViewerDialog::onRegionSelected(const QRect& region)
{
    if (!valid_ || !drawCropBtn_ || !drawCropBtn_->isChecked()) return;
    const QRect bounds(QPoint(0, 0), QSize(frame_.width, frame_.height));
    const QRect clamped = region.intersected(bounds);
    if (clamped.width() < 2 || clamped.height() < 2) return;
    const QSize displaySize = preview_->frameRegionScreenSize(clamped);
    if (displaySize.isEmpty() || displaySize.width() < 2 || displaySize.height() < 2) return;
    exportCrop_ = TimelapseExportCrop{clamped, displaySize};
    drawCropBtn_->setChecked(false);
    preview_->setExportCropBox(clamped);
    updateDragTools();
    updateCropStatus();
}

void ClipViewerDialog::clearCrop()
{
    exportCrop_.reset();
    if (preview_) preview_->setExportCropBox(std::nullopt);
    updateCropStatus();
}

std::optional<int> ClipViewerDialog::nextPlaybackIndex() const
{
    if (loopRange_->isChecked())
        return currentIndex_ >= rangeLast_ ? rangeFirst_ : currentIndex_ + 1;
    if (currentIndex_ >= frameCount_ - 1) return std::nullopt;
    return currentIndex_ + 1;
}

double ClipViewerDialog::stepDurationSeconds(int fromIndex, int toIndex) const
{
    const double nominal = 1.0 / sourceFps_;
    if (reader_ && reader_->hasFrameTimes() && toIndex == fromIndex + 1)
    {
        const double dt = std::chrono::duration<double>(
            reader_->frameTime(toIndex) - reader_->frameTime(fromIndex)).count();
        if (std::isfinite(dt) && dt > 0.0 && dt <= std::max(5.0, 4.0 * nominal))
            return dt;
    }
    return nominal;
}

void ClipViewerDialog::schedulePlaybackWait(std::chrono::nanoseconds wait)
{
    const auto clamped = std::max(std::chrono::nanoseconds::zero(), wait);
    const auto roundedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        clamped + std::chrono::microseconds{500}).count();
    const int timeoutMs = static_cast<int>(std::min<long long>(roundedMs, std::numeric_limits<int>::max()));
    playTimer_->start(timeoutMs);
}

void ClipViewerDialog::updatePlaybackWarning()
{
    if (!statusLabel_ || !playbackWarning_) return;
    if (playing_ && playbackPacer_.isSlow())
    {
        const double recorded = playbackPacer_.recordedFps() > 0.0 ? playbackPacer_.recordedFps() : sourceFps_;
        const QString rateKind = reader_ && !reader_->hasFrameTimes() ? QStringLiteral("nominal") : QStringLiteral("recorded");
        playbackWarning_->setText(QString("⚠ Playing at %1 fps (%2 %3 fps) — showing every frame")
            .arg(playbackPacer_.actualFps(), 0, 'f', 1).arg(rateKind).arg(recorded, 0, 'f', 1));
        statusLabel_->hide();
        playbackWarning_->show();
    }
    else
    {
        playbackWarning_->hide();
        playbackWarning_->clear();
        statusLabel_->show();
    }
}

void ClipViewerDialog::playPause()
{
    if (playing_)
    {
        stopPlayback();
        return;
    }
    if (!valid_ || frameCount_ < 2) return;
    if (loopRange_->isChecked())
    {
        if (currentIndex_ < rangeFirst_ || currentIndex_ >= rangeLast_)
            if (!showFrame(rangeFirst_)) return;
    }
    else if (currentIndex_ >= frameCount_ - 1)
    {
        if (!showFrame(0)) return;
    }
    playing_ = true;
    playBtn_->setText("⏸ Pause");
    playbackTimerResolution_ = std::make_unique<FineSleepResolution>();
    const auto next = nextPlaybackIndex();
    const double nextSec = next ? stepDurationSeconds(currentIndex_, *next) : (1.0 / sourceFps_);
    schedulePlaybackWait(playbackPacer_.startWait(std::chrono::steady_clock::now(), nextSec));
    updatePlaybackWarning();
}

void ClipViewerDialog::stopPlayback()
{
    if (!playing_) return;
    playing_ = false;
    if (playTimer_) playTimer_->stop();
    playbackTimerResolution_.reset();
    playbackPacer_.reset();
    if (playBtn_) playBtn_->setText("▶ Play");
    updatePlaybackWarning();
}

void ClipViewerDialog::advancePlayback()
{
    if (!valid_ || !playing_) return;
    const int prev = currentIndex_;
    const auto next = nextPlaybackIndex();
    if (!next)
    {
        stopPlayback();
        return;
    }
    const double stepSec = stepDurationSeconds(prev, *next);
    if (!showFrame(*next, true))
    {
        stopPlayback();
        return;
    }
    const auto afterNext = nextPlaybackIndex();
    const double nextSec = afterNext ? stepDurationSeconds(*next, *afterNext) : (1.0 / sourceFps_);
    const auto wait = playbackPacer_.recordStep(std::chrono::steady_clock::now(), stepSec, nextSec);
    updatePlaybackWarning();
    schedulePlaybackWait(wait);
}

void ClipViewerDialog::stepFrame(int delta)
{
    if (!valid_) return;
    stopPlayback();
    showFrame(currentIndex_ + delta);
}

QString ClipViewerDialog::suggestedGifPath() const
{
    return QDir(QFileInfo(serPath_).absolutePath()).filePath(QFileInfo(serPath_).completeBaseName() + "_clip.gif");
}

void ClipViewerDialog::chooseGifOutput()
{
    if (!valid_ || exporting_) return;
    stopPlayback();
    QString path = QFileDialog::getSaveFileName(this, "Export animated GIF", suggestedGifPath(),
        "Animated GIF (*.gif)");
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".gif"), Qt::CaseInsensitive)) path += ".gif";
    QString error;
    if (!exportGifToPath(path, error))
        statusLabel_->setText("GIF export failed: " + error);
}

bool ClipViewerDialog::exportGifToPath(const QString& outputPath, QString& error)
{
    error.clear();
    if (!valid_ || frameCount_ <= 0)
    {
        error = errorText_.isEmpty() ? QStringLiteral("No readable SER recording.") : errorText_;
        return false;
    }
    if (exporting_)
    {
        error = "A GIF export is already running.";
        return false;
    }
    stopPlayback();
    ClipGifExportOptions options;
    options.startFrame = rangeFirst_;
    options.endFrame = rangeLast_;
    options.fps = gifFps_->value();
    options.tone = currentTone();
    if (exportCrop_)
    {
        options.crop = exportCrop_->region;
        options.outputSize = exportCrop_->displaySize;
    }
    exporting_ = true;
    if (statusLabel_) statusLabel_->setText("Exporting GIF…");
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    ClipGifExportResult result;
    const bool ok = exportSerClipGif(serPath_, outputPath, options, result);
    QApplication::restoreOverrideCursor();
    exporting_ = false;
    if (!ok)
    {
        error = result.error.isEmpty() ? QStringLiteral("GIF export failed.") : result.error;
        if (statusLabel_) statusLabel_->setText("GIF export failed: " + error);
        return false;
    }
    if (statusLabel_)
        statusLabel_->setText(QString("GIF saved: %1 (%2 frames, %3 × %4 px)")
            .arg(QDir::toNativeSeparators(outputPath)).arg(result.frames)
            .arg(result.size.width()).arg(result.size.height()));
    return true;
}

ClipAviExportOptions ClipViewerDialog::aviOptions() const
{
    ClipAviExportOptions options;
    options.startFrame = rangeFirst_;
    options.endFrame = rangeLast_;
    options.rawMosaic = aviColour_->currentData().toBool();
    options.compactGrey = aviFormat_->currentData().toBool();
    if (aviLevels_->isChecked())
    {
        options.blackLevel = blackLevel_->value();
        options.whiteLevel = whiteLevel_->value();
    }
    return options;
}

void ClipViewerDialog::updateAviSummary()
{
    if (!valid_ || !reader_) return;
    ClipAviPlan plan;
    QString error;
    const bool usable = planClipAvi(*reader_, frame_, aviOptions(), plan, error);
    aviExportBtn_->setEnabled(usable);
    aviFormat_->setEnabled(plan.pixels != AviWriter::Pixels::Rgb888);
    aviSummary_->setText(usable
        ? QString("Pixels: %1. %2 frames at %3 fps, about %4 MB. A CSV beside the AVI lists each frame's time.")
              .arg(plan.conversion).arg(plan.frames()).arg(plan.framesPerSecond, 0, 'f', 3)
              .arg(plan.bytes / 1e6, 0, 'f', plan.bytes < 10'000'000 ? 1 : 0)
        : error);
}

void ClipViewerDialog::chooseAviOutput()
{
    if (!valid_ || exporting_) return;
    stopPlayback();
    const QFileInfo source(serPath_);
    QString path = QFileDialog::getSaveFileName(this, "Export uncompressed AVI",
        source.dir().filePath(source.completeBaseName() + "_export.avi"), "Uncompressed AVI (*.avi)");
    if (path.isEmpty()) return;
    // The Save dialog asked only about the name it returned.
    const bool completed = !path.endsWith(QStringLiteral(".avi"), Qt::CaseInsensitive);
    if (completed) path += ".avi";
    QStringList existing;
    if (completed && QFileInfo::exists(path)) existing << QFileInfo(path).fileName();
    const QString times = clipAviTimesPath(path);
    if (QFileInfo::exists(times)) existing << QFileInfo(times).fileName();
    if (!existing.isEmpty()
        && QMessageBox::question(this, "Export uncompressed AVI",
               "Replace the existing " + existing.join(" and ") + "?") != QMessageBox::Yes)
        return;
    QString error;
    if (!exportAviToPath(path, error)) statusLabel_->setText("AVI export: " + error);
}

bool ClipViewerDialog::exportAviToPath(const QString& outputPath, QString& error)
{
    error.clear();
    if (!valid_ || exporting_)
    {
        error = valid_ ? QStringLiteral("An export is already running.") : errorText_;
        return false;
    }
    stopPlayback();
    const ClipAviExportOptions options = aviOptions();
    ClipAviExportResult result;
    runExport("AVI", [&, ser = serPath_](const auto& progress, const std::atomic<bool>& cancel) {
        (void)exportSerClipAvi(ser, outputPath, options, result, progress, &cancel);
    });
    if (!result.ok)
    {
        error = result.error;
        statusLabel_->setText("AVI export: " + error);
        return false;
    }
    statusLabel_->setText(QString("AVI saved: %1 (%2 frames; pixels: %3). Frame times: %4%5")
        .arg(QDir::toNativeSeparators(result.aviPath)).arg(result.plan.frames()).arg(result.plan.conversion)
        .arg(QFileInfo(result.timesPath).fileName())
        .arg(result.gaps > 0 ? QString(". %1 gaps in time are marked there.").arg(result.gaps) : QString()));
    return true;
}

void ClipViewerDialog::runExport(const QString& kind,
    const std::function<void(const std::function<void(int, int)>& progress, const std::atomic<bool>& cancel)>& write)
{
    exporting_ = true;
    const QString title = QString("Exporting %1…").arg(kind);
    statusLabel_->setText(title);

    // The worker has its own reader; it shares only these two with the window.
    std::atomic<bool> cancel{false};
    std::atomic<int> done{0};
    QProgressDialog progress(title, "Cancel", 0, rangeLast_ - rangeFirst_ + 1, this);
    progress.setObjectName("clipViewerExportProgress");
    progress.setWindowTitle(QString("Export %1").arg(kind));
    progress.setWindowModality(Qt::WindowModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(0);
    connect(&progress, &QProgressDialog::canceled, this, [&cancel] { cancel = true; });
    connect(&progress, &QDialog::rejected, this, [&cancel] { cancel = true; });
    QTimer poll;
    connect(&poll, &QTimer::timeout, this, [&] {
        if (!cancel) progress.setValue(done);
    });
    poll.start(100);
    progress.show(); // From the start, so that Escape cancels the export.
    QEventLoop loop;
    {
        const std::jthread worker([&] {
            write([&done](int frames, int) { done = frames; }, cancel);
            QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
        });
        loop.exec();
    }
    poll.stop();
    exporting_ = false;
}

ClipSerExportOptions ClipViewerDialog::serOptions() const
{
    ClipSerExportOptions options;
    options.startFrame = rangeFirst_;
    options.endFrame = rangeLast_;
    if (exportCrop_) options.crop = exportCrop_->region;
    return options;
}

void ClipViewerDialog::updateSerSummary()
{
    if (!valid_ || !serSummary_) return;
    const QRect area = clipSerArea(frame_, serOptions().crop);
    const int frames = rangeLast_ - rangeFirst_ + 1;
    const auto bytes = static_cast<double>(clipSerBytes(frame_, area, frames));
    serSummary_->setText(QString("%1 × %2 px%3, %4 frames, about %5 MB. Same pixel values and frame times as the recording.%6")
        .arg(area.width()).arg(area.height()).arg(exportCrop_ ? QString(" from (%1, %2)").arg(area.x()).arg(area.y()) : QString())
        .arg(frames).arg(bytes / 1e6, 0, 'f', bytes < 1e7 ? 1 : 0)
        .arg(exportCrop_ && area != exportCrop_->region ? " Grown to whole 2 × 2 colour cells of the camera." : ""));
}

void ClipViewerDialog::chooseSerOutput()
{
    if (!valid_ || exporting_) return;
    stopPlayback();
    const QFileInfo source(serPath_);
    QString path = QFileDialog::getSaveFileName(this, "Export unprocessed SER",
        source.dir().filePath(source.completeBaseName() + "_part.ser"), "SER recording (*.ser)");
    if (path.isEmpty()) return;
    // The Save dialog asked only about the name it returned.
    if (!path.endsWith(QStringLiteral(".ser"), Qt::CaseInsensitive))
    {
        path += ".ser";
        if (QFileInfo::exists(path)
            && QMessageBox::question(this, "Export unprocessed SER",
                   "Replace the existing " + QFileInfo(path).fileName() + "?") != QMessageBox::Yes)
            return;
    }
    QString error;
    if (!exportSerToPath(path, error)) statusLabel_->setText("SER export: " + error);
}

bool ClipViewerDialog::exportSerToPath(const QString& outputPath, QString& error)
{
    error.clear();
    if (!valid_ || exporting_)
    {
        error = valid_ ? QStringLiteral("An export is already running.") : errorText_;
        return false;
    }
    stopPlayback();
    const ClipSerExportOptions options = serOptions();
    ClipSerExportResult result;
    runExport("SER", [&, ser = serPath_](const auto& progress, const std::atomic<bool>& cancel) {
        (void)exportSerClipSer(ser, outputPath, options, result, progress, &cancel);
    });
    if (!result.ok)
    {
        error = result.error;
        statusLabel_->setText("SER export: " + error);
        return false;
    }
    statusLabel_->setText(QString("SER saved: %1 (%2 frames, %3 × %4 px).%5")
        .arg(QDir::toNativeSeparators(result.path)).arg(result.frames).arg(result.area.width()).arg(result.area.height())
        .arg(result.nominalTimes ? " The recording has no frame times, so those of the copy are counted at 30 fps." : ""));
    return true;
}
