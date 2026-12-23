#include "tests/watch_scenario_station.h"

#include "display/local_lunar_solver.h"
#include "settings/site_settings.h"
#include "settings/watch_settings.h"
#include "tests/watch_scenario_sky.h"
#include "ui/collab_dialog.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace {

void say(const QString& event, QJsonObject fields = {})
{
    fields.insert("event", event);
    fields.insert("utc_ms", static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    std::cout << QJsonDocument(fields).toJson(QJsonDocument::Compact).constData() << std::endl;
}

class Station : public QObject
{
public:
    Station(const ScenarioTelescope& telescope, const QString& folder)
        : telescope_(telescope), folder_(folder),
          camera_(telescope, drawScenarioMoon(telescope, QDateTime::currentMSecsSinceEpoch())),
          window_(std::make_unique<MainWindow>(nullptr, folder + "/output", camera_.api()))
    {
        window_->setLunarMapDirectory(defaultLunarMapDirectory());
        window_->show();
        auto* source = child<QComboBox>("sourceComboBox");
        source->setCurrentIndex(source->findData("zwo"));
        connect(&watch_, &QTimer::timeout, this, &Station::look);
        watch_.start(100);
        say("ready");
    }

    void command(const QJsonObject& json)
    {
        const QString what = json["cmd"].toString();
        if (what == "join") join(json["url"].toString(), json["invite"].toString());
        else if (what == "monitor")
        {
            // Can be changed only while nothing runs.
            if (telescope_.testingTools) child<QAction>("testingToolsAction")->setChecked(true);
            child<QPushButton>("startButton")->click();
        }
        else if (what == "lock") lockWanted_ = true;
        else if (what == "flashes")
        {
            QList<ScenarioFlash> flashes;
            for (const auto& flash : json["flashes"].toArray()) flashes.append(ScenarioFlash::fromJson(flash.toObject()));
            camera_.setFlashes(flashes);
        }
        else if (what == "blip")
        {
            auto* preview = child<PreviewWidget>("previewWidget");
            QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->rect().center());
            child<QDoubleSpinBox>("blipAmplitudeSpinBox")->setValue(150);
            auto* inject = child<QPushButton>("injectBlipButton");
            const auto place = preview->selectedPosition();
            if (!inject->isEnabled())
                say("problem", {{"text", QString("The test flash cannot be used. Place chosen: %1").arg(place ? "yes" : "no")}});
            inject->click();
            say("blip", {{"text", child<QLabel>("blipPositionLabel")->text()}});
        }
        else if (what == "finish") finishing_ = true;
        else say("problem", {{"text", "Unknown command " + what}});
    }

private:
    template <typename T> T* child(const char* name) const { return window_->findChild<T*>(QLatin1String(name)); }
    [[nodiscard]] bool monitoring() const { return child<QPushButton>("monitoringButton")->text().startsWith("Stop"); }

    void join(const QString& url, const QString& invite)
    {
        child<QAction>("collabAction")->trigger();
        dialog_ = window_->findChild<CollabDialog*>();
        const auto edit = [this](const char* name) { return dialog_->findChild<QLineEdit*>(QLatin1String(name)); };
        edit("collabClientUrl")->setText(url);
        edit("collabClientInvite")->setText(invite);
        edit("collabClientNickname")->setText(telescope_.name);
        edit("collabClientSite")->setText(telescope_.site);
        auto* role = dialog_->findChild<QComboBox*>("collabClientRole");
        role->setCurrentIndex(role->findData(static_cast<int>(telescope_.role == "compare" ? CollabRole::Compare : CollabRole::Recover)));
        dialog_->findChild<QPushButton*>("collabClientJoinBtn")->click();
    }

    // Tells the runner when something has changed, and presses the next button
    // as soon as it can be pressed.
    void look()
    {
        tell("monitoring", monitoring());
        if (!monitoringWanted_ && child<QPushButton>("monitoringButton")->isEnabled())
        {
            monitoringWanted_ = true;
            child<QPushButton>("monitoringButton")->click();
        }
        const QString coordinates = child<QLabel>("lunarCoordsStatusLabel")->text();
        tell("locked", coordinates.startsWith("Locked ("));
        if (coordinates.startsWith("Not solved:") || coordinates.startsWith("Lost")) sayOnce("lock_problem", coordinates);
        if (auto* solve = child<QPushButton>("determineLunarCoordsButton"); lockWanted_ && monitoring() && solve->isEnabled())
        {
            lockWanted_ = false;
            solve->click();
        }
        if (dialog_)
        {
            tell("joined", dialog_->observerClient()->isLive() && dialog_->acceptsNewDetections());
            if (!dialog_->clientReportPath().isEmpty()) sayOnce("report", dialog_->clientReportPath());
        }
        if (QWidget* box = QApplication::activeModalWidget())
        {
            const auto* message = qobject_cast<QMessageBox*>(box);
            sayOnce("problem", "A window waits for an answer: " + (message ? message->text() : box->windowTitle()));
        }
        if (finishing_) finish();
    }

    void finish()
    {
        if (monitoring())
        {
            if (!stopClicked_) child<QPushButton>("monitoringButton")->click();
            stopClicked_ = true;
            return;
        }
        // The nightly report is written after the last clip.
        if (++ticksAfterStop_ < 30) return;
        watch_.stop();
        saveMyStation();
        window_->close();
        window_.reset();
        if (!camera_.saveFrameList(folder_ + "/camera_frames.csv")) say("problem", {{"text", "The list of frames could not be saved."}});
        say("finished");
        QCoreApplication::exit(0);
    }

    // What the My Station tab holds at the end of the night (Feature-98).
    void saveMyStation()
    {
        QJsonArray highlights, history;
        if (dialog_)
        {
            const CollabStationActivity& activity = dialog_->stationActivity();
            for (const auto& h : activity.highlights())
                highlights.append(QJsonObject{{"event_id", h.eventId}, {"text", h.headline + " | " + h.details}});
            for (const auto& line : activity.history())
                history.append(QJsonObject{{"category", static_cast<int>(line.category)}, {"problem", line.problem},
                    {"station", line.station}, {"what", line.what}, {"result", line.result}, {"event_id", line.eventId}});
        }
        QFile file(folder_ + "/my_station.json");
        if (!file.open(QIODevice::WriteOnly)
            || file.write(QJsonDocument(QJsonObject{{"highlights", highlights}, {"history", history}}).toJson()) < 0)
            say("problem", {{"text", "What My Station shows could not be saved."}});
    }

    void tell(const QString& what, bool on)
    {
        if (states_.value(what) == on) return;
        states_[what] = on;
        say(what, {{"on", on}, {"text", what == "locked" ? child<QLabel>("lunarCoordsStatusLabel")->text() : QString{}}});
    }
    void sayOnce(const QString& event, const QString& text)
    {
        if (said_.value(event) == text) return;
        said_[event] = text;
        say(event, {{"text", text}});
    }

    const ScenarioTelescope telescope_;
    const QString folder_;
    ScenarioCamera camera_;
    std::unique_ptr<MainWindow> window_;
    CollabDialog* dialog_{nullptr};
    QTimer watch_;
    QMap<QString, bool> states_;
    QMap<QString, QString> said_;
    bool monitoringWanted_{false};
    bool lockWanted_{false};
    bool finishing_{false};
    bool stopClicked_{false};
    int ticksAfterStop_{0};
};

} // namespace

