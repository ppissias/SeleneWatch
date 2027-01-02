#include "recording/ser_reader.h"
#include "recording/ser_writer.h"
#include "sky/focus_guide.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

// Feature-147: the width of a star, finding a star to focus on, and the advice while the
// lens is turned. The skies are drawn here, with a calculation of their own.

namespace {

using std::chrono::milliseconds;
using Say = FocusGuide::Say;
using Work = FocusGuide::Work;
constexpr double kFwhm = 2.3548;

struct Kind
{
    PixelFormat format{PixelFormat::Mono8};
    int bits{8};
    BayerPattern bayer{BayerPattern::None};
};

// One star. Its light is the sum above the sky in 100 ms, as a share of the camera's range.
struct Star
{
    double x, y, light;
};

struct Sky
{
    Kind kind;
    int width{640}, height{480};
    std::vector<Star> stars;
    std::vector<QPoint> hot;   // Single bright pixels, which no lens makes wider.
    double level{0.1};         // In 100 ms.
    double slope{0};           // So much brighter at the right edge than at the left one.
    double noise{0.012};
    double sharp{2.0};         // The width of a star in focus.
    bool roof{false};          // A lit roof at the lower edge.
    bool disc{false};          // The lens makes an even disc, as out of focus, and not a soft spot.
};

// blur: how wide the lens makes a point of light, added to its width in focus.
FramePtr draw(const Sky& sky, double blur, double exposure = 0.1, QPointF shift = {}, unsigned seed = 1)
{
    auto frame = std::make_shared<Frame>();
    frame->width = sky.width;
    frame->height = sky.height;
    frame->format = sky.kind.format;
    frame->significantBits = sky.kind.bits;
    frame->bayer = sky.kind.bayer;
    frame->data.assign(frameBytes(sky.width, sky.height, sky.kind.format), 0);
    const double range = frameMaxCode(*frame), times = exposure / 0.1;
    std::mt19937 random(seed);
    std::normal_distribution<double> noise(0, sky.noise);
    std::vector<double> light(size_t(sky.width) * sky.height);
    for (size_t p = 0; p < light.size(); ++p) light[p] = (sky.level + sky.slope * double(p % size_t(sky.width)) / sky.width) * times;
    const double sigma = sky.disc ? sky.sharp / kFwhm : std::hypot(sky.sharp, blur) / kFwhm;
    // A disc is the sum of many points.
    std::vector<QPointF> points{{0, 0}};
    if (sky.disc && blur > 0)
    {
        points.clear();
        for (double j = -blur / 2; j <= blur / 2; j += 0.5)
            for (double i = -blur / 2; i <= blur / 2; i += 0.5)
                if (std::hypot(i, j) <= blur / 2) points.push_back({i, j});
    }
    for (const Star& whole : sky.stars)
    for (const QPointF& point : points)
    {
        const Star star{whole.x, whole.y, whole.light / double(points.size())};
        const double x = star.x + shift.x() + point.x(), y = star.y + shift.y() + point.y();
        const int reach = static_cast<int>(std::ceil(5 * sigma)) + 1;
        // The share of the light between two edges of a pixel.
        const auto part = [sigma](double from) { return 0.5 * (std::erf((from + 1) / (sigma * std::numbers::sqrt2)) - std::erf(from / (sigma * std::numbers::sqrt2))); };
        for (int j = std::max(0, int(y) - reach); j <= std::min(sky.height - 1, int(y) + reach); ++j)
            for (int i = std::max(0, int(x) - reach); i <= std::min(sky.width - 1, int(x) + reach); ++i)
                light[size_t(j) * sky.width + i] += star.light * times * part(i - x) * part(j - y);
    }
    if (sky.roof)
        for (int j = sky.height - 90; j < sky.height; ++j)
            for (int i = 0; i < sky.width; ++i)
                if (j > sky.height - 90 + std::abs(i - sky.width / 3) / 5) light[size_t(j) * sky.width + i] += 0.25 + ((i / 9 + j / 7) % 2 ? 0.05 : 0);
    for (const QPoint& p : sky.hot) light[size_t(p.y()) * sky.width + p.x()] += 0.35 * times;
    for (int j = 0; j < sky.height; ++j)
        for (int i = 0; i < sky.width; ++i)
        {
            const size_t at = size_t(j) * sky.width + i;
            double v = light[at];
            if (sky.kind.bayer != BayerPattern::None) v *= (i + j) % 2 ? 1.0 : (j % 2 ? 0.45 : 0.7);
            const auto code = std::clamp(std::lround((v + noise(random)) * range), 0L, long(range));
            if (sky.kind.format == PixelFormat::Mono16)
            {
                frame->data[2 * at] = uint8_t(code & 0xFF);
                frame->data[2 * at + 1] = uint8_t(code >> 8);
            }
            else if (sky.kind.format == PixelFormat::Mono8) frame->data[at] = uint8_t(code);
            else for (int k = 0; k < 3; ++k) frame->data[3 * at + k] = uint8_t(code);
        }
    return frame;
}

double apart(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }
QPointF at(const Star& star) { return {star.x, star.y}; }

std::optional<StarWidth> nearest(const Frame& frame, QPointF place, double within = 12)
{
    const auto stars = starsNear(frame, place, within);
    if (stars.empty()) return {};
    return std::ranges::min(stars, {}, [place](const StarWidth& s) { return apart(s.place, place); });
}

// Some stars and hot pixels, and a roof. The first star is a good one.
Sky someSky()
{
    Sky sky;
    sky.roof = true;
    sky.stars = {{290.3, 200.7, 3.4}, {80.2, 90.6, 1.1}, {520.8, 120.1, 2.0}, {430.5, 300.4, 0.9}, {150.4, 290.9, 1.4}};
    std::mt19937 random(3);
    std::uniform_int_distribution<int> x(10, 629), y(10, 469);
    for (int i = 0; i < 40; ++i) sky.hot.push_back({x(random), y(random)});
    // Two side by side look more like a star.
    sky.hot.push_back({330, 60});
    sky.hot.push_back({331, 60});
    return sky;
}

// A camera, a lens and somebody who turns it. Frames follow each other in the time that
// the exposure takes.
class Evening
{
public:
    Sky sky;
    double exposure{0.03};
    double shortest{0.001}, longest{10};
    double blur{0};
    QPointF shift;
    FocusGuide guide;
    FocusGuide::Time time{};
    int changes{0};
    std::vector<Say> said;

