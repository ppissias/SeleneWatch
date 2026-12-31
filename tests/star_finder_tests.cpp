#include "guiding/lock_tracker.h"
#include "sky/star_finder.h"
#include "sky/star_lookup.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QRect>
#include <QtTest/QTest>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

// Feature-144: finding stars in a frame, telling which one is the chosen star, and keeping
// the mark on it. The fields are drawn here, with a calculation of their own.

namespace {

using std::chrono::milliseconds;
using Clock = StarFollower::Clock;
constexpr double kDegree = std::numbers::pi / 180;
constexpr int kWidth = 640, kHeight = 480;

// How a frame is delivered.
struct Kind
{
    PixelFormat format{PixelFormat::Mono16};
    int bits{16};
    BayerPattern bayer{BayerPattern::None};
};

// One star of the drawing. x to the right and y down from the middle, in pixels.
struct Drawn
{
    double x, y, light;
};

struct Field
{
    Kind kind;
    std::vector<Drawn> stars;
    double sky{0.06}, noise{0.004}; // Of the range.
    double width{1.4};              // Of a star, as sigma.
    std::vector<QPoint> hot;
};

FramePtr draw(const Field& field, QPointF shift = {}, double turnDeg = 0, unsigned seed = 1)
{
    auto frame = std::make_shared<Frame>();
    frame->width = kWidth;
    frame->height = kHeight;
    frame->format = field.kind.format;
    frame->significantBits = field.kind.bits;
    frame->bayer = field.kind.bayer;
    frame->data.assign(frameBytes(kWidth, kHeight, field.kind.format), 0);
    const double range = frameMaxCode(*frame);
    std::mt19937 random(seed);
    std::normal_distribution<double> noise(0, field.noise);
    std::vector<double> light(size_t(kWidth) * kHeight, field.sky);
    const double c = std::cos(turnDeg * kDegree), s = std::sin(turnDeg * kDegree);
    for (const Drawn& star : field.stars)
    {
        const double x = kWidth / 2.0 + c * star.x - s * star.y + shift.x(), y = kHeight / 2.0 + s * star.x + c * star.y + shift.y();
        const int r = 14;
        for (int j = std::max(0, int(y) - r); j <= std::min(kHeight - 1, int(y) + r); ++j)
            for (int i = std::max(0, int(x) - r); i <= std::min(kWidth - 1, int(x) + r); ++i)
            {
                const double dx = i + 0.5 - x, dy = j + 0.5 - y, w2 = 2 * field.width * field.width;
                light[size_t(j) * kWidth + i] += star.light * std::exp(-(dx * dx + dy * dy) / w2) / (std::numbers::pi * w2);
            }
    }
    for (const QPoint& p : field.hot) light[size_t(p.y()) * kWidth + p.x()] += 0.7;
    for (int j = 0; j < kHeight; ++j)
        for (int i = 0; i < kWidth; ++i)
        {
            const size_t at = size_t(j) * kWidth + i;
            double v = light[at];
            // Red, green and blue pixels see the same star differently.
            if (field.kind.bayer != BayerPattern::None) v *= (i + j) % 2 ? 1.0 : (j % 2 ? 0.45 : 0.7);
            const auto code = std::clamp(std::lround((v + noise(random)) * range), 0L, long(range));
            if (field.kind.format == PixelFormat::Mono16)
            {
                frame->data[2 * at] = uint8_t(code & 0xFF);
                frame->data[2 * at + 1] = uint8_t(code >> 8);
            }
            else if (field.kind.format == PixelFormat::Mono8) frame->data[at] = uint8_t(code);
            else for (int k = 0; k < 3; ++k) frame->data[3 * at + k] = uint8_t(code);
        }
    return frame;
}

// What the camera delivers when only a part of its sensor is read.
FramePtr region(const Frame& whole, QRect cut)
{
    auto frame = std::make_shared<Frame>(whole);
    frame->width = cut.width();
    frame->height = cut.height();
    frame->data.resize(frameBytes(cut.width(), cut.height(), whole.format));
    const size_t pixel = whole.data.size() / (size_t(whole.width) * whole.height);
    for (int y = 0; y < cut.height(); ++y)
        std::copy_n(whole.data.begin() + ptrdiff_t(pixel * (size_t(cut.y() + y) * whole.width + cut.x())), pixel * cut.width(), frame->data.begin() + ptrdiff_t(pixel * y * cut.width()));
    return frame;
}

QPointF native(const Drawn& star, QPointF shift = {}) { return QPointF{kWidth / 2.0 + star.x, kHeight / 2.0 + star.y} + shift; }
double apart(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

constexpr double kRa = 83.0, kDec = 22.0, kScale = 1.8, kZero = 13.0;

// Where on the sky a place of the drawing is: by turning the direction of the middle.
StarPosition skyAt(double x, double y, double upAngleDeg, bool mirrored)
{
    const double t = upAngleDeg * kDegree, up = -y * kScale / 3600 * kDegree, right = x * kScale / 3600 * kDegree * (mirrored ? 1 : -1);
    // right is to the west for a normal picture with north up, and to the east for a mirrored one.
    const double e = right * std::cos(t) + up * std::sin(t), n = -right * std::sin(t) + up * std::cos(t);
    const double rho = std::hypot(e, n), c = std::atan(rho), dec = kDec * kDegree;
    if (rho == 0) return {kRa, kDec};
    const double d = std::asin(std::cos(c) * std::sin(dec) + n * std::sin(c) * std::cos(dec) / rho);
    const double a = std::atan2(e * std::sin(c), rho * std::cos(dec) * std::cos(c) - n * std::sin(dec) * std::sin(c));
    return {kRa + a / kDegree, d / kDegree};
}

double magnitudeOf(double light) { return kZero - 2.5 * std::log10(light); }

// Forty stars and the chosen one, which is the first.
Field someStars(Kind kind = {})
{
    Field field;
    field.kind = kind;
    field.stars.push_back({35, -22, 1.6});
    std::mt19937 random(7);
    std::uniform_real_distribution<double> x(-300, 300), y(-220, 220), m(-0.5, 2.2);
    while (field.stars.size() < 41)
    {
        const Drawn next{x(random), y(random), 1.2 * std::pow(10, -0.4 * m(random)) * 3};
        if (std::ranges::all_of(field.stars, [&](const Drawn& s) { return std::hypot(s.x - next.x, s.y - next.y) > 25; })) field.stars.push_back(next);
    }
    return field;
}

std::vector<CatalogueStar> databaseOf(const Field& field, double upAngleDeg = 0, bool mirrored = false)
{
    std::vector<CatalogueStar> database;
    for (const Drawn& star : field.stars) database.push_back({vectorTo(skyAt(star.x, star.y, upAngleDeg, mirrored)), magnitudeOf(star.light)});
    return database;
}

KnownStar chosen(const Field& field, double upAngleDeg = 0, bool mirrored = false)
{
    KnownStar star;
    star.name = "UCAC4 560-000001";
    const auto place = skyAt(field.stars[0].x, field.stars[0].y, upAngleDeg, mirrored);
    star.raDeg = place.raDeg;
    star.decDeg = place.decDeg;
    star.magnitude = magnitudeOf(field.stars[0].light);
    return star;
}

const auto kTonight = std::chrono::system_clock::time_point{std::chrono::seconds{1'798'000'000}};

} // namespace

class StarFinderTest : public QObject
{
    Q_OBJECT

private slots:
    void starsAreFoundInEveryFormat_data();
    void starsAreFoundInEveryFormat();
    void hotPixelsAndEmptySkyAreNoStars();
    void anOverexposedStarIsFound();
    void placesOnTheSkyAndInThePicture();
    void theStarGetsItsName_data();
    void theStarGetsItsName();
    void anotherStarDoesNotGetTheName();
    void withoutTheDatabaseThePlaceIsOnlyCalculated();
    void theMarkStaysWhileTheStarIsGone_data();
    void theMarkStaysWhileTheStarIsGone();
    void afterACloudTheFieldIsRecognised();
    void aSmallerRegionKeepsTheMark();
    void anotherFieldIsNotTaken();
    void withFewStarsTheMarkIsStillKept();
    void itIsFastEnough();
    void theGuideStarIsBrightAndAlone();
    void theGuideStarIsHeld_data();
    void theGuideStarIsHeld();
    void aCloudDoesNotMoveTheGuiding();
};

void StarFinderTest::starsAreFoundInEveryFormat_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bits");
    QTest::addColumn<bool>("bayer");
    QTest::newRow("mono 8") << int(PixelFormat::Mono8) << 8 << false;
    QTest::newRow("mono 12") << int(PixelFormat::Mono16) << 12 << false;
    QTest::newRow("mono 16") << int(PixelFormat::Mono16) << 16 << false;
    QTest::newRow("RGB") << int(PixelFormat::RGB888) << 8 << false;
    QTest::newRow("raw 8") << int(PixelFormat::Mono8) << 8 << true;
    QTest::newRow("raw 16") << int(PixelFormat::Mono16) << 16 << true;
}

void StarFinderTest::starsAreFoundInEveryFormat()
{
    QFETCH(int, format);
    QFETCH(int, bits);
    QFETCH(bool, bayer);
    const Field field = someStars({PixelFormat(format), bits, bayer ? BayerPattern::RGGB : BayerPattern::None});
    const auto frame = draw(field);
    const auto stars = findStars(*frame);
    double worst = 0;
    for (const Drawn& drawn : field.stars)
    {
        const auto near = std::ranges::min_element(stars, {}, [&](const FrameStar& s) { return apart(s.place, native(drawn)); });
        QVERIFY(near != stars.end());
        worst = std::max(worst, apart(near->place, native(drawn)));
        const auto same = starNear(*frame, native(drawn) + QPointF{2, -2}, 5);
        QVERIFY(same && apart(same->place, near->place) < 0.2);
    }
    QVERIFY2(worst < (bayer ? 0.8 : 0.4), qPrintable(QString::number(worst)));
    QVERIFY2(stars.size() <= field.stars.size() + 1, qPrintable(QString::number(stars.size())));
    // Light in the numbers of the camera, within 15 percent.
    const double range = frameMaxCode(*frame);
    const auto first = starNear(*frame, native(field.stars[0]), 4);
    if (!bayer) QVERIFY2(std::abs(first->light / range / field.stars[0].light - 1) < 0.15, qPrintable(QString::number(first->light / range)));
    QVERIFY(!first->overexposed && first->peak > 0.1 && first->peak < 0.4);
}

void StarFinderTest::hotPixelsAndEmptySkyAreNoStars()
{
    for (const auto bayer : {BayerPattern::None, BayerPattern::GRBG})
    {
        Field field;
        field.kind.bayer = bayer;
        for (int i = 0; i < 60; ++i) field.hot.push_back({(37 * i + 11) % (kWidth - 8) + 4, (53 * i + 5) % (kHeight - 8) + 4});
        const auto frame = draw(field);
        const auto stars = findStars(*frame);
        QVERIFY2(stars.size() <= 2, qPrintable(QString::number(stars.size())));
        QVERIFY(!starNear(*frame, {100, 100}, 6));
        // Beside a hot pixel a star is still found.
        field.stars.push_back({100, 100, 1.5});
        const int beside = bayer == BayerPattern::None ? 5 : 10;
        field.hot = {{int(kWidth / 2 + 100 + beside), int(kHeight / 2 + 102)}};
        const auto star = starNear(*draw(field), native(field.stars[0]), beside + 2);
        QVERIFY(star && apart(star->place, native(field.stars[0])) < 1);
    }
    QVERIFY(findStars(Frame{}).empty());
}

void StarFinderTest::anOverexposedStarIsFound()
{
    Field field;
    field.stars = {{0, 0, 400}, {60, 0, 2}};
    field.width = 2.5;
    const auto stars = findStars(*draw(field));
    QCOMPARE(stars.size(), size_t{2});
    QVERIFY(stars[0].overexposed && !stars[1].overexposed);
    QVERIFY(apart(stars[0].place, native(field.stars[0])) < 0.3);
}

void StarFinderTest::placesOnTheSkyAndInThePicture()
{
    // North up, east to the left.
    const auto north = pixelOf({kRa, kDec, 2, 0, false}, {kRa, kDec + 100 / 3600.0}, 640, 480);
    QVERIFY(north && apart(*north, {320, 190}) < 0.01);
    const auto east = pixelOf({kRa, kDec, 2, 0, false}, {kRa + 100 / 3600.0 / std::cos(kDec * kDegree), kDec}, 640, 480);
    QVERIFY(east && apart(*east, {270, 240}) < 0.02);
    QVERIFY(apart(*pixelOf({kRa, kDec, 2, 0, true}, {kRa + 100 / 3600.0 / std::cos(kDec * kDegree), kDec}, 640, 480), {370, 240}) < 0.02);
    // The top of the picture is 90° from north toward east: east is up, north to the right.
    QVERIFY(apart(*pixelOf({kRa, kDec, 2, 90, false}, {kRa, kDec + 100 / 3600.0}, 640, 480), {370, 240}) < 0.01);
    for (const double angle : {0.0, 37.0, 200.0})
        for (const bool mirrored : {false, true})
            for (const Drawn& star : someStars().stars)
                QVERIFY(apart(*pixelOf({kRa, kDec, kScale, angle, mirrored}, skyAt(star.x, star.y, angle, mirrored), kWidth, kHeight), native(star)) < 0.01);
    QVERIFY(!pixelOf({kRa, kDec, 2, 0, false}, {kRa + 180, -kDec}, 640, 480));
}

void StarFinderTest::theStarGetsItsName_data()
{
    QTest::addColumn<double>("angle");
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<bool>("bayer");
    QTest::newRow("normal") << 0.0 << false << false;
    QTest::newRow("turned") << 128.0 << false << false;
    QTest::newRow("mirrored") << -33.0 << true << false;
    QTest::newRow("raw colour") << 12.0 << false << true;
}

void StarFinderTest::theStarGetsItsName()
{
    QFETCH(double, angle);
    QFETCH(bool, mirrored);
    QFETCH(bool, bayer);
    const Field field = someStars({PixelFormat::Mono16, 16, bayer ? BayerPattern::RGGB : BayerPattern::None});
    // The solver is a little wrong: seven pixels, 0.4% and a third of a degree.
    const auto middle = skyAt(5, -5, angle, mirrored);
    const StarSolution solution{middle.raDeg, middle.decDeg, kScale * 1.004, angle + 0.3, mirrored};
    KnownStar star = chosen(field, angle, mirrored);
    star.neighbours.emplace();
    const auto mark = markStar(*draw(field), star, solution, kTonight, databaseOf(field, angle, mirrored));
    QVERIFY2(mark.identified, qPrintable(mark.reason));
    QVERIFY(mark.reason.isEmpty());
    QVERIFY2(apart(mark.place, native(field.stars[0])) < (bayer ? 0.8 : 0.4), qPrintable(QString::number(apart(mark.place, native(field.stars[0])))));
    QVERIFY2(mark.compared >= 35, qPrintable(QString::number(mark.compared)));
    QVERIFY(mark.others.size() >= 38 && mark.seen && !mark.seen->overexposed);

    // A star that moves is looked for where it is tonight.
    star.motionRa = 3000;
    star.motionDec = -2000;
    star.year = yearOf(kTonight) - 20;
    const auto old = skyAt(field.stars[0].x, field.stars[0].y, angle, mirrored);
    star.raDeg = old.raDeg - 60 / 3600.0 / std::cos(old.decDeg * kDegree);
    star.decDeg = old.decDeg + 40 / 3600.0;
    QVERIFY(markStar(*draw(field), star, solution, kTonight, databaseOf(field, angle, mirrored)).identified);

    // A close one that nobody can separate is named.
    star = chosen(field, angle, mirrored);
    star.neighbours = std::vector<KnownStar::Neighbour>{{2.1, 14.5}};
    const auto pair = markStar(*draw(field), star, solution, kTonight, databaseOf(field, angle, mirrored));
    QVERIFY(pair.identified && pair.reason.contains("2.1″") && pair.reason.contains("14.5"));
}

void StarFinderTest::anotherStarDoesNotGetTheName()
{
    const Field complete = someStars();
    const auto database = databaseOf(complete);
    const KnownStar star = chosen(complete);
    const StarSolution solution{kRa, kDec, kScale, 0, false};
    const QPointF place = native(complete.stars[0]);

    // It is not to be seen: too faint in this picture. The place is still right.
    Field field = complete;
    field.stars.erase(field.stars.begin());
    auto mark = markStar(*draw(field), star, solution, kTonight, database);
    QVERIFY(mark.inPicture && !mark.identified && !mark.seen && mark.reason.contains("No star stands out"));
    QVERIFY(apart(mark.place, place) < 0.5);
    // A star beside it does not take over, also when it is overexposed.
    for (const double light : {3.0, 60.0})
    {
        field = complete;
        field.stars[0] = {complete.stars[0].x + 9, complete.stars[0].y, light};
        mark = markStar(*draw(field), star, solution, kTonight, database);
        QVERIFY2(!mark.identified, qPrintable(QString::number(light)));
        QVERIFY(apart(mark.place, place) < 0.5);
    }
    // One at its place that is much brighter, such as an unknown one.
    field = complete;
    field.stars[0].light *= 8;
    mark = markStar(*draw(field), star, solution, kTonight, database);
    QVERIFY2(!mark.identified && mark.reason.contains("brighter than expected"), qPrintable(mark.reason));
    // Two close to each other, both in the database: the right one, or none. When the picture
    // cannot separate them, the middle of their common light.
    for (const double distance : {1.5, 2.5, 3.5, 4.5, 6.0, 8.0})
        for (const double light : {0.8, 1.6, 5.0})
        {
            field = complete;
            field.stars.push_back({complete.stars[0].x + distance, complete.stars[0].y, light});
            mark = markStar(*draw(field), star, solution, kTonight, databaseOf(field));
            const double off = apart(mark.place, place);
            const double middle = distance < 4 ? distance * light / (light + 1.6) + 0.3 : 0;
            if (mark.identified) QVERIFY2(off < std::max(1.2, middle), qPrintable(QString("%1 px, light %2: %3").arg(distance).arg(light).arg(off)));
        }
    // Not in the picture.
    KnownStar far = star;
    far.decDeg += 1;
    QVERIFY(!markStar(*draw(complete), far, solution, kTonight, database).inPicture);
}

void StarFinderTest::withoutTheDatabaseThePlaceIsOnlyCalculated()
{
    const Field field = someStars();
    const auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, {});
    QVERIFY(mark.inPicture && !mark.identified && mark.reason.contains("star database"));
    QVERIFY(apart(mark.place, native(field.stars[0])) < 0.1);
    QVERIFY(mark.others.size() > 30);
}

void StarFinderTest::theMarkStaysWhileTheStarIsGone_data()
{
    QTest::addColumn<bool>("bayer");
    QTest::newRow("mono") << false;
    QTest::newRow("raw colour") << true;
}

void StarFinderTest::theMarkStaysWhileTheStarIsGone()
{
    QFETCH(bool, bayer);
    // Solved with a long exposure, recorded with a short one: only the brighter stars show.
    Field field = someStars({PixelFormat::Mono16, 16, bayer ? BayerPattern::RGGB : BayerPattern::None});
    auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    QVERIFY(mark.identified);
    const auto start = Clock::now();
    StarFollower follower(mark, start);
    for (Drawn& star : field.stars) star.light *= bayer ? 0.3 : 0.12;
    double worst = 0;
    int gone = 0, seen = 0;
    // Forty seconds, half a pixel of drift each, and a little turn. Gone from 15 to 20 s.
    for (int i = 1; i <= 80; ++i)
    {
        Field now = field;
        if (i >= 30 && i < 40) now.stars[0].light = 0;
        const QPointF shift{0.25 * i, -0.1 * i};
        const double turn = 0.01 * i, c = std::cos(turn * kDegree), s = std::sin(turn * kDegree);
        const auto frame = draw(now, shift, turn, unsigned(i));
        follower.update(*frame, start + milliseconds{500 * i});
        QVERIFY(follower.place());
        QCOMPARE(follower.by(), StarFollower::By::Others);
        const QPointF truth{kWidth / 2.0 + c * now.stars[0].x - s * now.stars[0].y + shift.x(), kHeight / 2.0 + s * now.stars[0].x + c * now.stars[0].y + shift.y()};
        worst = std::max(worst, apart(*follower.place(), truth));
        const bool there = starNear(*frame, *follower.place(), bayer ? 4 : 3).has_value();
        gone += !there;
        seen += there;
        if (now.stars[0].light == 0) QVERIFY(!there);
        QVERIFY(lightAt(*frame, *follower.place()));
    }
    QVERIFY2(worst < (bayer ? 1.2 : 0.7), qPrintable(QString::number(worst)));
    QCOMPARE(gone, 10);
    QCOMPARE(seen, 70);
}

void StarFinderTest::afterACloudTheFieldIsRecognised()
{
    const Field field = someStars();
    const auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    const auto start = Clock::now();
    StarFollower follower(mark, start);
    follower.update(*draw(field), start + milliseconds{500});
    Field cloud = field;
    cloud.stars.clear();
    follower.update(*draw(cloud), start + milliseconds{5000});
    QCOMPARE(follower.by(), StarFollower::By::Memory); // Kept for some seconds.
    QVERIFY(follower.place());
    follower.update(*draw(cloud), start + milliseconds{20000});
    QVERIFY(!follower.place() && follower.by() == StarFollower::By::Nothing);
    // The mount drifted in the meantime.
    const QPointF shift{58, -41};
    follower.update(*draw(field, shift), start + milliseconds{40000});
    QCOMPARE(follower.by(), StarFollower::By::Others);
    QVERIFY(apart(*follower.place(), native(field.stars[0], shift)) < 0.5);
    // A frame of another size, without a word that the region changed.
    follower.update(*region(*draw(field), {200, 100, 300, 240}), start + milliseconds{41000});
    QVERIFY(!follower.place());
}

// The observer finds the star in the whole picture and then makes the region smaller, for
// more frames a second. The name goes to the right star, or to none.
void StarFinderTest::aSmallerRegionKeepsTheMark()
{
    const Field field = someStars();
    const auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    std::mt19937 random(3);
    int found = 0, outside = 0, few = 0;
    for (int i = 0; i < 40; ++i)
    {
        const int width = 120 + 8 * int(random() % 30), height = 100 + 8 * int(random() % 25);
        // Most of them hold the star, as an observer would choose.
        const QPointF place = native(field.stars[0]);
        const QRect cut = i % 5 ? QRect(std::clamp(int(place.x()) - 20 - int(random() % (width - 40)), 0, kWidth - width), std::clamp(int(place.y()) - 20 - int(random() % (height - 40)), 0, kHeight - height), width, height)
            : QRect(int(random() % (kWidth - width)), int(random() % (kHeight - height)), width, height);
        const auto start = Clock::now();
        StarFollower follower(mark, start);
        follower.update(*draw(field), start + milliseconds{100});
        follower.regionChanged(width, height);
        QVERIFY(!follower.place());
        Field now = field;
        if (i % 4 == 3) now.stars[0].light = 0; // Its star is gone at this moment.
        const QPointF moved{3.5, -2};
        const auto stars = std::ranges::count_if(now.stars, [&](const Drawn& s) { return s.light > 0 && QRectF(cut).adjusted(8, 8, -8, -8).contains(native(s, moved)); });
        follower.update(*region(*draw(now, moved, 0, 50 + i), cut), start + milliseconds{3000});
        const QPointF at = native(field.stars[0], moved) - cut.topLeft();
        const bool within = at.x() >= 0 && at.y() >= 0 && at.x() < width && at.y() < height;
        if (follower.place())
        {
            QVERIFY2(within && apart(*follower.place(), at) < 0.7, qPrintable(QString("%1 x %2").arg(width).arg(height)));
            ++found;
        }
        else if (!within) ++outside;
        else
        {
            QVERIFY2(stars < 5, qPrintable(QString("%1 stars in %2 x %3").arg(stars).arg(width).arg(height)));
            ++few;
        }
    }
    qInfo("%d right, %d regions without the star, %d with too few stars", found, outside, few);
    QVERIFY(found >= 12);
}

void StarFinderTest::anotherFieldIsNotTaken()
{
    const Field field = someStars();
    const auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    const auto start = Clock::now();
    int wrong = 0;
    for (unsigned seed = 100; seed < 120; ++seed)
    {
        StarFollower follower(mark, start);
        Field other = field;
        std::mt19937 random(seed);
        std::uniform_real_distribution<double> x(-300, 300), y(-220, 220);
        for (Drawn& star : other.stars) { star.x = x(random); star.y = y(random); }
        follower.update(*draw(other, {}, 0, seed), start + std::chrono::minutes{1});
        wrong += follower.place().has_value();
    }
    QCOMPARE(wrong, 0);
}

void StarFinderTest::withFewStarsTheMarkIsStillKept()
{
    // After the solution only the chosen star is bright enough for the short exposure.
    Field field = someStars();
    const auto mark = markStar(*draw(field), chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    const auto start = Clock::now();
    StarFollower follower(mark, start);
    Field alone = field;
    alone.stars.resize(1);
    alone.stars[0].light *= 0.3;
    for (int i = 1; i < 20; ++i)
    {
        Field now = alone;
        if (i >= 8 && i < 14) now.stars.clear(); // Three seconds.
        const QPointF shift{0.1 * i, 0};
        follower.update(*draw(now, shift, 0, unsigned(i)), start + milliseconds{500 * i});
        QCOMPARE(follower.by(), now.stars.empty() ? StarFollower::By::Memory : StarFollower::By::Itself);
        QVERIFY(apart(*follower.place(), native(alone.stars[0], shift)) < 1.2);
    }
    // While it is gone, a much brighter star that drifts by does not become the chosen one.
    Field stranger = alone;
    stranger.stars[0].x += 5;
    stranger.stars[0].light *= 12;
    follower.update(*draw(stranger, {1.9, 0}), start + milliseconds{12000});
    QCOMPARE(follower.by(), StarFollower::By::Memory);
}

void StarFinderTest::itIsFastEnough()
{
    const Field field = someStars();
    const auto frame = draw(field);
    const auto mark = markStar(*frame, chosen(field), {kRa, kDec, kScale, 0, false}, kTonight, databaseOf(field));
    const auto start = Clock::now();
    StarFollower follower(mark, start);
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < 50; ++i) follower.update(*frame, start + milliseconds{i});
    const double each = clock.nsecsElapsed() / 50e6;
    clock.restart();
    for (int i = 0; i < 10; ++i) (void)findStars(*frame);
    qInfo("following %.2f ms a frame, finding %.1f ms for each million pixels", each, clock.nsecsElapsed() / 10e6 / (kWidth * kHeight / 1e6));
    QVERIFY(each < 20);
}

void StarFinderTest::theGuideStarIsBrightAndAlone()
{
    constexpr double reach = 74;
    const QPointF target{320, 240};
    const auto star = [](double x, double y, double light) { FrameStar s; s.place = {x, y}; s.light = light; s.noise = 1; s.peak = 0.3; return s; };
    std::vector<FrameStar> stars{star(100, 240, 900), star(500, 240, 800), star(330, 200, 700)};
    QCOMPARE(guideStar(stars, target, 640, 480, reach)->place, stars[0].place);
    stars[0].overexposed = true;
    QCOMPARE(guideStar(stars, target, 640, 480, reach)->place, stars[1].place);
    stars.push_back(star(540, 260, 300)); // Too faint to be taken for it.
    QCOMPARE(guideStar(stars, target, 640, 480, reach)->place, stars[1].place);
    stars.back().light = 500;
    QVERIFY(!guideStar(stars, target, 640, 480, reach)); // The third one is too close to the chosen star.
    stars = {star(50, 240, 900), star(600, 240, 900), star(150, 450, 900), star(150, 200, 15)};
    QVERIFY(!guideStar(stars, target, 640, 480, reach)); // At the edges, and too faint.
}

void StarFinderTest::theGuideStarIsHeld_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bits");
    QTest::addColumn<bool>("bayer");
    QTest::newRow("mono 16 bits") << int(PixelFormat::Mono16) << 16 << false;
    QTest::newRow("mono 8 bits") << int(PixelFormat::Mono8) << 8 << false;
    QTest::newRow("raw colour") << int(PixelFormat::Mono16) << 16 << true;
}

