#include "display/local_lunar_solver.h"
#include "recording/metadata_text.h"
#include "recording/moon_report.h"
#include "recording/nightly_report.h"
#include "timelapse/fits_io.h"
#include "timelapse/moon_size.h"
#include "timelapse/video_exporter.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTextStream>
#include <QtGui/QImage>
#include <QtTest/QTest>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/imgproc.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <cmath>

using namespace std::chrono;

namespace {

// The Royal Observatory, Greenwich.
constexpr double kLatitude = 51.4779, kLongitude = 0.0, kHeight = 46;

QString readText(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool writeText(const QString& path, const QString& text)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) == text.toUtf8().size();
}

// A setting Moon in ten drawn stacks, as the NASA maps show it at each time. Its
// size and its flatness are the calculated ones, changed by a known amount, so
// that a measurement which only repeats the calculation fails.
struct DrawnNight
{
    static constexpr int kStacks = 10;
    static constexpr double kRadius = 430; // px, of the first disk's width
    static constexpr double kTurn = 25;    // degrees, of the camera
    static constexpr double kExtraShrink = 0.5;      // %, over the whole night
    static constexpr double kFlatterBy = 1.6;        // times the calculated flattening
    static constexpr sys_time<seconds> kStart = sys_days{2026y / December / 16} + 19h;
    static constexpr minutes kStep{16};

    QTemporaryDir folder;
    QString session;
    double level{0};  // true change from the first to the last, %
    double upDown{0};

    static system_clock::time_point timeOf(int i) { return kStart + i * kStep; }

    bool draw(const QString& siteLines, bool dated = true, const char* preset = "moon")
    {
        session = folder.filePath("20261216-190000-000");
        if (!QDir().mkpath(session + "/stacks")) return false;
        LocalLunarSolver solver;
        const double firstSize = moonMoment(timeOf(0), kLatitude, kLongitude, kHeight).diameterArcsec;
        std::vector<MoonSizePercent> size;
        for (int i = 0; i < kStacks; ++i)
        {
            const auto moment = moonMoment(timeOf(i), kLatitude, kLongitude, kHeight);
            const auto seen = topocentricMoon(geocentricMoon(timeOf(i)), kLatitude, kLongitude, kHeight);
            const double width = moment.diameterArcsec / firstSize * (1 - kExtraShrink / 100 * i / (kStacks - 1));
            const double flat = kFlatterBy * *moment.flatteningArcsec / moment.diameterArcsec;
            size.push_back({100 * width, 100 * width * (1 - flat)});
            const QImage moon = QImage::fromData(QByteArray::fromBase64(solver.renderSyntheticMoonJpeg(
                computeLunarEphemeris(timeOf(i), kLatitude, kLongitude), kRadius * width, 960, 960, true, kTurn))).convertToFormat(QImage::Format_Grayscale8);
            if (moon.isNull()) return false;
            // North is turned by kTurn against the clock, and so is east from north.
            const double a = (kTurn + seen.zenithAngleDeg - seen.northAngleDeg) * 3.14159265358979 / 180;
            const cv::Point2d up(-std::sin(a), -std::cos(a)), middle(480, 480);
            // Squeezed along that line, and moved a little, as a mount leaves it.
            const cv::Matx22d s(1 - flat * up.x * up.x, -flat * up.x * up.y, -flat * up.x * up.y, 1 - flat * up.y * up.y);
            const cv::Point2d to = middle + cv::Point2d(1.7 * i - 6, 3 - 0.9 * i);
            const cv::Matx23d map(s(0, 0), s(0, 1), to.x - s(0, 0) * middle.x - s(0, 1) * middle.y,
                s(1, 0), s(1, 1), to.y - s(1, 0) * middle.x - s(1, 1) * middle.y);
            cv::Mat out;
            cv::warpAffine(cv::Mat(960, 960, CV_8U, const_cast<uchar*>(moon.constBits()), moon.bytesPerLine()), out, map, {960, 960}, cv::INTER_CUBIC);

            FitsImage stack;
            stack.width = stack.height = 960;
            stack.pixels.resize(960 * 960);
            for (int y = 0; y < 960; ++y)
                for (int x = 0; x < 960; ++x) stack.pixels[size_t(y) * 960 + x] = 0.02f + 0.7f * out.at<uchar>(y, x) / 255.f;
            if (dated)
            {
                stack.meta.dateObs = timeOf(i) - 5s;
                stack.meta.dateAvg = timeOf(i);
                stack.meta.dateEnd = timeOf(i) + 5s;
            }
            else stack.meta.sourceRelativeSeconds = 60.0 * i;
            stack.meta.targetPreset = preset;
            stack.meta.camera = "Test camera";
            stack.meta.framesCaptured = 400;
            stack.meta.framesKept = 100;
            stack.meta.qualityScore = 0.01 + 0.0001 * i;
            QString error;
            if (!writeFitsFloat(session + QString("/stacks/%1.fits").arg(i + 1, 4, 10, QChar('0')), stack, error)) return false;
        }
        level = size.back().level - size.front().level;
        upDown = size.back().upDown - size.front().upDown;
        return writeText(session + "/timelapse.txt", "software: test\npreset: " + QString(preset) + "\ninterval_seconds: 960\ncapture_window_seconds: 10\n" + siteLines);
    }