    [[nodiscard]] FocusGuide::Exposure camera() const { return {exposure, shortest, longest}; }
    void frame()
    {
        if (const auto wanted = guide.wantedExposure())
        {
            exposure = *wanted;
            ++changes;
            guide.exposureIs(exposure);
        }
        time += milliseconds(static_cast<int>(1000 * std::max(exposure, 0.03)));
        const auto picture = draw(sky, blur, exposure, shift, ++seed_);
        if (guide.work() == Work::Search) guide.found(starsToFocus(*picture, mask), sky.width, sky.height, time);
        else if (guide.work() == Work::Measure) guide.measured(starsNear(*picture, guide.place(), FocusGuide::kSurroundings), time);
        const Say say = guide.view().say;
        if (said.empty() || said.back() != say) said.push_back(say);
    }
    void watch(double seconds)
    {
        const auto end = time + milliseconds(static_cast<int>(1000 * seconds));
        while (time < end) frame();
    }
    // Lets go of the lens and waits for advice.
    Say turnTo(double newBlur)
    {
        blur = newBlur;
        watch(2.5);
        return guide.view().say;
    }
    bool find()
    {
        guide.search(camera());
        for (int i = 0; i < 20 && guide.work() != Work::Measure && guide.view().say == Say::Searching; ++i) frame();
        return guide.work() == Work::Measure;
    }
    DetectionMask mask;

private:
    unsigned seed_{0};
};

} // namespace

class StarFocusTests : public QObject
{
    Q_OBJECT
private slots:
    void plainSkyAroundAStar();
    void theWidthOfAStar_data();
    void theWidthOfAStar();
    void anOverexposedStarIsNamed();
    void findsAStarAndNothingElse_data();
    void findsAStarAndNothingElse();
    void aSkyBrighterToOneSide();
    void findsNothingWhereNothingIs();
    void aMaskedStarIsNotTaken();
    void brightAndVerySharpStarsAreFound();
    void throughTheFocusAndBack_data();
    void throughTheFocusAndBack();
    void turningBackEarlyClaimsNoBest();
    void aStarThatIsSharpAtFirst();
    void aShakeDoesNotSpoilTheBest();
    void brightAndFaintStars();
    void theExposureStaysWhileTheLensIsTurned_data();
    void theExposureStaysWhileTheLensIsTurned();
    void findingAgainNearTheFocusIsFiner();
    void aNudgeAndANeighbour();
    void clicks();
    void withoutAnExposureToChange();
    void theObserverChangesTheCamera();
    void aPracticeRecording();
    void savedClips();
};

void StarFocusTests::theWidthOfAStar_data()
{
    QTest::addColumn<Kind>("kind");
    QTest::newRow("mono 8") << Kind{};
    QTest::newRow("mono 16") << Kind{PixelFormat::Mono16, 16, BayerPattern::None};
    QTest::newRow("12 bits in 16") << Kind{PixelFormat::Mono16, 12, BayerPattern::None};
    QTest::newRow("RGB") << Kind{PixelFormat::RGB888, 8, BayerPattern::None};
    QTest::newRow("raw Bayer") << Kind{PixelFormat::Mono16, 16, BayerPattern::RGGB};
}

