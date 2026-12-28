#include "timelapse/alignment_points.h"
#include "timelapse/burst_tiles.h"
#include "timelapse/fits_io.h"
#include "timelapse/processing_record.h"
#include "timelapse/stack_image.h"
#include "timelapse/stack_processor.h"
#include "timelapse/tile_alignment.h"
#include "timelapse/video_exporter.h"

#include "recording/ser_reader.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/imgproc.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <random>

namespace {

// Ground with detail in every direction and size, known at every sub-pixel
// place, so that a stack can be bent exactly.
class Ground
{
public:
    Ground()
    {
        std::mt19937 random(96);
        std::uniform_real_distribution<double> angle(0, 6.283185), wavelength(7, 45);
        for (Wave& wave : waves_)
        {
            const double direction = angle(random), k = 6.283185 / wavelength(random);
            wave = {k * std::cos(direction), k * std::sin(direction), angle(random)};
        }
    }
    [[nodiscard]] double at(double x, double y) const
    {
        double sum = 0;
        for (const Wave& wave : waves_) sum += std::sin(wave.kx * x + wave.ky * y + wave.phase);
        return 0.4 + 0.035 * sum;
    }

private:
    struct Wave { double kx, ky, phase; };
    std::array<Wave, 32> waves_{};
};

using Bend = std::function<QPointF(double, double)>;  // where a pixel's ground lies on the reference
using Light = std::function<double(double, double)>; // brightness factor

FitsImage picture(int w, int h, const Bend& bend, const Light& light = {}, unsigned seed = 1)
{
    static const Ground ground;
    std::mt19937 random(seed);
    std::normal_distribution<float> noise(0.0f, 0.004f);
    FitsImage out;
    out.width = w;
    out.height = h;
    out.channels = 1;
    out.meta.targetPreset = "moon";
    out.pixels.resize(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const QPointF p = bend(x, y);
            const double lit = light ? light(x, y) : 1.0;
            out.pixels[static_cast<size_t>(y) * w + x]
                = std::clamp(static_cast<float>(ground.at(p.x(), p.y()) * lit) + noise(random), 0.001f, 1.0f);
        }
    return out;
}

QPointF unbent(double x, double y) { return {x, y}; }

StackAlignment tiles()
{
    StackAlignment out;
    out.mode = StackRealignMode::Tiles;
    return out;
}

// One shift and turn for the whole picture.
StackAlignment boxOverAll(const FitsImage& reference)
{
    StackAlignment out;
    out.mode = StackRealignMode::FeatureBox;
    out.featureBox = QRect(30, 30, reference.width - 60, reference.height - 60);
    return out;
}

// The picture as a camera frame of the burst, ready to stack.
RawBurstFrame burstFrame(const FitsImage& image, int index)
{
    Frame frame;
    frame.width = image.width;
    frame.height = image.height;
    frame.format = PixelFormat::Mono16;
    frame.significantBits = 16;
    frame.frameIndex = static_cast<uint64_t>(index);
    frame.data.resize(image.pixels.size() * 2);
    for (size_t i = 0; i < image.pixels.size(); ++i)
    {
        const auto value = static_cast<uint16_t>(std::lround(image.pixels[i] * 65535.0f));
        frame.data[2 * i] = static_cast<uint8_t>(value & 0xff);
        frame.data[2 * i + 1] = static_cast<uint8_t>(value >> 8);
    }
    RawBurstFrame out = scoreRawBurstFrame(frame);
    out.copyPixels(frame);
    return out;
}

// RMS distance, in px, between the ground of two stacks at places chosen by
// keep. Found from brightness differences and slopes, without the code under test.
double movementLeft(const FitsImage& stack, const FitsImage& reference, const std::function<bool(cv::Point2f)>& keep = {})
{
    constexpr int kHalf = 14;
    const int w = reference.width;
    double sum = 0;
    int n = 0;
    for (int cy = 45; cy < reference.height - 45; cy += 29)
        for (int cx = 45; cx < w - 45; cx += 29)
        {
            if (keep && !keep(cv::Point2f(static_cast<float>(cx), static_cast<float>(cy)))) continue;
            double xx = 0, xy = 0, yy = 0, dx = 0, dy = 0;
            for (int y = cy - kHalf; y <= cy + kHalf; ++y)
                for (int x = cx - kHalf; x <= cx + kHalf; ++x)
                {
                    const size_t i = static_cast<size_t>(y) * w + x;
                    const auto slope = [&](size_t step) {
                        return (reference.pixels[i + step] - reference.pixels[i - step]
                            + stack.pixels[i + step] - stack.pixels[i - step]) / 4.0;
                    };
                    const double gx = slope(1), gy = slope(static_cast<size_t>(w)), d = stack.pixels[i] - reference.pixels[i];
                    xx += gx * gx; xy += gx * gy; yy += gy * gy; dx += gx * d; dy += gy * d;
                }
            const double det = xx * yy - xy * xy;
            sum += std::pow((yy * dx - xy * dy) / det, 2) + std::pow((xx * dy - xy * dx) / det, 2);
            ++n;
        }
    return n > 0 ? std::sqrt(sum / n) : 1e9;
}

} // namespace

