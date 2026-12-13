#include "ui/polar_alignment_dialog.h"
#include "ui/horizon_dialog.h"

#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>

#include <cmath>

namespace {
using namespace std::chrono;

// Two simulated balconies without a view of the pole. Generated independently
// using ERFA pmat76 and gmst82 and rigid rotations in the mount's base frame.
// Axis elevation starts 27' high in the north and 27' low in the south.
// Base heading starts 42' east in the north, 42' west in the south.
// Mid-exposure times are 0, 120, 240, 540 and 660 s from 2026-03-20 00:00 UTC.
// The last two solves represent a partial and then complete base correction.
PolarPlan balcony(bool south = false)
{
    PolarPlan plan{south ? -35. : 40., south ? -10. : 10., {south ? 290. : 110.,30},
        south ? -15. : 15., 2min,5min,{}};
    plan.horizon.lower[0] = 20;
    plan.horizon.upper[0] = 60;
    plan.horizon.fromAz = south ? 270 : 90;
    plan.horizon.toAz = south ? 340 : 160;
    return plan;
}

std::vector<PolarSample> observations(bool south = false)
{
    const StarSolution north[] = {
        {242.048672129, 5.490171459, 1, -46.179809375, false},
        {227.065639268, 5.529744201, 1, -46.012782868, false},
        {212.081190537, 5.612525738, 1, -45.862205366, false},
        {212.413608194, 6.104050260, 1, -46.100354435, false},
        {212.503273834, 6.240828952, 1, -46.167163499, false}};
    const StarSolution southern[] = {
        {112.664286449, -2.474206211, 1, 129.466317161, true},
        {127.661228975, -2.623089744, 1, 129.515842156, true},
        {142.659858351, -2.779854147, 1, 129.526722060, true},
        {142.374022612, -2.657521488, 1, 128.967150951, true},
        {142.295514646, -2.624714194, 1, 128.811792865, true}};
    std::vector<PolarSample> shots;
    for (int t : {0,120,240,540,660})
    {
        const auto exposure = shots.size() == 1 ? 6s : 2s;
        const auto elapsed = seconds(t) + exposure/2;
        shots.push_back({(south ? southern : north)[shots.size()], sys_days{2026y/March/20}+elapsed,
            steady_clock::time_point{} + elapsed, double(exposure.count())});
    }
    return shots;
}
} // namespace

// Geometry, rejection and manual workflow against fixed independent solves.
class PolarTest : public QObject
{
    Q_OBJECT
private slots:
    void recoverAndAdjust()
    {
        for (bool south : {false,true})
        {
            const auto plan = balcony(south);
            const auto data = observations(south);
            const auto shots = std::span(data);
            const auto first = measurePolar(plan,shots.first(1));
            QVERIFY2(first.problem.isEmpty(), qPrintable(first.problem));
            QVERIFY(std::abs(first.field.altitude-30) < 0.0001);
            QVERIFY(std::abs(first.field.azimuth-plan.first.azimuth) < 0.0001);
            const auto hint = polarHint(plan,plan.first,data[0].utc-1s);
            QVERIFY(std::abs(hint.raDeg-data[0].solution.raDeg) < 0.0001);
            QVERIFY(std::abs(hint.decDeg-data[0].solution.decDeg) < 0.0001);
            QVERIFY(!measurePolar(plan,shots.first(2)).correction);
            const auto result = measurePolar(plan,shots.first(3));
            QVERIFY2(result.correction,qPrintable(result.problem));
            const double sign = south ? 1 : -1;
            QVERIFY(std::abs(result.correction->total-(south ? 43.808 : 41.920)) < 0.01);
            QVERIFY(std::abs(result.correction->raise-sign*27) < 0.01);
            QVERIFY(std::abs(result.correction->east-sign*42) < 0.01);
            const auto partial = measurePolar(plan,shots.first(4));
            QVERIFY2(partial.correction,qPrintable(partial.problem));
            QVERIFY(std::abs(partial.correction->raise-sign*6) < 0.01);
            QVERIFY(std::abs(partial.correction->east-sign*9) < 0.01);
            auto done = data;
            done.erase(done.begin()+3);
            const auto final = measurePolar(plan,done);
            QVERIFY2(final.correction,qPrintable(final.problem));
            QVERIFY(final.correction->total < 0.01);
        }
    }

