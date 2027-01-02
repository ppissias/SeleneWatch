// Feature-73. The window owns the selection in source pixels and reads one
// immutable frame per measurement. Neither worker can change camera settings. The Focus tabs
// are in mainwindow_focus.cpp and mainwindow_focus_meter.cpp.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"
#include "ui/detection_panel.h"
#include "recording/metadata_text.h"
#include "settings/watch_settings.h"

#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtWidgets/QDialog>
#include <QtWidgets/QFrame>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

void MainWindow::setupMeasure()
{
    measureWindow_ = new QDialog(this, Qt::Window);
    measureWindow_->setObjectName("measureWindow");
    measureWindow_->setWindowTitle("Measure");
    auto* scroll = new QScrollArea(measureWindow_);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    measurePanel_ = new MeasurePanel;
    measurePanel_->setContentsMargins(8, 8, 8, 8);
    scroll->setWidget(measurePanel_);
    auto* windowLayout = new QVBoxLayout(measureWindow_);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    windowLayout->addWidget(scroll);
    measureWindow_->resize(480, 530);
    if (const QByteArray geometry = QSettings().value("measure/geometry").toByteArray(); !geometry.isEmpty())
        measureWindow_->restoreGeometry(geometry);
    connect(measureWindow_, &QDialog::finished, this, [this] {
        QSettings().setValue("measure/geometry", measureWindow_->saveGeometry());
        measureButton_->setChecked(false);
        if (drawingArea_ || drawingLimbBox_) chooseDrawing(Drawing::None);
        updateMeasure();
    });
    measureTimer_ = new QTimer(this);
    measureTimer_->setInterval(250);
    connect(measureTimer_, &QTimer::timeout, this, &MainWindow::refreshAreaHistogram);
    connect(measureButton_, &QToolButton::toggled, this, [this](bool on) {
        if (on)
        {
            measureWindow_->show();
            measureWindow_->raise();
            measureWindow_->activateWindow();
            updateMeasure();
        }
        else if (measureWindow_->isVisible()) measureWindow_->close();
    });
    connect(measurePanel_, &MeasurePanel::tabChanged, this, [this] {
        if (drawingArea_ || drawingLimbBox_) chooseDrawing(Drawing::None);
        updateMeasure();
    });
    connect(measurePanel_, &MeasurePanel::drawToggled, this, [this](bool on) {
        chooseDrawing(on ? Drawing::Area : Drawing::None);
    });
    connect(measurePanel_, &MeasurePanel::clearRequested, this, [this] { setMeasureShape({}); });
    if (const auto saved = savedLimbBox()) limbBox_ = saved;
    connect(measurePanel_, &MeasurePanel::drawLimbBoxToggled, this, [this](bool on) {
        if (on)
        {
            drawingLimbBox_ = true;
            chooseDrawing(Drawing::LimbBox);
            updateFlashWidth();
            showMessage("Drag a box on the preview across a clean stretch of the lit lunar edge against dark sky.", 6000);
        }
        else if (drawingLimbBox_) chooseDrawing(Drawing::None);
    });
    connect(measurePanel_, &MeasurePanel::clearLimbBoxRequested, this, [this] {
        limbBox_.reset();
        saveLimbBox(std::nullopt);
        if (drawingLimbBox_) chooseDrawing(Drawing::None);
        limbPlaces_.clear();
        updateLimbMarks();
        updateFlashWidth();
    });
    // A previous estimate is available, but only an explicit choice activates it.
    measurePanel_->setSeeingArcsec(QSettings().value("autotune/seeing", 2.5).toDouble());
    connect(measurePanel_, &MeasurePanel::pointWidthModeChanged, this, [this](MeasurePanel::PointWidthMode mode) {
        pointWidthMode_ = mode;
        updateFlashWidth();
    });
    connect(measurePanel_, &MeasurePanel::seeingChanged, this, [this](double arcsec) {
        QSettings().setValue("autotune/seeing", arcsec);
        if (seeingWidthPixels(arcsec, resolvedObservingSite().arcsecPerPixel()))
            pointWidthMode_ = MeasurePanel::PointWidthMode::Seeing;
        updateFlashWidth();
    });
    connect(measurePanel_, &MeasurePanel::configureOpticsRequested, this, &MainWindow::onSiteAndInstrument);
    connect(measurePanel_, &MeasurePanel::measureLimbRequested, this, &MainWindow::startLimbMeasurement);
    setupLensFocus();
    updateMeasure();
}