// The box of the size that the window of an occultation takes, on a star that wanders and twinkles.
void StarFinderTest::theGuideStarIsHeld()
{
    QFETCH(int, format);
    QFETCH(int, bits);
    QFETCH(bool, bayer);
    Field field;
    field.kind = {static_cast<PixelFormat>(format), bits, bayer ? BayerPattern::RGGB : BayerPattern::None};
    field.stars = {{10, 5, 2}, {-150, 40, 4}, {170, -90, 0.8}, {60, 180, 0.6}};
    const int box = bayer ? 16 : 10;
    const FramePtr first = draw(field);
    const auto star = guideStar(findStars(*first), native(field.stars[0]), kWidth, kHeight, LockTracker::kSearchRadius + box);
    QVERIFY(star && apart(star->place, native(field.stars[1])) < 0.5);
    const auto corner = [&](double middle) { const int at = int(std::lround(middle - box / 2.0)); return bayer ? at / 2 * 2 : at; };
    LockTracker tracker;
    QVERIFY2(tracker.lock(*first, {corner(star->place.x()), corner(star->place.y()), box, box}), tracker.status().message.c_str());
    double worst = 0;
    for (int i = 1; i <= 60; ++i)
    {
        const QPointF moved{0.11 * i, -0.07 * i};
        Field now = field;
        now.stars[1].light *= 1 + 0.25 * std::sin(i * 1.7);
        if (i > 20) now.stars[0].light = 0; // The chosen star is gone.
        auto frame = std::make_shared<Frame>(*draw(now, moved, 0, 100 + i));
        frame->frameIndex = i;
        frame->timestamp = kTonight + milliseconds{250 * i};
        tracker.step(*frame);
        QCOMPARE(tracker.status().state, LockState::Locked);
        if (i > 3) worst = std::max(worst, apart({tracker.status().foundDx, tracker.status().foundDy}, moved));
    }
    qInfo("at most %.2f pixels from its place", worst);
    QVERIFY(worst < 0.6);
}