void StarFocusTests::theWidthOfAStar()
{
    QFETCH(Kind, kind);
    Sky sky;
    sky.kind = kind;
    sky.noise = 0.004;
    sky.stars = {{300.3, 200.8, 3.0}};
    double before = 0;
    for (const double blur : {0.0, 1.5, 3.0, 5.0, 8.0, 12.0})
    {
        if (kind.bayer == BayerPattern::None) sky.stars[0].light = blur > 6 ? 9 : 2.4;
        const auto star = nearest(*draw(sky, blur), at(sky.stars[0]));
        QVERIFY2(star, qPrintable(QString("no star with a blur of %1").arg(blur)));
        // The pixels of the camera add a little to a sharp star. The blocks of raw colour
        // are too coarse to tell the sharpest ones apart.
        const double pixel = kind.bayer == BayerPattern::None ? 1 : 2;
        const double expected = std::hypot(sky.sharp, blur, 0.68 * pixel);
        QVERIFY2(std::abs(star->width - expected) < 0.12 * expected + (pixel > 1 ? 0.8 : 0.15), qPrintable(QString("blur %1: %2 instead of %3").arg(blur).arg(star->width).arg(expected)));
        QVERIFY(star->width > before || (pixel > 1 && blur < 2));
        before = star->width;
        QVERIFY(apart(star->place, at(sky.stars[0])) < 0.5 * pixel);
        QVERIFY(!star->overexposed);
    }
}

void StarFocusTests::anOverexposedStarIsNamed()
{
    Sky sky;
    sky.stars = {{300.3, 200.8, 12.0}};
    const auto sharp = nearest(*draw(sky, 0), at(sky.stars[0]));
    QVERIFY(sharp && sharp->overexposed);
    const auto wide = nearest(*draw(sky, 8), at(sky.stars[0]));
    QVERIFY(wide && !wide->overexposed && wide->peak < 0.5);
}

void StarFocusTests::findsAStarAndNothingElse_data()
{
    QTest::addColumn<Kind>("kind");
    QTest::newRow("mono 8") << Kind{};
    QTest::newRow("RGB") << Kind{PixelFormat::RGB888, 8, BayerPattern::None};
    QTest::newRow("raw Bayer") << Kind{PixelFormat::Mono16, 16, BayerPattern::GRBG};
}

void StarFocusTests::findsAStarAndNothingElse()
{
    QFETCH(Kind, kind);
    Sky sky = someSky();
    sky.kind = kind;
    // With raw colour a star in perfect focus is as small as a hot pixel, so there may be none.
    for (const double blur : {0.0, 2.0, 4.0, 7.0, 11.0})
        for (const unsigned seed : {1u, 2u, 3u})
        {
            const auto stars = starsToFocus(*draw(sky, blur, 0.1, {}, seed), {});
            QVERIFY2(!stars.empty() || blur > 10 || (blur < 1 && kind.bayer != BayerPattern::None), qPrintable(QString("none with a blur of %1").arg(blur)));
            for (const StarWidth& star : stars)
                QVERIFY2(std::ranges::any_of(sky.stars, [&](const Star& s) { return apart(star.place, at(s)) < 2; }),
                    qPrintable(QString("blur %1: no star at %2, %3 (width %4)").arg(blur).arg(star.place.x()).arg(star.place.y()).arg(star.width)));
        }
}

// Town lights. The stars are faint and wide there, and the roof still is no star.
void StarFocusTests::aSkyBrighterToOneSide()
{
    Sky sky = someSky();
    sky.slope = 0.3;
    for (const double blur : {0.0, 5.0, 8.0})
        for (const unsigned seed : {1u, 2u, 3u})
        {
            const auto stars = starsToFocus(*draw(sky, blur, 0.1, {}, seed), {});
            QVERIFY2(!stars.empty(), qPrintable(QString("none with a blur of %1").arg(blur)));
            for (const StarWidth& star : stars)
                QVERIFY2(std::ranges::any_of(sky.stars, [&](const Star& s) { return apart(star.place, at(s)) < 2.5; }),
                    qPrintable(QString("blur %1: no star at %2, %3 (width %4)").arg(blur).arg(star.place.x()).arg(star.place.y()).arg(star.width)));
        }
}

void StarFocusTests::findsNothingWhereNothingIs()
{
    Sky sky = someSky();
    sky.stars.clear();
    for (const unsigned seed : {1u, 2u, 3u, 4u}) QVERIFY(starsToFocus(*draw(sky, 0, 0.2, {}, seed), {}).empty());
    Evening evening;
    evening.sky = sky;
    QVERIFY(!evening.find());
    QCOMPARE(evening.guide.view().say, Say::NoStar);
    QCOMPARE(evening.guide.work(), Work::None);
    QCOMPARE(evening.exposure, 0.2); // The longest shows the most while the lens is turned.
}

