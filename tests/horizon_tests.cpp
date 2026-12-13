#include "ui/horizon_dialog.h"

#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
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
        auto h = parseHorizon("# Az Alt\r\n 0 14\n 5\t69 # wall\n350 20\n360 14\n", {}, {}, 0, error, true);
        QVERIFY2(h, qPrintable(error));
        QCOMPARE(h->lower.size(), size_t{3});
        QCOMPARE(h->opening(355, 0).lower, 17.);
        QCOMPARE(h->opening(362, 0).lower, 36.);
        QCOMPARE(h->opening(0, 0).upper, 90.);
        for (auto bad : {"", "# empty", "5 10", "0 30\n360 40", "1 NaN\n2 3", "0 10\n1 2 3",
                         "-1 2\n0 3", "20 20\n361 0", "1 91\n3 40", "0 14\n4 3\ntruncated"})
        {
            QVERIFY(!parseHorizon(bad, {}, {}, 2, error, true));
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
        QTest::mouseClick(chart, Qt::LeftButton, Qt::NoModifier, chart->rect().center());
        QVERIFY(dialog.findChild<QDoubleSpinBox*>("trialAzimuth")->value() > 150);
        tabs->setCurrentIndex(1);
        QTest::mouseClick(chart, Qt::LeftButton, Qt::NoModifier, chart->rect().center());
        QVERIFY(!lower->toPlainText().isEmpty());
        lower->setPlainText("0 bad");
        QVERIFY(!save->isEnabled());
        QVERIFY(dialog.findChild<QLabel*>("fieldSummary")->text().isEmpty());
        lower->setPlainText("0 25\n90 25\n115 42\n125 25\n220 25");
        dialog.findChild<QPlainTextEdit*>("upperEdge")->setPlainText("0 60");
        dialog.findChild<QPlainTextEdit*>("sectors")->setPlainText("225 315\n350 10");
        dialog.findChild<QDoubleSpinBox*>("skyMargin")->setValue(3);
        QVERIFY(save->isEnabled());
        const auto folder = qEnvironmentVariable("SELENEWATCH_HORIZON_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder + "/edit.png"));
        tabs->setCurrentIndex(0);
        dialog.findChild<QDoubleSpinBox*>("trialAzimuth")->setValue(90);
        dialog.findChild<QDoubleSpinBox*>("trialAltitude")->setValue(35);
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder + "/plan.png"));
        QVERIFY(loadHorizon(site, error)->lower.empty());
        save->click();
        QCOMPARE(dialog.result(), QDialog::Accepted);
        HorizonDialog reopened(site, {});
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
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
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