void MainWindow::setMeasureShape(MaskShape shape)
{
    if (drawingArea_) chooseDrawing(Drawing::None);
    measureArea_.reset();
    measureShape_.clear();
    readyGround_.reset();
    if (!shape.empty() && latestFrame_)
    {
        auto area = std::make_shared<TuneArea>();
        area->width = latestFrame_->width;
        area->height = latestFrame_->height;
        area->inside.resize(static_cast<size_t>(area->width) * area->height);
        DetectionMask({shape}).fill(area->width, area->height, area->inside.data());
        if (std::ranges::find(area->inside, uint8_t{1}) == area->inside.end())
            showMessage("The selection contains no pixels. Draw a larger area.", 4000);
        else
        {
            measureShape_ = std::move(shape);
            measureArea_ = std::move(area);
        }
    }
    updateMeasure();
}

void MainWindow::resetMeasurements()
{
    if (!measurePanel_) return;
    resetLimbMeasurement();
    setMeasureShape({});
    readyNoise_.reset();
}

void MainWindow::resetLimbMeasurement()
{
    ++limbGeneration_;
    limbRun_.reset();
    measuredWidth_.reset();
    measuredLimbAt_.clear();
    limbPlaces_.clear();
    limbResult_.clear();
    if (pointWidthMode_ == MeasurePanel::PointWidthMode::Limb)
        pointWidthMode_ = MeasurePanel::PointWidthMode::Off;
    if (drawingLimbBox_) chooseDrawing(Drawing::None);
    updateLimbMarks();
}

void MainWindow::updateMeasure()
{
    if (!measurePanel_) return;
    const bool live = latestFrame_ && !lunarAtlasImage_ && tlViewMode_ == TimelapseViewMode::Live;
    const bool areaVisible = live && measureWindow_->isVisible() && measurePanel_->tab() == MeasurePanel::Tab::Area;
    if (!live && (drawingArea_ || drawingLimbBox_)) chooseDrawing(Drawing::None);
    measurePanel_->setAvailable(live, measureArea_ != nullptr);
    QPolygon outline;
    if (areaVisible)
        for (const auto& p : measureShape_) outline << QPoint(p.x, p.y);
    ui_->previewWidget->setMeasureArea(std::move(outline));
    histogramSelection_.reset();
    histogramFrame_.reset();
    measurePanel_->showArea({}, {});
    if (areaVisible && measureArea_)
    {
        measureTimer_->start();
        refreshAreaHistogram();
    }
    else measureTimer_->stop();
    updateLimbMarks();
    updateFlashWidth();
    updateLensFocus();
}

void MainWindow::refreshAreaHistogram()
{
    using namespace std::chrono_literals;
    if (histogramJob_.valid())
    {
        if (histogramJob_.wait_for(0s) != std::future_status::ready) return;
        const auto result = histogramJob_.get();
        if (histogramSelection_ && histogramSelection_ == measureArea_)
        {
            measurePanel_->showArea(result, histogramAim_);
            if (result) readyGround_ = ReadyGround{result->median, result->high, cameraTuning()};
        }
    }
    if (!measureArea_ || !latestFrame_ || !measureTimer_->isActive()) return;
    if (histogramFrame_.lock() == latestFrame_) return;
    histogramFrame_ = latestFrame_;
    histogramSelection_ = measureArea_;
    histogramAim_.reset();
    if (workspace_ != Workspace::TimeLapse && workspace_ != Workspace::LunarAtlas)
        histogramAim_ = tuneAim(tuneWorkflow(target(), detectionPanel_->settings()));
    const double high = histogramAim_ ? histogramAim_->high : 0;
    histogramJob_ = std::async(std::launch::async, [frame = latestFrame_, area = measureArea_, high] {
        return areaHistogram(*frame, *area, high, 256);
    });
}

