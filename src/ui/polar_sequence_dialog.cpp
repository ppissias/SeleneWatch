#include "ui/polar_sequence_dialog.h"

#include "mounts/polar_turn.h"
#include "ui/polar_visuals.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

#include <algorithm>
#include <cmath>

using namespace std::chrono;
using Phase = PolarSequence::State;

namespace {
QString fieldText(SkyDirection field)
{
    return QString("Az %1°    Alt %2°").arg(field.azimuth,0,'f',1).arg(field.altitude,0,'f',1);
}

QString utcText()
{
    return QDateTime::currentDateTimeUtc().toString("HH:mm:ss 'UTC'");
}

QString siteText(double latitude, double longitude)
{
    return QString("%1° %2, %3° %4").arg(std::abs(latitude),0,'f',5).arg(latitude < 0 ? "S" : "N")
        .arg(std::abs(longitude),0,'f',5).arg(longitude < 0 ? "W" : "E");
}

QString clockText(system_clock::time_point utc)
{
    return QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(utc.time_since_epoch()).count(),QTimeZone::UTC)
        .toString("HH:mm:ss");
}

} // namespace

PolarSequenceDialog::PolarSequenceDialog(PolarPlan plan, Guider& guider, Guider::MountFactory simulator,
    std::function<QString()> unavailable, QWidget* parent, std::optional<PolarAlignmentDialog::Input> live,
    std::optional<MountPointing> verifiedHome)
    : QDialog(parent), plan_(std::move(plan)), guider_(guider), simulator_(std::move(simulator)),
      unavailable_(std::move(unavailable)), live_(std::move(live))
{
    const bool practice = live_ && plan_.simulated;
    setWindowTitle(practice ? "Polar alignment · Simulation" : live_ ? "Polar alignment · Live run" : "Polar alignment · EQMOD simulator");
    setMinimumWidth(640);
    auto* layout = new QVBoxLayout(this);
    auto line = [&](const QString& text, const char* name) {
        auto* label = new QLabel(text);
        label->setObjectName(name);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        return label;
    };
    auto* title = line(practice ? "Simulation  ·  Only the telescope simulator moves" : live_ ? "The telescope will move  ·  Supervised field test" :
        "EQMOD simulator only  ·  Synthetic star fields","sequenceTitle");
    auto font = title->font();
    font.setBold(true);
    title->setFont(font);
    title->setToolTip(practice ? "The assistant works as with a real mount: the same checks, slews, exposures and plate solving. "
        "The mount is a program and the stars are drawn, so nothing real moves and nothing real is measured." : live_ ? "Experimental. The horizon checks predicted sight lines. It cannot certify the driver's "
        "actual path, mount limits, home position or stopping distance. Keep an independent stop within reach." :
        "Start with EQMOD Simulator at pole home. Check that site coordinates and UTC match. "
        "Only the simulator can move here. STOP cancels pending steps and checks standstill after a slew.");
    addHelpLink(title,title);
    line(practice ? "The simulated camera looks where the crooked mount of the simulation points. Approve each slew, as at the telescope." : live_ ? "Watch the tube, counterweights and cables throughout. Approve each slew separately. "
        "STOP requests an abort. If the driver or connection fails, stop at the mount immediately." :
        "This run moves the installed simulator through Guiding. It uses no camera or physical mount. "
         "For real measurements, focus until stars are distinct.","sequenceIntro");
    banner_ = makePolarBanner("sequenceBanner");
    layout->addWidget(banner_);
    steps_ = new QLabel;
    steps_->setObjectName("sequenceSteps");
    steps_->setTextFormat(Qt::RichText);
    layout->addWidget(steps_);
    clock_ = line({},"sequenceClock");
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(22);
    grid->setVerticalSpacing(9);
    int column = 0;
    for (auto heading : {"Field","Move","Planned view","Progress","","Camera solve"})
    {
        auto* label = new QLabel(heading);
        label->setFont(font);
        grid->addWidget(label,0,column++);
    }
    layout->addLayout(grid);
    const auto trial = visibilityTrial(plan_.latitude,plan_.longitude,system_clock::now(),plan_.first,
        plan_.step,plan_.interval,plan_.adjustment,plan_.extraChecks);
    for (int i = 0; i < int(plan_.views()); ++i)
    {
        grid->addWidget(new QLabel(QString("View %1").arg(i+1)),i+1,0);
        const auto turn = QString("%1° %2").arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east");
        auto* move = new QLabel(i ? turn : "From home");
        if (!i) move->setObjectName("sequenceDeparture");
        grid->addWidget(move,i+1,1);
        grid->addWidget(new QLabel(fieldText(trial.fields[i])),i+1,2);
        auto* row = new QLabel("Planned");
        row->setObjectName(QString("sequenceView%1").arg(i+1));
        grid->addWidget(row,i+1,3);
        rows_.push_back(row);
        auto* thumb = new QLabel;
        thumb->setObjectName(QString("sequenceThumb%1").arg(i+1));
        thumb->setFixedSize(72,54);
        thumb->hide();
        grid->addWidget(thumb,i+1,4);
        thumbs_.push_back(thumb);
        auto* result = new QLabel;
        result->setObjectName(QString("sequenceResult%1").arg(i+1));
        result->setWordWrap(true);
        grid->addWidget(result,i+1,5);
        results_.push_back(result);
    }
    grid->setColumnStretch(1,1);
    grid->setColumnStretch(2,2);
    grid->setColumnStretch(5,3);
    grid->setColumnMinimumWidth(3,110);
    layout->addSpacing(4);
    tracking_ = line({},"sequenceTracking");
    position_ = line("Position unavailable until connected.","sequencePosition");
    each_ = new QCheckBox("Ask before each slew");
    each_->setObjectName("sequenceAsk");
    each_->setToolTip("Start approves the first move. Clear this box to approve all moves in this plan at once.");
    each_->setChecked(true);
    miss_ = new QCheckBox("Simulate a failed solve");
    miss_->setObjectName("sequenceMiss");
    miss_->setToolTip("Fail the next simulated solve once to practise retrying without another slew.");
    auto* options = new QHBoxLayout;
    options->addWidget(each_);
    options->addWidget(miss_);
    layout->addLayout(options);
    confirm_ = new QCheckBox(practice ? "I looked at the planned views. Only the simulator will move." : live_ ? "I checked the full travel of both axes, the clearance to stop, the independent stop and the active mount limits. I will supervise." :
        "I checked the site, UTC and route. The simulator is at pole home.");
    confirm_->setObjectName("sequenceConfirm");
    confirm_->setToolTip("Your check of the whole route. The telescope may pass behind marked obstructions on its way. "
        "Sky checks cannot establish mechanical clearance, "
        "the tripod, the pier or how far the mount travels while stopping.");
    if (live_)
    {
        connection_ = guider_.status().guide.liveConnection;
        if (verifiedHome && verifiedHome->setupConnection && verifiedHome->setupConnection == connection_
            && poleHomeProblem(*verifiedHome).isEmpty())
            goodHome_ = std::move(verifiedHome);
        each_->hide();
        miss_->setVisible(practice);
        if (practice)
        {
            miss_->setText("Hide the stars, as clouds would");
            miss_->setToolTip("The next solve fails. Clear the box and retry without another slew.");
            connect(miss_,&QCheckBox::toggled,this,[this](bool on) { live_->simulation->hideStars(on); });
        }
        else title->setStyleSheet("color: #cf4536;");
        recheck_ = new QPushButton("Check home again");
        recheck_->setObjectName("checkHome");
        recheck_->setAutoDefault(false);
        recheck_->setToolTip("Read the mount and check the planned views. No movement or change to coordinates.");
        options->addWidget(recheck_);
        if (practice)
        {
            prepare_ = new QPushButton("Prepare the simulator");
            prepare_->setObjectName("prepareSimulator");
            prepare_->setAutoDefault(false);
            prepare_->setToolTip("Gives the telescope simulator your place, switches its tracking on and turns it to pole home.");
            connect(prepare_,&QPushButton::clicked,this,[this] {
                if (run_ || done_) return;
                live_->simulation->toPoleHome();
                checkHomeAgain(true);
                nextRead_ = steady_clock::now()+3s; // It can seem to be home before it starts to move.
            });
            options->addWidget(prepare_);
        }
        blindRetry_ = new QCheckBox("Search blind on retry (if rough alignment is over 3° off)");
        blindRetry_->setObjectName("sequenceBlindRetry");
        blindRetry_->setToolTip("Clear the 3° position hint for the next retry so the solver searches the whole sky.");
        blindRetry_->hide();
        options->addWidget(blindRetry_);
        // The owner confirms pole home by eye. Drivers differ in what they
        // report at home, and no reading proves the mechanical position.
        auto* home = new QWidget;
        home->setObjectName("sequenceHome");
        auto* homeRow = new QHBoxLayout(home);
        homeRow->setContentsMargins(0,0,0,0);
        auto* picture = new PoleHomePicture(plan_.latitude);
        picture->setObjectName("sequenceHomePicture");
        homeRow->addWidget(picture);
        auto* homeColumn = new QVBoxLayout;
        auto* caption = new QLabel(QString("Start at pole home: counterweight bar hanging down, telescope "
            "parallel to the polar axis and pointing at the %1 celestial pole. %2")
            .arg(plan_.latitude >= 0 ? "north" : "south",practice ? "Prepare the simulator puts it there." : "Check it at the mount."));
        caption->setWordWrap(true);
        homeColumn->addStretch();
        homeColumn->addWidget(caption);
        homeColumn->addStretch();
        homeRow->addLayout(homeColumn,1);
        layout->addWidget(home);
        homeConfirm_ = new QCheckBox(practice ? "The simulator is at pole home, as in the picture." : "The mount is physically at pole home, as in the picture.");
        homeConfirm_->setObjectName("sequenceHomeConfirm");
        homeConfirm_->setToolTip("Home means the counterweight bar hangs straight down and the telescope points "
            "at the celestial pole. A valid reading cannot prove the mechanical position.");
        layout->addWidget(homeConfirm_);
        connect(recheck_,&QPushButton::clicked,this,[this] { checkHomeAgain(true); });
        connect(homeConfirm_,&QCheckBox::toggled,this,[this] { checkHomeAgain(false); });
        line("Use sidereal tracking. Start clears the guide lock and calibration. No Sync or automatic return.",
            "sequenceLiveSetup");
    }
    layout->addWidget(confirm_);
    status_ = line({},"sequenceStatus");
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    status_->setFont(font);
    status_->setMinimumHeight(status_->fontMetrics().lineSpacing()*3);
    auto* details = new CollapsibleSection("Details");
    details->setObjectName("sequenceDetails");
    log_ = new QPlainTextEdit;
    log_->setObjectName("sequenceLog");
    log_->setReadOnly(true);
    log_->setMaximumHeight(110);
    log_->setMaximumBlockCount(120);
    details->contentLayout()->addWidget(log_);
    layout->addWidget(details);
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    action_ = new QPushButton(live_ ? "Slew from home to View 1" : "Connect EQMOD simulator");
    action_->setObjectName("sequenceAction");
    stop_ = new QPushButton("STOP");
    stop_->setObjectName("sequenceStop");
    stop_->setStyleSheet("QPushButton:enabled { background: #b32628; color: white; font-weight: bold; }");
    stop_->setMinimumWidth(150);
    auto stopFont = stop_->font();
    stopFont.setPointSizeF(stopFont.pointSizeF()*1.4);
    stopFont.setBold(true);
    stop_->setFont(stopFont);
    stop_->setEnabled(false);
    back_ = new QPushButton("Back to plan");
    for (auto* button : {action_,stop_,back_})
    {
        button->setMinimumHeight(46);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    back_->setDefault(true);
    connect(action_,&QPushButton::clicked,this,&PolarSequenceDialog::advance);
    connect(stop_,&QPushButton::clicked,this,&PolarSequenceDialog::stop);
    connect(back_,&QPushButton::clicked,this,&PolarSequenceDialog::reject);
    timer_ = new QTimer(this);
    connect(timer_,&QTimer::timeout,this,&PolarSequenceDialog::poll);
    timer_->start(100);
    steps_->setText(polarProgressText(int(plan_.views()),0,true));
    showPolarStage(banner_,PolarStage::Waiting,live_ ? "Checking the mount and the start position"
        : "Connect the simulator to begin");
    installControlHelp(this);
    poll();
}

void PolarSequenceDialog::checkHomeAgain(bool forgetHome)
{
    if (run_ || done_) return;
    ready_ = false;
    if (forgetHome) goodHome_.reset();
    prediction_.reset();
    predicted_ = false;
    loggedDrift_ = false;
    discardReading_ = reading_.valid();
    nextRead_ = {};
    action_->setEnabled(false);
    status_->setText("Checking home and planned views…");
}

void PolarSequenceDialog::showResult(size_t index, const PolarSample& sample, StarPosition expected, const QImage& image)
{
    if (index >= results_.size()) return;
    const auto& s = sample.solution;
    results_[index]->setText(QString("RA %1  Dec %2°\n%3′ from the mount%4")
        .arg(polarRa(s.raDeg)).arg(s.decDeg,0,'f',2)
        .arg(60 * equatorialFieldDistance({s.raDeg, s.decDeg}, expected),0,'f',1)
        .arg(live_ && !plan_.simulated ? "" : " (simulated)"));
    record(QString("View %1 camera solve · J2000 · %2 UTC · %3").arg(index+1)
        .arg(QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(sample.utc.time_since_epoch()).count(),QTimeZone::UTC)
            .toString("HH:mm:ss.zzz"),results_[index]->text()));
    if (image.isNull()) return;
    thumbs_[index]->setPixmap(QPixmap::fromImage(image.scaled(thumbs_[index]->size(),Qt::KeepAspectRatio,
        Qt::SmoothTransformation)));
    thumbs_[index]->show();
}