// Feature-96: tile alignment, the points and zones of the observer, and what a
// processed folder remembers.
class AlignmentTests : public QObject
{
    Q_OBJECT

private slots:
    void tilesFollowABentPicture();
    void tilesLeaveAnUndistortedPictureAlone();
    void darkGroundIsNotBent();
    void aCreepingShadowIsLeftOutByAZoneOrByRemovedPoints();
    void aSinglePointAgainstItsNeighboursIsRejected();
    void spacingAndNumberFollowOneRule();
    void placedPointsAreUsedExactlyAndSayWhyNot();
    void tooFewPlacedPointsKeepTheSavedAlignment();
    void aStackThatFindsFewOfItsPointsIsKeptAsSaved();
    void editorAddsRemovesAndTakesBack();
    void choicesSurviveSavingAndLoading();
    void shakeIsMeasuredWithoutSlowDrift();
    void validAreaSurvivesFitsAndHidesAWideBlackBorder();
    void rebuiltVideoKeepsHandMadeChoicesAndHasNoBlackEdge();
    void stacksWithNothingInCommonAreReported();
    void tilesInABurstStraightenEveryFrame();
    void aBirdDoesNotBendTheGround_data();
    void aBirdDoesNotBendTheGround();
    void aBurstWithoutTimeKeepsItsSingleShifts();
    void aRealSessionIfGiven();
};

void AlignmentTests::tilesFollowABentPicture()
{
    const FitsImage reference = picture(420, 360, unbent);
    // A shift, a slight rotation, and seeing that moves each part differently, by
    // 0.7 px RMS: more than the 0.4 px between the stacks of the observer's session.
    const Bend bend = [](double x, double y) {
        const double a = 0.3 * 3.14159265 / 180, u = x - 210, v = y - 180;
        return QPointF(210 + std::cos(a) * u - std::sin(a) * v + 4.3 + 0.85 * std::sin(x / 45.0 + 0.7) * std::cos(y / 52.0),
            180 + std::sin(a) * u + std::cos(a) * v - 2.6 + 0.75 * std::cos(x / 50.0 - y / 60.0));
    };
    const FitsImage stack = picture(420, 360, bend, {}, 2);
    // The best possible result: the same interpolation along the true movement.
    // It alone places detail up to 0.05 px off, which is not the alignment's doing.
    cv::Mat map(360, 420, CV_32FC2), best;
    for (int y = 0; y < 360; ++y)
        for (int x = 0; x < 420; ++x)
        {
            QPointF q(x, y);
            for (int round = 0; round < 20; ++round) q -= bend(q.x(), q.y()) - QPointF(x, y);
            map.at<cv::Point2f>(y, x) = {static_cast<float>(q.x()), static_cast<float>(q.y())};
        }
    cv::remap(fitsToMat(stack), best, map, {}, cv::INTER_LANCZOS4);
    const FitsImage ideal = matToFits(best);
    const SessionAlignResult rigid = realignStackToReference(stack, reference, boxOverAll(reference));
    const SessionAlignResult bent = realignStackToReference(stack, reference, tiles());
    QVERIFY(!bent.keptSavedAlignment && bent.inliers > bent.totalPoints * 9 / 10);
    const auto inside = [&](cv::Point2f p) { return bent.validOverlap.adjusted(24, 24, -24, -24).contains(QPoint(cvRound(p.x), cvRound(p.y))); };
    const double left = movementLeft(bent.aligned, ideal, inside);
    const double leftRigid = movementLeft(rigid.aligned, reference, inside);
    qInfo("movement left: one shift and turn %.3f px, tiles %.3f px", leftRigid, left);
    QVERIFY2(left <= 0.1, qPrintable(QString::number(left)));
    QVERIFY(leftRigid > 0.4);
    // The black border the bending left is outside the valid area. Single dark
    // pixels are ground.
    const QRect r = bent.validOverlap;
    QVERIFY2(r.width() > 380 && r.height() > 325, qPrintable(QString("%1 x %2").arg(r.width()).arg(r.height())));
    const cv::Mat inValid = fitsToMat(bent.aligned)(cv::Rect(r.x(), r.y(), r.width(), r.height()));
    for (const cv::Mat& edge : {inValid.row(0), inValid.row(inValid.rows - 1), inValid.col(0), inValid.col(inValid.cols - 1)})
        QVERIFY(cv::countNonZero(edge) > static_cast<int>(edge.total()) * 9 / 10);
}

void AlignmentTests::tilesLeaveAnUndistortedPictureAlone()
{
    const FitsImage reference = picture(360, 320, unbent);
    const SessionAlignResult same = realignStackToReference(picture(360, 320, unbent, {}, 3), reference, tiles());
    QVERIFY(!same.keptSavedAlignment);
    const double left = movementLeft(same.aligned, reference);
    QVERIFY2(left <= 0.05, qPrintable(QString::number(left)));

    // A plain shift is found as a shift. The interpolation itself places detail
    // up to 0.05 px off, so the shift is checked and not the picture.
    const SessionAlignResult moved = realignStackToReference(
        picture(360, 320, [](double x, double y) { return QPointF(x + 2.4, y - 1.7); }, {}, 3), reference, tiles());
    QVERIFY2(std::abs(moved.shiftX - 2.4) < 0.02 && std::abs(moved.shiftY + 1.7) < 0.02 && std::abs(moved.rotationDeg) < 0.01,
        qPrintable(QString("%1 %2 %3").arg(moved.shiftX).arg(moved.shiftY).arg(moved.rotationDeg)));
    for (const AlignmentPoint& p : moved.points.points)
        if (p.state == AlignmentPointState::Used)
            QVERIFY2(std::hypot(p.movedBefore.x() + 2.4, p.movedBefore.y() - 1.7) < 0.1,
                qPrintable(QString("%1,%2: %3 %4").arg(p.centre.x()).arg(p.centre.y()).arg(p.movedBefore.x()).arg(p.movedBefore.y())));
}

