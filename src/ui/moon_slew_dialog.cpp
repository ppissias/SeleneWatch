#include "ui/moon_slew_dialog.h"

#include "mounts/slew_watch.h"
#include "sky/moon_position.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

#include <cmath>

using namespace std::chrono;
using State = MoonSlew::State;

namespace {

// Closer than this the whole Moon is in any picture that shows it at all.
constexpr double kOnTheMoonDegrees = 0.1;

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

MoonSlewDialog::MoonSlewDialog(MoonPlace place, Guider& guider, std::function<QString()> unavailable,
    PolarAlignmentDialog::Input live, QWidget* parent)
    : QDialog(parent), place_(place), guider_(guider), unavailable_(std::move(unavailable)), live_(std::move(live))
    , connection_(guider.status().guide.liveConnection), run_(guider, place, connection_)
{
    const bool practice = place_.simulated;
    setObjectName("moonSlewDialog");
    setWindowTitle(practice ? "Go to the Moon · Simulation" : "Go to the Moon");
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
    auto* title = line(practice ? "Simulation  ·  Only the telescope simulator moves" : "The telescope will move by itself", "moonTitle");
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    if (!practice) title->setStyleSheet("color: #cf4536;");
    line(practice ? "Everything works as with a real mount, but the mount is a program and the stars are drawn. The drawn sky has no Moon."
        : "Stay at the telescope and watch the tube, the counterweight and the cables the whole time. STOP works at any time. "
          "If the telescope does not stop, switch the mount off.", "moonIntro");
    banner_ = makePolarBanner("moonBanner");
    layout->addWidget(banner_);
    steps_ = new QLabel;
    steps_->setObjectName("moonSteps");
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
    moon_ = fact("The Moon", "moonWhere");
    mount_ = fact("The mount", "moonMount");
    off_ = fact("The mount is off by", "moonOff");
    off_->setToolTip("From where the mount says it looks to where the stars show that it looks. The slew takes this into account. "
        "Nothing is changed in the mount.");
    way_ = fact("Way to the Moon", "moonWay");
    side_ = line({}, "moonSide");
    QFont large = side_->font();
    large.setPointSizeF(large.pointSizeF() * 1.25);
    large.setBold(true);
    side_->setFont(large);
    side_->setMinimumHeight(2 * QFontMetrics(large).lineSpacing());

    confirm_ = new QCheckBox(practice ? "I read the warning. Only the simulator will move."
        : "I looked at the whole way: tube, counterweight and cables are free, also if the mount\nturns over to its other side. I stay beside it.");
    confirm_->setObjectName("moonConfirm");
    confirm_->setToolTip("SeleneWatch knows where the telescope ends, but not which way the mount turns, and it cannot see the tripod or the pier.");
    layout->addWidget(confirm_);
    if (live_.camera) layout->addWidget(camera_ = new PolarCameraBox(*live_.camera));
    if (practice)
    {
        prepare_ = new QPushButton("Prepare the simulator");
        prepare_->setObjectName("moonPrepare");
        prepare_->setAutoDefault(false);
        prepare_->setToolTip("Gives the telescope simulator your place, switches its tracking on and turns it to pole home.");
        connect(prepare_, &QPushButton::clicked, this, [this] { live_.simulation->toPoleHome(); });
        layout->addWidget(prepare_, 0, Qt::AlignLeft);
    }
    status_ = line({}, "moonStatus");
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    status_->setMinimumHeight(3 * status_->fontMetrics().lineSpacing());
    auto* details = new CollapsibleSection("Details");
    details->setObjectName("moonDetails");
    log_ = new QPlainTextEdit;
    log_->setObjectName("moonLog");
    log_->setReadOnly(true);
    log_->setMaximumHeight(110);
    log_->setMaximumBlockCount(200);
    details->contentLayout()->addWidget(log_);
    layout->addWidget(details);

    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    action_ = new QPushButton("Solve the stars here");
    action_->setObjectName("moonAction");
    stop_ = new QPushButton("STOP");
    stop_->setObjectName("moonStop");
    stop_->setToolTip("Stops the telescope. While nothing moves, it ends the present step.");
    stop_->setStyleSheet("QPushButton { background: #b32628; color: white; font-weight: bold; }");
    stop_->setMinimumWidth(190);
    QFont stopFont = stop_->font();
    stopFont.setPointSizeF(stopFont.pointSizeF() * 1.6);
    stopFont.setBold(true);
    stop_->setFont(stopFont);
    close_ = new QPushButton("Close");
    close_->setObjectName("moonClose");
    for (auto* button : {action_, stop_, close_})
    {
        button->setMinimumHeight(52);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    connect(action_, &QPushButton::clicked, this, &MoonSlewDialog::act);
    connect(stop_, &QPushButton::clicked, this, &MoonSlewDialog::stop);
    connect(close_, &QPushButton::clicked, this, &MoonSlewDialog::reject);
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &MoonSlewDialog::poll);
    timer_->start(100);
    installControlHelp(this);
    poll();
}

void MoonSlewDialog::record(const QString& text)
{
    log_->appendPlainText(QDateTime::currentDateTimeUtc().toString("HH:mm:ss 'UTC'   ") + text);
}

void MoonSlewDialog::tell(PolarStage stage, const QString& headline, const QString& text)
{
    showPolarStage(banner_, stage, headline);
    status_->setText(text);
}

void MoonSlewDialog::act()
{
    if (!ended_.isEmpty() || capturing_ || !live_.unavailable().isEmpty()) return;
    stopPressed_ = false;
    if (run_.state() == State::Approval)
    {
        if (!confirm_->isChecked()) return;
        record("Slew approved.");
        live_.discardCalibration();
        run_.approve();
    }
    else if (run_.state() == State::Idle)
    {
        confirm_->setChecked(false);
        run_.look();
    }
    poll();
}

void MoonSlewDialog::stop()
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

void MoonSlewDialog::reject()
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

bool MoonSlewDialog::onTheMoon() const
{
    return run_.state() == State::Approval && run_.plan()->aim.moonFromCamera <= kOnTheMoonDegrees;
}

// The sentence about the side of the pier, which the observer must not overlook.
void MoonSlewDialog::showSides()
{
    const auto& plan = run_.plan();
    const State state = run_.state();
    const bool wanted = plan && plan->aim.problem.isEmpty() && (state == State::Approval || state == State::Moving
        || (state == State::Checking && confirm_->isChecked()));
    QString text;
    if (wanted && plan->flips())
        text = QString("⚠ The mount will turn over to its other side of the pier (from %1 to %2). The tube makes a long way.")
            .arg(pierSideName(plan->mount.pier), pierSideName(*plan->mount.destination));
    else if (wanted && plan->mayFlip())
        text = "⚠ The driver does not say whether the mount changes its side of the pier. Expect that it turns over.";
    else if (wanted && plan->mount.pier != PierSide::NotApplicable) text = "The mount stays on its side of the pier.";
    side_->setText(text);
    side_->setStyleSheet(text.startsWith("⚠") ? "color: #e0572f;" : QString());
}

void MoonSlewDialog::showPlan()
{
    const auto now = system_clock::now();
    const SkyDirection moon = topocentricMoon(geocentricMoon(now), place_.latitude, place_.longitude).direction;
    moon_->setText(moon.altitude < 0 ? "Below the horizon" : directionText(moon));
    const GuideStatus guide = guider_.status().guide;
    mount_->setText(!guide.mountConnected ? "Not connected" : QString::fromStdString(guide.mountName)
        + (guide.mount.slewing ? " · moving" : guide.mount.tracking ? " · tracking" : " · not tracking"));
    const auto& plan = run_.plan();
    off_->setText(plan ? angle(plan->aim.mountOff) : "Not known yet");
    if (!plan || !plan->aim.problem.isEmpty()) way_->setText("—");
    else if (run_.state() == State::Moving && guide.setupPosition)
        way_->setText(QString("%1 left of %2").arg(angle(mountDistance(guide.setupPosition->raDeg, guide.setupPosition->decDeg,
            plan->aim.target.raDeg, plan->aim.target.decDeg)), angle(plan->travel)));
    else way_->setText(angle(plan->travel));
    showSides();
}

void MoonSlewDialog::poll()
{
    if (capturing_) return;
    if (ended_.isEmpty())
    {
        ended_ = unavailable_();
        if (ended_.isEmpty() && (!connection_ || guider_.status().guide.liveConnection != connection_))
            ended_ = "The connection of the mount changed. Close this window and open it again.";
        if (!ended_.isEmpty())
        {
            record(ended_);
            if (run_.busy()) run_.stop();
        }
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
    const QString still = ended_.isEmpty() ? live_.unavailable() : ended_;
    const bool rest = state == State::Idle || state == State::Approval;
    action_->setText(state == State::Approval ? "Slew to the Moon" : run_.arrived() || run_.plan() ? "Solve again here" : "Solve the stars here");
    action_->setEnabled(rest && still.isEmpty() && (state != State::Approval || confirm_->isChecked()));
    confirm_->setEnabled(state == State::Approval);
    if (camera_) camera_->setEnabled(rest && ended_.isEmpty());
    if (prepare_) prepare_->setEnabled(state == State::Idle && ended_.isEmpty());
    steps_->setText(polarStepsText({"Solve the stars", "Read the warning", "Slew", "Look at the picture"},
        run_.arrived() || onTheMoon() ? 3 : state == State::Moving || state == State::Stopping ? 2 : state == State::Approval ? 1 : 0));
    switch (state)
    {
    case State::Idle:
        if (changed) record(run_.arrived() ? "The slew has finished." : run_.message().isEmpty() ? "Ready." : run_.message());
        if (!still.isEmpty()) tell(PolarStage::Attention, "Needs your attention", still);
        else if (run_.arrived())
            tell(PolarStage::Adjust, "The slew has finished", place_.simulated
                ? "The drawn sky has no Moon. Press Solve again here to see how far the middle of the picture is from it."
                : "Close this window and look at the picture. If the Moon is not in it, press Solve again here: beside the Moon the stars show the way exactly.");
        else if (!run_.message().isEmpty()) tell(PolarStage::Attention, "The telescope stands still", run_.message());
        else if (const QString problem = moonSlewProblem(place_, system_clock::now()); !problem.isEmpty())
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
        const MoonAim& aim = run_.plan()->aim;
        if (changed)
            record(QString("Stars solved. The mount is off by %1. The Moon is %2 from the middle of the picture, %3.")
                .arg(angle(aim.mountOff), angle(aim.moonFromCamera), directionText(aim.moon)));
        const bool there = onTheMoon();
        tell(there ? PolarStage::Adjust : PolarStage::Attention, there ? "The telescope looks at the Moon" : "Read the warning, then approve the slew",
            !run_.message().isEmpty() ? run_.message()
            : there ? QString("The middle of the picture is %1 from the middle of the Moon. No slew is needed.").arg(angle(aim.moonFromCamera))
            : QString("The Moon is %1 from the middle of the picture. SeleneWatch does not know which way the mount turns.").arg(angle(aim.moonFromCamera)));
        break;
    }
    case State::Moving:
        if (changed)
        {
            record("Slewing to the Moon.");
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

void MoonSlewDialog::capture()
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
    picture.simulated = place_.simulated;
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
    if (picture.restorationFailed) ended_ = "The exposure could not be set back. Stop the preview and start it again.";
    if (cancelCapture_ || picture.cancelled || !ended_.isEmpty()) run_.stop();
    else run_.solved(picture.sample, picture.message + (place_.simulated ? QString()
        : " If the Moon or its glare is in the picture already, you are there: close this window."));
    poll();
}