void PolarSequenceDialog::record(const QString& text)
{
    log_->appendPlainText(utcText()+"   "+text);
}

void PolarSequenceDialog::describe(const MountPointing& p)
{
    position_->setText(QString("Mount   %1    RA %2    Dec %3°").arg(fieldText({p.azimuth,p.altitude}))
        .arg(polarRa(p.raDeg)).arg(p.decDeg,0,'f',4));
}

void PolarSequenceDialog::advance()
{
    if (closing_ || done_ || link_.valid() || !unavailable_().isEmpty()) return;
    if (!connection_ && !live_)
    {
        action_->setEnabled(false);
        status_->setText("Connecting to EQMOD_SIM.Telescope…");
        link_ = guider_.requestSimulatorLink(simulator_);
        return;
    }
    if (!run_)
    {
        if (!ready_ || !confirm_->isChecked() || reading_.valid()) return;
        if (live_)
        {
            if (!homeConfirm_->isChecked() || !connection_ ||
                connection_ != guider_.status().guide.liveConnection || !live_->unavailable().isEmpty()) return;
            homeConfirm_->setEnabled(false);
            recheck_->setEnabled(false);
            if (prepare_) prepare_->setEnabled(false);
            live_->discardCalibration();
        }
        run_.emplace(guider_,plan_,each_->isChecked(),live_ ? connection_ : 0,live_ ? goodHome_ : std::nullopt);
        confirm_->setEnabled(false);
        each_->setEnabled(false);
        stop_->setEnabled(true);
        record(each_->isChecked() ? "Approved departure from home." : "Approved all simulator moves.");
    }
    else if (run_->state() == Phase::Approval)
        record(QString("Approved move to view %1.").arg(run_->samples().size()+1));
    action_->setEnabled(false);
    if (run_->state() == Phase::Retry)
    {
        record("Retrying here without moving.");
        run_->retry();
    }
    else run_->approve();
    poll();
}