void AlignmentTests::darkGroundIsNotBent()
{
    // Lit only on the right; no point may stand in the dark.
    const Light sunrise = [](double x, double) { return 0.02 + 0.98 / (1 + std::exp((200 - x) / 4)); };
    const FitsImage reference = picture(480, 300, unbent, sunrise);
    for (const AlignmentPoint& p : alignmentPoints(reference, tiles()).points)
        QVERIFY2(p.centre.x() > 185, qPrintable(QString::number(p.centre.x())));
    // Far from the points the field fades to nothing.
    std::vector<cv::Point2f> points;
    std::vector<TileMatch> matches;
    for (int y = 20; y < 300; y += 24)
        for (int x = 260; x < 470; x += 24)
        {
            points.emplace_back(static_cast<float>(x), static_cast<float>(y));
            matches.push_back({{1.5f, -1.0f}, AlignmentPointState::Used});
        }
    const TileField field(cv::Size(480, 300), points, matches, tileReaches(points));
    QVERIFY(cv::norm(field.at({350, 150}) - cv::Point2f(1.5f, -1.0f)) < 0.05);
    QVERIFY(cv::norm(field.at({15, 150})) < 0.05);
}

void AlignmentTests::aCreepingShadowIsLeftOutByAZoneOrByRemovedPoints()
{
    // The ground stands still while the edge of a shadow moves 5 px across it.
    const auto shadowTo = [](double edge) -> Light {
        return [edge](double x, double) { return 0.12 + 0.88 / (1 + std::exp((edge - x) / 1.5)); };
    };
    const FitsImage reference = picture(420, 320, unbent, shadowTo(150));
    const FitsImage stack = picture(420, 320, unbent, shadowTo(155), 4);
    const auto ground = [](cv::Point2f p) { return p.x > 200; };

    StackAlignment zoned = tiles();
    zoned.exclusionZones = {QRect(0, 0, 180, 320)};
    const SessionAlignResult withZone = realignStackToReference(stack, reference, zoned);
    QVERIFY(!withZone.keptSavedAlignment);
    for (const AlignmentPoint& p : withZone.points.points)
        QVERIFY(!alignmentSquare(p.centre, withZone.points.side).intersects(zoned.exclusionZones.front()));
    QVERIFY2(movementLeft(withZone.aligned, reference, ground) <= 0.1, "zone");

    StackAlignment removed = tiles();
    removed.placedPoints.emplace();
    for (const AlignmentPoint& p : alignmentPoints(reference, tiles()).points)
        if (p.centre.x() > 185) removed.placedPoints->push_back(p.centre);
    const SessionAlignResult withoutPoints = realignStackToReference(stack, reference, removed);
    QVERIFY(!withoutPoints.keptSavedAlignment);
    QVERIFY2(movementLeft(withoutPoints.aligned, reference, ground) <= 0.1, "removed points");
}

void AlignmentTests::aSinglePointAgainstItsNeighboursIsRejected()
{
    const FitsImage reference = picture(360, 320, unbent);
    // One small patch of ground lies 4 px beside where it should.
    const QPoint odd = alignmentPoints(reference, tiles()).points.at(60).centre;
    const QRect patch(odd.x() - 24, odd.y() - 24, 48, 48);
    const FitsImage stack = picture(360, 320, [&](double x, double y) {
        return patch.contains(QPoint(static_cast<int>(x), static_cast<int>(y))) ? QPointF(x + 4, y) : QPointF(x, y);
    }, {}, 5);
    const SessionAlignResult result = realignStackToReference(stack, reference, tiles());
    QCOMPARE(result.points.points.at(60).centre, odd);
    QVERIFY2(result.points.points.at(60).state == AlignmentPointState::AgainstNeighbours,
        qPrintable(alignmentPointReason(result.points.points.at(60).state)));
    QVERIFY(movementLeft(result.aligned, reference, [&](cv::Point2f p) {
        return !patch.adjusted(-60, -60, 60, 60).contains(QPoint(cvRound(p.x), cvRound(p.y)));
    }) <= 0.05);
}

void AlignmentTests::spacingAndNumberFollowOneRule()
{
    const FitsImage reference = picture(640, 480, unbent);
    const auto count = [&](int spacing, int number) {
        StackAlignment a = tiles();
        a.pointSpacing = spacing;
        a.maxPoints = number;
        return alignmentPoints(reference, a).points;
    };
    const auto nearest = [](const std::vector<AlignmentPoint>& points) {
        double best = 1e9;
        for (size_t i = 0; i < points.size(); ++i)
            for (size_t k = 0; k < i; ++k)
            {
                const QPoint d = points[i].centre - points[k].centre;
                best = std::min(best, std::hypot(d.x(), d.y()));
            }
        return best;
    };
    const size_t automatic = count(0, 0).size();
    // Most of the picture gets points; its dark hollows do not.
    QVERIFY2(automatic > 250 && automatic < 480, qPrintable(QString::number(automatic)));
    QVERIFY(count(48, 0).size() < automatic / 3);
    // The number wins when the spacing gives too many, the spacing when it does not.
    const auto fewer = count(24, 100);
    QVERIFY2(fewer.size() <= 100 && fewer.size() >= 60, qPrintable(QString::number(fewer.size())));
    QVERIFY(nearest(fewer) > 40);
    QCOMPARE(count(48, 1500).size(), count(48, 0).size());
    // With only a number the spacing follows from it.
    const auto many = count(0, 1000);
    QVERIFY2(many.size() <= 1000 && many.size() >= 700, qPrintable(QString::number(many.size())));
    QVERIFY(count(4, 0).size() <= static_cast<size_t>(StackAlignment::kMaxPoints));
}