    static QString siteLines(double focalLength)
    {
        return QString("observer: Somebody\nsite: Somewhere\nsite_latitude_deg: %1\nsite_longitude_deg: %2\nsite_height_m: 46\nfocal_length_mm: %3\npixel_size_um: 3.75\n")
            .arg(kLatitude).arg(kLongitude).arg(focalLength);
    }

    [[nodiscard]] std::vector<QString> stacks() const
    {
        std::vector<QString> out;
        for (const QString& f : QDir(session + "/stacks").entryList({"*.fits"}, QDir::Files, QDir::Name)) out.push_back(session + "/stacks/" + f);
        return out;
    }
};

ObservingSite greenwich()
{
    ObservingSite site;
    site.latitudeDeg = kLatitude;
    site.longitudeDeg = kLongitude;
    site.heightM = kHeight;
    return site;
}

} // namespace

// Feature-99: the reports on the Moon's distance and size.
class MoonReportTest final : public QObject
{
    Q_OBJECT
private slots:
    void theSizeIsMeasuredInThePictures();
    void aProcessedTimelapseGetsAReport();
    void aPictureHasTheTimeOfItsOwnStack();
    void withoutSiteTimeOrMoonThereAreNoNumbers();
    void theNightlyReportTellsOfTheMoon();
};

void MoonReportTest::theSizeIsMeasuredInThePictures()
{
    DrawnNight night;
    QVERIFY(night.draw({}));
    const MoonSizeMeasurement size = measureMoonSize(night.stacks(), greenwich());
    QVERIFY2(size.measured(), qPrintable(size.notMeasured));
    QCOMPARE(size.samples.size(), size_t(DrawnNight::kStacks - 1)); // all but the reference
    const QByteArray facts = QString("width %1 ± %2 (drawn %3, calculated %4), height %5 ± %6 (drawn %7, calculated %8), scale %9")
        .arg(size.measuredChange.level).arg(size.changeError.level).arg(night.level).arg(size.calculatedChange.level)
        .arg(size.measuredChange.upDown).arg(size.changeError.upDown).arg(night.upDown).arg(size.calculatedChange.upDown).arg(size.arcsecPerPixel).toUtf8();
    qInfo("%s", facts.constData());
    // The pictures decide, not the calculation, which is half a percent away.
    QVERIFY2(std::abs(size.measuredChange.level - night.level) < 0.08, facts);
    QVERIFY2(std::abs(size.measuredChange.upDown - night.upDown) < 0.08, facts);
    QVERIFY2(std::abs(size.measuredChange.level - size.calculatedChange.level) > 0.4, facts);
    // The scale from the maps: the first disk was drawn 860 px wide.
    const double drawn = moonMoment(DrawnNight::timeOf(0), kLatitude, kLongitude, kHeight).diameterArcsec / (2 * DrawnNight::kRadius);
    QVERIFY2(std::abs(size.arcsecPerPixel / drawn - 1) < 0.015, facts);

    QVERIFY(!measureMoonSize(night.stacks(), ObservingSite{}).measured());
    const std::vector<QString> all = night.stacks();
    QVERIFY(!measureMoonSize({all[0], all[1]}, greenwich()).measured());
}