void MainWindow::updateFlashWidth()
{
    if (!measurePanel_) return;
    const ResolvedSite resolved = resolvedObservingSite();
    const ObservingSite& site = resolved.site;
    const bool pixelFromCamera = resolved.pixelFromCamera;
    const auto scale = resolved.arcsecPerPixel();
    const double pixelUm = site.pixelSizeUm;

    const bool monoStream = !latestFrame_
        || ((latestFrame_->format == PixelFormat::Mono8 || latestFrame_->format == PixelFormat::Mono16)
            && latestFrame_->bayer == BayerPattern::None);
    const double seeing = measurePanel_->seeingArcsec();
    const auto seeingPx = seeingWidthPixels(seeing, scale);

    // Keep the active mode consistent with what is currently available.
    if (pointWidthMode_ == MeasurePanel::PointWidthMode::Seeing && !seeingPx)
        pointWidthMode_ = MeasurePanel::PointWidthMode::Off;
    if (pointWidthMode_ == MeasurePanel::PointWidthMode::Limb && !monoStream)
        pointWidthMode_ = MeasurePanel::PointWidthMode::Off;

    const PointWidth active = currentPointWidth();
    detectionPanel_->setPointWidth(active.fwhmPixels);
    session_->setPointWidth(active);

    MeasurePanel::SharpnessState state;
    state.mode = pointWidthMode_;
    state.hasImageScale = scale.has_value();
    state.monoStream = monoStream;
    state.limbAvailable = session_->isRunning() && !lunarAtlasImage_ && latestFrame_ && monoStream && tlViewMode_ == TimelapseViewMode::Live;
    state.limbMeasuring = limbRun_.has_value();
    state.limbResult = limbResult_;
    state.limbBox = limbBox_;
    if (limbBox_ && latestFrame_)
        state.limbBoxWarning = limbBoxProblem(*limbBox_, QSize(latestFrame_->width, latestFrame_->height));
    state.drawingLimbBox = drawingLimbBox_;

    if (scale)
    {
        state.opticsSummary = QString("Optics: %1 mm · %2 µm%3 → %4″/px")
            .arg(site.focalLengthMm, 0, 'f', 0).arg(pixelUm, 0, 'f', 2)
            .arg(pixelFromCamera ? " (from camera)" : "").arg(*scale, 0, 'f', 2);
    }
    else if (site.focalLengthMm > 0)
        state.opticsSummary = QString("Optics: %1 mm · pixel size not set — image scale unknown").arg(site.focalLengthMm, 0, 'f', 0);
    else if (pixelUm > 0)
        state.opticsSummary = QString("Optics: Focal length not set · %1 µm%2 — image scale unknown")
            .arg(pixelUm, 0, 'f', 2).arg(pixelFromCamera ? " (from camera)" : "");
    else
        state.opticsSummary = "Optics: Focal length and pixel size not set — image scale unknown";

    state.seeingPixelsText = seeingPx
        ? QString("→ %1 px FWHM").arg(*seeingPx, 0, 'f', 1)
        : QString("(needs focal length and pixel size)");

    if (pointWidthMode_ == MeasurePanel::PointWidthMode::Off)
        state.activeSummary = "Active for nightly report: Off (using fallback limits).";
    else if (pointWidthMode_ == MeasurePanel::PointWidthMode::Limb)
    {
        if (measuredWidth_)
        {
            const QString atText = measuredLimbAt_.isEmpty() ? QString() : QString(" at %1 UTC").arg(measuredLimbAt_);
            const QString arcsecText = scale
                ? QString("; about %1″ at %2″/px").arg(measuredWidth_->fwhmPixels * *scale, 0, 'f', 1).arg(*scale, 0, 'f', 2)
                : QString();
            state.activeSummary = QString("Active for nightly report: %1 px FWHM (measured on %4%2%3) — sharpness check ON.")
                .arg(measuredWidth_->fwhmPixels, 0, 'f', 1).arg(atText, arcsecText, QString::fromStdString(measuredWidth_->source));
        }
        else
            state.activeSummary = "Active for nightly report: Not measured yet — click Measure on the limb above "
                "(using fallback limits until measured).";
    }
    else if (seeingPx)
    {
        state.activeSummary = QString("Active for nightly report: %1 px FWHM (estimated from %2″ seeing at %3″/px%4) — "
            "sharpness check ON.").arg(*seeingPx, 0, 'f', 1).arg(seeing, 0, 'f', 1).arg(*scale, 0, 'f', 2)
            .arg(pixelFromCamera ? ", camera pixel size" : "");
        if (!monoStream) state.activeSummary += " Note: sharpness check runs on mono streams only.";
    }

    if (active.known())
    {
        const int footprint = faintFlashFootprintPixels(active.fwhmPixels);
        const DetectionSettings det = detectionPanel_->settings();
        if (det.minPixels > footprint && !det.enhancedFlashes)
        {
            state.minPatchWarning = true;
            state.minPatchAdvice = QString("At %1 px FWHM, a flash at 1.5 × K covers about %2 px. Minimum patch "
                "(%3 px) may miss faint flashes. Try a smaller patch and check with a marked test flash.")
                .arg(active.fwhmPixels, 0, 'f', 1).arg(footprint).arg(det.minPixels);
        }
        else if (det.minPixels > footprint && det.enhancedFlashes)
        {
            state.minPatchAdvice = QString("At %1 px FWHM, a faint flash (~1.5 × K) covers about %2 px. Current Minimum "
                "patch is %3 px, with Enhanced flash detection on to catch smaller spots.")
                .arg(active.fwhmPixels, 0, 'f', 1).arg(footprint).arg(det.minPixels);
        }
        else
        {
            state.minPatchAdvice = QString("At %1 px FWHM, a faint flash (~1.5 × K) covers about %2 px. Your current "
                "Minimum patch (%3 px) fits.")
                .arg(active.fwhmPixels, 0, 'f', 1).arg(footprint).arg(det.minPixels);
        }
    }
    measurePanel_->setSharpnessState(state);
}

