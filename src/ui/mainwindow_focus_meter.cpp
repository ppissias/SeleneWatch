// Feature-149. Only the window knows about the current preview, the other tools and
// the worker. A slow search owns its one frame and can outlive the window.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"
#include "ui/focus_meter_tab.h"
#include "ui/occultation_dialog.h"
#include "ui/occultation_watch.h"

#include <QtCore/QThreadPool>
#include <QtCore/QTimer>
#include <QtWidgets/QDialog>

using namespace std::chrono_literals;

void MainWindow::setupFocusMeter()
{
    meter_.timer = new QTimer(this);
    meter_.timer->setInterval(100); // Also age the graph when the source stops delivering.
    connect(meter_.timer, &QTimer::timeout, this, &MainWindow::updateLensFocus);
    auto* tab = measurePanel_->meterTab();
    connect(tab, &FocusMeterTab::edgeRequested, this, [this] {
        if (!meter_.active || !meterProblem().isEmpty()) return;
        meter_.stale = true;
        meter_.readings.edge(std::chrono::steady_clock::now());
        showFocusMeter();
    });
    connect(tab, &FocusMeterTab::restartRequested, this, [this] {
        if (!meter_.active || !meterProblem().isEmpty()) return;
        meter_.stale = true;
        meter_.readings.start({latestFrame_->width, latestFrame_->height}, meter_.readings.view().colour);
        showFocusMeter();
    });
}

QString MainWindow::meterProblem() const
{
    if (!session_->isRunning() || !latestFrame_) return "Start Preview first.";
    if (session_->sourceFinished()) return "The recording has ended. Start it again.";
    if (session_->mode() != Session::Mode::Preview || session_->modeChangePending()) return "The focus meter is available in Preview.";
    if (tlViewMode_ != TimelapseViewMode::Live || lunarAtlasImage_) return "Return to the live picture first.";
    if (plateSolve_ || mountDialog_) return "Finish the star-field setup first.";
    if (planetExposure_) return "Close the planet exposure helper first.";
    if (occultation_->locked() || (occultationDialog_ && occultationDialog_->isVisible())) return "Close the window of the occultation first.";
    return {};
}

void MainWindow::meterFrame(bool settling, bool newLayout)
{
    meter_.settling = settling;
    if (!meter_.active) return;
    if (newLayout && meterProblem().isEmpty())
    {
        meter_.active = false; // Start again from this frame with the new size and colour.
        updateLensFocus();
    }
    else if (settling)
    {
        // Even a single settling frame between two timer ticks matters.
        meter_.stale = true;
        meter_.readings.settling(true, std::chrono::steady_clock::now());
    }
}

void MainWindow::showFocusMeter()
{
    measurePanel_->meterTab()->showMeter(meter_.readings.view(), std::chrono::steady_clock::now(), {});
    updateLimbMarks();
    showStarMark();
}

void MainWindow::updateFocusMeter()
{
    const bool open = measureWindow_->isVisible() && measurePanel_->tab() == MeasurePanel::Tab::Telescope;
    if (open != meter_.timer->isActive())
    {
        if (open) meter_.timer->start();
        else meter_.timer->stop();
    }
    const auto now = std::chrono::steady_clock::now();
    const QString problem = open ? meterProblem() : QString();
    if (!open || !problem.isEmpty())
    {
        if (meter_.active)
        {
            meter_.active = false;
            meter_.stale = true;
            meter_.readings = {};
            updateLimbMarks();
            showStarMark();
            measurePanel_->meterTab()->showMeter({}, now, problem);
        }
        else if (open) measurePanel_->meterTab()->showMeter({}, now, problem);
        return;
    }
    if (!meter_.active || meter_.run != session_->runId() || meter_.workspace != workspace_)
    {
        meter_.active = true;
        meter_.run = session_->runId();
        meter_.workspace = workspace_;
        meter_.stale = true;
        meter_.sampled.reset();
        meter_.readings.start({latestFrame_->width, latestFrame_->height},
            latestFrame_->format == PixelFormat::RGB888 || isRawBayer(*latestFrame_));
    }
    auto& meter = meter_.readings;
    meter.settling(meter_.settling, now);
    meter.tick(now);
    if (meter_.job.valid() && meter_.job.wait_for(0ms) == std::future_status::ready)
    {
        auto result = meter_.job.get();
        if (!meter_.stale) meter.accept(result, now);
    }
    showFocusMeter();

    constexpr auto pace = 100ms; // At most ten measurements per second.
    if (meter_.job.valid() || now < meter_.next || meter_.sampled.lock() == latestFrame_ || hasTestFlash(*latestFrame_)) return;
    const auto task = meter.work(now);
    if (task.kind == FocusMeter::Work::None) return;
    meter_.sampled = latestFrame_;
    meter_.next = now + pace;
    meter_.stale = false;
    // Unlike an async future, the future of a packaged task never joins on destruction.
    std::packaged_task<FocusMeter::Result()> job([source = latestFrame_, task]() mutable {
        const auto frame = std::move(source); // Release the pixels even if the tab stays closed.
        try { return FocusMeter::measure(*frame, task); }
        catch (const MemoryLimitError&) { return FocusMeter::Result{}; }
        catch (const std::bad_alloc&) { return FocusMeter::Result{}; } // The capture comes first.
    });
    meter_.job = job.get_future();
    QThreadPool::globalInstance()->start(std::move(job));
}