void StarFocusTests::aMaskedStarIsNotTaken()
{
    Evening evening;
    evening.sky = someSky();
    evening.blur = 3;
    QVERIFY(evening.find());
    const QPointF first = evening.guide.place();
    evening.mask = evening.mask.with(DetectionMask::rectangle(int(first.x()) - 20, int(first.y()) - 20, 40, 40));
    QVERIFY(evening.find());
    QVERIFY(apart(evening.guide.place(), first) > 40);
}

// Nearly in focus, the clearest stars of a 200 ms exposure are overexposed, and a star can be
// almost as small as a hot pixel.
void StarFocusTests::brightAndVerySharpStarsAreFound()
{
    Sky sky = someSky();
    sky.stars = {{290.3, 200.7, 20}, {520.8, 120.1, 30}};
    const auto bright = starsToFocus(*draw(sky, 0, 0.2), {});
    QCOMPARE(bright.size(), size_t(2));
    QVERIFY(bright[0].overexposed && bright[1].overexposed);

    sky.sharp = 1.1;
    sky.stars = {{290.5, 200.5, 1.2}, {520.5, 120.5, 1.4}};
    const auto sharp = starsToFocus(*draw(sky, 0), {});
    QCOMPARE(sharp.size(), size_t(2));
    QVERIFY(sharp[0].tiny());
    // It can be used, and it is not called sharp before it has changed.
    Evening evening;
    evening.sky = sky;
    QVERIFY(evening.find());
    evening.watch(2.5);
    QCOMPARE(evening.guide.view().say, Say::VerySmall);
    QCOMPARE(evening.turnTo(4), Say::Wider);
}

void StarFocusTests::throughTheFocusAndBack_data()
{
    QTest::addColumn<Kind>("kind");
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("step");
    QTest::newRow("mono 8") << Kind{} << 9.0 << 2.0;
    QTest::newRow("mono 8, small steps") << Kind{} << 9.0 << 1.2;
    QTest::newRow("mono 8, from far out") << Kind{} << 12.0 << 2.0;
    QTest::newRow("RGB") << Kind{PixelFormat::RGB888, 8, BayerPattern::None} << 9.0 << 2.0;
    QTest::newRow("raw Bayer") << Kind{PixelFormat::Mono16, 16, BayerPattern::RGGB} << 9.0 << 2.0;
}

// The blur goes to zero, the star gets wider on the other side, and the lens comes back.
void StarFocusTests::throughTheFocusAndBack()
{
    QFETCH(Kind, kind);
    QFETCH(double, from);
    QFETCH(double, step);
    Evening evening;
    evening.sky = someSky();
    evening.sky.kind = kind;
    evening.sky.stars = {{290.3, 200.7, 9.0}, {520.8, 120.1, 7.0}};
    evening.blur = from;
    QVERIFY(evening.find());
    evening.watch(2.5);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    const int changes = evening.changes;
    double focus = from; // Below zero is the other side.
    bool wider = false;
    while (focus > -6 && !wider)
    {
        focus -= step;
        const Say say = evening.turnTo(std::abs(focus));
        const auto view = evening.guide.view();
        QVERIFY2(view.steady, qPrintable(QString("no advice at %1").arg(focus)));
        QVERIFY(say != Say::CloseToBest);
        if (focus > 2.5) QVERIFY2(say == Say::Sharper, qPrintable(QString("at %1: %2").arg(focus).arg(int(say))));
        wider = say == Say::Wider;
    }
    QVERIFY(wider);
    QVERIFY(focus < 0);
    // Now with smaller turns, and always as the words say.
    Say say = Say::Wider;
    double turn = -std::min(step, 1.5);
    for (int i = 0; i < 12 && say != Say::CloseToBest; ++i)
    {
        if (say == Say::Wider) turn = -turn;
        say = evening.turnTo(std::abs(focus += turn));
    }
    QCOMPARE(say, Say::CloseToBest);
    QVERIFY2(std::abs(focus) <= 2, qPrintable(QString::number(focus)));
    QCOMPARE(evening.changes, changes); // The exposure stays while the lens is turned.
    QVERIFY(*evening.guide.view().best < 5); // Overexposed, a star looks wider than its 2 pixels.
}