PointWidth MainWindow::currentPointWidth() const
{
    if (!measurePanel_ || pointWidthMode_ == MeasurePanel::PointWidthMode::Off) return {};
    if (pointWidthMode_ == MeasurePanel::PointWidthMode::Limb)
        return measuredWidth_.value_or(PointWidth{});
    const auto scale = resolvedObservingSite().arcsecPerPixel();
    const auto widthPx = seeingWidthPixels(measurePanel_->seeingArcsec(), scale);
    if (!widthPx) return {};
    return {*widthPx, "typed", QString("%1 arcsec seeing at %2 arcsec per pixel").arg(measurePanel_->seeingArcsec(), 0, 'f', 1)
        .arg(*scale, 0, 'f', 2).toStdString()};
}

void MainWindow::updateLimbMarks()
{
    if (meter_.active && measurePanel_->tab() == MeasurePanel::Tab::Telescope)
    {
        ui_->previewWidget->setLimbMarks({}, meter_.readings.view().places);
        return;
    }
    const bool shown = measureWindow_ && measureWindow_->isVisible() && measurePanel_->tab() == MeasurePanel::Tab::Seeing
        && tlViewMode_ == TimelapseViewMode::Live && !lunarAtlasImage_;
    ui_->previewWidget->setLimbMarks(shown ? limbBox_ : std::nullopt, shown ? limbPlaces_ : std::vector<QPointF>{});
}

// The reason most frames gave.
static QString commonest(const QStringList& problems)
{
    QString reason;
    qsizetype most = 0;
    for (const QString& problem : problems)
        if (const qsizetype n = problems.count(problem); n > most) { most = n; reason = problem; }
    return reason;
}