void PolarSequenceDialog::preflight(const GuideStatus& guide)
{
    const auto now = steady_clock::now();
    if (reading_.valid() && reading_.wait_for(0s) == std::future_status::ready)
    {
        ready_ = false;
        try
        {
            if (discardReading_)
            {
                discardReading_ = false;
                reading_ = guider_.requestPointing();
                return;
            }
            const auto p = reading_.get();
            describe(p);
            auto issue = pointingProblem(p,plan_.latitude,plan_.longitude,system_clock::now());
            if (issue.isEmpty() && (p.setupConnection != connection_ || p.slewing || p.pier == PierSide::Unknown))
                issue = "Check connection, standstill and reported pier side.";
            if (issue.isEmpty() && !p.canSlewAsync) issue = "This driver does not support asynchronous slews.";
            bool tracked = false;
            if (issue.isEmpty())
            {
                // With an earlier verified home reading, an hour angle that
                // followed sidereal tracking since then is still pole home.
                const auto departure = checkedPolarDeparture(plan_,p,system_clock::now(),
                    goodHome_ ? &*goodHome_ : nullptr);
                issue = departure.problem;
                tracked = departure.homeTracked;
                if (issue.isEmpty())
                {
                    if (!goodHome_) goodHome_ = p;
                    if (live_)
                    {
                        // The next read checks the driver's prediction with
                        // this reading's hour angle as tracking advances.
                        prediction_ = polarPrediction(plan_,p,departure);
                        if (!predicted_)
                        {
                            predicted_ = true;
                            reading_ = guider_.requestPointing(prediction_);
                            status_->setText("Checking each destination with the driver…");
                            action_->setEnabled(false);
                            return;
                        }
                    }
                }
            }
            if (!issue.isEmpty())
            {
                prediction_.reset();
                predicted_ = false;
                loggedDrift_ = false;
            }
            ready_ = issue.isEmpty();
            const auto driftNote = tracked && goodHome_
                ? QString(" Hour angle followed sidereal tracking since the home check at %1 UTC.").arg(clockText(goodHome_->utc))
                : QString{};
            if (!ready_ || !loggedHome_)
            {
                record(QString("%1 · ASCOM system %2 · %3 UTC · %4").arg(position_->text()).arg(p.equatorialSystem)
                    .arg(clockText(p.utc),ready_ ? "Home and planned views checked."+driftNote : issue));
                loggedHome_ = ready_;
            }
            if (tracked && !loggedDrift_)
            {
                loggedDrift_ = true;
                record(driftNote.trimmed());
            }
            showPolarStage(banner_,ready_ ? PolarStage::Waiting : PolarStage::Attention,
                ready_ ? "Ready · Confirm the checks below" : "Needs your attention · Check the readings below");
            status_->setText(!ready_ ? issue : live_ ? "Home, site, UTC and planned views checked."+driftNote+
                " Approve the first slew when ready." : "Ready at home. Start will move the simulator to view 1.");
        }
        catch (const std::exception& e)
        {
            prediction_.reset();
            predicted_ = false;
            status_->setText(QString::fromUtf8(e.what()));
            record(status_->text());
            showPolarStage(banner_,PolarStage::Attention,"Check the mount or return to the plan");
        }
        nextRead_ = now+2s;
    }
    if (guide.mount.parked || guide.mount.slewing || !guide.mount.tracking || !guide.mount.connected ||
        guide.mountNotResponding || !guide.mountError.empty())
    {
        ready_ = false;
        prediction_.reset();
        predicted_ = false;
        showPolarStage(banner_,PolarStage::Attention,"Needs your attention · Check the mount");
        status_->setText(guide.mountNotResponding ? "Mount not responding. Check the controller."
            : !guide.mountError.empty() ? QString::fromStdString(guide.mountError)
            : "Check the mount is unparked, tracking at sidereal rate and settled.");
    }
    else if (!reading_.valid() && now >= nextRead_)
        reading_ = guider_.requestPointing(prediction_);
    confirm_->setEnabled(ready_);
    action_->setEnabled(ready_ && confirm_->isChecked() && !reading_.valid() &&
        (!live_ || homeConfirm_->isChecked()));
}