void StarFocusTests::turningBackEarlyClaimsNoBest()
{
    Evening evening;
    evening.sky = someSky();
    evening.blur = 9;
    QVERIFY(evening.find());
    evening.watch(2);
    QCOMPARE(evening.turnTo(7), Say::Sharper);
    QCOMPARE(evening.turnTo(5), Say::Sharper);
    QCOMPARE(evening.turnTo(7), Say::Wider);
    // Here it can only say what it has seen.
    QCOMPARE(evening.turnTo(5), Say::CloseToBest);
    QCOMPARE(evening.turnTo(2), Say::Sharper);
}

void StarFocusTests::aStarThatIsSharpAtFirst()
{
    Evening evening;
    evening.sky = someSky();
    evening.blur = 0;
    QVERIFY(evening.find());
    evening.watch(2);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    QCOMPARE(evening.turnTo(3.5), Say::Wider);
    QVERIFY(evening.turnTo(0) != Say::CloseToBest); // Only one side was tried.
    QCOMPARE(evening.turnTo(3.5), Say::Wider);
    QCOMPARE(evening.turnTo(0), Say::CloseToBest);
}

void StarFocusTests::aShakeDoesNotSpoilTheBest()
{
    Evening evening;
    evening.sky = someSky();
    evening.blur = 4;
    QVERIFY(evening.find());
    evening.watch(2.5);
    const double before = *evening.guide.view().best;
    std::mt19937 random(5);
    std::uniform_real_distribution<double> by(-6, 6), wide(0, 5);
    int steady = 0;
    for (int i = 0; i < 60; ++i)
    {
        evening.shift = {by(random), by(random)};
        evening.blur = 4 + wide(random);
        evening.frame();
        if (i > 20 && evening.guide.view().steady) ++steady;
    }
    QVERIFY2(steady < 8, qPrintable(QString::number(steady)));
    evening.shift = {3, 2};
    evening.turnTo(4);
    QVERIFY(evening.guide.view().steady);
    QVERIFY(std::abs(*evening.guide.view().best - before) < 0.5);
}

void StarFocusTests::brightAndFaintStars()
{
    Evening bright;
    bright.sky.stars = {{300.3, 200.8, 60.0}};
    bright.shortest = 0.02;
    bright.guide.choose({300, 200}, 10, bright.camera());
    // Too bright also with the shortest exposure: it can be used, and the tab says so.
    bright.watch(3);
    QCOMPARE(bright.guide.view().say, Say::TryATurn);
    QVERIFY(std::abs(bright.exposure - 0.02) < 1e-9);
    QVERIFY(bright.guide.view().overexposed);

    Evening faint;
    faint.sky.stars = {{300.3, 200.8, 0.16}};
    faint.exposure = 0.03;
    faint.longest = 0.06;
    faint.blur = 1;
    faint.guide.choose({300, 200}, 10, faint.camera());
    faint.watch(6);
    const Say say = faint.guide.view().say;
    QVERIFY2(say == Say::TooFaint || say == Say::NoStarHere || say == Say::Lost || say == Say::Wait, qPrintable(QString::number(int(say))));
    QVERIFY(!faint.guide.view().steady);

    Evening longer;
    longer.sky.stars = {{300.3, 200.8, 1.2}};
    longer.exposure = 0.03;
    longer.blur = 1;
    longer.guide.choose({300, 200}, 10, longer.camera());
    longer.watch(6);
    QCOMPARE(longer.guide.view().say, Say::TryATurn);
}

void StarFocusTests::theExposureStaysWhileTheLensIsTurned_data()
{
    QTest::addColumn<double>("light");
    QTest::addColumn<double>("from");
    QTest::addColumn<bool>("disc");
    for (const double light : {2.0, 6.0, 20.0, 60.0})
        for (const double from : {4.0, 9.0, 14.0})
            for (const bool disc : {false, true})
                QTest::addRow("light %g from %g%s", light, from, disc ? ", disc" : "") << light << from << disc;
}

// One exposure for all of it, with room for the star as it gets sharper, and the smallest
// width still where the focus is best.
void StarFocusTests::theExposureStaysWhileTheLensIsTurned()
{
    QFETCH(double, light);
    QFETCH(double, from);
    QFETCH(bool, disc);
    Evening evening;
    evening.sky.disc = disc;
    evening.sky.stars = {{300.3, 200.8, light}};
    evening.blur = from;
    evening.exposure = 0.1;
    evening.guide.choose({300, 200}, 12, evening.camera());
    evening.watch(4);
    if (evening.guide.view().say == Say::TooFaint || evening.guide.view().say == Say::NoStarHere) QSKIP("Too faint while it is so wide.");
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    const int changes = evening.changes;
    const double exposure = evening.exposure;
    double best = 99, bestAt = 99;
    for (double focus = from - 1; focus >= 0; focus -= 1)
    {
        evening.turnTo(focus);
        const auto view = evening.guide.view();
        QVERIFY(view.now);
        if (*view.now < best - 0.05) { best = *view.now; bestAt = focus; }
    }
    Say say = Say::Wait;
    double closeAt = -1;
    for (double focus = 1; focus <= 5 && say != Say::Wider; focus += 1) say = evening.turnTo(focus);
    const double widerAt = evening.blur;
    for (double focus = widerAt - 1; focus >= 0 && closeAt < 0; focus -= 0.5)
        if (evening.turnTo(focus) == Say::CloseToBest) closeAt = focus;
    QCOMPARE(evening.changes, changes);
    QCOMPARE(evening.exposure, exposure);
    QCOMPARE(bestAt, 0.0);
    QVERIFY2(widerAt <= 3, qPrintable(QString::number(widerAt)));
    QVERIFY2(closeAt >= 0 && closeAt <= 2, qPrintable(QString::number(closeAt)));
    QVERIFY2(best < 3.2, qPrintable(QString::number(best))); // At most a few times overexposed.
}

