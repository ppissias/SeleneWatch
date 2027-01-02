#include "sky/focus_meter.h"

#include <QtTest/QTest>

using namespace std::chrono_literals;
using Work = FocusMeter::Work;
using TargetKind = FocusMeter::Target;
using Mark = FocusMeter::Mark;
using Time = FocusMeter::Time;

namespace {
FocusMeter::Spot star(int x, double light = 1, bool plain = true, double width = 4)
{
    return {StarWidth{{double(x), 80}, width, light, 20 * light}, plain};
}

FocusMeter::Result sky(std::initializer_list<FocusMeter::Spot> spots)
{
    return {{}, spots};
}

FocusMeter::Result limb(double width, int x = 70)
{
    FrameWidth edge;
    edge.fwhmPixels = width;
    edge.places.emplace_back(x, 100);
    return {edge, {}};
}
} // namespace

class FocusMeterTests : public QObject
{
    Q_OBJECT
private slots:
    void choosingAndKeepingAnEdge()
    {
        FocusMeter meter;
        meter.start({600, 400}, false);
        Time t{};
        for (const int width : {6, 0, 5, 0, 5})
        {
            QCOMPARE(meter.work(t).kind, Work::Edge);
            meter.accept(width ? limb(width) : FocusMeter::Result{}, t);
            t += 200ms;
        }
        QCOMPARE(meter.view().target, TargetKind::Edge);
        QCOMPARE(meter.view().readings.size(), 3u);
        meter.accept({}, t + 60s);
        QVERIFY(meter.view().missing);
        QCOMPARE(meter.work(t + 60s).kind, Work::Edge);
        meter.start({600, 400}, false);
        for (int i = 0; i < 5; ++i) meter.accept(i < 2 ? limb(6) : FocusMeter::Result{}, t += 200ms);
        QCOMPARE(meter.work(t).kind, Work::Search);
        meter.accept({}, t);
        QVERIFY(meter.view().nothing);
        QCOMPARE(meter.work(t).kind, Work::None);
        QCOMPARE(meter.work(t + 1s).kind, Work::Edge);
    }

    void plainMajorityAndConfirmation()
    {
        FocusMeter meter;
        meter.start({600, 400}, true);
        Time t{};
        QCOMPARE(meter.work(t).kind, Work::Search);
        const auto hot = star(60, 10, true, 1);
        const auto crater = star(180, 6, false);
        meter.accept(sky({star(90), crater, hot}), t);
        QVERIFY(meter.view().nothing);
        const auto clear = sky({star(90), crater, star(300, 2), hot, star(420, 10, false, 1)});
        meter.accept(clear, t += 1s);
        QCOMPARE(meter.work(t).place, QPointF(300, 80));
        meter.accept(sky({star(90)}), t += 200ms);
        QVERIFY(!meter.view().star);
        meter.accept(clear, t += 1s);
        meter.accept(sky({star(301, 2)}), t += 200ms);
        QCOMPARE(meter.view().target, TargetKind::Star);
        QCOMPARE(meter.view().star->place.x(), 301.);
    }