void MoonReportTest::aProcessedTimelapseGetsAReport()
{
    DrawnNight night;
    // A focal length that does not fit the pictures.
    QVERIFY(night.draw(DrawnNight::siteLines(600)));
    const QString stack = night.stacks().front();
    const QString before = readText(stack);
    VideoToneSettings tone;
    tone.writeMp4 = false;
    // The report describes the video. Without one there is none.
    QString processed;
    const auto withoutVideo = resharpenTimelapseSession(night.session, {}, {}, tone, false, processed);
    QVERIFY(withoutVideo.ok && withoutVideo.reportPath.isEmpty() && withoutVideo.reportProblem.isEmpty());
    QVERIFY(QFileInfo::exists(processed) && !QFileInfo::exists(processed + "/report.html"));
    tone.writeSer = true;
    QString folder;
    const auto done = resharpenTimelapseSession(night.session, {}, sharpeningForPreset(SharpeningPreset::Mild), tone, false, folder);
    QVERIFY2(done.ok, qPrintable(done.error));
    QCOMPARE(done.reportProblem, QString());
    QCOMPARE(QFileInfo(done.reportPath), QFileInfo(folder + "/report.html"));
    const QString html = readText(done.reportPath);
    QVERIFY(html.contains("16 December 2026") && html.contains("Distance from the site"));
    QVERIFY(html.contains(">Calculated<") && html.contains(">Measured<"));
    QVERIFY(html.contains("which does not fit the pictures"));
    QCOMPARE(html.count("data:image/jpeg;base64,"), 2);
    QVERIFY(html.contains("data-view='blink'"));
    // The page stands alone and tells nobody where it was made or by whom.
    for (const QString& secret : {QDir::toNativeSeparators(night.folder.path()), night.folder.path(), QString("Somebody"), QString("Somewhere"),
             QString::number(kLatitude), QString("http")})
        QVERIFY2(!html.contains(secret), qPrintable(secret));
    QCOMPARE(readText(stack), before);
    QVERIFY(!QFileInfo::exists(night.session + "/report.html"));

    // Tiles bend every stack onto the reference and take the change out, so a run
    // on the processed folder still measures the stacks of the capture.
    RealignOptions tiles;
    tiles.alignment.mode = StackRealignMode::Tiles;
    tiles.saveAlignedStacks = true;
    QString aligned, again;
    QVERIFY(resharpenTimelapseSession(night.session, {}, {}, tone, false, aligned, {}, nullptr, {}, tiles).ok);
    const auto second = resharpenTimelapseSession(aligned, {}, {}, tone, false, again);
    QVERIFY2(second.ok, qPrintable(second.error));
    const auto measuredRow = [](const QString& page) { return page.section("<tr><th>Width (level)", 1).section("</tr>", 0, 0); };
    QVERIFY(!measuredRow(html).isEmpty());
    QCOMPARE(measuredRow(readText(second.reportPath)), measuredRow(html));
}

// Cloud over the last stack: the report shows the last one that could be
// measured, and that picture has its own time.
void MoonReportTest::aPictureHasTheTimeOfItsOwnStack()
{
    DrawnNight night;
    QVERIFY(night.draw(DrawnNight::siteLines(600)));
    const auto times = [&]() -> QStringList {
        VideoToneSettings tone;
        tone.writeMp4 = false;
        tone.writeSer = true;
        QString folder;
        const auto done = resharpenTimelapseSession(night.session, {}, {}, tone, false, folder);
        QStringList out;
        for (const QString& part : readText(done.reportPath).split("<figcaption>").mid(1)) out << part.section("</figcaption>", 0, 0);
        return out;
    };
    const auto caption = [](const char* name, int stack) {
        return name + QString::fromUtf8(" · ") + utcDateTime(DrawnNight::timeOf(stack)).toString("HH:mm:ss") + " UTC";
    };
    QCOMPARE(times(), QStringList({caption("First", 0), caption("Last", DrawnNight::kStacks - 1)}));

    const QString last = night.stacks().back();
    FitsImage cloud;
    QString error;
    QVERIFY(readFitsFloat(last, cloud, error));
    for (size_t i = 0; i < cloud.pixels.size(); ++i) cloud.pixels[i] = 0.2f + 0.001f * static_cast<float>(i * 7919 % 13);
    QVERIFY(QFile::remove(last) && writeFitsFloat(last, cloud, error));
    QCOMPARE(times(), QStringList({caption("First", 0), caption("Last", DrawnNight::kStacks - 2)}));
}