// From far out the exposure must be long, and the star is overexposed in focus.
void StarFocusTests::findingAgainNearTheFocusIsFiner()
{
    Evening evening;
    evening.sky.stars = {{300.3, 200.8, 20.0}};
    evening.blur = 14;
    QVERIFY(evening.find());
    evening.watch(3);
    evening.turnTo(1);
    QVERIFY(evening.guide.view().overexposed);
    const double exposure = evening.exposure, width = *evening.guide.view().now;
    QVERIFY(evening.find());
    evening.watch(3);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    QVERIFY(!evening.guide.view().overexposed);
    QVERIFY(evening.exposure < 0.7 * exposure);
    QVERIFY(*evening.guide.view().best < width);
}

void StarFocusTests::aNudgeAndANeighbour()
{
    // A star 10 pixels away that is a little brighter: a click there must not choose by itself.
    Evening pair;
    pair.sky.stars = {{300.3, 200.8, 2.0}, {310.3, 200.8, 2.2}};
    pair.guide.choose({300, 200}, 8, pair.camera());
    pair.watch(1);
    QCOMPARE(pair.guide.view().say, Say::NotAlone);

    Evening evening;
    evening.sky = someSky();
    evening.sky.stars = {{290.3, 200.7, 3.4}, {350.3, 200.7, 3.7}};
    evening.blur = 4;
    evening.exposure = 0.1;
    evening.guide.choose({290, 200}, 10, evening.camera());
    evening.watch(2);
    evening.turnTo(1);
    QCOMPARE(evening.guide.view().say, Say::Sharper);
    const double best = *evening.guide.view().best;
    evening.shift = {12, 5};
    evening.watch(2);
    QVERIFY(apart(evening.guide.place(), {302.3, 205.7}) < 2);
    // Too far to be sure. The other star now stands where this one was, or nearly.
    evening.shift = {-52, 30};
    evening.watch(3);
    const auto view = evening.guide.view();
    QVERIFY2(view.say == Say::Lost, qPrintable(QString::number(int(view.say))));
    QVERIFY(std::abs(*view.best - best) < 0.1);
    evening.guide.choose({238, 231}, 10, evening.camera());
    evening.guide.choose({239, 231}, 10, evening.camera()); // A second click before the answer to the first.
    evening.watch(2);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    QVERIFY(std::abs(*evening.guide.view().best - best) < 0.3);
}

void StarFocusTests::clicks()
{
    Evening evening;
    evening.sky = someSky();
    evening.blur = 3;
    evening.exposure = 0.1;
    evening.guide.choose({400, 100}, 10, evening.camera());
    evening.watch(1);
    QCOMPARE(evening.guide.view().say, Say::NoStarHere);
    evening.guide.choose({520, 121}, 10, evening.camera());
    evening.watch(2.5);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    evening.turnTo(1);
    const double best = *evening.guide.view().best;
    // Another star starts anew.
    evening.blur = 6;
    evening.guide.choose({290, 201}, 10, evening.camera());
    evening.watch(2.5);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    QVERIFY(*evening.guide.view().best > best + 1);
    evening.guide.stop();
    QCOMPARE(evening.guide.view().say, Say::Nothing);
    QVERIFY(!evening.guide.view().star);

    // A hot pixel can be clicked. It is not called a star in focus.
    Evening hot;
    hot.sky.hot = {{300, 200}};
    hot.exposure = 0.15;
    hot.guide.choose({300, 200}, 8, hot.camera());
    hot.watch(2.5);
    QCOMPARE(hot.guide.view().say, Say::VerySmall);
}

void StarFocusTests::withoutAnExposureToChange()
{
    Evening evening;
    evening.sky = someSky();
    evening.exposure = 0.1;
    evening.shortest = evening.longest = 0;
    evening.blur = 4;
    QVERIFY(evening.find());
    evening.watch(2);
    QCOMPARE(evening.turnTo(1.5), Say::Sharper);
    QCOMPARE(evening.changes, 0);
    QVERIFY(!evening.guide.view().canChangeExposure);
}