void PolarSequenceDialog::poll()
{
    const auto guide = guider_.status().guide;
    clock_->setText(QString("Site %1    ·    %2    ·    %3").arg(siteText(plan_.latitude,plan_.longitude),
        QDateTime::currentDateTimeUtc().toString("dd MMM yyyy"),utcText()));
    tracking_->setText(!guide.mountConnected ? "Mount disconnected" :
        QString("%1    ·    Tracking %2    ·    %3").arg(QString::fromStdString(guide.mountName),guide.mount.tracking ? "on" : "off",
            guide.mount.slewing ? "Slewing" : "Slewing off"));
    if (link_.valid())
    {
        if (link_.wait_for(0s) != std::future_status::ready)
        {
            if (guide.mountNotResponding) status_->setText("Simulator not responding. Check EQMOD.");
            return;
        }
        const auto issue = link_.get();
        if (releasing_)
        {
            connection_ = 0;
            if (!issue.isEmpty())
            {
                releasing_ = closing_ = false;
                back_->setEnabled(true);
                return finish("Check simulator disconnection. "+issue,true);
            }
            return QDialog::reject();
        }
        if (!issue.isEmpty())
        {
            if (closing_) return QDialog::reject();
            return finish(issue);
        }
        connection_ = guider_.status().guide.setupConnection;
        if (!connection_) return finish("Simulator connection lost. Return to the plan.");
        if (closing_) return release();
        record("Simulator connected. Checking pole home and route.");
        action_->setText("Start polar alignment");
        status_->setText("Checking the simulator…");
        return;
    }
    if (done_) return;
    const auto issue = unavailable_();
    if (!issue.isEmpty() || (live_ ? (!connection_ || guide.liveConnection != connection_) :
        (connection_ && guide.setupConnection != connection_)))
    {
        const auto reason = issue.isEmpty() ? QString("Mount connection changed. Return to the plan.") : issue;
        if (!run_) return finish(reason);
        if (run_->state() != Phase::Stopping)
        {
            record(reason);
            run_->stop();
        }
    }
    if (run_) return updateRun(guide);
    if (connection_) return preflight(guide);
    confirm_->setEnabled(false);
    action_->setEnabled(!guide.mountConnected && !guide.mountNotResponding);
    status_->setText(action_->isEnabled()
        ? "Connect the simulator at pole home. Use sidereal tracking. Start requires separate approval."
        : "Disconnect the existing mount in Guiding first. This tool cannot replace your connection.");
}

