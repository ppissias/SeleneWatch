#pragma once

#include "sources/frame_source.h"

#include <QtTest/QtTest>

#include <atomic>
#include <memory>

// Feature-141, the same check for every camera family: a listener that allows
// one exposure and nothing else, as a time-lapse with two exposures does.
class ExposureOnlyListener final : public FrameSourceListener
{
public:
    explicit ExposureOnlyListener(double allowed) : allowed_(allowed) {}
    void onFrame(std::shared_ptr<Frame>) override { ++frames; }
    void onDiscontinuity() override {}
    bool cameraSettingsEditable() const override { return false; }
    bool exposureEditable(double seconds) const override { return seconds == allowed_; }
    void onSettingsChanged(const StreamInfo& info, std::chrono::duration<double>) override
    {
        reported = info.liveExposureSeconds;
        ++changes;
    }
    void onEnded() override {}
    void onFailed(const std::string&) override { failed = true; }

    std::atomic<int> frames{0}, changes{0};
    std::atomic<double> reported{0};
    std::atomic<bool> failed{false};

private:
    double allowed_;
};

template <class Control, class Value, class Source>
void checkOnlyTheExposureChanges(Source& source)
{
    constexpr double allowed = 0.002;
    ExposureOnlyListener listener(allowed);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    const auto before = source.actualProfile().current.controls;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.frames >= 2, 3000);

    QVERIFY(source.acceptsExposure(allowed));
    QVERIFY(!source.acceptsExposure(1e9));
    QVERIFY(!source.acceptsExposure(std::numeric_limits<double>::quiet_NaN()));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, source.requestExposure(1e9));

    // Another exposure, and the allowed one together with a second control.
    source.requestExposure(0.005);
    int seen = listener.frames;
    QTRY_VERIFY_WITH_TIMEOUT(listener.frames >= seen + 3, 3000);
    auto both = std::map<Control, Value>{{Control::Exposure, 2000}, {Control::Gain, before.at(Control::Gain)}};
    source.requestLiveControls(both);
    seen = listener.frames;
    QTRY_VERIFY_WITH_TIMEOUT(listener.frames >= seen + 3, 3000);
    QCOMPARE(listener.changes.load(), 0);
    QVERIFY(source.actualProfile().current.controls == before);

    source.requestExposure(allowed);
    QTRY_COMPARE_WITH_TIMEOUT(listener.changes.load(), 1, 3000);
    QCOMPARE(listener.reported.load(), allowed);
    auto expected = before;
    expected[Control::Exposure] = 2000;
    QVERIFY(source.actualProfile().current.controls == expected);
    source.stop();
    QVERIFY(!listener.failed);
}