// The second review: a cloud dims all stars, and the lock must not go over to another one.
void StarFinderTest::aCloudDoesNotMoveTheGuiding()
{
    Field field;
    field.kind = {PixelFormat::Mono8, 8, BayerPattern::None};
    field.stars = {{10, 5, 6}, {-150, 40, 3}, {-115, 25, 1.4}, {-190, 60, 1.2}};
    const auto star = guideStar(findStars(*draw(field)), native(field.stars[0]), kWidth, kHeight, LockTracker::kSearchRadius + 10);
    QVERIFY(star && apart(star->place, native(field.stars[1])) < 0.5);
    for (const double through : {0.3, 0.1, 0.03})
    {
        LockTracker tracker;
        QVERIFY(tracker.lock(*draw(field), {int(star->place.x()) - 5, int(star->place.y()) - 5, 10, 10}));
        double most = 0;
        for (int i = 1; i <= 120; ++i)
        {
            Field now = field;
            if (i >= 20 && i < 80) for (Drawn& s : now.stars) s.light *= through;
            auto frame = std::make_shared<Frame>(*draw(now, {}, 0, 500 + i));
            frame->frameIndex = i;
            frame->timestamp = kTonight + milliseconds{100 * i};
            tracker.step(*frame);
            if (tracker.status().state == LockState::Locked && tracker.status().estimateValid)
                most = std::max(most, std::hypot(tracker.status().estimateDx, tracker.status().estimateDy));
        }
        QVERIFY2(most < 1, qPrintable(QString("moved %1 pixels").arg(most)));
        QCOMPARE(tracker.status().state, LockState::Locked);
    }
}

QTEST_GUILESS_MAIN(StarFinderTest)
#include "star_finder_tests.moc"
