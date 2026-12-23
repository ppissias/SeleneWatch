#include "ui/polar_alignment_dialog.h"
#include "ui/polar_projection.h"
#include "ui/polar_visuals.h"
#include "ui/polar_sequence_dialog.h"
#include "ui/horizon_dialog.h"
#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "mounts/polar_turn.h"
#include "recording/event_writer.h"
#include "scripted_mount.h"

#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QPlainTextEdit>
#include <QtCore/QTimer>
#include <QtWidgets/QSpinBox>

#include <cmath>
#include <numbers>
#include <random>
#include <set>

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
    plan.air.pressureHpa = 0; // ERFA fixtures are geometric directions.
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

// Geometry, rejection and the run and adjustment windows against fixed independent solves.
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

    void projection()
    {
        const auto plan = balcony();
        auto shots = observations();
        shots.resize(3);
        const auto result = measurePolar(plan,shots);
        QVERIFY(result.correction);
        auto& current = shots.back();
        auto path = polarPath(plan,current,*result.correction,{});
        QVERIFY(path);
        QVERIFY(QLineF({},path->target).length() > 420);
        current.solution.mirrored = true;
        const auto mirror = polarPath(plan,current,*result.correction,{});
        QVERIFY(mirror);
        QVERIFY(std::abs(mirror->target.x()+path->target.x()) < 0.001);
        QVERIFY(std::abs(mirror->target.y()-path->target.y()) < 0.001);
        auto zero = *result.correction;
        zero.east = zero.raise = 0;
        const QPointF star{-12,33};
        const auto still = polarPath(plan,current,zero,star);
        QVERIFY(still);
        QVERIFY(QLineF(star,still->target).length() < 0.001);
    }

    void noiseAndSlips()
    {
        std::mt19937 random(78);
        std::normal_distribution<double> noise;
        for (bool south : {false,true})
        {
            const auto plan = balcony(south);
            auto data = observations(south);
            data.erase(data.begin()+3);
            const auto initial = measurePolar(plan,std::span(data).first(3));
            QVERIFY(initial.correction);
            const auto reference = *initial.correction;
            QVERIFY(std::abs(reference.middleSensitivity-polarSensitivity(plan)) < 0.01);
            for (double sign : {-1.,1.})
            {
                auto slip = data;
                slip[1].solution.decDeg += sign/60;
                QVERIFY(measurePolar(plan,slip).problem.contains("rotation"));
                auto roll = data;
                roll[2].solution.upAngleDeg -= sign/60;
                roll[3].solution.upAngleDeg += sign/60;
                const auto done = measurePolar(plan,roll);
                QVERIFY2(done.correction,qPrintable(done.problem));
                QVERIFY(done.correction->total < 0.01);
            }
            double sum = 0, refreshed = 0;
            constexpr int trials = 1000;
            for (int i = 0; i < trials; ++i)
            {
                auto noisy = data;
                for (auto& sample : noisy)
                {
                    auto& s = sample.solution;
                    s.raDeg += noise(random)/(3600*std::cos(s.decDeg*std::numbers::pi/180));
                    s.decDeg += noise(random)/3600;
                    s.upAngleDeg += noise(random)/60;
                }
                const auto fit = measurePolar(plan,std::span(noisy).first(3));
                QVERIFY2(fit.correction,qPrintable(fit.problem));
                const double up = fit.correction->raise-reference.raise;
                const double east = (fit.correction->east-reference.east)*std::cos(plan.latitude*std::numbers::pi/180);
                sum += up*up + east*east;
                const auto result = measurePolar(plan,noisy);
                QVERIFY2(result.correction,qPrintable(result.problem));
                refreshed += result.correction->total*result.correction->total;
            }
            QVERIFY(std::abs(std::sqrt(sum/trials)/reference.modelRms-1) < 0.10);
            QVERIFY(std::sqrt(refreshed/trials) < 1.15*reference.modelRms);
        }
    }

    void untouchedBase()
    {
        // Rotate the fixture's third ray independently about its known
        // mechanical axis, then use polarHint to express the centre in
        // J2000. At 600 s inject +15″ RA drive error (8 minute sinusoid).
        // At 900 s use pure sidereal tracking. Keep the reported roll
        // unchanged to exercise the centre-only adjustment separately.
        for (bool south : {false,true})
        {
            const auto plan = balcony(south);
            auto shots = observations(south);
            shots.resize(3);
            const auto original = measurePolar(plan,shots);
            QVERIFY(original.correction);
            for (auto elapsed : {600s,900s})
            {
                auto fresh = shots.back();
                fresh.utc += elapsed;
                fresh.steady += elapsed;
                const bool periodic = elapsed == 600s;
                const StarPosition centre = periodic
                    ? (south ? StarPosition{142.6555389712,-2.7484577726} : StarPosition{212.0798523418,5.6264589194})
                    : (south ? StarPosition{142.6596558242,-2.7327355449} : StarPosition{212.0854081550,5.6338236089});
                fresh.solution.raDeg = centre.raDeg;
                fresh.solution.decDeg = centre.decDeg;
                shots.push_back(fresh);
                const auto report = measurePolar(plan,shots);
                QVERIFY2(report.correction,qPrintable(report.problem));
                const double limit = periodic ? report.correction->modelRms : 0.001;
                QVERIFY(std::abs(report.correction->total-original.correction->total) < limit);
                QVERIFY(std::abs(report.correction->raise-original.correction->raise) < limit);
                QVERIFY(std::abs(report.correction->east-original.correction->east) < limit);
                shots.pop_back();
            }
        }
    }

    void refraction()
    {
        QVERIFY(std::abs(60*refractionDegrees(30,{})-1.746) < 0.002);
        QCOMPARE(refractionDegrees(30,{0,10}),0.);
        QCOMPARE(refractionDegrees(90,{}),0.);
        for (bool south : {false,true})
        {
            auto plan = balcony(south);
            auto shots = observations(south);
            shots.resize(3);
            const auto vacuum = plan;
            plan.air = {1010,10};
            for (size_t count = shots.size(); count > 0; --count)
            {
                auto& shot = shots[count-1];
                const auto field = measurePolar(vacuum,std::span(shots).first(count));
                QVERIFY2(field.problem.isEmpty(),qPrintable(field.problem));
                const auto hint = polarHint(plan,field.field,shot.utc-seconds(int(shot.exposureSeconds/2)));
                shot.solution.raDeg = hint.raDeg;
                shot.solution.decDeg = hint.decDeg;
            }
            const auto corrected = measurePolar(plan,shots);
            const auto uncorrected = measurePolar(vacuum,shots);
            QVERIFY2(corrected.correction,qPrintable(corrected.problem));
            QVERIFY(uncorrected.correction);
            QVERIFY(std::abs(std::abs(corrected.correction->raise)-27) < 0.01);
            QVERIFY(std::abs(uncorrected.correction->raise-corrected.correction->raise) > 1);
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

    void planningAndExtraChecks()
    {
        const auto start = sys_days{2026y/March/20};
        for (bool south : {false,true})
        {
            auto plan = balcony(south);
            const auto suggested = suggestedPolarStep(plan,start);
            QVERIFY(suggested && std::abs(*suggested) >= 15);
            plan.step = *suggested;
            QVERIFY(checkPolarRoute(plan,start).isEmpty());
            for (double step = std::abs(*suggested)+1; step <= 45; ++step)
                for (int sign : {1,-1})
                {
                    plan.step = step*sign;
                    QVERIFY(!checkPolarRoute(plan,start).isEmpty());
                }
            QVERIFY(!suggestedPolarStep(plan,start+12h));
            plan = balcony(south);
            plan.extraChecks = true;
            plan.step /= 2;
            plan.interval = 1min;
            QCOMPARE(polarSensitivity(plan),polarSensitivity(balcony(south)));
            std::vector<PolarSample> shots;
            for (int i = 0; i <= 5; ++i)
            {
                const auto dt = i*plan.interval;
                const auto field = trialField(plan.first,plan.latitude,std::min(i,4)*plan.step,dt);
                const auto centre = polarHint(plan,field,start+dt);
                shots.push_back({{centre.raDeg,centre.decDeg,1,0,false},start+dt+1s,
                    steady_clock::time_point{}+dt+1s,2});
                const auto report = measurePolar(plan,shots);
                QVERIFY2(report.problem.isEmpty(),qPrintable(report.problem));
                QCOMPARE(report.correction.has_value(),i >= 4);
                if (report.correction) QVERIFY(report.correction->total < 0.01);
            }
            for (int i : {1,3})
            {
                auto bad = shots;
                bad[i].solution.decDeg += 20./3600;
                QVERIFY(measurePolar(plan,bad).problem.contains("10″"));
            }
            plan.interval = 7min;
            QVERIFY(!checkPolarPlan(plan,start).isEmpty());
        }
    }

    // The run checks pole home and its route along this great circle.
    void poleHomePath()
    {
        for (bool south : {false,true})
        {
            const auto plan = balcony(south);
            const auto home = poleHomeField(plan,0);
            QVERIFY(std::abs(std::remainder(home.azimuth-(south ? 180 : 0),360.)) < 1e-9);
            QVERIFY(std::abs(home.altitude-std::abs(plan.latitude)) < 1e-9);
            QVERIFY(polarFieldDistance(poleHomeField(plan,1),plan.first) < 1e-9);
            const auto midway = poleHomeField(plan,0.5);
            QVERIFY(std::abs(polarFieldDistance(home,midway)-polarFieldDistance(midway,plan.first)) < 1e-9);
        }
    }

    void routeChecks()
    {
        const auto start = observations()[0].utc;
        auto plan = balcony();
        const auto issue = checkPolarRoute(plan,start);
        QVERIFY2(issue.isEmpty(),qPrintable(issue));
        QVERIFY(checkPolarRoute(balcony(true),start).isEmpty());
        // The telescope may pass behind a pillar or a low beam between two views.
        auto pillar = plan;
        pillar.horizon.sectors.push_back({116,116.01});
        QVERIFY2(checkPolarRoute(pillar,start).isEmpty(),qPrintable(checkPolarRoute(pillar,start)));
        auto beam = plan;
        beam.horizon.upper[116] = 28;
        beam.horizon.upper[115] = beam.horizon.upper[117] = 60;
        QVERIFY2(checkPolarRoute(beam,start).isEmpty(),qPrintable(checkPolarRoute(beam,start)));
        // A view behind the pillar is refused.
        const auto second = trialField(plan.first,plan.latitude,plan.step,plan.interval);
        plan.horizon.sectors.push_back({second.azimuth-0.1,second.azimuth+0.1});
        QVERIFY(checkPolarRoute(plan,start).contains("Blocked sector"));
        QVERIFY(!checkPolarRoute(balcony(),start+12h).isEmpty());
    }

    void fullTurnWindow()
    {
        const auto start = observations()[0].utc;
        auto plan = balcony();
        // A low roof just beyond two minutes of drift at the target.
        plan.horizon = {};
        const auto atTwo = trialField(plan.first, plan.latitude, plan.step, 2min);
        const auto atThree = trialField(plan.first, plan.latitude, plan.step, 3min);
        QVERIFY(atThree.altitude > atTwo.altitude);
        // Margin (2°) plus pointing allowance (1.1°) takes 3.1° vertically.
        plan.horizon.upper[0] = (atTwo.altitude + atThree.altitude) / 2 + 3.1;
        QVERIFY(checkPolarArc(plan, atTwo, 0, start, 0s).isEmpty());
        QVERIFY(!checkPolarArc(plan, atThree, 0, start, 0s).isEmpty());
        QVERIFY(!checkPolarArc(plan, plan.first, plan.step, start, 2min).isEmpty());

        // Issue 1.3: open sky near zenith is not blocked by a phantom roof,
        // and a high roof applies only margin + radius (3.1°) vertically.
        PolarPlan highOpen{40, 0, {110, 82}, 10, 2min, 3min, {}};
        highOpen.horizon.margin = 10;
        QVERIFY2(checkPolarArc(highOpen, {110, 83}, 0, start, 0s).isEmpty(),
            qPrintable(checkPolarArc(highOpen, {110, 83}, 0, start, 0s)));
        PolarPlan highRoof{40, 0, {110, 70}, 10, 2min, 3min, {}};
        highRoof.horizon.margin = 2;
        highRoof.horizon.upper[0] = 75;
        QVERIFY2(checkPolarArc(highRoof, {110, 70}, 0, start, 0s).isEmpty(),
            qPrintable(checkPolarArc(highRoof, {110, 70}, 0, start, 0s)));
        QVERIFY(!checkPolarArc(highRoof, {110, 72.5}, 0, start, 0s).isEmpty());

        const auto instant = steady_clock::time_point{};
        MountPointing p{110,30,40,10,start,true,true,5,20,0,PierSide::East,false};
        PolarTurn turn(p,15,instant,{},instant-2s);
        p.slewing = true;
        for (int i = 1; i <= 179; ++i)
        {
            p.utc = start+seconds(i);
            QCOMPARE(turn.observe(p,instant+seconds(i)).isEmpty(), i <= 178);
        }
    }

    void positionAndTurnChecks()
    {
        const auto start = observations()[0].utc;
        const auto instant = steady_clock::time_point{};
        MountPointing p{110,30,40,10,start,true,true,5,20,0,PierSide::East,false};
        QVERIFY(pointingProblem(p,40,10,start).isEmpty());
        QVERIFY(!pointingProblem(p,40,-10,start).isEmpty());
        QVERIFY(!pointingProblem(p,40,10,start+10s).isEmpty());
        PolarTurn turn(p,15,instant);
        auto reading = p;
        reading.raDeg = 350;
        reading.slewing = true;
        for (int i = 1; i <= 5; ++i)
        {
            reading.utc = start+seconds(i);
            reading.slewing = i == 1;
            QVERIFY(turn.observe(reading,instant+seconds(i)).isEmpty());
            QCOMPARE(turn.settled(),i == 5);
        }
        auto rejected = [&](auto change) {
            auto wrong = p;
            change(wrong);
            PolarTurn test(p,15,instant);
            QVERIFY(!test.observe(wrong,instant+1s).isEmpty());
        };
        rejected([](auto& v) { v.raDeg += 3; });
        rejected([](auto& v) { v.decDeg += 1; });
        rejected([](auto& v) { v.pier = PierSide::West; });
        rejected([](auto& v) { v.equatorialSystem = 2; });
        rejected([](auto& v) { v.utc += 1h; });
        QVERIFY(!turn.observe(reading,instant+10s).isEmpty());
    }

    void automaticSetupBlocked()
    {
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        int connections = 0;
        auto unavailable = [] { return QString("Observing in progress."); };
        auto factory = [&]() -> std::unique_ptr<Mount> {
            ++connections;
            throw std::runtime_error("No simulator installed.");
        };
        PolarSequenceDialog blocked(balcony(),guider,factory,unavailable);
        auto* action = blocked.findChild<QPushButton*>("sequenceAction");
        QVERIFY(action && !action->isEnabled());
        action->click();
        QCOMPARE(connections,0);
        PolarSequenceDialog missing(balcony(),guider,factory,[] { return QString{}; });
        missing.show();
        auto* connectButton = missing.findChild<QPushButton*>("sequenceAction");
        QVERIFY(!connectButton->isDefault() && connectButton->isEnabled());
        QVERIFY(!missing.findChild<QPushButton*>("sequenceStop")->isEnabled());
        connectButton->click();
        QTRY_VERIFY(missing.findChild<QLabel*>("sequenceStatus")->text().contains("No simulator"));
        QCOMPARE(connections,1);
        QVERIFY(!guider.status().guide.mountConnected);
        missing.reject();
        QVERIFY(!missing.isVisible());
    }

    // The planner chooses View 1, direction and turn size together and
    // reports when no usable plan exists. No mount is involved.
    void recommendedViews()
    {
        const auto start = sys_days{2026y/March/20}; // Local midnight at longitude 0.
        // The default planner field is hidden behind a blocked sector.
        PolarPlan plan{40,0,{90,45},15,2min,3min,{},{0,10}};
        plan.horizon.sectors.push_back({80,100});
        QVERIFY(!polarDeparture(plan,-90,start).problem.isEmpty());
        const auto outside = recommendedPolarViews(plan,start,-90);
        QVERIFY2(!outside.views.empty(), qPrintable(outside.problem));
        for (const auto& choice : outside.views)
        {
            QVERIFY(std::abs(std::remainder(choice.first.azimuth-90,360)) > 10);
            auto trial = plan;
            trial.first = choice.first;
            trial.step = choice.step;
            const auto departure = polarDeparture(trial,-90,start);
            QVERIFY2(departure.problem.isEmpty(), qPrintable(departure.problem));
            QVERIFY2(checkPolarRoute(trial,start).isEmpty(), qPrintable(checkPolarRoute(trial,start)));
        }
        // Three and five views in both hemispheres, each suggested plan valid.
        for (bool south : {false,true})
        for (bool five : {false,true})
        {
            PolarPlan p{40,0,{90,45},15,1min,3min,{},{0,10}};
            if (south) { p.latitude = -40; p.first = {270,45}; }
            p.extraChecks = five;
            if (five) p.step = 7.5;
            const double home = south ? 90 : -90;
            const auto found = recommendedPolarViews(p,start,home);
            QVERIFY2(!found.views.empty(), qPrintable(found.problem));
            QCOMPARE(p.views(), five ? size_t{5} : size_t{3});
            for (const auto& choice : found.views)
            {
                QVERIFY(std::abs(choice.step) <= (five ? 22.5 : 45.)+1e-9);
                QVERIFY(std::abs(choice.step) >= (five ? 5. : 10.)-1e-9);
                QVERIFY(choice.meridianDistance >= 2);
                auto trial = p;
                trial.first = choice.first;
                trial.step = choice.step;
                const auto departure = polarDeparture(trial,home,start);
                QVERIFY2(departure.problem.isEmpty(), qPrintable(departure.problem));
                QVERIFY2(checkPolarRoute(trial,start).isEmpty(), qPrintable(checkPolarRoute(trial,start)));
            }
        }
        // The widest possible turn is marginal: a 45° westward turn from
        // the default field crosses the meridian, so smaller turns win.
        PolarPlan base{40,0,{90,45},15,2min,3min,{},{0,10}};
        auto wide = base;
        wide.step = 45;
        QVERIFY(!checkPolarRoute(wide,start).isEmpty());
        const auto widest = suggestedPolarStep(base,start);
        QVERIFY(widest && std::abs(*widest) < 45);
        const auto alternate = recommendedPolarViews(base,start,-90);
        QVERIFY2(!alternate.views.empty(), qPrintable(alternate.problem));
        for (const auto& choice : alternate.views)
        {
            auto trial = base;
            trial.first = choice.first;
            trial.step = choice.step;
            const auto departure = polarDeparture(trial,-90,start);
            QVERIFY2(departure.problem.isEmpty(), qPrintable(departure.problem));
            QVERIFY2(checkPolarRoute(trial,start).isEmpty(), qPrintable(checkPolarRoute(trial,start)));
        }
        // A delay that reaches dawn invalidates the plan.
        const auto dawn = nextSunCrossing(40,0,-6,start,Crossing::Rising);
        QVERIFY(dawn);
        const auto early = *dawn-10min;
        PolarPlan before{40,0,{90,45},15,1min,3min,{},{0,10}};
        const auto earlyChoices = recommendedPolarViews(before,early,-90);
        QVERIFY2(!earlyChoices.views.empty(), qPrintable(earlyChoices.problem));
        auto chosen = before;
        chosen.first = earlyChoices.views.front().first;
        chosen.step = earlyChoices.views.front().step;
        QVERIFY2(checkPolarRoute(chosen,early).isEmpty(), qPrintable(checkPolarRoute(chosen,early)));
        const auto delayed = recommendedPolarViews(before,early+20min,-90);
        QVERIFY(delayed.views.empty());
        QVERIFY2(delayed.problem.contains("6° below the horizon"), qPrintable(delayed.problem));
        QVERIFY(checkPolarRoute(chosen,early+20min).contains("6° below the horizon"));
        // No viable plan reports why.
        PolarPlan none{40,0,{90,45},15,1min,3min,{},{0,10}};
        none.horizon.upper[0] = 10;
        const auto empty = recommendedPolarViews(none,start,-90);
        QVERIFY(empty.views.empty() && !empty.problem.isEmpty());
        PolarPlan narrow{40,0,{90,45},15,1min,3min,{},{0,10}};
        narrow.horizon.fromAz = 0;
        narrow.horizon.toAz = 10;
        const auto noneNarrow = recommendedPolarViews(narrow,start,-90);
        QVERIFY(noneNarrow.views.empty() && !noneNarrow.problem.isEmpty());
    }

    // Live preflight: a missing prediction blocks the start and explains it.
    // A predicted flip keeps the ticked confirmations but disables Start;
    // rechecks and confirmations never send a slew.
    void livePreflight()
    {
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        scripted::Script script;
        script.fault = scripted::Script::Sequence;
        script.live = true;
        script.noPrediction = true;
        guider.requestConnect([&script] { return std::make_unique<scripted::TestMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,3000);
        QVERIFY(guider.status().guide.liveConnection);
        const auto plan = scripted::sequencePlan(script.longitude);
        PolarAlignmentDialog::Input input;
        input.unavailable = [] { return QString{}; };
        input.capture = [](PolarCapture&) {};
        input.discardCalibration = [] {};
        PolarSequenceDialog dialog(plan,guider,{},[] { return QString{}; },nullptr,input);
        dialog.show();
        auto* status = dialog.findChild<QLabel*>("sequenceStatus");
        auto* action = dialog.findChild<QPushButton*>("sequenceAction");
        auto* homeConfirm = dialog.findChild<QCheckBox*>("sequenceHomeConfirm");
        auto* safety = dialog.findChild<QCheckBox*>("sequenceConfirm");
        QVERIFY(status && action && homeConfirm && safety);
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("no ASCOM pier prediction"),
            "The missing prediction was not reported",8000);
        QVERIFY(!action->isEnabled() && !safety->isEnabled());
        // The prediction becomes available: the next reading passes.
        script.noPrediction = false;
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("Home, site, UTC and planned views checked"),
            "The ready state was not reached",10000);
        QTRY_VERIFY(homeConfirm->isEnabled() && safety->isEnabled());
        homeConfirm->setChecked(true);
        safety->setChecked(true);
        QTRY_VERIFY(action->isEnabled());
        QVERIFY(action->text().contains("Slew from home to View 1"));
        QCOMPARE(script.sent.load(),0);
        QCOMPARE(script.pulses.load(),0);
        // The driver now predicts a flip for view 1. The recheck disables
        // the action and keeps the confirmation ticked.
        script.flipAt = script.checking.load()+1;
        dialog.findChild<QPushButton*>("checkHome")->click();
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("would cause a meridian flip"),
            "The predicted flip was not reported",10000);
        QVERIFY(!action->isEnabled());
        QVERIFY(homeConfirm->isChecked() && safety->isChecked());
        // The one-shot flip clears; the next reading restores the ready state
        // without ticking the confirmations again.
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("Home, site, UTC and planned views checked"),
            "The ready state was not restored",10000);
        QTRY_VERIFY(action->isEnabled());
        QVERIFY(homeConfirm->isChecked() && safety->isChecked());
        // A failed driver read blocks the start, says what happened and
        // keeps the ticked confirmations.
        script.failReads = true;
        dialog.findChild<QPushButton*>("checkHome")->click();
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("Mount read failed"),"The failed read was not shown",10000);
        QVERIFY(!action->isEnabled() && homeConfirm->isChecked() && safety->isChecked());
        script.failReads = false;
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("Home, site, UTC and planned views checked"),
            "The ready state was not restored after the read failure",10000);
        QTRY_VERIFY(action->isEnabled());
        QCOMPARE(script.sent.load(),0);
        QCOMPARE(script.pulses.load(),0);
        dialog.reject();
        QVERIFY(guider.status().guide.mountConnected); // Closing never disconnects the observer's mount.
    }

    // Issue 1.2 + 1.1 UI: handed-off verified home survives ticking homeConfirm
    // after 6 minutes of sidereal drift; Check home again clears it; a failed
    // live solve offers blind retry and View 2 hints from View 1's solved sky.
    void trackedHomeHandoffAndBlindRetry()
    {
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        scripted::Script script;
        script.fault = scripted::Script::Sequence;
        script.live = true;
        script.driftDeg = 1.5; // ~6 min sidereal drift since home was verified in the planner.
        guider.requestConnect([&script] { return std::make_unique<scripted::TestMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,3000);
        const auto plan = scripted::sequencePlan(script.longitude);
        auto handedHome = guider.requestPointing().get();
        handedHome.hourAngleDeg = -90.0;
        handedHome.utc -= 359s; // 1.5° / (360° / 86164.09 s) = 359 s.

        int captureCount = 0;
        std::vector<std::optional<StarPosition>> hintsSeen;
        PolarAlignmentDialog::Input input;
        input.unavailable = [] { return QString{}; };
        input.discardCalibration = [] {};
        input.capture = [&](PolarCapture& cap) {
            ++captureCount;
            hintsSeen.push_back(cap.hint);
            if (captureCount == 1)
            {
                cap.message = "Simulated View 1 nearby miss";
                return;
            }
            QTest::qWait(100);
            const auto utc = system_clock::now();
            // Offset View 1 solved sky by +2° in azimuth from the mount to verify View 2 hints follow it.
            const auto field = trialField(plan.first, plan.latitude, (captureCount == 2 ? 0. : plan.step), 0s);
            const auto pos = polarHint(plan, {field.azimuth + 2.0, field.altitude}, utc - 40ms);
            cap.sample = PolarSample{{pos.raDeg, pos.decDeg, 1, 0, false}, utc, steady_clock::now(), 0.08};
        };

        // Explicit Check home again forgets handedHome and rejects the drifted reading.
        {
            PolarSequenceDialog rechecked(plan, guider, {}, [] { return QString{}; }, nullptr, input, handedHome);
            rechecked.show();
            auto* recheckStatus = rechecked.findChild<QLabel*>("sequenceStatus");
            QTRY_VERIFY2_WITH_TIMEOUT(recheckStatus->text().contains("followed sidereal tracking"),
                qPrintable(recheckStatus->text()), 8000);
            rechecked.findChild<QPushButton*>("checkHome")->click();
            QTRY_VERIFY2_WITH_TIMEOUT(recheckStatus->text().contains("outside −91° to −89°"),
                qPrintable(recheckStatus->text()), 8000);
            rechecked.reject();
            QTRY_VERIFY_WITH_TIMEOUT(!rechecked.isVisible(), 8000);
        }

        PolarSequenceDialog dialog(plan, guider, {}, [] { return QString{}; }, nullptr, input, handedHome);
        dialog.show();
        auto* status = dialog.findChild<QLabel*>("sequenceStatus");
        auto* action = dialog.findChild<QPushButton*>("sequenceAction");
        auto* homeConfirm = dialog.findChild<QCheckBox*>("sequenceHomeConfirm");
        auto* safety = dialog.findChild<QCheckBox*>("sequenceConfirm");
        auto* blindRetry = dialog.findChild<QCheckBox*>("sequenceBlindRetry");
        QVERIFY(status && action && homeConfirm && safety && blindRetry && blindRetry->isHidden());
        QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains("followed sidereal tracking"),
            qPrintable(status->text()), 8000);
        // Ticking homeConfirm rechecks predictions without discarding handedHome.
        homeConfirm->setChecked(true);
        safety->setChecked(true);
        QTRY_VERIFY2_WITH_TIMEOUT(action->isEnabled(), qPrintable(status->text()), 8000);

        // Start View 1: first solve fails -> blindRetry appears -> tick it -> retry sends no hint.
        action->click();
        QTRY_VERIFY2_WITH_TIMEOUT(action->isEnabled() && action->text().contains("Retry"),
            qPrintable(status->text()), 10000);
        QVERIFY(blindRetry->isVisible() && !blindRetry->isChecked());
        blindRetry->setChecked(true);
        action->click();
        QTRY_VERIFY2_WITH_TIMEOUT(action->isEnabled() && action->text().contains("view 2"),
            qPrintable(status->text()), 10000);
        QCOMPARE(captureCount, 2);
        QVERIFY(hintsSeen[0].has_value());
        QVERIFY(!hintsSeen[1].has_value()); // Blind retry cleared the hint.
        QVERIFY(blindRetry->isHidden());

        // Approve View 2: hint must follow View 1's solved sky (+2° offset), not the raw mount.
        const auto mountAtView2 = polarHint(plan, trialField(plan.first, plan.latitude, plan.step, 0s), system_clock::now());
        action->click();
        QTRY_VERIFY2_WITH_TIMEOUT(captureCount == 3, qPrintable(status->text()), 10000);
        QVERIFY(hintsSeen[2].has_value());
        QVERIFY(equatorialFieldDistance(*hintsSeen[2], mountAtView2) > 1.0);
        dialog.reject();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isVisible(), 8000);
    }

    // The live checklist shows pole home for the owner to confirm by eye.
    // Without a live ASCOM connection nothing can start.
    void liveChecklist()
    {
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        int captures = 0;
        PolarAlignmentDialog::Input input;
        input.unavailable = [] { return QString{}; };
        input.capture = [&](PolarCapture&) { ++captures; };
        input.discardCalibration = [] {};
        for (double latitude : {40.,-33.})
        {
            auto plan = balcony();
            plan.latitude = latitude;
            PolarSequenceDialog dialog(plan,guider,{},[] { return QString{}; },nullptr,input);
            dialog.show();
            QVERIFY(dialog.windowTitle().contains("Live run"));
            auto* banner = dialog.findChild<QLabel*>("sequenceBanner");
            auto* steps = dialog.findChild<QLabel*>("sequenceSteps");
            QVERIFY(banner && steps && steps->text().contains("▶ Home"));
            auto* home = dialog.findChild<QWidget*>("sequenceHome");
            auto* picture = dialog.findChild<QWidget*>("sequenceHomePicture");
            auto* confirm = dialog.findChild<QCheckBox*>("sequenceHomeConfirm");
            auto* safety = dialog.findChild<QCheckBox*>("sequenceConfirm");
            QVERIFY(home && picture && confirm && safety && home->isVisible());
            QVERIFY(picture->toolTip().contains(latitude > 0 ? "north" : "south"));
            QVERIFY(confirm->text().contains("pole home") && confirm->text().contains("picture"));
            QVERIFY(safety->text().contains("independent stop") && safety->text().contains("mount limits"));
            QVERIFY(!safety->text().contains("site, UTC"));
            QVERIFY(!dialog.findChild<QCheckBox*>("sequenceLimits"));
            // The safety acknowledgement unlocks with the live checks; the
            // home confirmation can be ticked while the mount is not ready.
            QVERIFY(confirm->isEnabled() && !safety->isEnabled());
            const auto folder = qEnvironmentVariable("SELENEWATCH_POLAR_SHOTS");
            if (!folder.isEmpty())
                QVERIFY(dialog.grab().save(folder+QString("/live-checklist-%1.png").arg(latitude > 0 ? "north" : "south")));
            for (auto* check : dialog.findChildren<QCheckBox*>()) if (check->isEnabled()) check->setChecked(true);
            auto* action = dialog.findChild<QPushButton*>("sequenceAction");
            QVERIFY(!action->isEnabled());
            action->click();
            // There is no start-at-View-1 path: home is the only start.
            QVERIFY(!dialog.findChild<QCheckBox*>("sequenceAtFirst"));
            QVERIFY(dialog.findChild<QPushButton*>("checkHome"));
            QVERIFY(home->isVisible() && confirm->isChecked());
            QVERIFY(!action->isEnabled() && steps->text().contains("▶ Home"));
            dialog.reject();
        }
        QCOMPARE(captures,0);
        QVERIFY(!guider.status().guide.mountConnected);
    }

    // The run window through a whole run with the scripted mount on the
    // simulator path: the banner follows each stage, each view shows its
    // solved centre and the strip ends at Adjust. Nothing physical moves.
    void runWindow()
    {
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        scripted::Script script;
        script.fault = scripted::Script::Sequence;
        const auto plan = scripted::sequencePlan(script.longitude);
        PolarSequenceDialog dialog(plan,guider,[&script] { return std::make_unique<scripted::TestMount>(script); },
            [] { return QString{}; });
        dialog.show();
        auto* banner = dialog.findChild<QLabel*>("sequenceBanner");
        auto* steps = dialog.findChild<QLabel*>("sequenceSteps");
        auto* action = dialog.findChild<QPushButton*>("sequenceAction");
        auto* confirm = dialog.findChild<QCheckBox*>("sequenceConfirm");
        auto* stop = dialog.findChild<QPushButton*>("sequenceStop");
        auto* status = dialog.findChild<QLabel*>("sequenceStatus");
        QVERIFY(banner && steps && action && confirm && stop && status);
        QVERIFY(dialog.findChild<QWidget*>("sequenceDetails"));
        const auto stage = [banner] { return PolarStage(banner->property("stage").toInt()); };
        QVERIFY(steps->text().contains("▶ Home"));
        std::set<PolarStage> seen;
        QTimer watch;
        connect(&watch,&QTimer::timeout,&dialog,[&] { seen.insert(stage()); });
        watch.start(10);
        action->click();
        QTRY_VERIFY_WITH_TIMEOUT(confirm->isEnabled(),10000);
        QCOMPARE(stage(),PolarStage::Waiting);
        confirm->click();
        QTRY_VERIFY(action->isEnabled());
        for (int view = 1; view <= 3; ++view)
        {
            action->click();
            QTRY_VERIFY_WITH_TIMEOUT(action->isEnabled() || !stop->isEnabled(),20000);
            const auto result = dialog.findChild<QLabel*>(QString("sequenceResult%1").arg(view))->text();
            QVERIFY2(result.contains("RA") && result.contains("(simulated)"),qPrintable(status->text()));
            if (view == 3) break;
            QVERIFY2(action->text().contains(QString("view %1").arg(view+1)),qPrintable(status->text()));
            QCOMPARE(stage(),PolarStage::Waiting);
            QVERIFY(steps->text().contains(QString("✓ View %1").arg(view)));
            QVERIFY(steps->text().contains(QString("▶ View %1").arg(view+1)));
        }
        QVERIFY2(status->text().contains("Simulation complete"),qPrintable(status->text()));
        QCOMPARE(stage(),PolarStage::Measuring);
        QVERIFY(steps->text().contains("▶ Adjust"));
        QVERIFY(seen.count(PolarStage::Moving) && seen.count(PolarStage::Solving));
        QVERIFY(!seen.count(PolarStage::Attention));
        const auto folder = qEnvironmentVariable("SELENEWATCH_POLAR_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/run-complete.png"));
        dialog.reject();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isVisible(),12000);
        QCOMPARE(script.sent.load(),3);
        QCOMPARE(script.pulses.load(),0);
    }

    // Isolated, opt-in GUI test on the dedicated EQMOD simulator. A fixture
    // sets tracking at home. No physical driver, camera or selected settings.
    void eqmodAssistant()
    {
        const auto mode = qEnvironmentVariable("SELENEWATCH_EQMOD_ASSISTANT_TEST");
        if (mode != "run" && mode != "stop" && mode != "close") QSKIP("Optional EQMOD simulator UI");
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        const PolarPlan plan{40,0,trialField({0,80},40,-70,0s),15,1min,3min,{}, {0,10}};
        PolarSequenceDialog dialog(plan,guider,&AscomMount::setupSimulator,[] { return QString{}; });
        dialog.show();
        auto* action = dialog.findChild<QPushButton*>("sequenceAction");
        auto* confirm = dialog.findChild<QCheckBox*>("sequenceConfirm");
        auto* stop = dialog.findChild<QPushButton*>("sequenceStop");
        auto* status = dialog.findChild<QLabel*>("sequenceStatus");
        auto* log = dialog.findChild<QPlainTextEdit*>("sequenceLog");
        auto* each = dialog.findChild<QCheckBox*>("sequenceAsk");
        QVERIFY(each->isChecked() && !confirm->isChecked() && !stop->isEnabled());
        action->click();
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.setupConnection,10000);
        QTRY_VERIFY_WITH_TIMEOUT(confirm->isEnabled(),10000);
        QVERIFY(!action->isEnabled());
        if (mode != "run") each->click();
        confirm->click();
        QTRY_VERIFY(action->isEnabled());
        action->click();
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mount.slewing,10000);
        QVERIFY(stop->isEnabled());
        QTRY_COMPARE(dialog.findChild<QLabel*>("sequenceView1")->text(),QString("Slewing"));
        const auto folder = qEnvironmentVariable("SELENEWATCH_POLAR_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/automatic-moving.png"));
        if (mode == "close")
        {
            dialog.close();
            QVERIFY(dialog.isVisible());
        }
        else if (mode == "stop")
        {
            stop->click();
            QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("Standstill confirmed"),10000);
            QVERIFY(!guider.status().guide.mount.slewing);
            QVERIFY(!log->toPlainText().contains("accepted"));
            dialog.reject();
        }
        else
        {
            QTRY_VERIFY_WITH_TIMEOUT(action->isEnabled() || !stop->isEnabled(),70000);
            QVERIFY2(action->text().contains("view 2"),qPrintable(log->toPlainText()));
            dialog.findChild<QCheckBox*>("sequenceMiss")->click();
            action->click();
            QTRY_VERIFY_WITH_TIMEOUT(action->isEnabled() || !stop->isEnabled(),30000);
            QVERIFY2(action->text().contains("Retry"),qPrintable(log->toPlainText()));
            if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/automatic-retry.png"));
            action->click();
            QTRY_VERIFY_WITH_TIMEOUT(action->isEnabled() || !stop->isEnabled(),10000);
            QVERIFY2(action->text().contains("view 3"),qPrintable(log->toPlainText()));
            action->click();
            QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(),30000);
            QVERIFY2(status->text().contains("Simulation complete"),qPrintable(log->toPlainText()));
            QVERIFY(action->isHidden());
            if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/automatic-complete.png"));
            QCOMPARE(log->toPlainText().count("accepted"),3);
            QCOMPARE(log->toPlainText().count("starting slew"),3);
            QCOMPARE(guider.status().guide.pulses,0);
            dialog.reject();
        }
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isVisible(),12000);
        QVERIFY(!guider.status().guide.mountConnected);
    }

    // Optional integration check. An external test controller owns the
    // simulator movements. SeleneWatch reads the normal guiding connection.
    void eqmodSimulator()
    {
        if (!qEnvironmentVariableIsSet("SELENEWATCH_TEST_EQMOD_SIM"))
            QSKIP("Optional EQMOD simulator with two externally initiated 15 degree turns");
        QTemporaryDir directory;
        QObject context;
        EventWriter writer(&context,directory.path(),size_t{1} << 20,{});
        Guider guider(writer,{});
        guider.requestConnect([] { return std::make_unique<AscomMount>("EQMOD_SIM.Telescope"); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,5000);
        std::optional<MountPointing> origin;
        for (int i = 0; i < 2; ++i)
        {
            std::optional<PolarTurn> turn;
            const auto deadline = steady_clock::now()+35s;
            while (steady_clock::now() < deadline)
            {
                auto result = guider.requestPointing();
                QVERIFY(result.wait_for(3s) == std::future_status::ready);
                MountPointing current{};
                try { current = result.get(); }
                catch (const std::exception& e) { QFAIL(e.what()); }
                if (!origin) origin = current;
                const auto problem = pointingProblem(current,origin->latitude,origin->longitude,system_clock::now());
                QVERIFY2(problem.isEmpty(),qPrintable(problem));
                if (!turn) turn.emplace(current,15,steady_clock::now());
                const auto issue = turn->observe(current,steady_clock::now());
                QVERIFY2(issue.isEmpty(),qPrintable(issue));
                if (turn->settled()) break;
                QTest::qWait(250);
            }
            QVERIFY(turn && turn->settled());
        }
        QCOMPARE(guider.status().guide.pulses,0);
    }

    // The knob adjustment after a run: fresh solves of the last view, the
    // large summary, pause and resume, overshoot and reversal.
    void adjustmentFeedback()
    {
        auto shots = observations();
        auto overshoot = shots.back();
        overshoot.solution.raDeg += 0.045;
        overshoot.solution.decDeg += 0.068;
        overshoot.solution.upAngleDeg -= 0.033;
        for (int i = 0; i < 2; ++i)
        {
            overshoot.utc += 4s;
            overshoot.steady += 4s;
            shots.push_back(overshoot);
        }
        const auto plan = balcony();
        int index = int(plan.views());
        bool failure = false;
        auto time = shots[index-1].utc+1s;
        auto steady = shots[index-1].steady+1s;
        auto starField = [](PolarCapture& capture) {
            capture.message = "Simulated star field";
            capture.preview = QImage(420,300,QImage::Format_RGB32);
            capture.preview.fill(QColor("#071120"));
            capture.native = capture.preview.size();
            for (int i = 0; i < 80; ++i)
            {
                const int x = (i*163)%420, y = (i*i*31+29)%300;
                capture.stars.emplace_back(x+0.5,y+0.5);
                capture.preview.setPixelColor(x,y,Qt::white);
            }
        };
        PolarAlignmentDialog::Input input;
        input.utc = [&] { return time; };
        input.steady = [&] { return steady; };
        input.unavailable = [] { return QString{}; };
        input.discardCalibration = [] {};
        bool hinted = true;
        input.capture = [&](PolarCapture& capture) {
            hinted &= capture.hint.has_value();
            if (failure) { capture.message = "No stars."; return; }
            capture.sample = shots.at(index++);
            starField(capture);
            time = capture.sample->utc+1s;
            steady = capture.sample->steady+1s;
        };
        PolarCapture final;
        final.sample = shots[index-1];
        starField(final);
        PolarAlignmentDialog dialog(plan,input,{shots.begin(),shots.begin()+index},final,nullptr);
        dialog.show();
        auto* solve = dialog.findChild<QPushButton*>("measurePolar");
        auto* result = dialog.findChild<QLabel*>("polarCorrection");
        auto* step = dialog.findChild<QLabel*>("polarStep");
        auto* banner = dialog.findChild<QLabel*>("polarBanner");
        auto* total = dialog.findChild<QLabel*>("polarTotal");
        auto* knobs = dialog.findChild<QLabel*>("polarKnobs");
        auto* steps = dialog.findChild<QLabel*>("polarSteps");
        QVERIFY(solve && result && step && banner && total && knobs && steps);
        const auto stage = [banner] { return PolarStage(banner->property("stage").toInt()); };
        QCOMPARE(stage(),PolarStage::Adjust);
        QVERIFY(banner->text().contains("Adjust your knobs"));
        QVERIFY(steps->text().contains("✓ View 3") && steps->text().contains("▶ Adjust"));
        QVERIFY2(total->text().contains("Polar error") && total->isVisible(),qPrintable(total->text()));
        QVERIFY2(knobs->text().contains("Lower") && knobs->text().contains("Turn west"),qPrintable(knobs->text()));
        QVERIFY(result->text().contains("Lower") && result->text().contains("west"));
        auto* projection = dialog.findChild<QWidget*>("polarProjection");
        QVERIFY(projection && projection->isVisible());
        QVERIFY(dialog.findChild<QSpinBox*>()->y() > projection->geometry().bottom());
        const auto folder = qEnvironmentVariable("SELENEWATCH_POLAR_SHOTS");
        if (!folder.isEmpty()) QVERIFY(dialog.grab().save(folder+"/adjust.png"));
        // A failed refresh pauses the feedback and hides the directions.
        failure = true;
        const QString previous = result->text();
        QCOMPARE(solve->text(),"Pause feedback");
        QTRY_COMPARE_WITH_TIMEOUT(solve->text(),"Resume feedback",4000);
        QCOMPARE(result->text(),previous);
        QVERIFY(!result->isVisible() && step->text().contains("Stale"));
        QVERIFY(!projection->isVisible() && !total->isVisible());
        QCOMPARE(stage(),PolarStage::Waiting);
        failure = false;
        solve->click();
        QTRY_VERIFY(result->isVisible() && result->text().contains("6′"));
        QTRY_VERIFY(result->text().contains("error   Within model tolerance"));
        QVERIFY2(total->text().contains("improving") && total->text().contains("Within goal"),qPrintable(total->text()));
        auto* refresh = dialog.findChild<QTimer*>("polarRefresh");
        refresh->start(0);
        QTRY_VERIFY(result->text().contains("Possible overshoot"));
        QVERIFY(!result->text().contains("Reverse"));
        refresh->start(0);
        QTRY_VERIFY(result->text().contains("Reverse"));
        QVERIFY(result->text().contains("Turn east") && knobs->text().contains("Turn east"));
        QVERIFY(hinted);
        solve->click();
        QVERIFY(!result->isVisible());
        time += 121s;
        steady += 121s;
        QTest::qWait(1100);
        QVERIFY(!result->isEnabled());
    }

    // Three solves within goal show the closing summary and the one-click
    // fresh run, which closes the window with its own result code.
    void alignmentDone()
    {
        const auto plan = balcony();
        const auto start = observations()[0].utc;
        std::vector<PolarSample> shots;
        for (size_t i = 0; i < plan.views(); ++i)
        {
            const auto dt = i*plan.interval;
            const auto field = trialField(plan.first,plan.latitude,i*plan.step,dt);
            const auto centre = polarHint(plan,field,start+dt);
            shots.push_back({{centre.raDeg,centre.decDeg,1,0,false},start+dt+1s,
                steady_clock::time_point{}+dt+1s,2});
        }
        auto time = shots.back().utc+5s;
        auto steady = shots.back().steady+5s;
        PolarAlignmentDialog::Input input;
        input.utc = [&] { return time; };
        input.steady = [&] { return steady; };
        input.unavailable = [] { return QString{}; };
        input.discardCalibration = [] {};
        input.capture = [&](PolarCapture& capture) {
            auto next = shots.back();
            next.utc = time-1s;
            next.steady = steady-1s;
            capture.sample = next;
            time += 5s;
            steady += 5s;
        };
        PolarCapture final;
        final.sample = shots.back();
        PolarAlignmentDialog dialog(plan,input,shots,final,nullptr);
        dialog.show();
        auto* done = dialog.findChild<QLabel*>("polarDone");
        auto* again = dialog.findChild<QPushButton*>("measureAgain");
        auto* refresh = dialog.findChild<QTimer*>("polarRefresh");
        auto* total = dialog.findChild<QLabel*>("polarTotal");
        QVERIFY(done && again && refresh && total);
        QVERIFY2(total->text().contains("Within goal"),qPrintable(total->text()));
        QVERIFY(done->isHidden()); // One solve is not enough.
        refresh->start(0);
        QTRY_VERIFY(total->text().contains("Within goal"));
        QTest::qWait(50);
        QVERIFY(done->isHidden());
        refresh->start(0);
        QTRY_VERIFY2(done->isVisible(),"The closing summary is not shown after three solves");
        QVERIFY(done->text().contains("return the mount to pole home on the controller before a new run"));
        QVERIFY(done->text().contains("calibrate guiding again"));
        QVERIFY(again->isEnabled());
        again->click();
        QVERIFY(!dialog.isVisible());
        QCOMPARE(dialog.result(),int(PolarAlignmentDialog::kMeasureAgain));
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
