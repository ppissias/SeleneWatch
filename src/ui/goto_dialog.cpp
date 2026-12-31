#include "ui/goto_dialog.h"

#include "mounts/slew_watch.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

#include <algorithm>
#include <cmath>

using namespace std::chrono;
using State = GotoRun::State;

namespace {

// The target counts as centred within this share of the picture's shorter side.
constexpr double kNearShare = 0.25;

QString angle(double degrees)
{
    return degrees < 1 ? QString("%1′").arg(60 * degrees, 0, 'f', 0) : QString("%1°").arg(degrees, 0, 'f', 1);
}

QString directionText(SkyDirection d)
{
    static const char* const names[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    return QString("%1° high in the %2").arg(d.altitude, 0, 'f', 0).arg(names[static_cast<int>(std::lround(d.azimuth / 45)) % 8]);
}

} // namespace

GotoDialog::GotoDialog(TargetSite site, Guider& guider, std::function<QString()> unavailable,
    PolarAlignmentDialog::Input live, QWidget* parent)
    : QDialog(parent), site_(site), guider_(guider), unavailable_(std::move(unavailable)), live_(std::move(live))
    , connection_(guider.status().guide.liveConnection), run_(guider, site, connection_)
{
    const bool practice = site_.simulated;
    setObjectName("goToDialog");
    setWindowTitle(practice ? "Go to… · Simulation" : "Go to…");
    setMinimumWidth(620);
    auto* layout = new QVBoxLayout(this);
    const auto line = [&](const QString& text, const char* name) {
        auto* label = new QLabel(text);
        label->setObjectName(name);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        return label;
    };
    auto* title = line(practice ? "Simulation  ·  Only the simulator moves" : "The telescope will move by itself", "goToTitle");
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    if (!practice) title->setStyleSheet("color: #cf4536;");
    line(practice ? "Everything works as with a real mount, but the mount is a program and the stars are drawn. The drawn sky has no Moon and no planets."
        : "Stay at the telescope and watch the tube, the counterweight and the cables the whole time. STOP works at any time. "
          "If the telescope does not stop, switch the mount off.", "goToIntro");
    auto* choice = new QHBoxLayout;
    layout->addLayout(choice);
    auto* targetLabel = new QLabel("Go to");
    target_ = new QComboBox;
    target_->setObjectName("goToTarget");
    for (const SkyTarget target : {SkyTarget::Moon, SkyTarget::Jupiter, SkyTarget::Saturn, SkyTarget::Uranus, SkyTarget::Neptune})
    {
        QString name = targetName(target);
        target_->addItem(name.remove("the "), static_cast<int>(target));
    }
    target_->setToolTip("Where the telescope is sent. SeleneWatch calculates the position on this computer, without the internet.");
    targetLabel->setBuddy(target_);
    choice->addWidget(targetLabel);
    choice->addWidget(target_);
    choice->addStretch();
    connect(target_, &QComboBox::currentIndexChanged, this, [this] {
        // The approval was for another target.
        if (run_.state() == State::Approval) run_.stop();
        confirm_->setChecked(false);
        poll();
    });
    banner_ = makePolarBanner("goToBanner");
    layout->addWidget(banner_);
    steps_ = new QLabel;
    steps_->setObjectName("goToSteps");
    layout->addWidget(steps_);

    auto* facts = new QGridLayout;
    facts->setHorizontalSpacing(18);
    facts->setColumnStretch(1, 1);
    layout->addLayout(facts);
    const auto fact = [&](const QString& name, const char* objectName) {
        const int row = facts->rowCount();
        auto* label = new QLabel(name);
        auto* value = new QLabel("—");
        value->setObjectName(objectName);
        value->setTextFormat(Qt::PlainText);
        value->setWordWrap(true);
        facts->addWidget(label, row, 0, Qt::AlignTop);
        facts->addWidget(value, row, 1);
        return value;
    };
    where_ = fact("The target", "goToWhere");
    mount_ = fact("The mount", "goToMount");
    off_ = fact("The mount is off by", "goToOff");
    off_->setToolTip("From where the mount says it looks to where the stars show that it looks.");
    sync_ = fact("Sync", "goToSync");
    sync_->setToolTip("Tells the mount where it really looks, once in each run and before it slews. The mount decides whether it accepts this. "
        "Near the pole the Sync waits until after the first slew, because there it could turn the mount's right ascension wrong.");
    way_ = fact("Way to go", "goToWay");
    side_ = line({}, "goToSide");
    QFont large = side_->font();
    large.setPointSizeF(large.pointSizeF() * 1.25);
    large.setBold(true);
    side_->setFont(large);
    side_->setMinimumHeight(2 * QFontMetrics(large).lineSpacing());

    confirm_ = new QCheckBox(practice ? "I read the warning. Only the simulator will move." : confirmText());
    confirm_->setObjectName("goToConfirm");
    confirm_->setToolTip("SeleneWatch knows where the telescope ends, but not which way the mount turns, and it cannot see the tripod or the pier. "
        "Your approval holds for this slew and for up to three short corrections on the same side of the pier.");
    layout->addWidget(confirm_);
    if (live_.camera) layout->addWidget(camera_ = new PolarCameraBox(*live_.camera));
    if (practice)
    {
        prepare_ = new QPushButton("Prepare the simulator");
        prepare_->setObjectName("goToPrepare");
        prepare_->setAutoDefault(false);
        prepare_->setToolTip("Gives the simulator your place, switches its tracking on and turns it to pole home.");
        connect(prepare_, &QPushButton::clicked, this, [this] { live_.simulation->toPoleHome(); });
        layout->addWidget(prepare_, 0, Qt::AlignLeft);
    }
    status_ = line({}, "goToStatus");
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    status_->setMinimumHeight(3 * status_->fontMetrics().lineSpacing());
    auto* details = new CollapsibleSection("Details");
    details->setObjectName("goToDetails");
    log_ = new QPlainTextEdit;
    log_->setObjectName("goToLog");
    log_->setReadOnly(true);
    log_->setMaximumHeight(110);
    log_->setMaximumBlockCount(200);
    details->contentLayout()->addWidget(log_);
    layout->addWidget(details);

    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    action_ = new QPushButton("Solve the stars here");
    action_->setObjectName("goToAction");
    stop_ = new QPushButton("STOP");
    stop_->setObjectName("goToStop");
    stop_->setToolTip("Stops the telescope. While nothing moves, it ends the present step.");
    stop_->setStyleSheet("QPushButton { background: #b32628; color: white; font-weight: bold; }");
    stop_->setMinimumWidth(190);
    QFont stopFont = stop_->font();
    stopFont.setPointSizeF(stopFont.pointSizeF() * 1.6);
    stopFont.setBold(true);
    stop_->setFont(stopFont);
    close_ = new QPushButton("Close");
    close_->setObjectName("goToClose");
    for (auto* button : {action_, stop_, close_})
    {
        button->setMinimumHeight(52);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    connect(action_, &QPushButton::clicked, this, &GotoDialog::act);
    connect(stop_, &QPushButton::clicked, this, &GotoDialog::stop);
    connect(close_, &QPushButton::clicked, this, &GotoDialog::reject);
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &GotoDialog::poll);
    timer_->start(100);
    installControlHelp(this);
    poll();
}

void GotoDialog::record(const QString& text)
{
    log_->appendPlainText(QDateTime::currentDateTimeUtc().toString("HH:mm:ss 'UTC'   ") + text);
}

void GotoDialog::tell(PolarStage stage, const QString& headline, const QString& text)
{
    showPolarStage(banner_, stage, headline);
    status_->setText(text);
}

void GotoDialog::act()
{
    if (!blocked_.isEmpty() || capturing_ || !live_.unavailable().isEmpty()) return;
    stopPressed_ = false;
    if (run_.state() == State::Approval)
    {
        if (!confirm_->isChecked()) return;
        record("Approved.");
        live_.discardCalibration();
        run_.approve();
    }
    else if (run_.state() == State::Idle)
    {
        confirm_->setChecked(false);
        run_.look(chosen());
    }
    poll();
}

void GotoDialog::stop()
{
    record("STOP pressed.");
    if (capturing_)
    {
        cancelCapture_ = true;
        return;
    }
    stopPressed_ = run_.state() == State::Idle;
    run_.stop();
    poll();
}

void GotoDialog::reject()
{
    closing_ = true;
    if (capturing_)
    {
        cancelCapture_ = true;
        return;
    }
    if (run_.busy()) run_.stop();
    if (!run_.busy()) QDialog::reject();
}

GotoTarget GotoDialog::chosen() const
{
    const auto kind = static_cast<SkyTarget>(target_->currentData().toInt());
    return kind == SkyTarget::Star ? star_ : GotoTarget{kind};
}

void GotoDialog::offerStar(const GotoTarget& star, bool wanted)
{
    star_ = star;
    target_->insertItem(0, star.star, static_cast<int>(SkyTarget::Star));
    if (wanted) target_->setCurrentIndex(0);
    poll();
}

QString GotoDialog::syncText() const
{
    const auto& plan = run_.plan();
    if (!plan || !plan->aim.problem.isEmpty()) return "—";
    if (plan->synced) return "Done in this run";
    if (!plan->mount.destination) return "—"; // Not read yet.
    if (plan->sync) return "Before the slew";
    if (!plan->mount.canSync) return "The driver has none. The slew takes the error into account.";
    return plan->aim.nearPole ? "After the first slew. The telescope looks too close to the pole." : "Not needed";
}

// Away from the pole the observer can see on which side the tube is. At home it is above the pier.
QString GotoDialog::confirmText() const
{
    const auto& plan = run_.plan();
    const QString free = "Tube, counterweight and cables are free the whole way, also if the mount\nturns over. I stay beside it.";
    if (!plan || plan->aim.nearPole || (plan->mount.pier != PierSide::East && plan->mount.pier != PierSide::West)) return free;
    return QString("The tube really is on the %1 side of the pier now. ").arg(pierSideName(plan->mount.pier)) + free;
}

// The sentence about the side of the pier, which the observer must not overlook.
void GotoDialog::showSides()
{
    const auto& plan = run_.plan();
    const State state = run_.state();
    const bool wanted = plan && plan->aim.problem.isEmpty() && plan->mount.destination && (state == State::Approval || state == State::Moving
        || (state == State::Checking && confirm_->isChecked()));
    QString text;
    if (wanted && plan->flips())
        text = QString("⚠ The mount will turn over to its other side of the pier (from %1 to %2). The tube makes a long way.")
            .arg(pierSideName(plan->mount.pier), pierSideName(*plan->mount.destination));
    else if (wanted && plan->mayFlip())
        text = "⚠ The driver does not say whether the mount changes its side of the pier. Expect that it turns over.";
    else if (wanted && plan->mount.pier != PierSide::NotApplicable)
        text = QString("The mount stays on its side of the pier (%1).").arg(pierSideName(plan->mount.pier));
    if (wanted && plan->farOff() && state != State::Moving)
        text += QString("\n⚠ The mount is %1 off. It may refuse the Sync, and its limits may be wrong.").arg(angle(plan->aim.mountOff));
    side_->setText(text);
    side_->setStyleSheet(text.contains("⚠") ? "color: #e0572f;" : QString());
}

void GotoDialog::showPlan()
{
    const auto now = system_clock::now();
    const SkyDirection direction = targetPlace(chosen(), site_, now).direction;
    where_->setText(direction.altitude < 0 ? "Below the horizon" : directionText(direction));
    const GuideStatus guide = guider_.status().guide;
    mount_->setText(!guide.mountConnected ? "Not connected" : QString::fromStdString(guide.mountName)
        + (guide.mount.slewing ? " · moving" : guide.mount.tracking ? " · tracking" : " · not tracking"));
    const auto& plan = run_.plan();
    off_->setText(plan ? angle(plan->aim.mountOff) : "Not known yet");
    sync_->setText(syncText());
    if (!plan || !plan->aim.problem.isEmpty() || run_.outcome() == GotoRun::Outcome::Near) way_->setText("—");
    else if (run_.state() == State::Moving && guide.setupPosition)
        way_->setText(QString("%1 left of %2").arg(angle(mountDistance(guide.setupPosition->raDeg, guide.setupPosition->decDeg,
            plan->aim.slewTo.raDeg, plan->aim.slewTo.decDeg)), angle(plan->travel)));
    else way_->setText(angle(plan->travel));
    showSides();
}

void GotoDialog::poll()
{
    if (capturing_) return;
    if (!exposureLost_)
    {
        // Asked each time: the observer can put some of it right, such as the tracking.
        QString problem = unavailable_();
        if (problem.isEmpty() && (!connection_ || guider_.status().guide.liveConnection != connection_))
            problem = "The connection of the mount changed. Close this window and open it again.";
        if (problem != blocked_ && !problem.isEmpty())
        {
            record(problem);
            if (run_.busy()) run_.stop();
        }
        blocked_ = problem;
    }
    run_.poll();
    const State state = run_.state();
    const bool changed = state != last_;
    last_ = state;
    if (closing_ && !run_.busy() && state != State::Unknown) return QDialog::reject();
    if (state == State::Solve)
    {
        // No exposure before the camera has taken over the last change of its settings.
        if (!camera_ || camera_->settled()) return capture();
        tell(PolarStage::Waiting, "Taking a picture", "Waiting for the camera to take over its new settings…");
    }

    showPlan();
    const QString still = blocked_.isEmpty() ? live_.unavailable() : blocked_;
    const bool rest = state == State::Idle || state == State::Approval;
    if (changed && state == State::Approval)
    {
        confirm_->setChecked(false); // The run can ask again.
        if (!site_.simulated) confirm_->setText(confirmText());
    }
    action_->setText(state == State::Approval ? "Go to " + targetName(run_.target()) : run_.plan() ? "Solve again here" : "Solve the stars here");
    target_->setEnabled(rest && blocked_.isEmpty());
    action_->setEnabled(rest && still.isEmpty() && (state != State::Approval || confirm_->isChecked()));
    confirm_->setEnabled(state == State::Approval);
    if (camera_) camera_->setEnabled(rest && blocked_.isEmpty());
    if (prepare_) prepare_->setEnabled(state == State::Idle); // It switches the tracking on, too.
    const bool arrived = state == State::Idle && run_.outcome() != GotoRun::Outcome::None;
    const bool correcting = run_.plan() && run_.plan()->correction;
    steps_->setText(polarStepsText({"Solve the stars", "Read the warning", "Slew and correct", "Look at the picture"},
        arrived ? 3 : state == State::Syncing || state == State::Moving || state == State::Stopping || correcting ? 2 : state == State::Approval ? 1 : 0));
    switch (state)
    {
    case State::Idle:
        if (changed) record(run_.outcome() == GotoRun::Outcome::Near ? "Arrived." : run_.message().isEmpty() ? arrived ? "The slew has finished." : "Ready." : run_.message());
        if (const QString unprepared = live_.simulation ? live_.simulation->homeProblem() : QString(); !unprepared.isEmpty())
            tell(PolarStage::Attention, "The simulator is not prepared", unprepared);
        else if (!still.isEmpty()) tell(PolarStage::Attention, "Needs your attention", still);
        else if (run_.outcome() == GotoRun::Outcome::Near)
            tell(PolarStage::Adjust, "The telescope looks at " + targetName(run_.target()), QString("By the stars, the middle of the picture is %1 from %2. "
                + QString(run_.target().kind == SkyTarget::Star ? "Close this window. The star is then marked in the picture." : "Close this window and set the exposure for it.")).arg(angle(run_.plan()->aim.fromCamera), targetName(run_.target())));
        else if (arrived)
            tell(PolarStage::Adjust, "The slew has finished", !run_.message().isEmpty() ? run_.message()
                : site_.simulated ? QString("The drawn sky has no Moon. Press Solve again here to see how far the middle of the picture is from it.")
                : QString("Close this window, shorten the exposure and look for the Moon. If it is not in the picture, press Solve again here."));
        else if (!run_.message().isEmpty()) tell(PolarStage::Attention, "The telescope stands still", run_.message());
        else if (const QString problem = targetProblem(chosen(), site_, system_clock::now()); !problem.isEmpty())
        {
            tell(PolarStage::Attention, "Not possible now", problem);
            action_->setEnabled(false);
        }
        else tell(PolarStage::Waiting, "Ready", stopPressed_ ? "Nothing is moving."
            : "First a picture of the stars where the telescope looks now. The telescope does not move for it.");
        break;
    case State::Checking:
        tell(PolarStage::Waiting, "Checking the mount", "Reading where the mount points…");
        break;
    case State::Solve:
        break;
    case State::Approval:
    {
        const TargetAim& aim = run_.plan()->aim;
        const QString name = targetName(run_.target());
        if (changed)
            record(QString("Stars solved. The mount is off by %1. From the middle of the picture to %2: %3. It is %4.")
                .arg(angle(aim.mountOff), name, angle(aim.fromCamera), directionText(aim.place.direction)));
        tell(PolarStage::Attention, "Read the warning, then approve", !run_.message().isEmpty() ? run_.message()
            : run_.plan()->farOff() ? QString("If the tube was moved by hand while the mount was off, compare the side of the pier above with the real one. "
                "If they differ, switch the mount off, move the tube to about its home position and switch the mount on again.")
            : QString("From the middle of the picture to %1: %2. SeleneWatch does not know which way the mount turns.").arg(name, angle(aim.fromCamera)));
        break;
    }
    case State::Syncing:
        if (changed) record("Sync sent.");
        tell(PolarStage::Waiting, "Telling the mount where it looks", "The telescope does not move for this.");
        break;
    case State::Moving:
        solved_.reset();
        if (changed)
        {
            record(run_.plan()->correction ? QString("Correcting by %1.").arg(angle(run_.plan()->travel))
                : run_.plan()->aim.beside ? QString("Slewing to a place beside the Moon.") : "Slewing to " + targetName(run_.target()) + ".");
            stop_->setFocus(); // The space bar stops, too.
        }
        tell(PolarStage::Moving, "The telescope moves", "Watch it. Press STOP, the space bar or Esc to stop it.");
        break;
    case State::Stopping:
        tell(PolarStage::Attention, "Stopping", guider_.status().guide.mountNotResponding
            ? "The driver does not answer. Stop the telescope at the mount now."
            : "The stop was sent. Waiting until the mount stands still. If it goes on, stop it at the mount now.");
        break;
    case State::Unknown:
        if (changed) record(run_.message());
        closing_ = false;
        tell(PolarStage::Attention, "Stop the telescope at the mount now", run_.message()
            + " SeleneWatch could not confirm that the mount stands still. STOP sends the command once more. "
              "Disconnect and connect the mount before the next slew.");
        break;
    }
}

void GotoDialog::capture()
{
    // The solver of the preview runs an event loop of its own meanwhile. STOP must work,
    // but the first exposure must be restored before anything else begins.
    capturing_ = true;
    cancelCapture_ = false;
    timer_->stop();
    action_->setEnabled(false);
    confirm_->setEnabled(false);
    if (camera_) camera_->setEnabled(false);
    if (prepare_) prepare_->setEnabled(false);
    record("Taking a picture of the stars.");
    showPolarStage(banner_, PolarStage::Imaging, "Taking a picture of the stars");
    PolarCapture picture;
    picture.simulated = site_.simulated;
    picture.hint = run_.hint();
    picture.unavailable = live_.unavailable;
    picture.progress = [this](const QString& progress) {
        status_->setText(cancelCapture_ ? "Stopping. The exposure is set back…" : progress);
        if (!cancelCapture_ && progress.contains("solving")) showPolarStage(banner_, PolarStage::Solving, "Solving the stars");
        const GuideStatus guide = guider_.status().guide;
        return !cancelCapture_ && guide.liveConnection == connection_ && !guide.mount.slewing && guide.mount.tracking
            && !guide.mountNotResponding && guide.mountError.empty();
    };
    live_.capture(picture);
    capturing_ = false;
    timer_->start();
    if (picture.restorationFailed)
    {
        exposureLost_ = true;
        blocked_ = "The exposure could not be set back. Stop the preview and start it again.";
    }
    if (cancelCapture_ || picture.cancelled || !blocked_.isEmpty()) run_.stop();
    else
    {
        const double shortSide = picture.sample ? std::min(picture.native.width(), picture.native.height()) * picture.sample->solution.arcsecPerPixel / 3600 : 0;
        if (picture.sample) solved_ = Solved{picture.frame, *picture.sample};
        run_.solved(picture.sample, picture.message + (site_.simulated || run_.target().kind == SkyTarget::Star ? QString()
            : " If " + targetName(run_.target()) + " or its glare is in the picture already, you are there: close this window."), kNearShare * shortSide);
    }
    poll();
}