void PolarSequenceDialog::updateRun(const GuideStatus& guide)
{
    run_->poll();
    const auto phase = run_->state();
    const auto count = run_->samples().size();
    for (size_t i = 0; i < count; ++i)
        if (rows_[i]->text() != "Solved")
        {
            rows_[i]->setText("Solved");
            record(QString("View %1 accepted.").arg(i+1));
        }
    steps_->setText(polarProgressText(int(plan_.views()),int(count)+1,true));
    if (guide.setupPosition) describe(*guide.setupPosition);
    const bool changed = phase != last_;
    last_ = phase;
    const auto view = QString("View %1 of %2").arg(count+1).arg(plan_.views());
    const auto state = [&](QString text) {
        if (count < rows_.size()) rows_[count]->setText(text);
    };
    action_->setEnabled(phase == Phase::Approval || phase == Phase::Retry);
    if (blindRetry_)
    {
        const bool showBlind = phase == Phase::Retry;
        blindRetry_->setVisible(showBlind);
        if (!showBlind && phase != Phase::Checking && phase != Phase::Solve) blindRetry_->setChecked(false);
    }
    switch (phase)
    {
    case Phase::Approval:
        state("Waiting");
        showPolarStage(banner_,PolarStage::Waiting,QString("Waiting for your approval · Slew to view %1").arg(count+1));
        action_->setText(QString("Approve slew to view %1").arg(count+1));
        status_->setText(view+"   ·   "+fieldText(nextPolarField(plan_,run_->samples(),system_clock::now()))+
            "   ·   Check clearance. Approve the slew or press STOP.");
        break;
    case Phase::Checking:
        state("Checking");
        showPolarStage(banner_,PolarStage::Moving,QString("Checking the mount · View %1").arg(count+1));
        action_->setText("Run in progress");
        status_->setText("Checking the mount position and plan…");
        break;
    case Phase::Moving:
        if (changed) record(view+"   ·   Checking and starting slew.");
        state(guide.mount.slewing ? "Slewing" : "Checking");
        showPolarStage(banner_,PolarStage::Moving,QString(guide.mount.slewing ? "Slewing to view %1" : "Settling at view %1")
            .arg(count+1));
        status_->setText(view+(guide.mount.slewing ? "   ·   Moving to the field…" : "   ·   Checking position and standstill…"));
        break;
    case Phase::Solve:
        state("Solving");
        if (live_) return captureLive();
        showPolarStage(banner_,PolarStage::Solving,QString("Plate solving · View %1 (simulated)").arg(count+1));
        if (changed)
        {
            exposure_ = steady_clock::now();
            describe(*run_->field());
            record(view+"   ·   Settled. Starting a fresh simulated exposure.");
        }
        status_->setText(view+"   ·   Simulating an exposure and plate solve…");
        if (steady_clock::now()-exposure_ >= 1s)
        {
            if (miss_->isChecked())
            {
                miss_->setChecked(false);
                run_->solved(run_->attempt(),{});
                record("Simulated solve failed. No move requested.");
            }
            else
            {
                const auto& p = *run_->field();
                const auto utc = system_clock::now();
                const auto hint = polarHint(plan_,{p.azimuth,p.altitude},utc-500ms);
                const PolarSample sample{{hint.raDeg,hint.decDeg,1,0,false},utc,steady_clock::now(),1};
                showResult(count,sample,hint,{});
                run_->solved(run_->attempt(),sample);
            }
        }
        break;
    case Phase::Retry:
        state("Needs retry");
        showPolarStage(banner_,PolarStage::Attention,QString("Needs your attention · No solve at view %1").arg(count+1));
        action_->setText("Retry solve");
        status_->setText(failure_.isEmpty() ? run_->message() : failure_.left(140)+"  ·  Retry here or STOP.");
        break;
    case Phase::Stopping:
        state("Stopping");
        showPolarStage(banner_,PolarStage::Attention,"Stopping the mount · Watch it");
        stop_->setEnabled(false);
        status_->setText(guide.mountNotResponding ? "Driver not responding. Motion unknown — stop at the mount."
            : "Abort requested. Waiting for fresh readings. If motion continues, stop at the mount now.");
        break;
    case Phase::Complete:
        if (live_)
        {
            done_ = true;
            timer_->stop();
            showPolarStage(banner_,PolarStage::Measuring,"Measuring the axis");
            record("Measurement complete. No further slews.");
            return accept();
        }
        return finish(QString("Simulation complete. %1 synthetic solves. Modelled polar error %2′. "
            "No real alignment was measured. Do not adjust the mount.").arg(count)
            .arg(run_->report().correction->total,0,'f',2));
    case Phase::Unknown:
        state("Unknown");
        return finish(run_->message(),true);
    case Phase::Failed:
        state("Blocked");
        return finish(run_->message());
    case Phase::Stopped:
        state("Stopped");
        return finish("Sequence stopped. "+run_->message());
    }
}