void AlignmentTests::placedPointsAreUsedExactlyAndSayWhyNot()
{
    const FitsImage reference = picture(360, 320, unbent);
    StackAlignment a = tiles();
    a.placedPoints = std::vector<QPoint>{{101, 97}, {250, 90}, {180, 220}, {60, 250}, {5, 160}, {300, 250}};
    a.exclusionZones = {QRect(290, 240, 20, 20)};
    const AlignmentPoints points = alignmentPoints(reference, a);
    QCOMPARE(points.points.size(), a.placedPoints->size());
    for (size_t i = 0; i < points.points.size(); ++i) QCOMPARE(points.points[i].centre, a.placedPoints->at(i));
    QVERIFY(points.points[4].state == AlignmentPointState::OutsidePicture);
    QVERIFY(points.points[5].state == AlignmentPointState::InExclusionZone);
    QCOMPARE(points.used(), 4);
    const FitsImage stack = picture(360, 320, [](double x, double y) { return QPointF(x + 3, y + 1); }, {}, 6);
    const SessionAlignResult result = realignStackToReference(stack, reference, a);
    QCOMPARE(result.totalPoints, 6);
    QCOMPARE(result.inliers, 4);
    QVERIFY(std::abs(result.shiftX - 3) < 0.1 && std::abs(result.shiftY - 1) < 0.1);
    QCOMPARE(result.points.points[0].inStack, QPoint(98, 96));
}

void AlignmentTests::tooFewPlacedPointsKeepTheSavedAlignment()
{
    const FitsImage reference = picture(300, 280, unbent);
    FitsImage stack = picture(300, 280, [](double x, double y) { return QPointF(x + 6, y); }, {}, 7);
    stack.meta.shiftX = 12.5;
    StackAlignment a = tiles();
    a.placedPoints = std::vector<QPoint>{{100, 100}, {200, 180}};
    const SessionAlignResult result = realignStackToReference(stack, reference, a);
    QVERIFY(result.keptSavedAlignment);
    QVERIFY(result.aligned.pixels == stack.pixels);
    QCOMPARE(result.aligned.meta.shiftX, 12.5);
    a.placedPoints = std::vector<QPoint>{}; // Clear all is not Automatic.
    QVERIFY(realignStackToReference(stack, reference, a).keptSavedAlignment);
}

// Feature-138: with fewer than a quarter of its points a stack is not bent. It
// keeps the alignment it was saved with, stays in the video and is named.
void AlignmentTests::aStackThatFindsFewOfItsPointsIsKeptAsSaved()
{
    const std::array<std::pair<int, int>, 5> needed{{{0, 3}, {9, 3}, {12, 3}, {13, 4}, {946, 237}}};
    for (const auto& [usable, fewest] : needed) QCOMPARE(StackAlignment::pointsNeeded(usable), fewest);

    const FitsImage reference = picture(420, 320, unbent);
    // The stack lies 3 px beside the reference, and thick cloud leaves only its right side.
    const auto cloudedTo = [](int edge, unsigned seed) {
        FitsImage stack = picture(420, 320, [](double x, double y) { return QPointF(x + 3, y); },
            [edge](double x, double) { return x < edge ? 0.0 : 1.0; }, seed);
        for (int y = 0; y < stack.height; ++y)
            for (int x = 0; x < edge; ++x) stack.pixels[static_cast<size_t>(y) * stack.width + x] += 0.3f;
        stack.meta.qualityScore = 5;
        return stack;
    };
    const FitsImage most = cloudedTo(340, 8), half = cloudedTo(200, 9);
    const SessionAlignResult few = realignStackToReference(most, reference, tiles());
    const QString counts = QString("%1 of %2, needed %3").arg(few.inliers).arg(few.totalPoints).arg(few.pointsNeeded);
    QVERIFY2(few.keptSavedAlignment && few.inliers >= StackAlignment::kFewestPoints && few.inliers < few.pointsNeeded, qPrintable(counts));
    QVERIFY(few.aligned.pixels == most.pixels);
    const SessionAlignResult enough = realignStackToReference(half, reference, tiles());
    QVERIFY2(!enough.keptSavedAlignment && std::abs(enough.shiftX - 3) < 0.1,
        qPrintable(QString("%1 of %2, shift %3").arg(enough.inliers).arg(enough.totalPoints).arg(enough.shiftX)));

    // So does a stack turned too far for its squares to be found again.
    const FitsImage turned = picture(420, 320, [](double x, double y) {
        const double a = 25 * 3.14159265 / 180, u = x - 210, v = y - 160;
        return QPointF(210 + std::cos(a) * u - std::sin(a) * v, 160 + std::sin(a) * u + std::cos(a) * v);
    }, {}, 10);
    const SessionAlignResult lost = realignStackToReference(turned, reference, tiles());
    QVERIFY2(lost.keptSavedAlignment && lost.aligned.pixels == turned.pixels, qPrintable(QString("%1 of %2").arg(lost.inliers).arg(lost.totalPoints)));

    QTemporaryDir tmp;
    QVERIFY(QDir().mkpath(tmp.filePath("stacks")));
    QString error;
    const std::array<const FitsImage*, 3> stacks{&reference, &most, &half};
    for (size_t i = 0; i < stacks.size(); ++i)
        QVERIFY2(writeFitsFloat(tmp.filePath(QString("stacks/000%1_stack.fits").arg(i + 1)), *stacks[i], error), qPrintable(error));
    VideoToneSettings tone;
    tone.writeMp4 = tone.writeGif = false;
    tone.writeSer = true;
    RealignOptions options;
    options.alignment = tiles();
    options.referenceFileName = "0001_stack.fits";
    QString out;
    const std::map<QString, bool> keepAll{{"0001_stack.fits", true}, {"0002_stack.fits", true}, {"0003_stack.fits", true}};
    const auto result = resharpenTimelapseSession(tmp.path(), {}, {}, tone, false, out, {}, nullptr, keepAll, options);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.stacksUsed, 3);
    QCOMPARE(result.notAligned, QStringList{"0002_stack.fits"});
    QCOMPARE(loadProcessingRecord(out)->notAligned(), 1);
}