int runScenarioStation(int argc, char* argv[], const QString& folder)
{
    QFile file(folder + "/station.json");
    if (!file.open(QIODevice::ReadOnly)) return 3;
    const auto telescope = ScenarioTelescope::fromJson(QJsonDocument::fromJson(file.readAll()).object());

    // The observer's settings are never read or changed: this station has a
    // file of its own.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder + "/settings");
    QCoreApplication::setOrganizationName("SeleneWatch");
    QCoreApplication::setApplicationName("WatchScenario");
    QApplication app(argc, argv);

    ObservingSite site;
    site.observer = telescope.name.toStdString();
    site.site = telescope.site.toStdString();
    site.telescope = "TEST";
    site.apertureMm = telescope.apertureMm;
    site.focalLengthMm = telescope.focalLengthMm(QDateTime::currentMSecsSinceEpoch());
    site.pixelSizeUm = 3.75;
    saveObservingSite(site);
    saveWatch(Watch::MoonFlashes);
    auto detection = savedDetectionSettings(Watch::MoonFlashes);
    detection.stabilizeDetection = true;
    detection.sigma = telescope.threshold;
    saveDetectionSettings(Watch::MoonFlashes, detection);
    auto capture = savedCaptureSettings(Watch::MoonFlashes);
    capture.postSeconds = telescope.postSeconds;
    capture.maxPostSeconds = std::max(10.0, telescope.postSeconds + 3);
    saveCaptureSettings(Watch::MoonFlashes, capture);

    Station station(telescope, folder);
    std::thread([&station] {
        for (std::string line; std::getline(std::cin, line);)
            QMetaObject::invokeMethod(&station, [&station, line] {
                station.command(QJsonDocument::fromJson(QByteArray::fromStdString(line)).object());
            }, Qt::QueuedConnection);
        // The runner has gone. Nothing here is worth keeping.
        std::_Exit(4);
    }).detach();
    const int result = app.exec();
    std::cout.flush();
    std::_Exit(result); // The thread above still waits for a line.
}