bool PolarSequenceDialog::completed() const
{
    return live_ && run_ && run_->state() == Phase::Complete && capture_.sample.has_value();
}

void PolarSequenceDialog::captureLive()
{
    // The existing Preview solver runs a nested event loop while waiting
    // for the worker and camera readback. STOP must remain actionable, but
    // no second exposure or close can overtake restoration of the first.
    const auto& p = *run_->field();
    describe(p);
    record("Settled at "+fieldText({p.azimuth,p.altitude})+(plan_.simulated ? ". Starting an exposure of the simulated sky." : ". Starting live exposure."));
    timer_->stop();
    capturing_ = true;
    capture_ = {};
    capture_.simulated = plan_.simulated;
    capture_.wantImage = true;
    const int view = int(run_->samples().size())+1;
    showPolarStage(banner_,PolarStage::Imaging,QString("Taking image · View %1").arg(view));
    // Compare the J2000 solve with the reported field at the mount snapshot time.
    const StarPosition mountHint = polarHint(plan_,{p.azimuth,p.altitude},p.utc);
    if (!blindRetry_ || !blindRetry_->isChecked())
    {
        if (run_->samples().empty()) capture_.hint = mountHint;
        else
        {
            const auto solveAt = system_clock::now();
            capture_.hint = polarHint(plan_,nextPolarField(plan_,run_->samples(),solveAt),solveAt);
        }
    }
    if (blindRetry_) blindRetry_->setChecked(false);
    record(position_->text()+QString(" · ASCOM system %1").arg(p.equatorialSystem));
    capture_.unavailable = live_->unavailable;
    capture_.progress = [this,view](const QString& progress) {
        status_->setText(cancelCapture_ ? "Cancelling solve and restoring exposure…" : progress);
        const bool solving = progress.contains("solving");
        if (!cancelCapture_)
            showPolarStage(banner_,solving ? PolarStage::Solving : PolarStage::Imaging,
                QString(solving ? "Plate solving · View %1" : "Taking image · View %1").arg(view));
        const auto guide = guider_.status().guide;
        return !cancelCapture_ && guide.liveConnection == connection_ && !guide.mount.slewing &&
            guide.mount.tracking && !guide.mountNotResponding && guide.mountError.empty();
    };
    live_->capture(capture_);
    capturing_ = false;
    timer_->start();
    if (capture_.restorationFailed)
    {
        closing_ = false;
        run_->stop();
        return finish("Exposure restoration unconfirmed. Stop and restart Preview.");
    }
    if (cancelCapture_ || capture_.cancelled || closing_) return stop();
    if (const auto issue = live_->unavailable(); !issue.isEmpty())
    {
        run_->stop();
        return finish(issue);
    }
    failure_ = capture_.sample ? QString{} : capture_.message;
    if (!failure_.isEmpty()) record(failure_);
    else showResult(size_t(view-1),*capture_.sample,mountHint,capture_.preview);
    run_->solved(run_->attempt(),capture_.sample);
}