void AlignmentTests::editorAddsRemovesAndTakesBack()
{
    AlignmentPointEditor editor;
    const QSize size(300, 200);
    const std::vector<QPoint> automatic{{50, 50}, {90, 50}, {130, 50}};
    QString reason;
    QVERIFY(!editor.touched() && !editor.canUndo());
    // The first click turns the points shown into placed ones.
    QVERIFY(editor.click({92, 51}, 5, 40, size, automatic, reason));
    QCOMPARE(*editor.placed(), (std::vector<QPoint>{{50, 50}, {130, 50}}));
    QVERIFY(editor.click({201, 103}, 5, 40, size, *editor.placed(), reason));
    QCOMPARE(editor.placed()->back(), QPoint(201, 103));
    QVERIFY(!editor.click({5, 5}, 4, 40, size, *editor.placed(), reason)); // its square leaves the picture
    QVERIFY(!reason.isEmpty());
    QCOMPARE(editor.placed()->size(), size_t(3));
    editor.undo();
    QCOMPARE(editor.placed()->size(), size_t(2));
    editor.clearAllPoints();
    QVERIFY(editor.placed().has_value() && editor.placed()->empty());
    editor.undo();
    QCOMPARE(editor.placed()->size(), size_t(2));
    editor.addZone(QRect(10, 10, 80, 80));
    editor.addZone(QRect(30, 30, 20, 20));
    QVERIFY(editor.removeZoneAt({35, 35})); // the smaller one
    QCOMPARE(editor.zones(), std::vector<QRect>{QRect(10, 10, 80, 80)});
    QVERIFY(!editor.removeZoneAt({250, 150}));
    editor.backToAutomatic();
    QVERIFY(!editor.placed().has_value() && editor.zones().size() == 1);
    while (editor.canUndo()) editor.undo();
    QVERIFY(!editor.touched());
}

void AlignmentTests::choicesSurviveSavingAndLoading()
{
    QTemporaryDir tmp;
    ProcessingRecord record;
    record.software = "SeleneWatch test";
    record.alignment = tiles();
    record.alignment.exclusionZones = {QRect(1, 2, 30, 40), QRect(5, 6, 70, 80)};
    record.alignment.pointSpacing = 32;
    record.alignment.maxPoints = 500;
    record.alignment.rectangleSize = 48;
    record.alignment.placedPoints = std::vector<QPoint>{};
    record.referenceFile = "0043_stack.fits";
    record.chosenByHand = {{"0001_stack.fits", false}, {"0002_stack.fits", true}};
    record.stacks = {{"0001_stack.fits", false, QRect(0, 0, 50, 50), 10, 12, false},
        {"0002_stack.fits", true, QRect(4, 5, 200, 190), 2, 12, true}, {"0003_stack.fits", true, QRect(10, 0, 210, 180), 12, 12, false}};
    record.shake = {30, 0.44, 0.18};
    QString error;
    QVERIFY2(saveProcessingRecord(tmp.path(), record, error), qPrintable(error));
    const auto loaded = loadProcessingRecord(tmp.path());
    QVERIFY(loaded.has_value());
    QVERIFY(loaded->alignment == record.alignment); // Clear all stays different from Automatic
    QCOMPARE(loaded->referenceFile, record.referenceFile);
    QVERIFY(loaded->chosenByHand == record.chosenByHand);
    QCOMPARE(loaded->stacks.size(), size_t(3));
    QCOMPARE(loaded->notAligned(), 1);
    QCOMPARE(loaded->shake.places, 30);
    QCOMPARE(loaded->commonArea({"0002_stack.fits", "0003_stack.fits"}), QRect(4, 5, 200, 190).intersected(QRect(10, 0, 210, 180)));
    QVERIFY(loaded->commonArea({"0002_stack.fits", "unknown.fits"}).isEmpty());
    record.alignment.placedPoints = std::vector<QPoint>{{7, 8}, {90, 100}};
    QVERIFY(saveProcessingRecord(tmp.path(), record, error));
    QVERIFY(loadProcessingRecord(tmp.path())->alignment == record.alignment);
    QTemporaryDir empty;
    QVERIFY(!loadProcessingRecord(empty.path()).has_value());
}