    void shakesAndAReplacement()
    {
        FocusMeter meter;
        meter.start({600, 400}, false);
        Time t{};
        meter.click({100, 80}, 1);
        QCOMPARE(meter.work(t).reach, 6.);
        for (int i = 0; i <= 5; ++i) meter.accept(sky({star(100)}), t += 500ms);
        QCOMPARE(meter.view().best.value_or(0), 4.);
        meter.accept(sky({star(100, 1, true, 1), star(130), star(115, 9)}), t += 200ms);
        QCOMPARE(meter.view().star->place.x(), 130.);
        for (int i = 0; i < 3; ++i) meter.accept({}, t += 100ms);
        QCOMPARE(meter.work(t).kind, Work::Search);
        meter.accept(sky({star(430)}), t += 100ms);
        QCOMPARE(meter.view().star->place.x(), 430.);
        QVERIFY(meter.view().marks.empty());
        const auto other = sky({star(120, 6)});
        const auto lost = t;
        for (int i = 0; i < 5; ++i) meter.accept(other, t += 500ms);
        QCOMPARE(meter.view().star->place.x(), 430.);
        meter.accept(other, lost + 3s);
        QCOMPARE(meter.work(lost + 3s).kind, Work::Near);
        meter.accept(other, lost + 3100ms);
        QCOMPARE(meter.view().star->place.x(), 120.);
        QCOMPARE(meter.view().marks.size(), 1u);
        QCOMPARE(meter.view().marks.front().mark, Mark::OtherStar);
        QCOMPARE(meter.view().best.value_or(0), 4.);
        meter.click({290, 80}, 10);
        meter.accept({}, lost + 3300ms);
        QVERIFY(meter.view().badClick);
        QCOMPARE(meter.work(lost + 3300ms).place, QPointF(120, 80));
        meter.settling(true, lost + 3500ms);
        meter.settling(true, lost + 3700ms);
        QCOMPARE(meter.work(lost + 3700ms).kind, Work::None);
        meter.settling(false, lost + 3900ms);
        meter.accept(sky({star(120, 0.1)}), lost + 4s);
        QCOMPARE(meter.view().star->light, 0.1);
        QCOMPARE(meter.view().marks.size(), 2u);
        QCOMPARE(meter.view().marks.back().mark, Mark::CameraChanged);
        QCOMPARE(meter.view().best.value_or(0), 4.);
    }

    void tooWideInBlocks()
    {
        FocusMeter meter;
        Time t{};
        meter.start({600, 400}, true);
        meter.click({100, 80}, 6);
        for (int i = 0; i < 10; ++i) meter.accept(sky({star(100, 1, true, 17)}), t += 500ms);
        QVERIFY(!meter.view().best);
        QVERIFY(meter.view().readings.empty());
        auto bayer = star(100, 1, true, 32);
        bayer.star.block = 2;
        meter.accept(sky({bayer}), t += 500ms);
        QCOMPARE(meter.view().readings.size(), 1u);
    }

    void medianGapMarksAndHistory()
    {
        FocusMeter meter;
        meter.start({600, 400}, false);
        Time t{};
        meter.edge(t);
        for (int i = 0; i < 20; ++i)
        {
            meter.accept(limb(i == 10 ? 1 : 6, 70 + i), t);
            QVERIFY(!meter.view().best);
            t += 100ms;
        }
        meter.accept(limb(6), t);
        QCOMPARE(meter.view().best.value_or(0), 6.);
        QVERIFY(meter.view().marks.empty());
        meter.tick(t += 1100ms);
        QVERIFY(!meter.view().now);
        for (int i = 0; i < 5; ++i)
        {
            meter.accept(limb(7, 180), t += 500ms);
            QCOMPARE(meter.view().readings.back().median.has_value(), i == 4);
        }
        QCOMPARE(meter.view().marks.size(), 1u);
        QCOMPARE(meter.view().marks.front().mark, Mark::PictureMoved);
        QCOMPARE(meter.view().best.value_or(0), 6.);
        for (int i = 0; i < 365; ++i) meter.accept(limb(8, 180), t += 500ms);
        QCOMPARE(meter.view().readings.front().time, t - 180s);
        QVERIFY(meter.view().marks.empty());
        QCOMPARE(meter.view().best.value_or(0), 6.);
        meter.click({220, 80}, 8);
        meter.accept(sky({star(220)}), t += 500ms);
        QVERIFY(!meter.view().best);
        QCOMPARE(meter.view().readings.size(), 1u);
        meter.edge(t);
        QVERIFY(meter.view().readings.empty());
    }
};

QTEST_GUILESS_MAIN(FocusMeterTests)
#include "focus_meter_tests.moc"