void MainWindow::startLimbMeasurement()
{
    if (limbRun_ || !session_->isRunning() || !latestFrame_) return;
    if ((latestFrame_->format != PixelFormat::Mono8 && latestFrame_->format != PixelFormat::Mono16)
        || latestFrame_->bayer != BayerPattern::None)
    {
        limbResult_ = "Limb measurement requires a mono camera (raw colour frames are not supported).";
        updateFlashWidth();
        return;
    }
    if (limbBox_)
    {
        if (const QString issue = limbBoxProblem(*limbBox_, QSize(latestFrame_->width, latestFrame_->height)); !issue.isEmpty())
        {
            limbResult_ = issue;
            updateFlashWidth();
            return;
        }
    }
    if (drawingLimbBox_) chooseDrawing(Drawing::None);
    // Keep any earlier valid width active while measuring so a failed attempt
    // does not silently turn sharpness checking Off.
    limbRun_.emplace();
    limbRun_->started = std::chrono::steady_clock::now();
    limbRun_->box = limbBox_;
    limbPlaces_.clear();
    updateLimbMarks();
    limbResult_ = limbBox_ ? "Measuring the limb in the box on the live image…" : "Measuring the limb on the live image…";
    updateFlashWidth();
    stepLimbMeasurement(++limbGeneration_);
}

void MainWindow::stepLimbMeasurement(uint64_t generation)
{
    using namespace std::chrono_literals;
    if (!limbRun_ || generation != limbGeneration_) return;
    LimbRun& run = *limbRun_;
    if (run.job.valid())
    {
        if (run.job.wait_for(0s) != std::future_status::ready)
        {
            QTimer::singleShot(50, this, [this, generation] { stepLimbMeasurement(generation); });
            return;
        }
        const FrameWidth width = run.job.get();
        ++run.frames;
        if (width.fwhmPixels)
        {
            run.widths.push_back(*width.fwhmPixels);
            run.edges += width.used;
            limbPlaces_ = width.places;
            updateLimbMarks();
        }
        else run.problems << width.problem;
    }
    // The sunlit limb gives a width at once or not at all: then try the earthlit one.
    if (!run.earthlit && run.widths.empty() && run.frames >= 10)
    {
        run.earthlit = true;
        run.brightProblem = commonest(run.problems);
        run.frames = 0;
        run.problems.clear();
        run.started = std::chrono::steady_clock::now();
        limbResult_ = "The bright edge of the Moon gives no width. Measuring the earthlit edge on the live image…";
        updateFlashWidth();
    }
    // About 30 frames with a width, or 60 tried, or 30 s. Of the earthlit limb 10 widths, or 20 tried.
    const size_t wanted = run.earthlit ? 10 : 30;
    if (run.widths.size() >= wanted || run.frames >= static_cast<int>(2 * wanted)
        || std::chrono::steady_clock::now() - run.started > 30s || !session_->isRunning())
        return finishLimbMeasurement();
    if (latestFrame_ && run.lastFrame != latestFrame_->frameIndex)
    {
        run.lastFrame = latestFrame_->frameIndex;
        const QRect box = run.box.value_or(QRect());
        if (!run.earthlit)
            run.job = std::async(std::launch::async, [frame = latestFrame_, box] { return measureLimbWidth(*frame, box); });
        else
        {
            // Large frames: fewer at once, so that they stay below about 256 MiB.
            constexpr size_t kMostBytes = size_t{256} * 1024 * 1024;
            const size_t size = std::clamp<size_t>(kMostBytes / std::max<size_t>(latestFrame_->data.size(), 1), 3, kEarthlitFrames);
            run.group.push_back(latestFrame_);
            if (run.group.size() >= size)
                run.job = std::async(std::launch::async,
                    [frames = std::exchange(run.group, {}), box] { return measureEarthlitLimbWidth(frames, box); });
        }
    }
    QTimer::singleShot(50, this, [this, generation] { stepLimbMeasurement(generation); });
}

