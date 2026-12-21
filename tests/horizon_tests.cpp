#include "ui/horizon_dialog.h"
#include "ui/polar_guide_dialog.h"
#include "guiding/guider.h"
#include "recording/event_writer.h"
#include "scripted_mount.h"

#include <QtCore/QSettings>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QTabWidget>

#include <cmath>

using namespace std::chrono;

// The example balcony is fictitious. No source, network, mount or real settings.
class HorizonTest : public QObject
{
    Q_OBJECT
private slots:
    void init() { QSettings().clear(); }

    void importAndInterpolate()
    {
        QString error;
        const auto edge = importHorizonEdge("# Az Alt\r\n 0 14\n 5\t69 # wall\n350 20\n360 14\n", error);
        QVERIFY2(edge, qPrintable(error));
        auto h = parseHorizon(Horizon::pairs(*edge), {}, {}, 0, error);
        QVERIFY2(h, qPrintable(error));
        QCOMPARE(h->lower.size(), size_t{3});
        QCOMPARE(h->opening(355, 0).lower, 17.);
        QCOMPARE(h->opening(362, 0).lower, 36.);
        QCOMPARE(h->opening(0, 0).upper, 90.);
        for (auto bad : {"", "# empty", "5 10", "0 30\n360 40", "1 NaN\n2 3", "0 10\n1 2 3",
                         "-1 2\n0 3", "20 20\n361 0", "1 91\n3 40", "0 14\n4 3\ntruncated"})
        {
            QVERIFY(!importHorizonEdge(bad, error));
            QVERIFY(!error.isEmpty());
        }
        QVERIFY(!parseHorizon({}, {}, "10 10", 2, error));
        QVERIFY(!parseHorizon({}, "0 -1", {}, 0, error));
        QVERIFY(!parseHorizon({}, {}, {}, -1, error));
    }

    void balcony()
    {
        QString error;
        const auto h = parseHorizon("0 25", "180 60", "225 315\n350 10", 2, error);
        QVERIFY(h);
        const auto gap = h->opening(90, 2);
        QCOMPARE(gap.lower, 27.);
        QCOMPARE(gap.upper, 58.);
        QVERIFY(!gap.obstruction(27).isEmpty());
        QVERIFY(!gap.obstruction(58).isEmpty());
        QVERIFY(gap.obstruction(45).isEmpty());
        for (double az : {0, 360, 12, 348, 270, -1, 223, 317}) QVERIFY(h->opening(az, 2).blocked);
        for (double az : {13, 222, 318, 347}) QVERIFY(!h->opening(az, 2).blocked);
        const auto peak = parseHorizon("350 25\n10 45\n10.1 80\n10.2 45", "0 60", {}, 2, error);
        QVERIFY(peak);
        QCOMPARE(peak->opening(0, 0).lower, 35.);
        QCOMPARE(peak->opening(359, 2).lower, 38.);
        QCOMPARE(peak->opening(9, 2).lower, 82.);
        QCOMPARE(peak->opening(9, 2).obstruction(50), "No opening");
        const auto all = parseHorizon({}, {}, "0 360", 0, error);
        QVERIFY(all && all->opening(180, 0).blocked);
        Horizon balcony;
        balcony.fromAz = 315;
        balcony.toAz = 45;
        for (int az : {0, 360, 42, 318}) QVERIFY(!balcony.opening(az, 2).blocked);
        for (int az : {43, 45, 180, 315, 317}) QVERIFY(balcony.opening(az, 2).blocked);
        balcony.fromAz = 0;
        QVERIFY(!balcony.opening(15, 2).blocked);
        QVERIFY(balcony.opening(359, 2).blocked);
        balcony.fromAz = 60;
        balcony.toAz = 360;
        QVERIFY(balcony.opening(1, 2).blocked);
        QVERIFY(!balcony.opening(357, 2).blocked);
        // Issue 1.3: absent profiles stay at 0° / 90° without a phantom roof,
        // and horizontal azimuth padding stays separate from vertical altitude margin.
        Horizon openSky;
        openSky.margin = 10;
        QCOMPARE(openSky.opening(90, 10).lower, 0.);
        QCOMPARE(openSky.opening(90, 10).upper, 90.);
        QCOMPARE(openSky.opening(90, 20, 3.1).upper, 90.);
        Horizon roof;
        roof.upper = {{0, 75}, {95, 65}, {96, 75}};
        const auto wideAz = roof.opening(90, 8.0, 3.1);
        QCOMPARE(wideAz.upper, 65. - 3.1);
        const auto flatRoof = roof.opening(180, 8.0, 3.1);
        QCOMPARE(flatRoof.upper, 75. - 3.1);
    }

