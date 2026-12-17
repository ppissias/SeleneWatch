#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "recording/event_writer.h"
#include "session/polar_sequence.h"
#include "scripted_mount.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <cmath>

namespace {
using namespace std::chrono;
using State = SetupResult::State;
using Phase = PolarSequence::State;
using namespace scripted;

// Use the measured horizontal field after each arrival. No camera, solver
// installation, saved settings or real observation participates.
PolarSample syntheticSolve(const PolarPlan& plan, const MountPointing& p)
{
    QTest::qWait(100);
    const auto utc = system_clock::now();
    const auto position = polarHint(plan,{p.azimuth,p.altitude},utc-40ms);
    return {{position.raDeg,position.decDeg,1,0,false},utc,steady_clock::now(),0.08};
}

// Each case has a fresh guider and temporary writer. No camera, session,
// settings or saved mount selection is consulted.
struct Fixture
{
    QTemporaryDir directory;
    QObject context;
    EventWriter writer{&context,directory.path(),size_t{1} << 20,{}};
    Script script;
    Guider guider{writer,{}};
    void start(Script::Fault fault)
    {
        script.fault = fault;
        guider.requestConnect([this] { return std::make_unique<TestMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,3000);
    }
};
} // namespace

// The optional integration case can only construct the EQMOD simulator.
// All other tests are local and independent of installed drivers.
class SetupTest final : public QObject
{
    Q_OBJECT
private slots:
    void preflight()
    {
        for (auto fault : {Script::NoAccess,Script::Parked,Script::NoAsync,Script::Flip,Script::StartupDrift})
        {
            Fixture f;
            f.start(fault);
            auto result = f.guider.requestSetupTurn(origin(),15).get();
            QCOMPARE(result.state,State::Refused);
            QCOMPARE(f.script.sent.load(),0);
            QCOMPARE(f.script.aborted.load(),0);
        }
        Fixture f;
        f.start(Script::None);
        auto p = origin();
        for (double step : {0.,4.,46.,-90.})
            QCOMPARE(f.guider.requestSetupTurn(p,step).get().state,State::Refused);
        p.raDeg += 3;
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        p = origin();
        p.utc -= 20s;
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        f.guider.offer({},true);
        QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
    }

    void arriveAndWrap()
    {
        Fixture f;
        f.start(Script::None);
        auto result = f.guider.requestSetupTurn(origin(),15).get();
        QVERIFY2(result.state == State::Arrived,result.reason.c_str());
        QVERIFY(result.position && !result.position->slewing);
        QCOMPARE(result.position->raDeg,350.);
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.aborted.load(),0);
        QCOMPARE(f.script.pulses.load(),0);
    }