    void rejectBadMeasurements()
    {
        const auto plan = balcony();
        auto shots = observations();
        shots.resize(3);
        auto reject = [&](auto change) {
            auto bad = shots;
            change(bad);
            const auto result = measurePolar(plan,bad);
            QVERIFY(!result.correction && !result.problem.isEmpty());
        };
        reject([](auto& v) { v[2].solution.upAngleDeg += 5; });
        reject([](auto& v) { v[1].solution.decDeg += 0.5; });
        reject([](auto& v) { v[1].solution.mirrored = true; });
        reject([](auto& v) { v[2].solution.arcsecPerPixel = 1.2; });
        reject([](auto& v) { v[1].utc += 1s; });
        reject([](auto& v) { v[1].steady = v[0].steady; });
        reject([](auto& v) { v[1].solution = v[0].solution; });
        reject([](auto& v) { v[2].solution = v[0].solution; });
        reject([](auto& v) { v[0].exposureSeconds = 0; });
        reject([](auto& v) { v[1].solution.upAngleDeg = NAN; });
        reject([](auto& v) { v = observations(); v.resize(4); v[3].solution.raDeg += 3; });
        auto wrong = plan;
        wrong.longitude *= -1;
        QVERIFY(!measurePolar(wrong,shots).problem.isEmpty());
        wrong = plan;
        wrong.step *= -1;
        QVERIFY(!measurePolar(wrong,shots).problem.isEmpty());
        wrong = plan;
        wrong.horizon.upper[0] = 46;
        QVERIFY(!checkPolarPlan(wrong,shots[0].utc).isEmpty());
        QVERIFY(!checkPolarPlan(plan,shots[0].utc+12h).isEmpty());
        wrong = plan;
        wrong.step = 2;
        QVERIFY(!checkPolarPlan(wrong,shots[0].utc).isEmpty());
        wrong = plan;
        wrong.first = {0,40};
        QVERIFY(!checkPolarPlan(wrong,shots[0].utc).isEmpty());
        wrong = plan;
        wrong.first = {170,35};
        wrong.horizon = {};
        QVERIFY(checkPolarPlan(wrong,shots[0].utc).contains("meridian"));
    }

    void manualSequence()
    {
        const auto shots = observations();
        int index = 0, discards = 0;
        bool failure = false;
        QString blocker;
        auto time = shots[0].utc-1s;
        auto steady = shots[0].steady-1s;
        PolarAlignmentDialog::Input input;
        input.utc = [&] { return time; };
        input.steady = [&] { return steady; };
        input.unavailable = [&] { return blocker; };
        input.discardCalibration = [&] { ++discards; };
        input.capture = [&](PolarCapture& capture) {
            QVERIFY(capture.hint.has_value());
            if (failure) { capture.message = "No stars."; return; }
            capture.sample = shots.at(index++);
            capture.message = "Simulated star field";
            time = capture.sample->utc+1s;
            steady = capture.sample->steady+1s;
        };
        PolarAlignmentDialog dialog(balcony(),input,nullptr);
        dialog.show();
        auto* confirm = dialog.findChild<QCheckBox*>("polarConfirmed");
        auto* solve = dialog.findChild<QPushButton*>("measurePolar");
        auto* result = dialog.findChild<QLabel*>("polarCorrection");
        auto* step = dialog.findChild<QLabel*>("polarStep");
        auto* status = dialog.findChild<QLabel*>("polarStatus");
        QVERIFY(solve && result && confirm && step && status);
        QVERIFY(!solve->isEnabled());
        blocker = "Guiding";
        confirm->click();
        QVERIFY(!solve->isEnabled() && status->text() == blocker);
        blocker.clear();
        confirm->click();
        auto measure = [&] {
            confirm->click();
            QVERIFY2(solve->isEnabled(),qPrintable(status->text()));
            solve->click();
            QVERIFY(!confirm->isChecked());
        };
        measure();
        QVERIFY(step->text().contains("west"));
        measure();
        QVERIFY(result->text().isEmpty());
        measure();
        QCOMPARE(discards,1);
        QVERIFY2(result->text().contains("Lower") && result->text().contains("west"), qPrintable(status->text()));
        const auto folder = qEnvironmentVariable("SELENEWATCH_POLAR_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/adjust.png"));
        failure = true;
        const QString previous = result->text();
        measure();
        QCOMPARE(result->text(),previous);
        QVERIFY(!result->isEnabled() && step->text().contains("Stale"));
        failure = false;
        measure();
        QVERIFY(result->isEnabled() && result->text().contains("6′"));
        measure();
        QVERIFY(result->text().contains("error   Under 0.5′"));
        time += 121s;
        steady += 121s;
        confirm->click();
        QVERIFY(!result->isEnabled());
        dialog.findChild<QPushButton*>("resetPolar")->click();
        QVERIFY(result->text().isEmpty() && step->text().contains("View 1"));
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc,argv);
    QTemporaryDir root;
    if (!root.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.path());
    app.setOrganizationName("SeleneWatchTests");
    app.setApplicationName("PolarTest");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(),9));
    PolarTest test;
    return QTest::qExec(&test,argc,argv);
}

#include "polar_alignment_tests.moc"