    void localDirections()
    {
        // Independent, airless AltAz values from Astropy 8.0.1 get_body at sea level.
        const auto north = sys_days{2025y/November/21} + 16h;
        const auto south = sys_days{2025y/June/3} + 3h;
        QVERIFY(std::abs(sunDirection(37.98, 23.73, north).azimuth - 252.36469) < 0.1);
        QVERIFY(std::abs(moonDirection(37.98, 23.73, north).azimuth - 237.68937) < 0.3);
        QVERIFY(std::abs(sunDirection(-33, 151, south).azimuth - 341.89620) < 0.1);
        QVERIFY(std::abs(moonDirection(-33, 151, south).azimuth - 75.97066) < 0.3);
        for (auto pole : {SkyDirection{0, 38}, SkyDirection{180, 33}})
        {
            const auto still = trialField(pole, pole.azimuth == 0 ? 38 : -33, 30, 12min);
            QVERIFY(std::abs(still.altitude - pole.altitude) < 1e-8);
            QVERIFY(std::abs(std::remainder(still.azimuth - pole.azimuth, 360)) < 1e-8);
        }
        QVERIFY(std::abs(trialField({90, 40}, 0, 15, 0s).altitude - 55) < 1e-8);
        QVERIFY(std::abs(trialField({90, 40}, 0, -15, 0s).altitude - 25) < 1e-8);
        QVERIFY(std::abs(trialField({270, 40}, 0, 0, 1h).altitude - 24.959) < .001);
        const auto trial = visibilityTrial(0, 0, sys_days{2025y/June/3}, {90, 40}, 15, 2min, 5min);
        QVERIFY(!trial.daylight);
        QVERIFY(std::abs(trial.spacing - 15.50137) < .001);
        QCOMPARE(trial.times[3], 9min);
        QVERIFY(std::abs(trial.fields[3].altitude - 72.256) < .001);
        const auto polar = visibilityTrial(-33, 151, south, {180, 33}, -15, 2min, 5min);
        QVERIFY(polar.daylight);
        QVERIFY(polar.spacing < .001);
    }

    void earlierSiteSettings()
    {
        ObservingSite site;
        site.latitudeDeg = -30;
        site.longitudeDeg = 50;
        QVERIFY(saveHorizon(site, {}));
        QSettings settings;
        const auto key = settings.allKeys().first();
        const QJsonArray earlier{"0 25", "0 60", "225 315", 3};
        settings.setValue(key, QJsonDocument(earlier).toJson());
        QString error;
        const auto h = loadHorizon(site, error);
        QVERIFY(h && h->fromAz == 0 && h->toAz == 360);
        QVERIFY(h->opening(270, 0).blocked);
        QCOMPARE(h->opening(90, h->margin).lower, 28.);
        auto bad = earlier;
        bad.append(-1);
        bad.append(180);
        settings.setValue(key, QJsonDocument(bad).toJson());
        QVERIFY(!loadHorizon(site, error));
        // Six-element maps keep restricting travel; the seventh stores the
        // visibility-only confirmation.
        const QJsonArray six{"0 25", "0 60", "225 315", 3, 50, 160};
        settings.setValue(key, QJsonDocument(six).toJson());
        const auto restrictive = loadHorizon(site, error);
        QVERIFY(restrictive && restrictive->fromAz == 50 && restrictive->toAz == 160 && !restrictive->visibilityOnly);
        Horizon mapped = *restrictive;
        mapped.visibilityOnly = true;
        QVERIFY(saveHorizon(site, mapped));
        const auto stored = QJsonDocument::fromJson(settings.value(key).toByteArray()).array();
        QCOMPARE(stored.size(), 7);
        QVERIFY(stored.at(6).toBool());
        const auto reloaded = loadHorizon(site, error);
        QVERIFY(reloaded && reloaded->visibilityOnly);
    }