void PolarSequenceDialog::stop()
{
    if (!run_ || done_ || run_->state() == Phase::Stopping) return;
    if (capturing_)
    {
        cancelCapture_ = true;
        return;
    }
    record("STOP requested.");
    run_->stop();
    updateRun(guider_.status().guide);
}

void PolarSequenceDialog::finish(QString text, bool unknown)
{
    done_ = true;
    action_->setEnabled(false);
    action_->hide();
    if (blindRetry_) blindRetry_->hide();
    if (recheck_) recheck_->setEnabled(false);
    if (prepare_) prepare_->setEnabled(false);
    stop_->setEnabled(false);
    confirm_->setEnabled(false);
    miss_->setEnabled(false);
    each_->setEnabled(false);
    status_->setText(text);
    record(text);
    const bool simulated = run_ && run_->state() == Phase::Complete;
    showPolarStage(banner_,simulated ? PolarStage::Measuring : PolarStage::Attention,
        simulated ? "Simulation complete · No real measurement" : unknown ? "Needs your attention · Check the mount now"
        : "Needs your attention · Run ended");
    if (unknown)
    {
        closing_ = false;
        status_->setStyleSheet("color: #e74c3c;");
        back_->setText("Acknowledge and close");
    }
    if (closing_) release();
}

void PolarSequenceDialog::release()
{
    if (live_ || !connection_) return QDialog::reject();
    releasing_ = true;
    back_->setEnabled(false);
    status_->setText("Disconnecting the simulator…");
    link_ = guider_.requestSimulatorLink({},connection_);
}

void PolarSequenceDialog::reject()
{
    if (releasing_) return;
    closing_ = true;
    if (link_.valid()) return;
    if (!run_ || done_) return release();
    stop();
}
