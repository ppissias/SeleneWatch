// Feature-119, experimental: Ask my agent. The button and its warning, the line that says
// that an agent has access, and the two texts that the observer gives to the agent.

#include "ui/mainwindow.h"
#include "ui/occultation_watch.h"

#include "selenewatch_version.h"
#include "ui/agent_dialog.h"
#include "ui/live_agent.h"
#include "ui/manual_dialog.h"
#include "ui/timelapse_panel.h"
#include "ui/widgets/elided_label.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QTimer>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QToolButton>

void MainWindow::setupAgent(QHBoxLayout* row)
{
    liveAgent_ = new LiveAgent(*this);
    liveAgent_->setParent(this);
    agentButton_ = new QToolButton(workspaceBarWidget_);
    agentButton_->setObjectName("askMyAgentButton");
    agentButton_->setProperty("toolWindowButton", true);
    agentButton_->setText("Ask my agent…");
    agentButton_->setToolTip("Experimental: let your own AI agent set up this watch, or ask it a question about your results.");
    row->addWidget(agentButton_);
    connect(agentButton_, &QToolButton::clicked, this, &MainWindow::askMyAgent);

    // Shown on every window size and in every mode as long as the agent has access.
    agentLine_ = new QWidget(this);
    agentLine_->setObjectName("agentLine");
    auto* line = new QHBoxLayout(agentLine_);
    line->setContentsMargins(0, 0, 0, 0);
    auto* text = new ElidedLabel({}, Qt::ElideRight, agentLine_);
    text->setObjectName("agentLineText");
    text->setMinimumWidth(230);
    auto* stop = new QPushButton("Stop agent", agentLine_);
    stop->setObjectName("agentLineStop");
    stop->setToolTip("Closes the way in for your agent and ends what it is doing now. Its settings stay as they are.");
    line->addWidget(text);
    line->addWidget(stop);
    messageRow_->addWidget(agentLine_);
    agentLine_->hide();
    connect(stop, &QPushButton::clicked, this, [this] { liveAgent_->close("The observer pressed Stop agent."); });
    connect(liveAgent_, &LiveAgent::changed, this, [this, text] {
        agentLine_->setVisible(liveAgent_->isOpen());
        text->setText(liveAgent_->connected() ? "Agent connected: " + liveAgent_->lastStep() : "Agent may connect");
    });
}

void MainWindow::askMyAgent()
{
    // With an agent at work, or the window open, the warning was read already.
    if (liveAgent_->isOpen() || (agentDialog_ && agentDialog_->isVisible()))
    {
        showAgentDialog();
        return;
    }
    auto* warning = new QMessageBox(QMessageBox::Warning, "Ask my agent is experimental",
        "Ask my agent is experimental and still being tested.", QMessageBox::Cancel, this);
    warning->setObjectName("askMyAgentExperimental");
    warning->setAttribute(Qt::WA_DeleteOnClose);
    warning->setInformativeText("So far it has only been tried with a simulated camera and a simulated mount, not under a real sky.\n\n"
        "Your agent changes the camera, guiding, mask and detection settings in this window, and they stay changed. "
        "Look at what it set before you start a watch.");
    warning->setDefaultButton(warning->addButton("Continue", QMessageBox::AcceptRole));
    connect(warning, &QDialog::accepted, this, &MainWindow::showAgentDialog);
    warning->open();
}

void MainWindow::showAgentDialog()
{
    if (!agentDialog_) agentDialog_ = new AgentDialog(*liveAgent_, this);
    agentDialog_->refreshPrompts();
    agentDialog_->show();
    agentDialog_->raise();
    agentDialog_->activateWindow();
}

// Monitoring, after every question to the observer was answered: the observer's own
// start and an agent's trial. False when it did not start.
bool MainWindow::beginMonitoring()
{
    // It would reopen the camera, and with that Preview its recording would be gone.
    if (occultation_->locked())
    {
        showMessage("The recording of an occultation is switched on. Cancel it in Session → Asteroid occultation… before you start monitoring.", 10000);
        openOccultation();
        return false;
    }
    if (!activeCamera()) return session_->requestMonitoring(true);
    // Reopen with the requested controls, then read them back before any
    // evidence frame. Never assign live Preview readbacks to buffered data.
    if (!validateCameraSettings()) return false;
    bufferReadoutTimer_->stop();
    session_->stop("monitoring settings boundary", true);
    startStream(Session::Mode::Monitoring, true);
    return session_->isRunning();
}