void MoonReportTest::withoutSiteTimeOrMoonThereAreNoNumbers()
{
    VideoToneSettings tone;
    tone.writeMp4 = false;
    tone.writeSer = true;
    const auto report = [&](DrawnNight& night) {
        QString folder;
        const auto done = resharpenTimelapseSession(night.session, {}, {}, tone, false, folder);
        return done.ok && done.reportProblem.isEmpty() ? readText(done.reportPath) : QString("failed: " + done.error + done.reportProblem);
    };
    DrawnNight noSite;
    QVERIFY(noSite.draw("site_latitude_deg: not entered\nsite_longitude_deg: not entered\n"));
    const QString placeless = report(noSite);
    QVERIFY2(placeless.contains("Not calculated: the latitude and longitude") && placeless.contains("First and last picture"), qPrintable(placeless.left(300)));
    QVERIFY(!placeless.contains("Distance from the site"));

    DrawnNight undated;
    QVERIFY(undated.draw(DrawnNight::siteLines(600), false));
    const QString timeless = report(undated);
    QVERIFY2(timeless.contains("no capture time") && !timeless.contains("Distance from the site") && !timeless.contains("1970"), qPrintable(timeless.left(300)));

    DrawnNight saturn;
    QVERIFY(saturn.draw(DrawnNight::siteLines(600), true, "planet"));
    QCOMPARE(report(saturn), QString());
}

void MoonReportTest::theNightlyReportTellsOfTheMoon()
{
    QTemporaryDir dir;
    int count = 0;
    const auto report = [&](const QString& site, const QString& stop, const QString& target = "moon", const QString& playback = {}) {
        const QString watch = dir.filePath(QString("events/%1/session-%2").arg(target).arg(++count));
        QDir().mkpath(watch);
        writeText(watch + "/candidates.txt", "2024-02-25T20:00:00.000Z session_start camera=\"Test\" " + site
            + " height_m=46 image_scale_arcsec_per_pixel=1.000" + playback + "\n");
        writeText(watch + "/session.txt", "2024-02-25T20:00:00.000Z monitoring_start target=" + target + " watch=moon_shadows\n" + stop
            + " monitoring_stop seconds=100 reason=user\n");
        QString error;
        return readText(writeNightlyReport(watch, error));
    };
    const QString atGreenwich = "latitude_deg=51.47790 longitude_deg=0.00000";
    const QString later = "2024-02-25T23:30:00.000Z";

    // The distances are those of JPL Horizons, 404,978 and 402,313 km, within 15 km.
    const QString html = report(atGreenwich, later);
    QVERIFY(html.contains("The Moon during this watch") && html.contains("href='#moon'"));
    const QString row = html.section("Distance from the site", 1).section("</tr>", 0, 0);
    const QStringList cells = row.split("<td>");
    QCOMPARE(cells.size(), 4);
    const auto km = [&](int i) { return cells[i].section(" km", 0, 0).remove(',').replace(QChar(0x2212), '-').toDouble(); };
    QVERIFY2(std::abs(km(1) - 404978) < 15 && std::abs(km(2) - 402313) < 15 && std::abs(km(3) + 2665) < 3, qPrintable(row));
    QVERIFY(html.contains("km towards the Moon") && html.contains("larger") && html.contains("less flat"));
    QVERIFY(html.contains("Width in pixels"));

    // Too short for a change; no place; the Moon not up; another target.
    const QString brief = report(atGreenwich, "2024-02-25T20:06:00.000Z");
    QVERIFY(brief.contains("too short for a change") && !brief.contains(">Change<"));
    const QString placeless = report("latitude_deg=not entered longitude_deg=not entered aperture_mm=not entered "
        "focal_length_mm=not entered pixel_size_um=not entered", later);
    QVERIFY(placeless.contains("Camera &amp; optics") && !placeless.contains(">not mm") && !placeless.contains("f=not") && !placeless.contains("not µm"));
    QVERIFY(placeless.contains("Not calculated: the latitude and longitude") && !placeless.contains("Distance from the site"));
    const QString south = report("latitude_deg=-31.27330 longitude_deg=149.06610", later);
    QVERIFY(south.contains("Distance from the site")); // it set during the watch
    const QString below = report("latitude_deg=-0.20000 longitude_deg=-78.50000", later);
    QVERIFY(below.contains("the Moon was below the horizon") && !below.contains("Distance from the site"));
    QVERIFY(!report(atGreenwich, later, "sky").contains("The Moon during this watch"));
    // The clock on the wall says nothing about a recording without its own time.
    QVERIFY(report(atGreenwich, later, "moon", " playback=\"as fast as possible\"").contains("Not calculated: the recording has no capture time"));
}

QTEST_MAIN(MoonReportTest)
#include "moon_report_tests.moc"
