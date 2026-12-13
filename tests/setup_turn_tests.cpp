#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "recording/event_writer.h"
#include "session/polar_sequence.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <cmath>

namespace {
using namespace std::chrono;
using State = SetupResult::State;
using Phase = PolarSequence::State;

PolarPlan sequencePlan(double longitude)
{
    // At 40 N, declination +50 culminates at altitude 80 due north.
    return {40,longitude,trialField({0,80},40,-70,0s),15,1min,3min,{}, {0,10}};
}

// Use the measured horizontal field after each arrival. No camera, solver
// installation, saved settings or real observation participates.
PolarSample syntheticSolve(const PolarPlan& plan, const MountPointing& p)
{
    QTest::qWait(100);
    const auto utc = system_clock::now();
    const auto position = polarHint(plan,{p.azimuth,p.altitude},utc-40ms);
    return {{position.raDeg,position.decDeg,1,0,false},utc,steady_clock::now(),0.08};
}

MountPointing origin()
{
    return {110,35,40,10,system_clock::now(),true,true,5,20,0,PierSide::East,false};
}

// Faults chosen before connection. The test only reads the atomic counters
// until the guide thread finishes the command.
struct Script
{
    enum Fault { None, NoAccess, Parked, NoAsync, Flip, Stale, Slip, Dropped, ThrowAfterSend,
        StuckAbort, SlowCheck, Moving, LateReply, StartupDrift, Sequence, LeavingHome };
    Fault fault = None;
    std::atomic<int> sent{}, aborted{}, disconnected{}, pulses{}, checking{};
    double target = 0;
    // Choose local midnight so scripted tests work in daylight too.
    double longitude = std::remainder(-duration<double>(system_clock::now().time_since_epoch()).count()/240,360.);
    bool sequence() const { return fault == Sequence || fault == LeavingHome; }
    // A physical driver chosen in Guiding: live setup access only. A polar
    // (fork or wedge) mount reports no German pier side. Set before connect.
    bool live = false, polarMount = false, atFirstField = false, noHourAngle = false;
};

// Scripted COM substitute. Only the guide thread may read or mutate its
// local state. The test owns Script and outlives the guider.
class TestMount final : public Mount, public SetupMotion
{
public:
    explicit TestMount(Script& script) : script_(script) {}
    std::string name() const override { return "Test setup mount"; }
    void connect() override {}
    void disconnect() override { ++script_.disconnected; }
    void pulseGuide(GuideDirection,int) override { ++script_.pulses; }
    void stopTracking() override { throw std::runtime_error("Unexpected tracking change."); }
    SetupMotion* setupMotion() override
    {
        return script_.live || script_.fault == Script::NoAccess ? nullptr : this;
    }
    SetupMotion* liveMotion() override { return script_.live ? this : nullptr; }
    PierSide destinationSide(double,double) override
    {
        ++script_.checking;
        if (script_.fault == Script::SlowCheck) std::this_thread::sleep_for(300ms);
        if (script_.polarMount) return PierSide::NotApplicable;
        return script_.fault == Script::Flip ? PierSide::West : PierSide::East;
    }
    void slewAsync(double raDeg,double decDeg) override
    {
        if (std::abs(decDeg-(script_.sequence() ? 50 : 20)) > 1e-6)
            throw std::runtime_error("Unexpected declination.");
        script_.target = raDeg;
        ++script_.sent;
        if (script_.fault == Script::ThrowAfterSend) throw std::runtime_error("Command reply lost.");
        if (script_.fault == Script::LateReply) std::this_thread::sleep_for(3200ms);
    }
    void abortSlew() override
    {
        ++script_.aborted;
        if (script_.fault == Script::StuckAbort) throw std::runtime_error("Abort failed.");
    }
    MountState state() override
    {
        MountState s;
        s.connected = !(script_.fault == Script::Dropped && script_.sent);
        s.tracking = true;
        s.parked = script_.fault == Script::Parked;
        s.pierSide = script_.polarMount ? PierSide::Unknown : PierSide::East;
        s.nonGermanEquatorial = script_.polarMount;
        s.slewing = script_.sent && !script_.aborted && (script_.fault == Script::Moving ||
            script_.fault == Script::StuckAbort || script_.fault == Script::LeavingHome);
        return s;
    }
    std::optional<MountPointing> pointing() override
    {
        auto p = origin();
        if (script_.sequence())
        {
            p.latitude = 40;
            p.longitude = script_.longitude;
            // Pole home at hour angle -90, or already at view 1 (-70).
            const bool home = !script_.sent && !script_.atFirstField;
            p.raDeg = script_.sent ? script_.target : home ? 5 : 345;
            p.decDeg = home ? 90 : 50;
            const double hourAngle = -90+std::remainder(5-p.raDeg,360.);
            if (!script_.noHourAngle) p.hourAngleDeg = hourAngle;
            const auto v = home ? SkyDirection{0,40} : trialField({0,80},40,hourAngle,0s);
            p.azimuth = v.azimuth;
            p.altitude = v.altitude;
            return p;
        }
        if (script_.fault == Script::StartupDrift && reads_++) p.raDeg += 0.3;
        if (script_.fault == Script::NoAsync) p.canSlewAsync = false;
        if (script_.sent)
        {
            p.raDeg = script_.fault == Script::Moving ? 2 : script_.target;
            if (script_.fault == Script::Slip) p.decDeg += 0.3;
            if (script_.fault == Script::Stale && !script_.aborted) p.utc -= 15s;
        }
        return p;
    }
private:
    Script& script_;
    int reads_ = 0;
};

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
        // A railing spike clears the ideal fixed-hour-angle rehearsal but
        // blocks a simulator which moves in declination before changing RA.
        auto railing = plan;
        railing.horizon.lower = {{29.9,0},{30,38},{30.1,0}};
        QVERIFY(checkRehearsalHome(railing,now+1min).isEmpty());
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
            if (!hourAngle) QVERIFY2(run.message().contains("Start at view 1"),qPrintable(run.message()));
        }
    }

    // A fork or wedge mount without an hour angle starts at view 1. The
    // first step solves in place. Every later slew needs its own approval.
    void liveSequenceAtFirstField()
    {
        Fixture f;
        f.script.live = f.script.polarMount = f.script.atFirstField = f.script.noHourAngle = true;
        f.start(Script::Sequence);
        const auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan,false,f.guider.status().guide.liveConnection,true);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            QCOMPARE(f.script.sent.load(),std::max(i-1,0));
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve,qPrintable(run.message()));
            QCOMPARE(run.field()->pier,PierSide::NotApplicable);
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),2);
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