void MainWindow::finishLimbMeasurement()
{
    const LimbRun run = std::move(*limbRun_);
    limbRun_.reset();
    // An edge that only a few of the groups found is likely something else.
    const bool enoughGroups = !run.earthlit || 2 * static_cast<int>(run.widths.size()) >= run.frames;
    const auto summary = enoughGroups ? summarizeWidths(run.widths) : std::nullopt;
    const QString at = QDateTime::currentDateTimeUtc().toString("HH:mm");
    // Where it measured: the observer's box, or the whole frame.
    const QString where = run.box ? QString("in the box %1 × %2 at (%3, %4)").arg(run.box->width()).arg(run.box->height())
        .arg(run.box->x()).arg(run.box->y()) : QString("on the whole frame");
    const QString region = run.box ? QString("%1,%2,%3,%4").arg(run.box->x()).arg(run.box->y()).arg(run.box->width())
        .arg(run.box->height()) : QString("frame");
    // Feature-79, for information: the width in arcseconds, when the image
    // scale is known (Settings → Site and instrument, or the camera's pixel).
    const auto resolved = resolvedObservingSite();
    const auto scale = resolved.arcsecPerPixel();
    if (summary)
    {
        const int edges = run.edges / static_cast<int>(run.widths.size());
        const QString seeing = scale
            ? QString(" That is about %1″ of seeing (median %2″) at %3″ per pixel.").arg(summary->lowerQuartile * *scale, 0, 'f', 1)
                  .arg(summary->median * *scale, 0, 'f', 1).arg(*scale, 0, 'f', 2)
                  .replace("per pixel.", resolved.pixelFromCamera ? "per pixel, with the pixel size the camera reports." : "per pixel.")
            : QString();
        measuredLimbAt_ = at;
        measuredWidth_ = PointWidth{summary->lowerQuartile, run.earthlit ? "earthlit limb" : "limb",
            QString("%8 at %1 UTC %6, lower quartile of %2 frames, median %3 px, upper quartile %4 px, %5 stretches of "
                    "limb per frame%7").arg(at).arg(summary->frames).arg(summary->median, 0, 'f', 2)
                .arg(summary->upperQuartile, 0, 'f', 2).arg(edges).arg(where)
                .arg(scale ? QString(", about %1 arcsec at %2 arcsec per pixel").arg(summary->lowerQuartile * *scale, 0, 'f', 1)
                                 .arg(*scale, 0, 'f', 2) : QString(),
                    run.earthlit ? "earthlit limb (at most this wide)" : "limb").toStdString()};
        pointWidthMode_ = MeasurePanel::PointWidthMode::Limb;
        limbResult_ = QString(run.earthlit
                ? "Measured on the earthlit limb at %1 UTC, %5: a point of light is at most %2 px wide (the sharper quarter of %3 "
                  "groups of frames, median %4 px).%6 Green circles mark the edge that was used."
                : "Measured on the limb at %1 UTC, %5: a point of light is %2 px wide (the sharper quarter of %3 "
                  "frames, median %4 px).%6 Green circles mark accepted edges.")
            .arg(at).arg(summary->lowerQuartile, 0, 'f', 1).arg(summary->frames).arg(summary->median, 0, 'f', 1)
            .arg(where, seeing);
        session_->logAutoTune(QString("%1 point_width source=%10 fwhm_px=%2 median_px=%3 upper_quartile_px=%4 frames=%5 "
                                      "tried=%6 stretches_per_frame=%7 region=%8%9\n").arg(utcText(std::chrono::system_clock::now()))
            .arg(summary->lowerQuartile, 0, 'f', 2).arg(summary->median, 0, 'f', 2).arg(summary->upperQuartile, 0, 'f', 2)
            .arg(summary->frames).arg(run.frames).arg(edges).arg(region)
            .arg(scale ? QString(" fwhm_arcsec=%1 arcsec_per_px=%2").arg(summary->lowerQuartile * *scale, 0, 'f', 2)
                             .arg(*scale, 0, 'f', 3) : QString(), run.earthlit ? "earthlit_limb" : "limb"));
    }
    else
    {
        QString reason = run.frames == 0 ? "no frames arrived" : commonest(run.problems);
        if (run.earthlit) reason = QString("The bright edge: %1 The earthlit edge: %2").arg(run.brightProblem, reason);
        limbResult_ = QString("Not measured %5 (%1 of %2 %6 gave a width; %3 are needed). %4")
            .arg(run.widths.size()).arg(run.frames)
            .arg(enoughGroups ? kMinWidthFrames : std::max(kMinWidthFrames, (run.frames + 1) / 2))
            .arg(reason, where, run.earthlit ? "groups of frames" : "frames");
        if (currentPointWidth().known()) limbResult_ += " Keeping the previous point width.";
    }
    showMessage(limbResult_, 8000);
    updateFlashWidth();
}