namespace {

// What an agent must keep to itself, in both texts.
constexpr auto kPrivateFacts = "hold my name, my exact place and the serial number of my camera: do not repeat them and do not send them anywhere.";

QString nativePath(const QString& path) { return QDir::toNativeSeparators(QDir::cleanPath(path)); }

QString commandLine() { return nativePath(QCoreApplication::applicationDirPath() + "/SeleneWatchCli.exe"); }

// The last watch with a report: its folder, start, length and number of clips. Folders are named by their start.
QString lastWatch(const QString& output)
{
    QString newest;
    for (const char* target : {"moon", "sky"})
    {
        const QDir watches(output + "/events/" + target);
        for (const QString& name : watches.entryList({"session-*"}, QDir::Dirs, QDir::Name | QDir::Reversed))
        {
            if (!QFile::exists(watches.filePath(name + "/report.html"))) continue;
            if (newest.isEmpty() || name > QFileInfo(newest).fileName()) newest = watches.filePath(name);
            break;
        }
    }
    if (newest.isEmpty()) return "There is no finished watch with a report yet.";
    const QDir watch(newest);
    const auto start = QDateTime::fromString(watch.dirName().mid(8, 15) + "Z", "yyyyMMdd-HHmmsst");
    QDateTime end;
    if (QFile journal(watch.filePath("candidates.txt")); journal.open(QIODevice::ReadOnly))
    {
        journal.seek(std::max<qint64>(0, journal.size() - 65536));
        for (const QByteArray& line : journal.readAll().split('\n'))
            if (const auto time = QDateTime::fromString(QString::fromLatin1(line.left(24)), Qt::ISODateWithMs); time.isValid()) end = time;
    }
    const qsizetype clips = QDir(watch.filePath("clips")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size();
    QString text = QString("The last one is of the %1").arg(newest.contains("/events/sky/") ? "sky" : "Moon");
    if (start.isValid()) text += ", started " + start.toString("d MMMM yyyy, HH:mm") + " UTC";
    if (start.isValid() && end.isValid() && end > start) text += QString(", %1 minutes long").arg(start.secsTo(end) / 60);
    return text + QString(", with %1 %2: ").arg(clips).arg(clips == 1 ? "clip" : "clips") + nativePath(watch.filePath("report.html"));
}

} // namespace

QString LiveAgent::questionPrompt() const
{
    const QString output = window_.session_->outputRoot();
    return QString(
        "I use SeleneWatch (%1). It watches the Moon and the sky through a camera and saves the original frames around anything that happens. "
        "A find is a candidate, never a discovery: please say what was measured and what is not known.\n"
        "\n"
        "Where things are:\n"
        "- Manual: %2\n"
        "- Everything saved: %3\n"
        "- events: one folder for each watch, named by its start in UTC. report.html is the nightly report. candidates.txt is the journal: "
        "every trigger, all settings and their changes, lost frames. guiding.txt has the lock and every guide pulse. faint/faint.txt lists "
        "the possible faint flashes. clips holds one folder for each event: event.txt (times, triggers, measurements, camera settings, one "
        "line for each frame), 00_overview.png, flash-*.html, and event.ser with the original frames.\n"
        "- %4\n"
        "- recordings: whole recordings (recording.ser with recording.txt).\n"
        "- timelapses: one folder for each time-lapse, with the stacks as FITS files and timelapse.txt.\n"
        "- collab: watches together with other observers.\n"
        "- Command line: \"%5\" --help. It searches recordings again with other settings (scan), measures their noise (tune) and lists "
        "what they are (inspect). It writes into a folder of its own.\n"
        "\n"
        "Please only read these files and do not change them. event.txt, candidates.txt and the reports %6\n"
        "\n"
        "My question: ")
        .arg(SELENEWATCH_VERSION, nativePath(findPackagedManualPath()), nativePath(output), lastWatch(output), commandLine(), kPrivateFacts);
}

QString LiveAgent::setupPrompt() const
{
    const bool lapse = window_.workspace_ == WorkspaceMode::TimeLapse;
    const bool shadows = !lapse && window_.watch_ == Watch::MoonShadows;
    const bool planet = lapse && window_.timelapsePanel_->settings().preset == TimelapsePreset::Planet;
    const QString goal = lapse ? QString("a time-lapse of %1").arg(planet ? "a planet" : "the Moon")
        : shadows ? "a watch for shadows and crossings: dark outlines of planes, birds or the ISS in front of the sunlit Moon"
                  : "a watch for flashes of meteoroid impacts on the dark side of the Moon, lit only by the Earth";
    QString text = QString(
        "Please set up my telescope camera in SeleneWatch for %1. SeleneWatch is open on this computer and I am at the telescope. "
        "You look through the camera and change the settings with this command:\n"
        "\n"
        "\"%2\" live --code %3 help\n"
        "\n"
        "Start with help, then status. Every command prints JSON. Open the pictures that look saves and look at them: they show what the "
        "numbers cannot. All places are X,Y in frame pixels. A command that takes long answers \"stillRunning\"; live wait then waits for it.\n"
        "\n"
        "A good order:\n").arg(goal, commandLine(), kCodePlace);
    if (lapse)
        text += "1. status and look. Is the target in the picture, sharp, and not cut off?\n"
                "2. camera --aim on the brightest part of the target, so that nothing burns out. Prefer a short exposure and a low gain.\n"
                "3. If a mount is connected or chosen: guide connect, guide calibrate, guide on, guide report. "
                "Without a mount, do not guide.\n"
                "4. timelapse: the interval, the length of a burst, the share of frames to keep. For the Moon, an anchor on sunlit ground with "
                "craters, and alignTiles for sharper stacks when the computer is fast enough.\n"
                "5. trial takes one burst and shows its stack. Look at it, improve once or twice, then stop.\n";
    else if (shadows)
        text += "1. status and look. Is the sunlit Moon in the picture and sharp?\n"
                "2. camera --aim on the brightest sunlit ground, so that nothing burns out.\n"
                "3. If a mount is connected or chosen: guide connect, guide calibrate, guide on, guide report. "
                "Without a mount, do not guide.\n"
                "4. detect stabilizeDetection=on, so that the picture's own movement does not trigger. look --show excluded; mask what does not belong to the sky.\n"
                "5. noise, then detect with a sigma just above it.\n"
                "6. trial --seconds 120. Look at every trigger: at the Moon's edge and at craters they come from moving air, not from an object. "
                "filterLunarArtifacts=on leaves those out. Improve once or twice, until a quiet minute stays quiet.\n";
    else
        text += "1. status and look. Is the dark side of the Moon in the picture and sharp? Where is the bright crescent?\n"
                "2. If a mount is connected or chosen, calibrate first: a short exposure that shows craters on the sunlit part, "
                "guide connect, guide calibrate. Without a mount, do not guide.\n"
                "3. Expose for the dark side: camera --aim on dark ground away from the crescent. Between 5% and 15% of full scale is good, "
                "about 10% is ideal. An exposure near 33 ms or shorter keeps short flashes bright. --aim raises the gain first; when it ends near the "
                "highest gain, try nearly 33 ms with less gain and compare noiseFrameToFramePercent. The crescent may burn out.\n"
                "4. guide on. If the lock did not survive the new exposure, lock auto first. The calibration stays valid. guide report shows how well it holds.\n"
                "5. detect stabilizeDetection=on faintSearch=on. measure --limb tells how wide a point of light is.\n"
                "6. look --show excluded: the crescent and its glare should be left out (ignoreAboveShare, ignoreMarginPixels), the dark ground "
                "not. mask what does not belong to the sky, such as a tree.\n"
                "7. noise, then detect with the sigma and minPixels just above the noise.\n"
                "8. trial --seconds 120 --test-flashes 10. It watches as a real night would and draws marked test flashes. Real triggers should be "
                "rare, and the brighter test flashes found. Several triggers at one place, such as the tips of the crescent, mean that this "
                "place should be left out: raise ignoreMarginPixels or add a mask. A higher sigma gives fewer false triggers but loses faint flashes. Improve once or twice, then stop.\n";
    text += "\n"
            "Please keep to this:\n"
            "- Time under the sky is precious: every minute of setting up is a minute without a watch. Try not to take more than 5 to 10 "
            "minutes. Good enough is good; do not go on for the last bit. One trial is often enough, two at most.\n"
            "- Keep the whole field of the camera, with as much of the Moon in it as possible: something can only be caught where the camera "
            "looks. Choose a smaller ROI only for a good reason, for example when framesLost keeps growing also with enhancedFlashes=off, and tell me.\n"
            "- Set a lock only if it is necessary. The stabilization chooses its own box, and guide calibrate takes the same box when guiding "
            "has no lock yet. If you must choose a box yourself, make it large and include the Moon's edge.\n"
            "- I start the real watch myself. There is no command for it. Guiding that you turned on goes on when I start, so leave it on if it holds well.";
    text += "\n"
            "- event.txt, candidates.txt, timelapse.txt and the reports that a trial saves " + QString(kPrivateFacts) + "\n"
            "- You cannot focus or move the telescope. Tell me when that is needed, and wait for me.\n"
            "- I can use the window at the same time. status shows what is set now.\n"
            "- At the end, tell me in a few plain sentences what you chose and why, what the last trial showed, and what you are not sure about.\n";
    return text;
}