void AlignmentTests::shakeIsMeasuredWithoutSlowDrift()
{
    // Places drift slowly by 3 px and jump by about 0.5 px from stack to stack.
    std::mt19937 random(5);
    std::normal_distribution<double> jumps(0.0, 0.5);
    std::vector<std::vector<ShakeSample>> stacks;
    for (int i = 0; i < 40; ++i)
    {
        std::vector<ShakeSample> samples;
        for (int p = 0; p < 6; ++p)
        {
            const double drift = 3.0 * i / 40, jump = jumps(random);
            samples.push_back({QPoint(100 * p, 50), QPointF(drift + jump, 0), QPointF(drift + jump / 5, 0)});
        }
        stacks.push_back(samples);
    }
    const ShakeMeasurement all = measureShake(stacks);
    QVERIFY(all.known() && all.places == 6);
    QVERIFY2(std::abs(all.before / all.after - 5) < 1 && all.before > 0.3 && all.before < 0.7,
        qPrintable(QString("%1 %2").arg(all.before).arg(all.after)));
    QCOMPARE(measureShake(stacks, QRect(0, 0, 150, 100)).places, 2);
    QVERIFY(!measureShake(stacks, QRect(0, 0, 150, 100)).known());
    QVERIFY(!measureShake({}).known());
}

void AlignmentTests::validAreaSurvivesFitsAndHidesAWideBlackBorder()
{
    // A stack shifted so far that more than a third of it is black.
    FitsImage stack = picture(300, 200, unbent);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 120; ++x) stack.pixels[static_cast<size_t>(y) * 300 + x] = 0.0f;
    stack.meta.shiftX = 120;
    const QRect byGeometry = fitsValidOverlapRect(stack);
    QVERIFY2(byGeometry.left() >= 120 && byGeometry.width() > 160, qPrintable(QString("%1 %2").arg(byGeometry.left()).arg(byGeometry.width())));
    stack.meta.validArea = QRect(130, 4, 160, 190);
    QTemporaryDir tmp;
    QString error;
    const QString path = tmp.filePath("stack.fits");
    QVERIFY2(writeFitsFloat(path, stack, error), qPrintable(error));
    FitsImage back;
    QVERIFY2(readFitsFloat(path, back, error), qPrintable(error));
    QVERIFY(back.meta.validArea.has_value());
    QCOMPARE(*back.meta.validArea, QRect(130, 4, 160, 190));
    QCOMPARE(fitsValidOverlapRect(back), QRect(130, 4, 160, 190));
}

void AlignmentTests::rebuiltVideoKeepsHandMadeChoicesAndHasNoBlackEdge()
{
    QTemporaryDir tmp;
    const QString session = tmp.filePath("session");
    QVERIFY(QDir().mkpath(session + "/stacks"));
    QString error;
    const std::array<double, 3> moved{0, 1.5, 32}; // px; the third would cost a wide edge
    for (size_t i = 0; i < moved.size(); ++i)
    {
        FitsImage stack = picture(256, 256, [&](double x, double y) { return QPointF(x + moved[i], y); }, {}, static_cast<unsigned>(10 + i));
        stack.meta.qualityScore = 10 - static_cast<double>(i);
        QVERIFY2(writeFitsFloat(QString("%1/stacks/000%2_stack.fits").arg(session).arg(i + 1), stack, error), qPrintable(error));
    }
    VideoToneSettings tone;
    tone.writeMp4 = false;
    tone.writeGif = false;
    tone.writeSer = true;
    tone.cropToOverlap = true;
    RealignOptions options;
    options.alignment = tiles();
    options.referenceFileName = "0001_stack.fits";
    const std::map<QString, bool> dropThird{{"0003_stack.fits", false}};

    // The smallest edge pixel of every frame of the exported SER.
    const auto check = [](const QString& folder, int frames, int narrowest, int widest) {
        SerReader reader;
        std::string readError;
        QVERIFY2(reader.open((folder + "/timelapse.ser").toStdWString(), 25.0, readError), readError.c_str());
        QCOMPARE(reader.frameCount(), frames);
        for (int i = 0; i < frames; ++i)
        {
            Frame frame;
            frame.data.resize(reader.frameBytes());
            QVERIFY2(reader.readFrame(i, frame, readError), readError.c_str());
            QVERIFY2(frame.width >= narrowest && frame.width <= widest, qPrintable(QString::number(frame.width)));
            // Ground is dark in a few places of an edge; a black border is dark along all of it.
            const auto* row = reinterpret_cast<const uint16_t*>(frame.data.data());
            int left = 0, right = 0;
            for (int y = 0; y < frame.height; ++y)
            {
                left += row[y * frame.width] < 200;
                right += row[(y + 1) * frame.width - 1] < 200;
            }
            QVERIFY2(left < frame.height / 10 && right < frame.height / 10, qPrintable(QString("%1 %2").arg(left).arg(right)));
        }
    };
    QString processed;
    const auto first = resharpenTimelapseSession(session, {}, {}, tone, false, processed, {}, nullptr, dropThird, options);
    QVERIFY2(first.ok, qPrintable(first.error));
    QCOMPARE(first.stacksUsed, 2);
    check(processed, 2, 244, 256);
    const auto record = loadProcessingRecord(processed);
    QVERIFY(record.has_value());
    QVERIFY(record->chosenByHand == dropThird);
    QCOMPARE(record->stacks.size(), size_t(3));
    QVERIFY(QFileInfo(session + "/stacks").dir().exists());

    // Rebuilt with the third stack: the picture is narrower and still clean.
    QString rebuilt;
    const auto again = resharpenTimelapseSession(processed, processed + "/sharpened", {}, tone, true, rebuilt, {}, nullptr,
        {{"0003_stack.fits", true}}, {});
    QVERIFY2(again.ok, qPrintable(again.error));
    QCOMPARE(again.stacksUsed, 3);
    check(rebuilt, 3, 205, 224);
}