void StarFocusTests::theObserverChangesTheCamera()
{
    Evening evening;
    evening.sky = someSky();
    evening.sky.stars = {{290.3, 200.7, 9.0}};
    evening.blur = 6;
    QVERIFY(evening.find());
    evening.watch(2);
    evening.exposure = 0.15;
    evening.guide.observerChangedCamera(0.15);
    const int changes = evening.changes;
    QVERIFY(!evening.guide.view().best); // Widths of another exposure do not compare.
    evening.watch(2.5);
    QCOMPARE(evening.guide.view().say, Say::TryATurn);
    QCOMPARE(evening.turnTo(0), Say::Sharper);
    QVERIFY(evening.guide.view().overexposed);
    QCOMPARE(evening.changes, changes);
    QCOMPARE(evening.exposure, 0.15);
}

// Forty seconds of somebody who turns the lens: nearer, through the focus, back, and a nudge
// while tightening. SELENEWATCH_FOCUS_PRACTICE=<folder> keeps the file, to play it in the window.
void StarFocusTests::aPracticeRecording()
{
    QTemporaryDir temporary;
    const QString keep = qEnvironmentVariable("SELENEWATCH_FOCUS_PRACTICE");
    const QString path = QDir(keep.isEmpty() ? temporary.path() : keep).filePath("focus-practice-TEST.ser");
    // The blur of every four seconds.
    constexpr double kLens[] = {9, 6.5, 4, 2, 0.4, 2.5, 4.5, 2, 0.4, 0.4};
    constexpr int kEach = 20, kFrames = kEach * static_cast<int>(std::size(kLens));
    Sky sky = someSky();
    sky.stars[0].light = 3;
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite | QIODevice::Truncate));
        SerWriter writer(file);
        QString error;
        std::mt19937 random(9);
        std::uniform_real_distribution<double> shake(-3, 3);
        for (int i = 0; i < kFrames; ++i)
        {
            const int part = i / kEach, in = i % kEach;
            const bool turning = in < 5 && part > 0;
            const double from = part ? kLens[part - 1] : kLens[0], blur = turning ? from + (kLens[part] - from) * (in + 1) / 6.0 : kLens[part];
            QPointF shift = part == 9 ? QPointF(13, 8) : QPointF();
            if (turning) shift += QPointF(shake(random), shake(random));
            auto frame = std::const_pointer_cast<Frame>(draw(sky, turning ? blur + 1 : blur, 0.1, shift, unsigned(i + 1)));
            frame->timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000} + i * milliseconds{200};
            frame->timestampKnown = true;
            frame->frameIndex = uint64_t(i);
            if (i == 0) QVERIFY2(writer.start(*frame, "TEST: a drawn sky to practise focusing", error), qPrintable(error));
            QVERIFY2(writer.append(*frame, error), qPrintable(error));
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(path.toStdWString(), 25, error), error.c_str());
    QCOMPARE(reader.frameCount(), kFrames);
    FocusGuide guide;
    guide.search({});
    std::vector<Say> atTheEnd;
    for (int i = 0; i < kFrames; ++i)
    {
        Frame frame;
        frame.data.resize(reader.frameBytes());
        QVERIFY2(reader.readFrame(i, frame, error), error.c_str());
        const FocusGuide::Time time{i * milliseconds{200}};
        if (guide.work() == Work::Search) guide.found(starsToFocus(frame, {}), frame.width, frame.height, time);
        else if (guide.work() == Work::Measure) guide.measured(starsNear(frame, guide.place(), FocusGuide::kSurroundings), time);
        if (i % kEach == kEach - 1) atTheEnd.push_back(guide.view().say);
    }
    const std::vector<Say> expected{Say::TryATurn, Say::Sharper, Say::Sharper, Say::Sharper, Say::Sharper, Say::Wider, Say::Wider, Say::Sharper, Say::CloseToBest, Say::CloseToBest};
    for (size_t i = 0; i < expected.size(); ++i)
        QVERIFY2(atTheEnd[i] == expected[i], qPrintable(QString("part %1: %2 instead of %3").arg(i).arg(int(atTheEnd[i])).arg(int(expected[i]))));
    QVERIFY(std::ranges::any_of(sky.stars, [&](const Star& star) { return apart(guide.place(), at(star) + QPointF(13, 8)) < 1; }));
}