    void editor()
    {
        ObservingSite site;
        QString error;
        QVERIFY(!loadHorizon(site, error));
        QVERIFY(!saveHorizon(site, {}));
        site.site = "Example balcony";
        site.latitudeDeg = 40;
        site.longitudeDeg = -70;
        site.heightM = 30;
        QSettings().setValue("site/focalLength", 900);
        HorizonDialog dialog(site, {});
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        auto* chart = dialog.findChild<QWidget*>("skyChart");
        auto* tabs = dialog.findChild<QTabWidget*>("horizonTabs");
        auto* lower = dialog.findChild<QPlainTextEdit*>("lowerEdge");
        auto* save = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
        QVERIFY(chart && tabs && lower && save);
        QVERIFY(tabs->tabText(0).contains("polar alignment"));
        QCOMPARE(tabs->tabText(1), QString("Obstructions (walls, roofs, trees)"));
        QCOMPARE(dialog.findChild<QLabel*>("polarTitle")->text(), QString("Polar alignment assistant"));
        QVERIFY(dialog.findChild<QLabel*>("polarSubtitle")->text().contains("knob adjustments"));
        QVERIFY(dialog.findChild<QLabel*>("skyChartTitle")->text().startsWith("Your sky tonight"));
        QCOMPARE(dialog.findChild<QLabel*>("fieldSummaryTitle")->text(), QString("Where the telescope will point"));
        auto* summary = dialog.findChild<QLabel*>("fieldSummary");
        QVERIFY(summary->text().contains("View 1 (start)") && summary->text().contains("While you adjust the knobs"));
        QVERIFY(dialog.findChild<QLabel*>("skyBodies")->text().contains("Moon: "));
        QVERIFY(dialog.findChild<QLabel*>("turnAccuracy")->text().contains("1′ error in one image"));
        QVERIFY(dialog.findChild<QLabel*>("obstructionsIntro")->text().contains("open sky"));
        auto* start = dialog.findChild<QPushButton*>("startPolar");
        QVERIFY(start && !start->isEnabled());
        // The solver may be installed on this PC; the mount is never connected here.
        const auto startReason = dialog.findChild<QLabel*>("startPolarReason")->text();
        QVERIFY2(startReason.contains("plate solving") || startReason.contains("Connect the mount"), qPrintable(startReason));
        auto* delay = dialog.findChild<QSpinBox*>("startDelay");
        auto* slider = dialog.findChild<QSlider*>("startDelaySlider");
        QVERIFY(delay && slider);
        slider->setValue(720);
        QCOMPARE(delay->value(), 720);
        delay->setValue(1440);
        QCOMPARE(slider->value(), 1440);
        slider->setValue(0);
        QCOMPARE(delay->value(), 0);
        QVERIFY(!dialog.findChild<QDoubleSpinBox*>("trialStep")->whatsThis().isEmpty());
        auto* extra = dialog.findChild<QCheckBox*>("polarExtraChecks");
        QVERIFY(extra && dialog.findChild<QPushButton*>("suggestPolarStep"));
        extra->click();
        QCOMPARE(dialog.findChild<QDoubleSpinBox*>("trialStep")->value(),7.5);
        QVERIFY(dialog.findChild<QLabel*>("fieldSummary")->text().contains("View 5"));
        extra->click();
        QCOMPARE(dialog.findChild<QDoubleSpinBox*>("trialStep")->value(),15.);
        QTest::mouseClick(chart, Qt::LeftButton, Qt::NoModifier, chart->rect().center());
        QVERIFY(dialog.findChild<QDoubleSpinBox*>("trialAzimuth")->value() > 150);
        tabs->setCurrentIndex(1);
        QTest::mouseClick(chart, Qt::LeftButton, Qt::NoModifier, chart->rect().center());
        QVERIFY(!lower->toPlainText().isEmpty());
        lower->setPlainText("0 bad");
        QVERIFY(!save->isEnabled());
        QVERIFY(dialog.findChild<QLabel*>("fieldSummary")->text().isEmpty());
        lower->setPlainText("0 25\n90 25\n115 42\n125 25\n220 25");
        auto* upper = dialog.findChild<QPlainTextEdit*>("upperEdge");
        auto* boundary = dialog.findChild<QComboBox*>("horizonBoundary");
        auto* importButton = dialog.findChild<QPushButton*>("importEdge");
        QVERIFY(upper && boundary && importButton);
        boundary->setCurrentIndex(1);
        QVERIFY(importButton->isVisible() && importButton->text().contains("upper"));
        QTemporaryDir directory;
        QFile file(directory.filePath("roof.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("0 60\n360 60\n");
        file.close();
        QTimer::singleShot(0, [&] {
            auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!picker) return;
            picker->selectFile(file.fileName());
            static_cast<QDialog*>(picker)->accept();
        });
        importButton->click();
        QCOMPARE(upper->toPlainText().trimmed(), "0 60");
        QVERIFY(lower->toPlainText().contains("115 42"));
        boundary->setCurrentIndex(2);
        QVERIFY(importButton->isHidden());
        dialog.findChild<QPlainTextEdit*>("sectors")->setPlainText("225 315\n350 10");
        dialog.findChild<QDoubleSpinBox*>("skyMargin")->setValue(3);
        auto* from = dialog.findChild<QSpinBox*>("visibleFrom");
        auto* to = dialog.findChild<QSpinBox*>("visibleTo");
        QVERIFY(from && to);
        auto drag = [chart](bool start, int dx) {
            const QPoint handle(start ? 40 : chart->width()-25, 16 + qRound((chart->height()-49) * (start ? 0.35 : 0.65)));
            QTest::mousePress(chart, Qt::LeftButton, Qt::NoModifier, handle);
            QTest::mouseMove(chart, handle + QPoint(dx, 0));
            QTest::mouseRelease(chart, Qt::LeftButton, Qt::NoModifier, handle + QPoint(dx, 0));
        };
        drag(true, 90);
        drag(false, -155);
        QVERIFY(from->value() > 0 && to->value() < 360);
        QCOMPARE(dialog.findChild<QPlainTextEdit*>("sectors")->toPlainText(), "225 315\n350 10");
        to->setValue(from->value());
        QVERIFY(!save->isEnabled());
        dialog.findChild<QPushButton*>("allAzimuths")->click();
        QCOMPARE(from->value(), 0);
        QCOMPARE(to->value(), 360);
        from->setValue(45);
        to->setValue(160);
        boundary->setCurrentIndex(0);
        QVERIFY(save->isEnabled());
        dialog.findChild<QDoubleSpinBox*>("trialAzimuth")->setValue(90);
        dialog.findChild<QDoubleSpinBox*>("trialAltitude")->setValue(35);
        const auto folder = qEnvironmentVariable("SELENEWATCH_HORIZON_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder + "/edit.png"));
        tabs->setCurrentIndex(0);
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder + "/plan.png"));
        QVERIFY(loadHorizon(site, error)->lower.empty());
        save->click();
        QVERIFY(dialog.isVisible() && !save->isEnabled());
        from->setValue(50);
        QVERIFY(save->isEnabled());
        save->click();
        to->setValue(175);
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Close)->click();
        QVERIFY(!dialog.isVisible());
        HorizonDialog reopened(site, {});
        reopened.findChild<QSpinBox*>("startDelay")->setValue(60);
        auto* start2 = reopened.findChild<QPushButton*>("startPolar");
        auto* reason = reopened.findChild<QLabel*>("startPolarReason");
        reopened.updateSolver(true);
        reopened.setEquipment("Connected · Test driver · Tracking",true,true,true);
        QVERIFY(!start2->isEnabled() && reason->text().contains("Start in"));
        QVERIFY(reopened.findChild<QLabel*>("polarMountStatus")->text().contains("Test driver"));
        QVERIFY(reopened.findChild<QPushButton*>("connectPolarMount")->isHidden());
        QVERIFY(!reopened.findChild<QPushButton*>("useMountPosition"));
        reopened.findChild<QSpinBox*>("startDelay")->setValue(0);
        reopened.findChild<QDoubleSpinBox*>("trialAzimuth")->setValue(110);
        reopened.findChild<QDoubleSpinBox*>("trialAltitude")->setValue(30);
        // Now the only check left is this plan's route at the real time of day.
        QTRY_VERIFY2(start2->isEnabled() || reason->text().startsWith("Route not clear"), qPrintable(reason->text()));
        reopened.setEquipment("Connected · Test driver · Parked",true,false,true);
        QVERIFY(!start2->isEnabled() && reason->text().contains("Connect the mount"));
        QCOMPARE(reopened.findChild<QDoubleSpinBox*>("trialAzimuth")->value(),110.);
        QCOMPARE(reopened.findChild<QDoubleSpinBox*>("trialAltitude")->value(),30.);
        QCOMPARE(reopened.findChild<QSpinBox*>("visibleFrom")->value(), 50);
        QCOMPARE(reopened.findChild<QSpinBox*>("visibleTo")->value(), 160);
        reopened.findChild<QPlainTextEdit*>("lowerEdge")->clear();
        reopened.reject();
        site.focalLengthMm = 1500;
        auto saved = loadHorizon(site, error);
        QVERIFY(saved && saved->lower.size() == 5 && saved->upper.size() == 1 && saved->sectors.size() == 2);
        QCOMPARE(saved->margin, 3.);
        QCOMPARE(QSettings().value("site/focalLength").toInt(), 900);
        site.site = "Other balcony";
        QVERIFY(loadHorizon(site, error)->lower.empty());
        site.site = "Example balcony";
        site.longitudeDeg = 70;
        QVERIFY(loadHorizon(site, error)->lower.empty());
        site.longitudeDeg = -70;
        site.heightM = 33;
        QVERIFY(loadHorizon(site, error)->lower.empty());
    }

    // The planner checklist covers the mount, home and site; a blocked map
    // offers the visibility-only confirmation; site mismatch actions only
    // read or copy values, and a predicted flip is skipped with its reason.
    void assistantChecks()
    {
        ObservingSite site;
        site.site = "Night balcony";
        site.latitudeDeg = 40;
        site.longitudeDeg = std::remainder(-duration<double>(system_clock::now().time_since_epoch()).count() / 240, 360.);
        site.heightM = 10;
        Horizon open;
        open.fromAz = 50;
        open.toAz = 175;
        open.margin = 2;
        QVERIFY(saveHorizon(site, open));
        HorizonDialog dialog(site, {});
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        for (auto* name : {"polarPreviewStatus","polarSolverStatus","polarMountStatus","polarHomeStatus",
                           "polarSiteStatus","polarViewsStatus"})
            QVERIFY2(dialog.findChild<QLabel*>(name), name);
        QVERIFY(dialog.findChild<QLabel*>("polarSiteStatus")->text().contains("Mount readings are not available"));
        QVERIFY(dialog.findChild<QLabel*>("polarHomeStatus")->text().contains("Mount readings are not available"));
        auto* chart = dialog.findChild<QWidget*>("skyChart");
        QVERIFY(chart && std::abs(chart->property("homeAltitude").toDouble()-40) < 1e-9);
        QVERIFY(std::abs(chart->property("homeAzimuth").toDouble()) < 1e-9);
        auto* visibility = dialog.findChild<QCheckBox*>("visibilityOnly");
        auto* tabs = dialog.findChild<QTabWidget*>("horizonTabs");
        auto* recommendation = dialog.findChild<QLabel*>("recommendedPlan");
        auto* action = dialog.findChild<QPushButton*>("visibilityOnlyAction");
        QVERIFY(visibility && tabs && recommendation && action);
        QVERIFY(visibility->text().contains("move through hidden sky"));
        QVERIFY(!visibility->isChecked() && !action->isHidden());
        // The map hides the pole. The action explains the difference and
        // confirms before the map becomes visibility-only.
        bool explained = false;
        QTimer::singleShot(0, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            explained = box->text().contains("Does this map describe only what the camera can see?") &&
                box->text().contains("still be in open sky");
            for (auto* button : box->buttons())
                if (box->buttonRole(button) == QMessageBox::AcceptRole) { button->click(); break; }
        });
        action->click();
        QVERIFY(explained);
        QVERIFY(visibility->isChecked());
        QCOMPARE(tabs->currentIndex(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(recommendation->text().contains("Plan 1 of"),15000);
        QTRY_VERIFY(dialog.findChild<QLabel*>("horizonMessage")->text().contains("Home is outside the observing window"));
        QVERIFY(dialog.findChild<QLabel*>("horizonMessage")->text().contains("The first exposure is at View 1."));
        QTRY_VERIFY(dialog.findChild<QLabel*>("polarViewsStatus")->text().contains("All 3 planned views are in open sky"));
        auto* recommend = dialog.findChild<QPushButton*>("recommendViews");
        QVERIFY(recommend && recommend->text().contains("1 of"));
        dialog.reject();

        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        scripted::Script script;
        script.fault = scripted::Script::Sequence;
        script.live = true;
        guider.requestConnect([&script] { return std::make_unique<scripted::TestMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,3000);
        ObservingSite mismatch = site;
        mismatch.site = "Scripted balcony";
        mismatch.longitudeDeg = script.longitude+0.1;
        QVERIFY(saveHorizon(mismatch, open));
        HorizonDialog live(mismatch, {}, nullptr, &guider);
        live.show();
        live.updateSolver(true);
        live.setEquipment("Connected · Test mount · Tracking",true,true,true);
        auto* siteRow = live.findChild<QLabel*>("polarSiteStatus");
        auto* homeRow = live.findChild<QLabel*>("polarHomeStatus");
        QTRY_VERIFY2(siteRow->text().contains("Site mismatch"), "The site row did not show the mismatch");
        QVERIFY(siteRow->text().contains("exceeds 0.05°") && siteRow->text().contains("Saved site"));
        QVERIFY(siteRow->text().contains("east positive"));
        QTRY_VERIFY(homeRow->text().contains("Confirmed at pole home"));
        auto* copy = live.findChild<QPushButton*>("copySavedSite");
        auto* use = live.findChild<QPushButton*>("useMountSite");
        QVERIFY(copy && use && copy->isVisible() && use->isVisible() && use->isEnabled());
        copy->click();
        QCOMPARE(QGuiApplication::clipboard()->text(),
            QString("40.000000, %1").arg(*mismatch.longitudeDeg,0,'f',6));
        double newLatitude = 0, newLongitude = 0;
        bool requested = false;
        QObject::connect(&live,&HorizonDialog::siteFromMountRequested,&live,[&](double a, double b) {
            requested = true;
            newLatitude = a;
            newLongitude = b;
        });
        QTimer::singleShot(0, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            for (auto* button : box->buttons())
                if (box->buttonRole(button) == QMessageBox::AcceptRole) { button->click(); break; }
        });
        use->click();
        QVERIFY(requested);
        QCOMPARE(newLatitude, 40.0);
        QCOMPARE(newLongitude, script.longitude);
        QCOMPARE(script.sent.load(), 0);
        QCOMPARE(script.pulses.load(), 0);
        live.reject();

        ObservingSite matching = site;
        matching.site = "Scripted night";
        matching.longitudeDeg = script.longitude;
        Horizon all;
        QVERIFY(saveHorizon(matching, all));
        script.flipAt = script.checking.load()+1;
        HorizonDialog planned(matching, {}, nullptr, &guider);
        planned.show();
        planned.updateSolver(true);
        planned.setEquipment("Connected · Test mount · Tracking",true,true,true);
        auto* planText = planned.findChild<QLabel*>("recommendedPlan");
        QTRY_VERIFY_WITH_TIMEOUT(planText->text().contains("Driver check passed"),15000);
        QVERIFY2(planText->text().contains("Plan 2 of"),qPrintable(planText->text()));
        QVERIFY2(planText->text().contains("Skipped plan 1: View 1 would cause a meridian flip"),
            qPrintable(planText->text()));
        QVERIFY(planText->text().contains("altitude") && planText->text().contains("nearest planned field"));
        auto* recommend2 = planned.findChild<QPushButton*>("recommendViews");
        QVERIFY(recommend2->text().contains("2 of"));
        // Issue 1.2: starting a live run hands off the planner's verified home reading.
        std::optional<MountPointing> handedHome;
        QObject::connect(&planned,&HorizonDialog::startRequested,&planned,[&](const PolarPlan&, std::optional<MountPointing> home) {
            handedHome = home;
        });
        auto* startPlanned = planned.findChild<QPushButton*>("startPolar");
        QTRY_VERIFY_WITH_TIMEOUT(startPlanned->isEnabled(),5000);
        startPlanned->click();
        QVERIFY(handedHome && handedHome->hourAngleDeg && std::abs(*handedHome->hourAngleDeg + 90) <= 1);
        QCOMPARE(script.sent.load(), 0);
        planned.reject();
    }

    // At local midnight the Sun is far below the horizon at 40° N all year,
    // so the start depends only on the plan and the equipment.
    void startAtNight()
    {
        ObservingSite site;
        site.site = "Night balcony";
        site.latitudeDeg = 40;
        site.longitudeDeg = std::remainder(-duration<double>(system_clock::now().time_since_epoch()).count() / 240, 360.);
        site.heightM = 10;
        Horizon open;
        open.fromAz = 50;
        open.toAz = 175;
        open.margin = 2;
        QVERIFY(saveHorizon(site, open));
        HorizonDialog dialog(site, {});
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        auto* start = dialog.findChild<QPushButton*>("startPolar");
        auto* reason = dialog.findChild<QLabel*>("startPolarReason");
        auto* step = dialog.findChild<QDoubleSpinBox*>("trialStep");
        auto* note = dialog.findChild<QLabel*>("turnExplanation");
        QVERIFY(start && reason && step && note && note->isHidden());
        dialog.updateSolver(true);
        dialog.setEquipment("Connected · Test driver · Tracking", true, true, true);
        dialog.findChild<QPushButton*>("suggestPolarStep")->click();
        QVERIFY2(note->isVisible() && note->text().contains("widest clear turn") && note->text().contains("At "),
            qPrintable(note->text()));
        QVERIFY(step->value() >= 10 && step->value() < 45);
        QTRY_VERIFY2(start->isEnabled(), qPrintable(reason->text()));
        QVERIFY(dialog.findChild<QLabel*>("turnAccuracy")->text().contains("1′ error in one image"));
        QVERIFY(dialog.findChild<QLabel*>("skyBodies")->text().contains("below the horizon (safe)"));
        const auto folder = qEnvironmentVariable("SELENEWATCH_HORIZON_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder + "/assistant.png"));
        bool requested = false;
        connect(&dialog, &HorizonDialog::startRequested, &dialog, [&](const PolarPlan& plan) {
            requested = true;
            QCOMPARE(plan.horizon.fromAz, 50);
            QCOMPARE(std::abs(plan.step), step->value());
        });
        start->click();
        QVERIFY(requested);
        // Any change to the plan hides the explanation.
        dialog.findChild<QDoubleSpinBox*>("trialAltitude")->setValue(dialog.findChild<QDoubleSpinBox*>("trialAltitude")->value() + 1);
        QVERIFY(note->isHidden());

        QString guideProblem;
        bool guided = false;
        QTimer::singleShot(0, &dialog, [&] {
            auto* how = dynamic_cast<PolarGuideDialog*>(QApplication::activeModalWidget());
            if (!how) return;
            guided = true;
            auto* heading = how->findChild<QLabel*>("polarGuideHeading");
            auto* next = how->findChild<QPushButton*>("polarGuideNext");
            auto* back = how->findChild<QPushButton*>("polarGuideBack");
            auto* play = how->findChild<QPushButton*>("polarGuidePlay");
            bool method = false;
            for (auto* label : how->findChildren<QLabel*>())
                method |= label->text().contains("plate solving") && label->text().contains("does not time star drift");
            if (!method) guideProblem = "The method line is missing.";
            if (!heading->text().startsWith("1 ·") || back->isEnabled()) guideProblem = "Step 1 is wrong.";
            for (int i = 0; i < PolarGuideDialog::kSteps; ++i)
            {
                if (!folder.isEmpty()) how->grab().save(folder + QString("/how-%1.png").arg(i + 1));
                if (i + 1 < PolarGuideDialog::kSteps) next->click();
            }
            if (!heading->text().contains("Within goal") || next->isEnabled() || !back->isEnabled())
                guideProblem = "Step 5 is wrong: " + heading->text();
            play->click();
            if (how->step() != 0) guideProblem = "Play did not restart.";
            if (!QTest::qWaitFor([how] { return how->step() == 1; }, 8000)) guideProblem = "Play did not advance.";
            how->accept();
        });
        dialog.findChild<QPushButton*>("polarHowItWorks")->click();
        QVERIFY(guided);
        QVERIFY2(guideProblem.isEmpty(), qPrintable(guideProblem));

        dialog.reject();
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_DontUseNativeDialogs);
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    QTemporaryDir root;
    if (!root.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
    app.setOrganizationName("SeleneWatchTests");
    app.setApplicationName("HorizonTest");
    HorizonTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "horizon_tests.moc"
