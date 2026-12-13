#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "recording/event_writer.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <cmath>

namespace {
using namespace std::chrono;
using State = SetupResult::State;

MountPointing origin()
{
    return {110,35,40,10,system_clock::now(),true,true,5,20,0,PierSide::East,false};
}

// Faults chosen before connection. The test only reads the atomic counters
// until the guide thread finishes the command.
struct Script
{
    enum Fault { None, NoAccess, Parked, NoAsync, Flip, Stale, Slip, Dropped, ThrowAfterSend,
        StuckAbort, SlowCheck, Moving, LateReply, StartupDrift };
    Fault fault = None;
    std::atomic<int> sent{}, aborted{}, disconnected{}, pulses{}, checking{};
    double target = 0;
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
    SetupMotion* setupMotion() override { return script_.fault == Script::NoAccess ? nullptr : this; }
    PierSide destinationSide(double,double) override
    {
        ++script_.checking;
        if (script_.fault == Script::SlowCheck) std::this_thread::sleep_for(300ms);
        return script_.fault == Script::Flip ? PierSide::West : PierSide::East;
    }
    void slewAsync(double raDeg,double decDeg) override
    {
        if (decDeg != 20) throw std::runtime_error("Unexpected declination.");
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
        s.pierSide = PierSide::East;
        s.slewing = script_.sent && !script_.aborted && (script_.fault == Script::Moving ||
            script_.fault == Script::StuckAbort);
        return s;
    }
    std::optional<MountPointing> pointing() override
    {
        auto p = origin();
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