    void stopBeforeDispatch()
    {
        Fixture f;
        f.start(Script::SlowCheck);
        auto reply = f.guider.requestSetupTurn(origin(),15);
        QTRY_VERIFY(f.script.checking.load());
        f.guider.abortSetupTurn();
        QCOMPARE(reply.get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
        QCOMPARE(f.script.aborted.load(),0);
    }

    void stopDuringMotion()
    {
        for (int action = 0; action < 5; ++action)
        {
            Fixture f;
            f.start(Script::Moving);
            auto reply = f.guider.requestSetupTurn(origin(),15);
            QTRY_VERIFY(f.guider.status().guide.setupPosition && f.guider.status().guide.mount.slewing);
            QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
            if (action == 0) f.guider.abortSetupTurn();
            if (action == 1) f.guider.requestDisconnect();
            if (action == 2) f.guider.shutdown();
            if (action == 3) f.guider.offer({},true);
            if (action == 4) f.guider.requestCalibration();
            const auto outcome = reply.get();
            QVERIFY2(outcome.state == State::Stopped,outcome.reason.c_str());
            QVERIFY(outcome.position && !outcome.position->slewing);
            QCOMPARE(f.script.sent.load(),1);
            QCOMPARE(f.script.aborted.load(),1);
            QCOMPARE(f.script.pulses.load(),0);
            if (action == 1 || action == 2) QTRY_COMPARE(f.script.disconnected.load(),1);
        }
    }

    void driverFailures()
    {
        for (auto fault : {Script::Stale,Script::Slip,Script::Dropped,Script::ThrowAfterSend,
                           Script::LateReply,Script::StuckAbort})
        {
            Fixture f;
            f.start(fault);
            auto reply = f.guider.requestSetupTurn(origin(),15);
            QTRY_VERIFY(f.script.sent.load());
            if (fault == Script::StuckAbort) f.guider.abortSetupTurn();
            const auto outcome = reply.get();
            if (fault == Script::Dropped || fault == Script::StuckAbort)
            {
                QCOMPARE(outcome.state,State::Unknown);
                QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
            }
            else
                QVERIFY2(outcome.state == State::Stopped,outcome.reason.c_str());
            QCOMPARE(f.script.aborted.load(),1);
            QCOMPARE(f.script.sent.load(),1);
        }
    }

    void simulatorConnection()
    {
        Fixture f;
        auto create = [&f]{ return std::make_unique<TestMount>(f.script); };
        f.script.fault = Script::Sequence;
        f.guider.offer({},true);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        f.guider.endGuiding("Stream stopped.");
        // A read on the guide thread drains the stream-end request first.
        f.guider.requestPointing().wait();
        QVERIFY(f.guider.requestSimulatorLink(create).get().isEmpty());
        const auto first = f.guider.status().guide.setupConnection;
        QVERIFY(first);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),0);
        QVERIFY(f.guider.requestSimulatorLink({},first).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),1);
        QVERIFY(f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(f.guider.requestSimulatorLink({},first).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),1);
        const auto second = f.guider.status().guide.setupConnection;
        QVERIFY(second && first != second);
        QVERIFY(f.guider.requestSimulatorLink({},second).get().isEmpty());
        f.script.fault = Script::NoAccess;
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::NoAccess);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(f.guider.status().guide.mountConnected);
        QCOMPARE(f.script.disconnected.load(),2);
        QCOMPARE(f.script.sent.load(),0);
    }

    void homeRoute()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        const auto now = system_clock::now();
        const auto leg = polarDeparture(plan,-90,now);
        QVERIFY2(leg.problem.isEmpty(),qPrintable(leg.problem));
        QVERIFY(std::abs(leg.westDeg-20) < 1e-6 && std::abs(leg.decDeg-50) < 1e-6);
        QVERIFY(!polarDeparture(plan,90,now).problem.isEmpty());
        QVERIFY(!polarDeparture(plan,-75,now).problem.isEmpty());
        // A railing spike leaves the planned views clear but blocks a mount
        // which moves in declination before changing RA on its way from home.
        auto railing = plan;
        railing.horizon.lower = {{29.9,0},{30,38},{30.1,0}};
        QVERIFY(checkPolarRoute(railing,now).isEmpty());
        QVERIFY(polarDeparture(railing,-90,now).problem.contains("Home route blocked"));
        auto south = plan;
        south.latitude = -40;
        south.first = trialField({180,80},-40,70,0s);
        south.step = -15;
        const auto mirrored = polarDeparture(south,90,now);
        QVERIFY2(mirrored.problem.isEmpty(),qPrintable(mirrored.problem));
        QVERIFY(std::abs(mirrored.westDeg+20) < 1e-6 && std::abs(mirrored.decDeg+50) < 1e-6);
        auto p = f.guider.requestPointing().get();
        p.decDeg = 80;
        QCOMPARE(f.guider.requestSetupDeparture(p,20,50).get().state,State::Refused);
        plan.horizon.sectors.push_back({15,15.1});
        QVERIFY(checkPolarRoute(plan,now).isEmpty());
        QVERIFY(plan.horizon.opening(0,plan.horizon.margin).obstruction(40).isEmpty());
        PolarSequence blocked(f.guider,plan);
        blocked.approve();
        QTRY_VERIFY((blocked.poll(),blocked.state() == Phase::Failed));
        QVERIFY2(blocked.message().contains("Home route blocked"),qPrintable(blocked.message()));
        QCOMPARE(f.script.sent.load(),0);
    }

    void sequenceApprovals()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            QCOMPARE(f.script.sent.load(),i);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve,qPrintable(run.message()));
            if (i == 1)
            {
                const auto old = run.attempt();
                run.solved(old,{});
                QCOMPARE(run.state(),Phase::Retry);
                run.retry();
                QTRY_VERIFY((run.poll(),run.state() == Phase::Solve));
                run.solved(old,run.samples().front());
                QCOMPARE(run.state(),Phase::Solve);
            }
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),3);
        QCOMPARE(f.script.pulses.load(),0);
        QVERIFY(run.report().correction);
    }

    void disconnectWhileWaiting()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan);
        run.approve();
        QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve),8000);
        run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
        QTRY_VERIFY((run.poll(),run.state() == Phase::Approval));
        f.guider.requestDisconnect();
        QTRY_VERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::Sequence);
        run.approve();
        QTRY_VERIFY((run.poll(),run.state() == Phase::Failed));
        QVERIFY2(run.message().contains("connection changed"),qPrintable(run.message()));
        QCOMPARE(f.script.sent.load(),1);
    }

    void stopDeparture()
    {
        Fixture f;
        f.start(Script::LeavingHome);
        const auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan,false);
        run.approve();
        QTRY_VERIFY((run.poll(),f.guider.status().guide.mount.slewing));
        run.stop();
        QCOMPARE(run.state(),Phase::Stopping);
        QTRY_VERIFY((run.poll(),run.state() == Phase::Stopped));
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.aborted.load(),1);
        QCOMPARE(run.attempt(),0u);
        QVERIFY(run.samples().empty());
    }

    void rejectOldExposure()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan,false);
        const auto old = syntheticSolve(plan,f.guider.requestPointing().get());
        run.approve();
        QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve),8000);
        run.solved(run.attempt(),old);
        QCOMPARE(run.state(),Phase::Failed);
        QCOMPARE(f.script.sent.load(),1);
        QVERIFY(run.samples().empty());
    }

    // A driver chosen in Guiding exposes only the live capability. Every
    // command must name the current live connection.
    void liveConnection()
    {
        Fixture f;
        f.script.live = true;
        f.start(Script::None);
        const auto guide = f.guider.status().guide;
        QVERIFY(guide.liveConnection && !guide.setupConnection);
        const auto p = f.guider.requestPointing().get();
        QCOMPARE(p.setupConnection,guide.liveConnection);
        QVERIFY(!p.hourAngleDeg); // A relative turn needs no hour angle.
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        QCOMPARE(f.guider.requestSetupTurn(p,15,guide.liveConnection+1).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
        const auto result = f.guider.requestSetupTurn(p,15,guide.liveConnection).get();
        QVERIFY2(result.state == State::Arrived,result.reason.c_str());
        QCOMPARE(result.position->raDeg,350.);
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.pulses.load(),0);
        // A reconnect invalidates the approval even at the same coordinates.
        f.guider.requestDisconnect();
        QTRY_VERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::None);
        const auto again = f.guider.status().guide.liveConnection;
        QVERIFY(again && again != guide.liveConnection);
        QCOMPARE(f.guider.requestSetupTurn(*result.position,15,guide.liveConnection).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),1);
        // A live approval cannot drive the simulator capability.
        Fixture simulator;
        simulator.start(Script::None);
        QVERIFY(!simulator.guider.status().guide.liveConnection);
        QCOMPARE(simulator.guider.requestSetupTurn(origin(),15,1).get().state,State::Refused);
        QCOMPARE(simulator.script.sent.load(),0);
    }

    // Leaving pole home needs the driver's hour angle. A simulator-mode
    // plan cannot command a live driver.
    void liveHomeDeparture()
    {
        for (bool hourAngle : {true,false})
        {
            Fixture f;
            f.script.live = true;
            f.script.noHourAngle = !hourAngle;
            f.start(Script::Sequence);
            const auto plan = sequencePlan(f.script.longitude);
            if (hourAngle)
            {
                PolarSequence simulatorPlan(f.guider,plan,false);
                simulatorPlan.approve();
                QTRY_VERIFY_WITH_TIMEOUT((simulatorPlan.poll(),simulatorPlan.state() == Phase::Failed),8000);
                QCOMPARE(f.script.sent.load(),0);
            }
            PolarSequence run(f.guider,plan,false,f.guider.status().guide.liveConnection);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == (hourAngle ? Phase::Solve : Phase::Failed),qPrintable(run.message()));
            QCOMPARE(f.script.sent.load(),hourAngle ? 1 : 0);
            if (!hourAngle) QVERIFY2(run.message().contains("hour angle unavailable"),qPrintable(run.message()));
        }
    }

    void previewNeverMoves()
    {
        Fixture f;
        f.script.live = true;
        f.start(Script::Sequence);
        const auto plan = sequencePlan(f.script.longitude);
        const auto p = f.guider.requestPointing().get();
        const auto departure = checkedPolarDeparture(plan,p,system_clock::now());
        QVERIFY2(departure.problem.isEmpty(),qPrintable(departure.problem));
        const auto query = polarPrediction(plan,p,departure);
        f.script.flipAt = 2;
        QVERIFY_THROWS_EXCEPTION(PredictedFlip,f.guider.requestPointing(query).get());
        f.script.unknownAt = 3;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,f.guider.requestPointing(query).get());
        QCOMPARE(f.guider.requestPointing(query).get().setupConnection,p.setupConnection);
        QCOMPARE(f.script.checking.load(),6);
        QCOMPARE(f.script.sent.load(),0);
        f.script.flipAt = 7; // Prediction changed after the plan was reviewed.
        const auto blocked = f.guider.requestSetupDeparture(p,departure.westDeg,departure.decDeg,p.setupConnection).get();
        QCOMPARE(blocked.state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
    }

    void liveSequenceHiddenHome()
    {
        Fixture f;
        f.script.live = f.script.polarMount = true;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        plan.horizon.sectors.push_back({355,5});
        QVERIFY(!polarDeparture(plan,-90,system_clock::now()).problem.isEmpty());
        plan.horizon.visibilityOnly = true;
        PolarSequence run(f.guider,plan,false,f.guider.status().guide.liveConnection);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            QCOMPARE(f.script.sent.load(),i);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve,qPrintable(run.message()));
            QCOMPARE(run.field()->pier,PierSide::NotApplicable);
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),3);
        QCOMPARE(f.script.pulses.load(),0);
        QVERIFY(run.report().correction);
    }

    void eqmodSequence()
    {
        const auto mode = qEnvironmentVariable("SELENEWATCH_EQMOD_SEQUENCE_TEST");
        if (mode != "1" && mode != "stop")
            QSKIP("Optional isolated EQMOD sequence from simulator home");
        Fixture f;
        auto& guider = f.guider;
        guider.requestConnect(&AscomMount::setupSimulator);
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected || !guider.status().guide.mountError.empty(),10000);
        QVERIFY2(guider.status().guide.mountConnected,guider.status().guide.mountError.c_str());
        const auto plan = sequencePlan(0);
        PolarSequence run(guider,plan,false);
        const auto start = steady_clock::now();
        run.approve();
        if (mode == "stop")
        {
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),guider.status().guide.mount.slewing ||
                run.state() == Phase::Failed),10000);
            QVERIFY2(run.state() == Phase::Moving,qPrintable(run.message()));
            run.stop();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() != Phase::Stopping),10000);
            QVERIFY2(run.state() == Phase::Stopped,qPrintable(run.message()));
            QVERIFY(!guider.status().guide.mount.slewing);
            QVERIFY(guider.status().guide.mount.tracking);
            QCOMPARE(run.attempt(),0u);
            qInfo() << "EQMOD departure cancelled" << run.message();
            return;
        }
        int moves = 0;
        bool retry = false;
        while (true)
        {
            const auto prior = run.state();
            run.poll();
            if (prior != Phase::Moving && run.state() == Phase::Moving) ++moves;
            if (run.state() == Phase::Solve)
            {
                QVERIFY(run.field() && !run.field()->slewing);
                qInfo() << "EQMOD settled field" << run.samples().size()+1
                        << duration_cast<milliseconds>(steady_clock::now()-start).count() << "ms";
                if (!retry && run.samples().size() == 1)
                {
                    retry = true;
                    run.solved(run.attempt(),{});
                    QCOMPARE(run.state(),Phase::Retry);
                    run.retry();
                }
                else run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            }
            if (run.state() != Phase::Moving && run.state() != Phase::Checking && run.state() != Phase::Stopping)
                break;
            if (steady_clock::now()-start > 120s) run.stop();
            QTest::qWait(40);
        }
        QVERIFY2(run.state() == Phase::Complete,qPrintable(run.message()));
        QCOMPARE(moves,3);
        QCOMPARE(run.samples().size(),size_t(3));
        QCOMPARE(run.attempt(),4u);
        QVERIFY(run.report().correction);
        QCOMPARE(guider.status().guide.pulses,0);
        QVERIFY(guider.status().guide.mount.tracking);
    }

    void eqmod()
    {
        if (qEnvironmentVariable("SELENEWATCH_EQMOD_TURN_TEST") != "1")
            QSKIP("Optional EQMOD simulator only");
        Fixture f;
        auto& guider = f.guider;
        guider.requestConnect(&AscomMount::setupSimulator);
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected || !guider.status().guide.mountError.empty(),10000);
        QVERIFY2(guider.status().guide.mountConnected,guider.status().guide.mountError.c_str());
        const auto initial = guider.requestPointing().get();
        QCOMPARE(guider.requestSetupTurn(initial,46).get().state,State::Refused);
        const auto unchanged = guider.requestPointing().get();
        QVERIFY(!unchanged.slewing && std::abs(std::remainder(unchanged.raDeg-initial.raDeg,360.)) < 0.02);
        qInfo() << "EQMOD 46 degree request refused before movement";
        for (int i = 0; i < 3; ++i)
        {
            const auto p = guider.requestPointing().get();
            const double step = i == 0 ? 15 : -15;
            auto reply = guider.requestSetupTurn(p,step);
            const auto start = steady_clock::now();
            bool sawMotion = false;
            auto stopRequested = start;
            while (reply.wait_for(50ms) != std::future_status::ready)
            {
                const auto status = guider.status().guide;
                if (status.mount.slewing && !sawMotion)
                {
                    sawMotion = true;
                    stopRequested = steady_clock::now();
                    if (i == 1) guider.abortSetupTurn();
                    if (i == 2) guider.requestDisconnect();
                }
                if (steady_clock::now()-start > 40s) guider.abortSetupTurn();
            }
            const auto result = reply.get();
            qInfo() << "EQMOD" << (i == 0 ? "arrival" : i == 1 ? "abort" : "disconnect")
                    << step << "degree command" << result.reason.c_str()
                    << duration_cast<milliseconds>(steady_clock::now()-(i ? stopRequested : start)).count() << "ms";
            QVERIFY2(result.state == (i == 0 ? State::Arrived : State::Stopped),result.reason.c_str());
            QVERIFY(sawMotion && result.position && !result.position->slewing);
            QVERIFY(result.position->pier == p.pier && std::abs(p.decDeg-result.position->decDeg) < 0.1);
            if (i == 2) QTRY_VERIFY(!guider.status().guide.mountConnected);
            else QVERIFY(guider.status().guide.mount.tracking);
            QCOMPARE(guider.status().guide.pulses,0);
        }
    }
};

QTEST_GUILESS_MAIN(SetupTest)
#include "setup_turn_tests.moc"