// Real recordings, which are only read: a folder with clips of one camera. A star is there in
// one clip and not hours later, a hot pixel stays.
void StarFocusTests::savedClips()
{
    const QDir folder(qEnvironmentVariable("SELENEWATCH_FOCUS_CLIPS"));
    if (qEnvironmentVariableIsEmpty("SELENEWATCH_FOCUS_CLIPS")) QSKIP("SELENEWATCH_FOCUS_CLIPS names no folder with saved sky clips.");
    const QStringList clips = folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    std::vector<std::vector<StarWidth>> found;
    for (const QString& clip : clips)
    {
        SerReader reader;
        std::string error;
        if (!reader.open(folder.filePath(clip + "/event.ser").toStdWString(), 25, error) || reader.frameCount() < 8) continue;
        // Eight frames added, as a longer exposure would show them.
        auto frame = std::make_shared<Frame>();
        frame->data.resize(reader.frameBytes());
        std::vector<int> sum;
        for (int i = 0; i < 8; ++i)
        {
            QVERIFY2(reader.readFrame(i, *frame, error), error.c_str());
            QCOMPARE(frame->format, PixelFormat::Mono8);
            sum.resize(frame->data.size());
            for (size_t p = 0; p < sum.size(); ++p) sum[p] += frame->data[p];
        }
        QElapsedTimer timer;
        timer.start();
        const auto single = starsToFocus(*frame, {});
        const qint64 ms = timer.elapsed();
        auto sorted = sum;
        std::ranges::nth_element(sorted, sorted.begin() + ptrdiff_t(sorted.size() / 2));
        const int level = sorted[sorted.size() / 2];
        for (size_t p = 0; p < sum.size(); ++p) frame->data[p] = uint8_t(std::clamp(sum[p] - level + 40, 0, 255));
        found.push_back(starsToFocus(*frame, {}));
        qInfo().noquote() << clip << QString("one frame: %1 stars in %2 ms; eight added: %3").arg(single.size()).arg(ms).arg(found.back().size());
        if (!single.empty()) qInfo().noquote() << QString("   first %1 %2 width %3").arg(single[0].place.x(), 0, 'f', 1).arg(single[0].place.y(), 0, 'f', 1).arg(single[0].width, 0, 'f', 2);
        for (const StarWidth& star : found.back())
            qInfo().noquote() << QString("   %1, %2  width %3  clear %4  peak %5").arg(star.place.x(), 0, 'f', 1).arg(star.place.y(), 0, 'f', 1).arg(star.width, 0, 'f', 2).arg(star.clear, 0, 'f', 0).arg(star.peak, 0, 'f', 2);
    }
    QVERIFY(found.size() > 1);
    for (size_t a = 0; a < found.size(); ++a)
    {
        if (found[a].empty()) continue;
        const QPointF place = found[a].front().place;
        int same = 0;
        for (size_t b = 0; b < found.size(); ++b)
            if (b != a && std::ranges::any_of(found[b], [&](const StarWidth& s) { return apart(s.place, place) < 2; })) ++same;
        QVERIFY2(same == 0, qPrintable(QString("%1, %2 is also there in %3 other clips").arg(place.x()).arg(place.y()).arg(same)));
    }
}

Q_DECLARE_METATYPE(Kind)
void StarFocusTests::plainSkyAroundAStar()
{
    for (const auto kind : {Kind{}, Kind{PixelFormat::Mono16, 16}, Kind{PixelFormat::Mono8, 8, BayerPattern::RGGB},
                            Kind{PixelFormat::Mono16, 16, BayerPattern::BGGR}, Kind{PixelFormat::RGB888, 8}})
    {
        Frame frame;
        frame.width = frame.height = 140;
        frame.format = kind.format;
        frame.significantBits = kind.bits;
        frame.bayer = kind.bayer;
        const int bytes = bytesPerPixel(frame.format);
        frame.data.resize(frame.width * frame.height * bytes);
        QVERIFY(onPlainSky(frame, StarWidth{{70, 70}})); // No noise at all.
        for (bool ground : {false, true})
        {
            std::mt19937 random(17);
            std::normal_distribution<double> noise(0, 3);
            for (int y = 0; y < frame.height; ++y)
                for (int x = 0; x < frame.width; ++x)
                {
                    const int colour = kind.bayer == BayerPattern::None ? 0 : (x % 2 + y % 2) * 55;
                    const int v = 30 + colour + int(std::lround(noise(random))) + (ground ? x / 2 : 0);
                    auto* pixel = frame.data.data() + (y * frame.width + x) * bytes;
                    std::fill_n(pixel, bytes, uint8_t(v)); // 16-bit samples are 257 times the 8-bit ones.
                }
            QCOMPARE(onPlainSky(frame, StarWidth{{70, 70}}), !ground);
            QCOMPARE(onPlainSky(frame, StarWidth{{2, 60}}), !ground);
        }
    }
}

QTEST_GUILESS_MAIN(StarFocusTests)
#include "star_focus_tests.moc"