void AlignmentTests::stacksWithNothingInCommonAreReported()
{
    QTemporaryDir tmp;
    QVERIFY(QDir().mkpath(tmp.filePath("stacks")));
    QString error;
    for (int i = 0; i < 2; ++i)
    {
        FitsImage stack = picture(200, 160, unbent, {}, static_cast<unsigned>(20 + i));
        stack.meta.validArea = i == 0 ? QRect(0, 0, 90, 160) : QRect(110, 0, 90, 160);
        QVERIFY(writeFitsFloat(tmp.filePath(QString("stacks/000%1_stack.fits").arg(i + 1)), stack, error));
    }
    VideoToneSettings tone;
    tone.writeMp4 = tone.writeGif = false;
    tone.writeSer = true;
    tone.cropToOverlap = true;
    QString out;
    const auto result = resharpenTimelapseSession(tmp.path(), {}, {}, tone, false, out);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains("common", Qt::CaseInsensitive), qPrintable(result.error));
}

// Set SELENEWATCH_ALIGN_SESSION to a copy of a Moon session (output goes into
// it), and optionally SELENEWATCH_ALIGN_REFERENCE to a file name in stacks/ and
// SELENEWATCH_ALIGN_CROP to x,y,width,height.
void AlignmentTests::tilesInABurstStraightenEveryFrame()
{
    // Every frame is moved as a whole and bent by the air in its own way; over
    // the burst the bending averages out, as it does through a telescope.
    std::vector<RawBurstFrame> bent, still;
    for (int i = 0; i < 12; ++i)
    {
        const double phase = 6.283185 * i / 12;
        bent.push_back(burstFrame(picture(420, 360, [phase](double x, double y) {
            return QPointF(x + 3 * std::sin(phase) + 1.6 * std::sin(x / 45.0 + phase) * std::cos(y / 52.0),
                y - 2 * std::cos(phase) + 1.6 * std::cos(x / 50.0 - y / 60.0 + phase));
        }, {}, static_cast<unsigned>(10 + i)), i));
        still.push_back(burstFrame(picture(420, 360, unbent, {}, static_cast<unsigned>(50 + i)), i));
    }
    const FitsImage truth = picture(420, 360, unbent);
    // Contrast against the true picture: 1 when no detail was lost. A stack lies
    // where its sharpest frame lay, so it is first shifted onto the true picture.
    const auto detail = [&](const FitsImage& stacked) {
        const FitsImage stack = realignStackToReference(stacked, truth, boxOverAll(truth)).aligned;
        const cv::Rect inner(40, 40, 340, 280);
        const auto fine = [&](const FitsImage& image) {
            cv::Mat smooth;
            const cv::Mat all = fitsToMat(image);
            cv::GaussianBlur(all, smooth, {}, 2.0);
            return cv::Mat((all - smooth)(inner)).clone();
        };
        const cv::Mat a = fine(stack), b = fine(truth);
        return a.dot(b) / b.dot(b);
    };
    const BurstStackResult single = stackBurst(bent), tiled = stackBurst(bent, {.tiles = true});
    QVERIFY(single.ok && !single.tilesUsed && single.alignmentName() == "single shift");
    QVERIFY2(tiled.ok && tiled.tilesUsed, qPrintable(tiled.tilesNotUsed));
    qInfo("fine detail kept: single shift %.3f, tiles %.3f, points %d used %.0f%%", detail(single.stack), detail(tiled.stack),
        tiled.tilePoints, 100 * tiled.tileUsedShare);
    QVERIFY(detail(tiled.stack) > 0.93 && detail(tiled.stack) > detail(single.stack) + 0.05);
    QCOMPARE(tiled.singleShiftFrames, 0);
    // Frames moved by up to 3 px and bent by up to 1.6 px more, with 4 px for the
    // interpolation: the usable area loses that and not much more, on any side.
    const QRect r = tiled.validOverlap;
    for (const int lost : {r.left(), r.top(), 419 - r.right(), 359 - r.bottom()})
        QVERIFY2(lost >= 5 && lost <= 12, qPrintable(QString("%1,%2 %3 x %4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));

    // Frames that were never bent lose nothing and move nowhere.
    const BurstStackResult stillTiled = stackBurst(still, {.tiles = true});
    QVERIFY(stillTiled.tilesUsed);
    const double moved = movementLeft(stillTiled.stack, truth);
    QVERIFY2(moved <= 0.05, qPrintable(QString::number(moved)));
}

void AlignmentTests::aBirdDoesNotBendTheGround_data()
{
    QTest::addColumn<int>("frames");
    QTest::newRow("5 frames, too few for clipping") << 5;
    QTest::newRow("6 frames") << 6;
    QTest::newRow("113 frames") << 113;
}

void AlignmentTests::aBirdDoesNotBendTheGround()
{
    QFETCH(int, frames);
    // A dark bird crosses still ground and is in every frame, so also in the
    // frames that make the reference.
    std::vector<cv::Mat> pictures;
    TrimmedMean reference;
    // The sharpest quarter, at least four, is spread over the burst.
    const int inReference = std::max(4, frames / 4);
    const auto birdAt = [frames](int i) { return QPointF(60 + 280.0 * i / (frames - 1), 110 + 60.0 * i / (frames - 1)); };
    for (int i = 0; i < frames; ++i)
    {
        const QPointF bird = birdAt(i);
        const FitsImage image = picture(400, 300, unbent, [bird](double x, double y) {
            const bool body = std::pow((x - bird.x()) / 22, 2) + std::pow((y - bird.y()) / 6, 2) < 1;
            const bool wing = std::pow((x - bird.x()) / 6, 2) + std::pow((y - bird.y()) / 20, 2) < 1;
            return body || wing ? 0.15 : 1.0;
        }, static_cast<unsigned>(100 + i));
        pictures.push_back(fitsToMat(image).clone());
        if (i * inReference / frames != (i - 1) * inReference / frames || i == 0) reference.add(pictures.back());
    }
    BurstTiles burst(reference.mean());
    for (const cv::Mat& p : pictures) burst.measure(p, {});
    QVERIFY(burst.finish());
    double worst = 0;
    for (int i = 0; i < frames; ++i)
    {
        cv::Mat map;
        burst.frameMap(static_cast<size_t>(i), map);
        for (int y = 40; y < 260; y += 4)
            for (int x = 40; x < 360; x += 4)
            {
                const cv::Point2f to = map.at<cv::Point2f>(y, x);
                worst = std::max(worst, static_cast<double>(std::hypot(to.x - static_cast<float>(x), to.y - static_cast<float>(y))));
            }
    }
    qInfo("%d frames: ground moved by at most %.3f px, points used %.0f%%, frames with one shift %d", frames, worst,
        100 * burst.usedShare(), burst.singleShiftFrames());
    QVERIFY2(worst <= 0.1, qPrintable(QString::number(worst)));
}

void AlignmentTests::aBurstWithoutTimeKeepsItsSingleShifts()
{
    std::vector<RawBurstFrame> burst;
    for (int i = 0; i < 8; ++i)
        burst.push_back(burstFrame(picture(240, 200, [i](double x, double y) { return QPointF(x + 0.7 * i, y - 0.4 * i); },
            {}, static_cast<unsigned>(i + 1)), i));
    int asked = 0;
    const BurstStackResult late = stackBurst(burst, {.tiles = true, .timeForTiles = [&asked](double) { return ++asked < 4; }});
    QVERIFY(late.ok && !late.tilesUsed);
    QCOMPARE(late.tilesNotUsed, QString("not enough time before the next burst"));
    QVERIFY(late.logFields().contains("tiles_not_used=\"not enough time before the next burst\""));
    // The same stack as without tiles, with no frame left out.
    const BurstStackResult single = stackBurst(burst);
    QVERIFY(late.stack.pixels == single.stack.pixels);
    QCOMPARE(late.validOverlap, single.validOverlap);
}

void AlignmentTests::aRealSessionIfGiven()
{
    const QString session = qEnvironmentVariable("SELENEWATCH_ALIGN_SESSION");
    if (session.isEmpty()) QSKIP("SELENEWATCH_ALIGN_SESSION is not set");
    VideoToneSettings tone;
    tone.writeMp4 = false;
    tone.writeGif = false;
    tone.writeSer = true;
    tone.cropToOverlap = true;
    const QStringList crop = qEnvironmentVariable("SELENEWATCH_ALIGN_CROP").split(',');
    if (crop.size() == 4)
    {
        const QRect region(crop[0].toInt(), crop[1].toInt(), crop[2].toInt(), crop[3].toInt());
        tone.exportCrop = TimelapseExportCrop{region, region.size()};
    }
    RealignOptions options;
    options.alignment = tiles();
    options.referenceFileName = qEnvironmentVariable("SELENEWATCH_ALIGN_REFERENCE");
    QString folder;
    QElapsedTimer timer;
    timer.start();
    const auto result = resharpenTimelapseSession(session, {}, {}, tone, false, folder, {}, nullptr, {}, options);
    QVERIFY2(result.ok, qPrintable(result.error));
    qInfo("%d stacks in %.1f s; shake %.3f to %.3f px at %d places; crop %.3f to %.3f px at %d places; not aligned: %s",
        result.stacksUsed, timer.elapsed() / 1000.0, result.shake.before, result.shake.after, result.shake.places,
        result.cropShake.before, result.cropShake.after, result.cropShake.places, qPrintable(result.notAligned.join(' ')));
    const auto record = loadProcessingRecord(folder);
    QVERIFY(record.has_value());
    int fewest = 1 << 30;
    for (const ProcessedStack& stack : record->stacks)
        if (stack.points > 0) fewest = std::min(fewest, stack.pointsUsed);
    qInfo("fewest points used in a stack: %d of %d", fewest, record->stacks.back().points);
}

QTEST_GUILESS_MAIN(AlignmentTests)
#include "alignment_tests.moc"
