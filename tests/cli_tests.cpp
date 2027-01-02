#include "drawn_meteor.h"

#include "cli/cli_options.h"
#include "cli/cli_report.h"
#include "cli/cli_runner.h"

#include "detection/target_defaults.h"
#include "recording/event_writer.h"
#include "recording/ser_writer.h"
#include "settings/detection_profiles.h"
#include "settings/watch_settings.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPoint>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <QtTest/QtTest>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

// Feature-86: every link to another page or file opens in a new tab.
bool everyCliReportLinkOpensInNewTab(const QString& html, QString* problem = nullptr)
{
    static const QRegularExpression tag(QStringLiteral("<a\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression href(QStringLiteral("\\bhref\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"));
    static const QRegularExpression target(QStringLiteral("\\btarget\\s*=\\s*[\"']_blank[\"']"));
    static const QRegularExpression rel(QStringLiteral("\\brel\\s*=\\s*[\"']noopener[\"']"));
    for (auto it = tag.globalMatch(html); it.hasNext();)
    {
        const QString text = it.next().captured(0);
        const auto match = href.match(text);
        if (!match.hasMatch()) continue;
        const QString value = match.captured(2).isEmpty() ? match.captured(3) : match.captured(2);
        if (value.startsWith('#')) continue;
        if (!target.match(text).hasMatch() || !rel.match(text).hasMatch())
        {
            if (problem) *problem = text;
            return false;
        }
    }
    return true;
}

// Deterministic small noise pattern (+/- 1..2 ADU) so per-pixel noise stays
// realistic without depending on random state.
uint8_t backgroundSample(int x, int y, int frameIndex, int baseLevel)
{
    const uint32_t h = static_cast<uint32_t>(x * 73856093u ^ y * 19349663u ^ frameIndex * 83492791u);
    const int jitter = static_cast<int>(h % 5u) - 2;
    return static_cast<uint8_t>(std::clamp(baseLevel + jitter, 0, 255));
}

struct SyntheticPatch
{
    int startFrame{0};
    int endFrame{0}; // inclusive
    int x{0};
    int y{0};
    int size{5};
    int delta{150}; // positive = flash, negative = dark crossing
};

bool writeSyntheticSer(const QString& path, int width, int height, int frameCount, double fps,
    int baseLevel, const std::vector<SyntheticPatch>& patches, QString& error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        error = file.errorString();
        return false;
    }

    Frame frame;
    frame.width = width;
    frame.height = height;
    frame.format = PixelFormat::Mono8;
    frame.significantBits = 8;
    frame.data.resize(static_cast<size_t>(width) * height);

    SerWriter writer(file);
    if (!writer.start(frame, "TestCam", error, true))
        return false;

    const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1796200000});
    const auto dt = std::chrono::duration_cast<std::chrono::system_clock::duration>(
        std::chrono::duration<double>(1.0 / fps));

    for (int f = 0; f < frameCount; ++f)
    {
        frame.frameIndex = static_cast<uint64_t>(f);
        frame.timestamp = t0 + dt * f;
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                int v = backgroundSample(x, y, f, baseLevel);
                for (const SyntheticPatch& p : patches)
                {
                    if (f >= p.startFrame && f <= p.endFrame
                        && x >= p.x && x < p.x + p.size && y >= p.y && y < p.y + p.size)
                    {
                        v = std::clamp(v + p.delta, 0, 255);
                    }
                }
                frame.data[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(v);
            }
        }
        if (!writer.append(frame, error))
            return false;
    }
    return writer.finish(error);
}

void appendLe32(QByteArray& out, uint32_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
    out.append(static_cast<char>((v >> 16) & 0xFF));
    out.append(static_cast<char>((v >> 24) & 0xFF));
}

void appendLe16(QByteArray& out, uint16_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
}

void patchLe32(QByteArray& out, qsizetype offset, uint32_t v)
{
    out[offset + 0] = static_cast<char>(v & 0xFF);
    out[offset + 1] = static_cast<char>((v >> 8) & 0xFF);
    out[offset + 2] = static_cast<char>((v >> 16) & 0xFF);
    out[offset + 3] = static_cast<char>((v >> 24) & 0xFF);
}

// Writes a minimal standards-compliant uncompressed Y800 AVI 1.0 with idx1.
bool writeSyntheticY800Avi(const QString& path, int width, int height, int frameCount, int fps,
    int baseLevel, const std::vector<SyntheticPatch>& patches)
{
    const uint32_t frameBytes = static_cast<uint32_t>(width * height);
    QByteArray avi;
    avi.append("RIFF", 4);
    const qsizetype riffSizePos = avi.size();
    appendLe32(avi, 0);
    avi.append("AVI ", 4);

    // LIST hdrl
    avi.append("LIST", 4);
    const qsizetype hdrlSizePos = avi.size();
    appendLe32(avi, 0);
    avi.append("hdrl", 4);

    // avih (56 bytes)
    avi.append("avih", 4);
    appendLe32(avi, 56);
    appendLe32(avi, static_cast<uint32_t>(1'000'000 / fps)); // dwMicroSecPerFrame
    appendLe32(avi, frameBytes * static_cast<uint32_t>(fps)); // dwMaxBytesPerSec
    appendLe32(avi, 0);
    appendLe32(avi, 0x10); // AVIF_HASINDEX
    appendLe32(avi, static_cast<uint32_t>(frameCount));
    appendLe32(avi, 0);
    appendLe32(avi, 1); // dwStreams
    appendLe32(avi, frameBytes);
    appendLe32(avi, static_cast<uint32_t>(width));
    appendLe32(avi, static_cast<uint32_t>(height));
    appendLe32(avi, 0);
    appendLe32(avi, 0);
    appendLe32(avi, 0);
    appendLe32(avi, 0);

    // LIST strl
    avi.append("LIST", 4);
    const qsizetype strlSizePos = avi.size();
    appendLe32(avi, 0);
    avi.append("strl", 4);

    // strh (56 bytes)
    avi.append("strh", 4);
    appendLe32(avi, 56);
    avi.append("vids", 4);
    avi.append("Y800", 4);
    appendLe32(avi, 0);
    appendLe16(avi, 0);
    appendLe16(avi, 0);
    appendLe32(avi, 0);
    appendLe32(avi, 1);                          // dwScale
    appendLe32(avi, static_cast<uint32_t>(fps)); // dwRate
    appendLe32(avi, 0);
    appendLe32(avi, static_cast<uint32_t>(frameCount));
    appendLe32(avi, frameBytes);
    appendLe32(avi, 0);
    appendLe32(avi, 0);
    appendLe16(avi, 0);
    appendLe16(avi, 0);
    appendLe16(avi, static_cast<uint16_t>(width));
    appendLe16(avi, static_cast<uint16_t>(height));

    // strf (BITMAPINFOHEADER, 40 bytes)
    avi.append("strf", 4);
    appendLe32(avi, 40);
    appendLe32(avi, 40);
    appendLe32(avi, static_cast<uint32_t>(width));
    appendLe32(avi, static_cast<uint32_t>(height));
    appendLe16(avi, 1);
    appendLe16(avi, 8);
    avi.append("Y800", 4);
    appendLe32(avi, frameBytes);
    appendLe32(avi, 0);
    appendLe32(avi, 0);
    appendLe32(avi, 0);
    appendLe32(avi, 0);

    patchLe32(avi, strlSizePos, static_cast<uint32_t>(avi.size() - strlSizePos - 4));
    patchLe32(avi, hdrlSizePos, static_cast<uint32_t>(avi.size() - hdrlSizePos - 4));

    // LIST movi
    avi.append("LIST", 4);
    const qsizetype moviSizePos = avi.size();
    appendLe32(avi, 0);
    const qsizetype moviTypePos = avi.size();
    avi.append("movi", 4);

    std::vector<uint32_t> chunkOffsets;
    chunkOffsets.reserve(static_cast<size_t>(frameCount));
    QByteArray pixels(static_cast<qsizetype>(frameBytes), '\0');
    for (int f = 0; f < frameCount; ++f)
    {
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                int v = backgroundSample(x, y, f, baseLevel);
                for (const SyntheticPatch& p : patches)
                {
                    if (f >= p.startFrame && f <= p.endFrame
                        && x >= p.x && x < p.x + p.size && y >= p.y && y < p.y + p.size)
                    {
                        v = std::clamp(v + p.delta, 0, 255);
                    }
                }
                pixels[static_cast<qsizetype>(y) * width + x] = static_cast<char>(v);
            }
        }
        chunkOffsets.push_back(static_cast<uint32_t>(avi.size() - moviTypePos));
        avi.append("00db", 4);
        appendLe32(avi, frameBytes);
        avi.append(pixels);
        if (frameBytes & 1u) avi.append('\0');
    }
    patchLe32(avi, moviSizePos, static_cast<uint32_t>(avi.size() - moviSizePos - 4));

    // idx1
    avi.append("idx1", 4);
    appendLe32(avi, static_cast<uint32_t>(frameCount * 16));
    for (int f = 0; f < frameCount; ++f)
    {
        avi.append("00db", 4);
        appendLe32(avi, 0x10);
        appendLe32(avi, chunkOffsets[static_cast<size_t>(f)]);
        appendLe32(avi, frameBytes);
    }
    patchLe32(avi, riffSizePos, static_cast<uint32_t>(avi.size() - riffSizePos - 4));

    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(avi) == avi.size();
}

QJsonObject readJsonFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

// Automated tests for Feature-62 (SeleneWatchCli): argument parsing, read-only
// settings resolution, recursive discovery safety, scan-only vs full parity,
// crossings AVI detection, K measured from the noise, and resume.
class CliTests : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void parseArgumentsAndWatchValidation();
    void settingsPrecedenceAndReadOnlyQSettings();
    void invalidConfigReportsField();
    void shadowMotionSurvivesBatchResume();
    void recursiveDiscoverySkipsOutputAndWatchFolders();
    void inspectSelectedRecordingsStopAndResumeWithReports();
    void scanOnlyAndFullModeFlashParity();
    void evidenceWithoutVideosNamesTheFrames();
    void onlyFramesOfTheRecordingAreLeftThere();
    void faintSearchListsWhatTheDetectorMisses();
    void faintSearchFindsMeteorsInTheSky();
    void failedClipExportCanBeResumed();
    void crossingsDetectionAndObjectLimitsOnAvi();
    void autoTuneStaysJustAboveTheNoise();
    void flash170201Replay_data();
    void flash170201Replay();
    void moon20261213Replay_data();
    void moon20261213Replay();
    void recursiveBatchResumeAndCorruptFileResilience();
    void resumeRejectsDifferentSettingsAndRescansReplacedInput();
    void resumeReusesTuneOnceCalibration();
    void batchReportLinksSourceFilesAndKFromReusesPriorK();
    void batchSummarySharedRowsPreserveStatusAndIdentityRules();

private:
    QString settingsAppName_;
};

void CliTests::initTestCase()
{
    QCoreApplication::setOrganizationName(QStringLiteral("SeleneWatch"));
    settingsAppName_ = QString("SeleneWatchCliTests_%1").arg(QCoreApplication::applicationPid());
    QCoreApplication::setApplicationName(settingsAppName_);
    QSettings().clear();
    QSettings().sync();
}

void CliTests::flash170201Replay_data()
{
    QTest::addColumn<QString>("fileName");
    QTest::addColumn<int>("frameCount");
    QTest::addColumn<qint64>("flashIndex");
    QTest::addColumn<bool>("tooShortToMeasure");
    QTest::newRow("padded-auto-tune") << QStringLiteral("Flash170201_replay_20s.ser") << 1060 << qint64{1010} << false;
    QTest::newRow("original-too-short") << QStringLiteral("Flash170201.ser") << 100 << qint64{50} << true;
}

void CliTests::flash170201Replay()
{
    QFETCH(QString, fileName);
    QFETCH(int, frameCount);
    QFETCH(qint64, flashIndex);
    QFETCH(bool, tooShortToMeasure);
    const QDir fixtures(QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data"));
    const auto recording = fixtures.filePath(fileName);
    if (!QFileInfo::exists(recording))
        QSKIP(qPrintable(QString("Optional fixture %1 is missing. See DEVELOPER.md.").arg(fileName)));

    QTemporaryDir output;
    QVERIFY(output.isValid());
    QStringList args{"SeleneWatchCli", "scan", recording, "--watch", "flashes", "--stabilize", "--one-frame",
        "--k", tooShortToMeasure ? "5" : "6", "--min-pixels", "8", "--max-pixels", "400", "--ignore-above", "0",
        "--fallback-fps", "49.26", "--auto-tune-k", "--auto-tune-seconds", "12", "--no-lunar-solve",
        "--disk-reserve-gib", "0", "--output", output.path()};
    if (tooShortToMeasure) args << "--no-warmup";
    QString progress, errors;
    QTextStream out(&progress), err(&errors);
    const int status = runCli(args, out, err);
    out.flush();
    err.flush();
    QVERIFY2(status == CliExitCode::Ok, qPrintable(progress + errors));

    const QDir resultDir(output.path());
    const auto results = readJsonFile(resultDir.filePath("batch_summary.json")).value("recordings").toArray();
    QCOMPARE(results.size(), 1);
    const auto result = results.at(0).toObject();
    QCOMPARE(result.value("frames_processed").toInt(), frameCount);
    QCOMPARE(result.value("auto_tuned").toBool(), !tooShortToMeasure);
    QCOMPARE(result.value("used_fallback_k").toBool(), tooShortToMeasure);
    // Too short, K stays as set. Otherwise the noise is so low that K goes as far down as auto-tune lets it.
    QCOMPARE(result.value("used_k").toDouble(), tooShortToMeasure ? 5.0 : 3.5);
    const auto candidates = result.value("candidates").toArray();
    QCOMPARE(candidates.size(), 2);
    QCOMPARE(candidates.at(0).toObject().value("trigger_frame_index").toInteger(), flashIndex);
    // The second bright patch beside the flash passes a frame earlier with the lower K.
    QCOMPARE(candidates.at(1).toObject().value("trigger_frame_index").toInteger(), tooShortToMeasure ? flashIndex + 1 : flashIndex);
    QCOMPARE(result.value("clips_saved").toInt(), 1);
    const QFileInfo evidenceReport(resultDir.filePath(result.value("report_path").toString()));
    QVERIFY(evidenceReport.isFile());
    const QDir clips(evidenceReport.dir().filePath("clips"));
    const auto clipFolders = clips.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(clipFolders.size(), 1);
    QFile metadata(clips.filePath(clipFolders.at(0) + "/event.txt"));
    QVERIFY(metadata.open(QIODevice::ReadOnly));
    QCOMPARE(metadata.readAll().contains(" test_source"), !tooShortToMeasure);
}

// Real clips from the Moon watch of 13 December 2026 (ZWO ASI120MM Mini,
// 1280 x 960 Mono8, about 30 fps), each replayed with the detector settings
// live when it was recorded. The expected results are those of the first
// replay with the current detector, not of the live run: the live detector
// had learned for longer, so some live triggers at the limb do not recur.
void CliTests::moon20261213Replay_data()
{
    QTest::addColumn<QString>("clip");
    QTest::addColumn<QString>("k");
    QTest::addColumn<QString>("ignoreAbove");
    QTest::addColumn<int>("candidates");
    QTest::addColumn<double>("movingPxPerSecond"); // 0: no clip may be Moving
    QTest::addColumn<QPoint>("flashPeak");         // (-1, -1): no single flash to check
    // Two satellites crossing the earthshine: Moving at their measured speed.
    QTest::newRow("crossing-1634") << "20261213-163439-934" << "12.9" << "0.15" << 1 << 523.0 << QPoint(-1, -1);
    QTest::newRow("crossing-1647") << "20261213-164715-452" << "12.9" << "0.15" << 21 << 619.0 << QPoint(-1, -1);
    // A one-frame 107-sigma point on the dark side, guide pulses in the clip.
    QTest::newRow("dark-flash-1704") << "20261213-170418-097" << "12.9" << "0.15" << 1 << 0.0 << QPoint(704, 30);
    // Dark-side backgrounds whose weak live triggers do not recur: stay quiet.
    QTest::newRow("background-1624") << "20261213-162403-924" << "12.2" << "0.2" << 0 << 0.0 << QPoint(-1, -1);
    QTest::newRow("background-1712") << "20261213-171211-010" << "12.9" << "0.15" << 0 << 0.0 << QPoint(-1, -1);
    // Shimmer at the crescent's edge and horns: never Moving, never strong. How
    // often it triggers depends on the stabilization (Feature-111, Feature-115).
    QTest::newRow("limb-quiet-1620") << "20261213-162046-472" << "11.4" << "0.2" << 0 << 0.0 << QPoint(-1, -1);
    QTest::newRow("limb-1618") << "20261213-161820-195" << "9.6" << "0.2" << 0 << 0.0 << QPoint(-1, -1);
    QTest::newRow("limb-1619") << "20261213-161919-029" << "9.6" << "0.2" << 1 << 0.0 << QPoint(-1, -1);
    QTest::newRow("limb-horns-1619") << "20261213-161908-366" << "9.6" << "0.2" << 2 << 0.0 << QPoint(-1, -1);
}

void CliTests::moon20261213Replay()
{
    QFETCH(QString, clip);
    QFETCH(QString, k);
    QFETCH(QString, ignoreAbove);
    QFETCH(int, candidates);
    QFETCH(double, movingPxPerSecond);
    QFETCH(QPoint, flashPeak);
    const QDir fixtures(QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/moon-20261213"));
    const auto recording = fixtures.filePath(clip + ".ser");
    if (!QFileInfo::exists(recording))
        QSKIP(qPrintable(QString("Optional fixture moon-20261213/%1.ser is missing. See DEVELOPER.md.").arg(clip)));

    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QStringList args{"SeleneWatchCli", "scan", recording, "--watch", "flashes", "--k", k, "--min-pixels", "2",
        "--max-pixels", "920", "--one-frame", "--ref-time", "2.05", "--min-noise-adu", "0.5", "--max-box-ratio", "30.34",
        "--ignore-above", ignoreAbove, "--enhanced-flashes", "--min-flash-score", "20", "--stabilize",
        "--no-lunar-solve", "--disk-reserve-gib", "0", "--output", output.path()};
    QString progress, errors;
    QTextStream out(&progress), err(&errors);
    const int status = runCli(args, out, err);
    out.flush();
    err.flush();
    QVERIFY2(status == CliExitCode::Ok, qPrintable(progress + errors));

    const QDir resultDir(output.path());
    const auto results = readJsonFile(resultDir.filePath("batch_summary.json")).value("recordings").toArray();
    QCOMPARE(results.size(), 1);
    const auto result = results.at(0).toObject();
    const auto found = result.value("candidates").toArray();
    QCOMPARE(found.size(), candidates);
    if (flashPeak.x() >= 0)
    {
        const auto flash = found.at(0).toObject();
        QCOMPARE(flash.value("trigger_frame_index").toInteger(), qint64{149});
        QVERIFY(std::abs(flash.value("peak_x").toInt() - flashPeak.x()) <= 2);
        QVERIFY(std::abs(flash.value("peak_y").toInt() - flashPeak.y()) <= 2);
    }
    if (candidates == 0) return;

    // Each clip's group line and the label of each trigger, as the report reads them.
    const QFileInfo evidenceReport(resultDir.filePath(result.value("report_path").toString()));
    QVERIFY(evidenceReport.isFile());
    const QDir clips(evidenceReport.dir().filePath("clips"));
    QStringList groups, labels;
    for (const auto& folder : clips.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        QFile metadata(clips.filePath(folder + "/event.txt"));
        QVERIFY(metadata.open(QIODevice::ReadOnly | QIODevice::Text));
        const auto text = QString::fromUtf8(metadata.readAll());
        static const QRegularExpression group("^group: (.*)$", QRegularExpression::MultilineOption);
        static const QRegularExpression label("spot_label=(\\w+)");
        if (const auto m = group.match(text); m.hasMatch()) groups << m.captured(1);
        for (auto it = label.globalMatch(text); it.hasNext();) labels << it.next().captured(1);
    }
    QVERIFY(!groups.isEmpty());
    const auto moving = groups.filter(QRegularExpression("^moving "));

    if (movingPxPerSecond > 0)
    {
        // The light is followed along one line at its own speed, and every
        // trigger on it is labelled as part of a moving track.
        QCOMPARE(moving.size(), 1);
        static const QRegularExpression speed("at (\\d+) px/s");
        const auto m = speed.match(moving.first());
        QVERIFY2(m.hasMatch(), qPrintable(moving.first()));
        QVERIFY2(std::abs(m.captured(1).toDouble() - movingPxPerSecond) <= 0.05 * movingPxPerSecond,
            qPrintable(moving.first()));
        QCOMPARE(labels.count("moving_track"), labels.size());
        return;
    }

    // Triggers at the two horns lie on a straight line, but shimmer is no track:
    // limb-horns-1619 was grouped Moving until Feature-85. Feature-92: its trigger
    // that passed the spot test as strong brightens over two frames to its peak
    // (509, 1244, 1690 ADU), and is strong no longer.
    QVERIFY2(moving.isEmpty(), qPrintable(moving.join("\n")));
    QCOMPARE(labels.count("strong"), 0);
}

void CliTests::inspectSelectedRecordingsStopAndResumeWithReports()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath("first night"));
    QVERIFY(root.mkpath("second night"));
    QString writeError;
    QVERIFY2(writeSyntheticSer(root.filePath("first night/moon.ser"), 64, 48, 20, 10, 30, {}, writeError), qPrintable(writeError));
    QVERIFY2(writeSyntheticSer(root.filePath("second night/moon.ser"), 64, 48, 20, 10, 30, {}, writeError), qPrintable(writeError));
    {
        QFile bad(root.filePath("second night/unreadable.avi"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        QCOMPARE(bad.write("unreadable"), 10);
    }
    QString output, errors;
    QTextStream out(&output), err(&errors);
    QCOMPARE(runCli({"SeleneWatchCli", "inspect", directory.path(), "--recursive"}, out, err), CliExitCode::Ok);
    const auto files = QJsonDocument::fromJson(output.toUtf8()).object().value("recordings").toArray();
    QCOMPARE(files.size(), 3);
    QCOMPARE(files.at(0).toObject().value("width").toInt(), 64);
    QCOMPARE(files.at(0).toObject().value("container").toString(), QString("SER"));
    QVERIFY(files.at(0).toObject().value("duration_seconds").toDouble() > 0);
    QVERIFY(!files.at(2).toObject().value("readable").toBool());
    QVERIFY(!files.at(2).toObject().value("error").toString().isEmpty());

    const auto list = root.filePath("selected.json");
    {
        QFile file(list);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("[\"first night/moon.ser\", \"second night/moon.ser\"]") > 0);
    }
    const auto stop = root.filePath("stop");
    { QFile marker(stop); QVERIFY(marker.open(QIODevice::WriteOnly)); }
    const auto destination = root.filePath("batch");
    const QStringList command{"SeleneWatchCli", "scan", "--input-list", list, "--scan-only", "--output", destination, "--stop-file", stop};
    QCOMPARE(runCli(command, out, err), CliExitCode::Stopped);
    QDir batch(destination);
    auto checkpoint = readJsonFile(batch.filePath("batch_summary.json"));
    QVERIFY(checkpoint.value("interrupted").toBool());
    QCOMPARE(checkpoint.value("selected_recordings").toInt(), 2);
    QVERIFY(checkpoint.value("recordings").toArray().isEmpty());
    QVERIFY(QFile::remove(stop));
    QCOMPARE(runCli(command + QStringList{"--resume"}, out, err), CliExitCode::Ok);
    checkpoint = readJsonFile(batch.filePath("batch_summary.json"));
    QVERIFY(!checkpoint.value("interrupted").toBool());
    QCOMPARE(checkpoint.value("recordings").toArray().size(), 2);
    QFile index(batch.filePath("batch_report.html"));
    QVERIFY(index.open(QIODevice::ReadOnly));
    const auto html = index.readAll();
    const auto pages = QDir(batch.filePath("recording-reports")).entryList({"*.html"}, QDir::Files);
    QCOMPARE(pages.size(), 2);
    for (const auto& page : pages)
    {
        const auto relative = "recording-reports/" + page;
        QVERIFY(html.contains(relative.toUtf8()));
        QFile report(batch.filePath(relative));
        QVERIFY(report.open(QIODevice::ReadOnly));
        const auto contents = report.readAll();
        QVERIFY(contents.contains("../batch_report.html"));
        QVERIFY(contents.contains("--accent:#86e0c4"));
    }

    const auto fallbackOutput = root.filePath("short recording batch");
    const QStringList shortCommand{"SeleneWatchCli", "scan", root.filePath("first night/moon.ser"), "--scan-only",
        "--auto-tune-k", "--auto-tune-seconds", "15", "--k", "7", "--output", fallbackOutput};
    QCOMPARE(runCli(shortCommand, out, err), CliExitCode::Ok);
    const auto fallback = readJsonFile(QDir(fallbackOutput).filePath("batch_summary.json"));
    const auto shortResult = fallback.value("recordings").toArray().at(0).toObject();
    QVERIFY(shortResult.value("used_fallback_k").toBool());
    QVERIFY(!shortResult.value("auto_tuned").toBool());
    QCOMPARE(shortResult.value("used_k").toDouble(), 7.0);
    QCOMPARE(shortResult.value("frames_processed").toInt(), 20);
    QVERIFY(shortResult.value("auto_tune_note").toString().contains("still learning the background"));
}

void CliTests::cleanupTestCase()
{
    QSettings().clear();
    QSettings().sync();
}

void CliTests::parseArgumentsAndWatchValidation()
{
    CliOptions opts;
    QString error;

    QVERIFY(parseCliArguments({"SeleneWatchCli", "--help"}, opts, error));
    QCOMPARE(opts.command, CliCommand::Help);

    QVERIFY(parseCliArguments({"SeleneWatchCli", "--version"}, opts, error));
    QCOMPARE(opts.command, CliCommand::Version);

    QVERIFY(parseCliArguments({
        "SeleneWatchCli", "scan", "a.ser", "b.avi", "-r", "--watch=crossings",
        "--k", "14.5", "--min-pixels=25", "--max-pixels", "15000", "--max-box-ratio", "8.5",
        "--two-frame", "--scan-only", "--auto-tune-k", "--auto-tune-seconds", "15",
        "--no-warmup", "--no-lunar-solve", "--filter-lunar-artifacts", "--output", "out"
    }, opts, error));
    QCOMPARE(opts.command, CliCommand::Scan);
    QCOMPARE(opts.inputs.size(), 2);
    QVERIFY(opts.recursive);
    QCOMPARE(opts.watch, Watch::MoonShadows);
    QVERIFY(opts.scanOnly);
    QVERIFY(opts.autoTuneK);
    QCOMPARE(opts.autoTuneSeconds, 15.0);
    QVERIFY(!opts.autoTunePatch);
    QVERIFY(opts.noWarmup);
    QVERIFY(opts.noLunarSolve);

    DetectionSettings det;
    CaptureSettings cap;
    QString src;
    QVERIFY2(resolveCliSettings(opts, det, cap, src, error), qPrintable(error));
    QCOMPARE(det.sigma, 14.5);
    QCOMPARE(det.minPixels, 25);
    QCOMPARE(det.maxDarkPixels, 15000);
    QCOMPARE(det.maxDarkBoxRatio, 8.5);
    QCOMPARE(det.oneFrame, false);
    QVERIFY(det.darkening);
    QVERIFY(det.filterLunarArtifacts);
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings",
        "--filter-lunar-artifacts", "--keep-lunar-artifacts"}, opts, error));
    QVERIFY(resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(!det.filterLunarArtifacts);
    QVERIFY(!parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--filter-lunar-artifacts=false"}, opts, error));

    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "flashes",
        "--enhanced-flashes", "--min-flash-score", "17.25"}, opts, error));
    QVERIFY(resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(det.enhancedFlashes);
    QCOMPARE(det.minFlashScore, 17.25);
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "flashes",
        "--enhanced-flashes", "--no-enhanced-flashes"}, opts, error));
    QVERIFY(resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(!det.enhancedFlashes);
    QCOMPARE(det.minFlashScore, 20.0);
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "flashes",
        "--min-flash-score", "0"}, opts, error));
    QVERIFY(!resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings",
        "--enhanced-flashes"}, opts, error));
    QVERIFY(!resolveCliSettings(opts, det, cap, src, error));

    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings", "--enhanced-shadows"}, opts, error));
    QVERIFY(resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(det.enhancedShadows && det.stabilizeDetection);
    QCOMPARE(det.sigma, 12.0);
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings",
        "--enhanced-shadows", "--no-enhanced-shadows"}, opts, error));
    QVERIFY(resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(!det.enhancedShadows && !det.stabilizeDetection);
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings",
        "--enhanced-shadows", "--no-stabilize"}, opts, error));
    QVERIFY(!resolveCliSettings(opts, det, cap, src, error));
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "flashes", "--enhanced-shadows"}, opts, error));
    QVERIFY(!resolveCliSettings(opts, det, cap, src, error));

    // Reject watch-incompatible flags cleanly.
    CliOptions badOpts;
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "crossings", "--ignore-above", "0.25"}, badOpts, error));
    QVERIFY(!resolveCliSettings(badOpts, det, cap, src, error));
    QVERIFY(error.contains("--ignore-above"));

    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", "flashes", "--star-drift"}, badOpts, error));
    QVERIFY(!resolveCliSettings(badOpts, det, cap, src, error));
    QVERIFY(error.contains("--star-drift"));

    // Feature-72: a Moon watch takes a camera-fixed mask for sensor defects.
    for (const char* watch : {"flashes", "crossings"})
    {
        CliOptions masked;
        QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--watch", watch,
            "--mask", "40,20 46,20 46,26 40,26"}, masked, error));
        QVERIFY2(resolveCliSettings(masked, det, cap, src, error), qPrintable(error));
        QCOMPARE(det.mask, DetectionMask({DetectionMask::rectangle(40, 20, 6, 6)}));
    }

    // Reject multiple base sources.
    QVERIFY(!parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--use-saved", "--profile", "Night"}, badOpts, error));
}

void CliTests::settingsPrecedenceAndReadOnlyQSettings()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    // Populate isolated QSettings with known saved values and a named profile.
    DetectionSettings savedFlashes = defaultDetectionSettings(Watch::MoonFlashes);
    savedFlashes.sigma = 9.5;
    savedFlashes.minPixels = 11;
    saveDetectionSettings(Watch::MoonFlashes, savedFlashes);

    SavedDetectionProfile profile;
    profile.name = QStringLiteral("EarthshineTest");
    profile.watch = Watch::MoonFlashes;
    profile.settings = defaultDetectionSettings(Watch::MoonFlashes);
    profile.settings.sigma = 7.25;
    profile.settings.minPixels = 6;
    profile.settings.maxPixels = 250;
    saveNamedDetectionProfile(profile);

    // `profiles` command lists the saved profile.
    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    const int profRc = runCli({"SeleneWatchCli", "profiles", "--watch", "flashes"}, out, err);
    QCOMPARE(profRc, CliExitCode::Ok);
    QVERIFY2(outText.contains("EarthshineTest"), qPrintable(outText));

    // --use-saved + CLI override.
    CliOptions opts;
    QString error;
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "dummy.ser", "--watch", "flashes",
        "--use-saved", "--min-pixels", "14"}, opts, error));
    DetectionSettings det;
    CaptureSettings cap;
    QString src;
    QVERIFY2(resolveCliSettings(opts, det, cap, src, error), qPrintable(error));
    QCOMPARE(det.sigma, 9.5);
    QCOMPARE(det.minPixels, 14);

    // --profile + CLI override.
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "dummy.ser", "--watch", "flashes",
        "--profile", "EarthshineTest", "--k", "8.0"}, opts, error));
    QVERIFY2(resolveCliSettings(opts, det, cap, src, error), qPrintable(error));
    QCOMPARE(det.sigma, 8.0);
    QCOMPARE(det.minPixels, 6);
    QCOMPARE(det.maxPixels, 250);

    // --config JSON + CLI override.
    const QString cfgPath = temp.filePath(QStringLiteral("cfg.json"));
    {
        QFile f(cfgPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"detection":{"sigma":10.5,"minPixels":9,"maxPixels":180,"oneFrame":false},"capture":{"postSeconds":4.5}})");
    }
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "dummy.ser", "--watch", "flashes",
        "--config", cfgPath, "--one-frame"}, opts, error));
    QVERIFY2(resolveCliSettings(opts, det, cap, src, error), qPrintable(error));
    QCOMPARE(det.sigma, 10.5);
    QCOMPARE(det.minPixels, 9);
    QCOMPARE(det.maxPixels, 180);
    QCOMPARE(det.oneFrame, true);
    QCOMPARE(cap.postSeconds, 4.5);

    // Verify QSettings were never modified by CLI resolution.
    const DetectionSettings after = savedDetectionSettings(Watch::MoonFlashes);
    QCOMPARE(after.sigma, 9.5);
    QCOMPARE(after.minPixels, 11);
}

void CliTests::shadowMotionSurvivesBatchResume()
{
    QTemporaryDir output;
    QVERIFY(output.isValid());
    CliBatchReport report;
    report.command = "scan";
    report.watch = Watch::MoonShadows;
    report.detection = defaultDetectionSettings(report.watch);
    report.detection.enhancedShadows = report.detection.stabilizeDetection = true;
    CliRecordingResult item;
    item.status = "ok";
    item.relativePath = "crossing.ser";
    item.inputPath = output.filePath(item.relativePath);
    item.identity = {item.inputPath, 1024, 17};
    item.skippedShadowFrames = 7;
    CliCandidateRecord candidate;
    candidate.shadowMethod = "motion";
    candidate.triggerFrameIndex = 42;
    candidate.onsetFrameIndex = 40;
    item.candidates.push_back(candidate);
    item.candidateCount = 1;
    QString error;
    CliBatchReport resumed = report;
    report.results.push_back(item);
    QVERIFY2(writeCliBatchOutputs(output.path(), report, error), qPrintable(error));
    QVERIFY2(loadCliBatchCheckpoint(output.path(), resumed, error), qPrintable(error));
    QCOMPARE(resumed.results.size(), size_t{1});
    QCOMPARE(resumed.results.front().skippedShadowFrames, uint64_t{7});
    QCOMPARE(resumed.results.front().candidates.size(), size_t{1});
    QCOMPARE(resumed.results.front().candidates.front().shadowMethod, QString("motion"));
    QFile csv(output.filePath("batch_candidates.csv"));
    QVERIFY(csv.open(QIODevice::ReadOnly));
    QVERIFY(csv.readLine().trimmed().endsWith(",shadow_method,ground_motion"));
    QVERIFY(csv.readLine().trimmed().endsWith(",motion,no"));
    resumed.detection.enhancedShadows = false;
    QVERIFY(!loadCliBatchCheckpoint(output.path(), resumed, error));
}

void CliTests::invalidConfigReportsField()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString configPath = temp.filePath("config.json");
    const QString outputDir = temp.filePath("out");
    QFile config(configPath);

    struct InvalidConfig
    {
        QByteArray json;
        QString message;
    };
    const std::vector<InvalidConfig> invalid{
        {R"({"detection":{"sigma":20,"minPixels":0}})", "minPixels must be at least 1"},
        {R"({"detection":{"sigma":"20"}})", "sigma must be a number"},
        {R"({"min_pixels":8.5})", "minPixels must be a whole number"},
        {R"({"detection":{"oneFrame":1}})", "oneFrame must be true or false"},
        {R"({"detection":{"minPixels":20,"maxPixels":10}})", "minPixels must not exceed maxPixels"},
        {R"({"detection":{"maxPixles":180}})", "maxPixles"},
        {R"({"capture":{"memoryMiB":15}})", "memoryMiB must be a whole number between 16 and 65536"},
        {R"({"capture":{"postSeconds":5,"maxPostSeconds":4}})", "maxPostSeconds must be at least postSeconds"},
    };
    for (const auto& entry : invalid)
    {
        QVERIFY(config.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(config.write(entry.json), entry.json.size());
        config.close();
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        QCOMPARE(runCli({"SeleneWatchCli", "scan", "missing.ser", "--config", configPath,
            "--output", outputDir}, out, err), CliExitCode::Usage);
        QVERIFY2(errText.contains(entry.message), qPrintable(errText));
        QVERIFY(!QFileInfo::exists(outputDir));
    }

    // Explicit overrides may fix a relationship between individually valid values.
    QVERIFY(config.open(QIODevice::WriteOnly | QIODevice::Truncate));
    config.write(R"({"k":20,"min_pixels":20,"max_pixels":10})");
    config.close();
    CliOptions opts;
    QString source, error;
    DetectionSettings detection;
    CaptureSettings capture;
    QVERIFY(parseCliArguments({"SeleneWatchCli", "scan", "a.ser", "--config", configPath,
        "--max-pixels", "40"}, opts, error));
    QVERIFY2(resolveCliSettings(opts, detection, capture, source, error), qPrintable(error));
    QCOMPARE(detection.sigma, 20.0);
    QCOMPARE(detection.minPixels, 20);
    QCOMPARE(detection.maxPixels, 40);
}

void CliTests::recursiveDiscoverySkipsOutputAndWatchFolders()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QDir root(temp.path());
    QVERIFY(root.mkpath("night1"));
    QVERIFY(root.mkpath("night1/session-20261202/clips/clip1"));
    QVERIFY(root.mkpath("output/nested"));

    auto touch = [&](const QString& rel) {
        QFile f(root.filePath(rel));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    };
    touch("top.ser");
    touch("notes.txt");
    touch("night1/inner.avi");
    touch("night1/session-20261202/session.txt");
    touch("night1/session-20261202/clips/clip1/event.txt");
    touch("night1/session-20261202/clips/clip1/exported.ser");
    touch("output/nested/already_out.ser");

    std::vector<DiscoveredRecording> found;
    QStringList warnings;
    QString error;

    // Non-recursive finds only top.ser.
    QVERIFY2(discoverRecordings({temp.path()}, false, root.filePath("output"), found, warnings, error), qPrintable(error));
    QCOMPARE(found.size(), size_t{1});
    QCOMPARE(found[0].relativePath, QStringLiteral("top.ser"));

    // Recursive finds top.ser and night1/inner.avi, skipping output/ and session-20261202/.
    QVERIFY2(discoverRecordings({temp.path()}, true, root.filePath("output"), found, warnings, error), qPrintable(error));
    QCOMPARE(found.size(), size_t{2});
    QStringList rels;
    for (const auto& r : found) rels << r.relativePath;
    QVERIFY(rels.contains(QStringLiteral("top.ser")));
    QVERIFY(rels.contains(QStringLiteral("night1/inner.avi")));
    QVERIFY(!warnings.isEmpty());
}

void CliTests::scanOnlyAndFullModeFlashParity()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString flashSer = temp.filePath(QStringLiteral("flash_event.ser"));
    const QString quietSer = temp.filePath(QStringLiteral("quiet_moon.ser"));
    QString serErr;
    QVERIFY2(writeSyntheticSer(flashSer, 128, 96, 120, 30.0, 22, {SyntheticPatch{90, 91, 52, 40, 5, 160}}, serErr),
        qPrintable(serErr));
    QVERIFY2(writeSyntheticSer(quietSer, 128, 96, 100, 30.0, 22, {}, serErr), qPrintable(serErr));

    const QString outScan = temp.filePath(QStringLiteral("out_scan"));
    const QString outFull = temp.filePath(QStringLiteral("out_full"));
    const QString outQuietDefault = temp.filePath(QStringLiteral("out_quiet_default"));
    const QString outQuietKeep = temp.filePath(QStringLiteral("out_quiet_keep"));

    // 1. --scan-only run.
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", flashSer, "--watch", "flashes",
            "--scan-only", "--k", "8", "--min-pixels", "8", "--output", outScan
        }, out, err);
        QCOMPARE(rc, CliExitCode::Ok);
        QVERIFY(QFileInfo::exists(QDir(outScan).filePath("batch_summary.json")));
        QVERIFY(QFileInfo::exists(QDir(outScan).filePath("batch_summary.csv")));
        QVERIFY(QFileInfo::exists(QDir(outScan).filePath("batch_candidates.csv")));
        QVERIFY(QFileInfo::exists(QDir(outScan).filePath("batch_report.html")));
        QVERIFY(!QDir(outScan).exists("events"));
    }

    // 2. Full evidence export run (same parameters, --no-lunar-solve for fast test).
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", flashSer, "--watch", "flashes",
            "--k", "8", "--min-pixels", "8", "--no-lunar-solve",
            "--history-seconds", "1", "--post-seconds", "0.5", "--max-post-seconds", "1",
            "--output", outFull
        }, out, err);
        QCOMPARE(rc, CliExitCode::Ok);
    }

    const QJsonObject scanJson = readJsonFile(QDir(outScan).filePath("batch_summary.json"));
    const QJsonObject fullJson = readJsonFile(QDir(outFull).filePath("batch_summary.json"));
    QVERIFY(!scanJson.value("software").toString().isEmpty());
    QCOMPARE(scanJson.value("summary").toObject().value("candidates").toInt(),
             fullJson.value("summary").toObject().value("candidates").toInt());
    QVERIFY(scanJson.value("summary").toObject().value("candidates").toInt() >= 1);

    const QJsonObject scanRec = scanJson.value("recordings").toArray().first().toObject();
    const QJsonObject fullRec = fullJson.value("recordings").toArray().first().toObject();
    QCOMPARE(scanRec.value("candidates").toArray().first().toObject().value("trigger_frame_index").toInteger(),
             fullRec.value("candidates").toArray().first().toObject().value("trigger_frame_index").toInteger());
    QCOMPARE(fullRec.value("candidates").toArray().first().toObject().value("trigger_frame_index").toInteger(), qint64{90});
    QCOMPARE(fullRec.value("clips_saved").toInt(), 1);
    QVERIFY(!fullRec.value("watch_folder").toString().isEmpty());
    QVERIFY(!fullRec.value("report_path").toString().isEmpty());
    QVERIFY(QFileInfo::exists(QDir(outFull).filePath(fullRec.value("report_path").toString())));

    // Feature-86: the full-mode batch report carries the finding cards and
    // their evidence directly at the top level, in new tabs.
    auto readText = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString fullBatch = readText(QDir(outFull).filePath("batch_report.html"));
    const QString watchFolder = fullRec.value("watch_folder").toString();
    QString badLink;
    QVERIFY2(everyCliReportLinkOpensInNewTab(fullBatch, &badLink), qPrintable(badLink));
    QVERIFY(fullBatch.contains("class='indexTable'"));
    QVERIFY(fullBatch.contains("id='recording-0-event-0'"));
    // Feature-88: compact cards, each with its event page beside the clips.
    QVERIFY(fullBatch.contains("src='" + watchFolder + "/thumbs/"));
    QVERIFY(fullBatch.contains("href='" + watchFolder + "/clips/"));
    QVERIFY(fullBatch.contains("<a class='detailsBtn' href=\"" + watchFolder + "/events/event-0001.html\""));
    QVERIFY(fullBatch.contains(">Open SER</a>"));
    QVERIFY(fullBatch.contains("data-open='view'") && fullBatch.contains(">Open in SeleneWatch</a>"));
    const QString eventPage = readText(QDir(outFull).filePath(watchFolder + "/events/event-0001.html"));
    QVERIFY(eventPage.contains("← Batch report</a>"));
    QVERIFY(eventPage.contains("class='thumbs'"));
    QVERIFY(!fullBatch.contains("Detected Candidates"));
    // The clip's selenewatch links resolve through its watch folder journal.
    QVERIFY(QFileInfo::exists(QDir(outFull).filePath(watchFolder + "/candidates.txt")));
    const QDir fullThumbs(QDir(outFull).filePath(watchFolder + "/thumbs"));
    QVERIFY(fullThumbs.exists());
    const QStringList thumbs = fullThumbs.entryList({"*.jpg"}, QDir::Files);
    QVERIFY(!thumbs.isEmpty());
    for (const QString& thumb : thumbs)
        QVERIFY2(QFileInfo(fullThumbs.filePath(thumb)).size() < (thumb.contains("_card") ? 200000 : 60000), qPrintable(thumb));

    // Scan-only mode keeps its candidate rows on the top-level batch report
    // per recording, with the same link rule.
    const QString scanBatch = readText(QDir(outScan).filePath("batch_report.html"));
    QVERIFY2(everyCliReportLinkOpensInNewTab(scanBatch, &badLink), qPrintable(badLink));
    QVERIFY(scanBatch.contains("Peak &sigma;"));
    QVERIFY(scanBatch.contains("<h4>Candidates ("));
    QVERIFY(scanBatch.contains("<td class='num'>90</td>"));
    QVERIFY(!scanBatch.contains("Detected Candidates"));
    QVERIFY(!scanBatch.contains("class='thumbs'"));

    // 3. Quiet recording omits empty watch folder by default, keeps it with --keep-empty.
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        QCOMPARE(runCli({"SeleneWatchCli", "scan", quietSer, "--watch", "flashes", "--k", "8",
            "--no-lunar-solve", "--output", outQuietDefault}, out, err), CliExitCode::Ok);
        const QJsonObject rec = readJsonFile(QDir(outQuietDefault).filePath("batch_summary.json"))
            .value("recordings").toArray().first().toObject();
        QCOMPARE(rec.value("candidate_count").toInt(), 0);
        QVERIFY(rec.value("watch_folder").toString().isEmpty());
        QVERIFY(!QDir(outQuietDefault).exists("events"));
    }
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        QCOMPARE(runCli({"SeleneWatchCli", "scan", quietSer, "--watch", "flashes", "--k", "8",
            "--no-lunar-solve", "--keep-empty", "--output", outQuietKeep}, out, err), CliExitCode::Ok);
        const QJsonObject rec = readJsonFile(QDir(outQuietKeep).filePath("batch_summary.json"))
            .value("recordings").toArray().first().toObject();
        QCOMPARE(rec.value("candidate_count").toInt(), 0);
        QVERIFY(!rec.value("watch_folder").toString().isEmpty());
        QVERIFY(QFileInfo::exists(QDir(outQuietKeep).filePath(rec.value("report_path").toString())));
    }
}

// Feature-106: everything about a clip is saved but its frames, and the report
// says where they are.
void CliTests::evidenceWithoutVideosNamesTheFrames()
{
    QTemporaryDir temp;
    const QString recording = temp.filePath("flash_event.ser");
    const QString outputDir = temp.filePath("out");
    QString error;
    QVERIFY2(writeSyntheticSer(recording, 128, 96, 120, 30.0, 22, {SyntheticPatch{90, 91, 52, 40, 5, 160}}, error), qPrintable(error));
    QFile before(recording);
    QVERIFY(before.open(QIODevice::ReadOnly));
    const QByteArray original = before.readAll();
    before.close();

    const QStringList args{"SeleneWatchCli", "scan", recording, "--k", "8", "--min-pixels", "8", "--no-lunar-solve",
        "--history-seconds", "1", "--post-seconds", "0.5", "--max-post-seconds", "1", "--output", outputDir};
    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    QCOMPARE(runCli(args + QStringList{"--no-clip-video"}, out, err), CliExitCode::Ok);
    const QJsonObject json = readJsonFile(QDir(outputDir).filePath("batch_summary.json"));
    QCOMPARE(json.value("capture").toObject().value("recordingClipVideo").toBool(true), false);
    const QJsonObject row = json.value("recordings").toArray().first().toObject();
    QCOMPARE(row.value("clips_saved").toInt(), 1);

    const QDir watch(QDir(outputDir).filePath(row.value("watch_folder").toString()));
    const QStringList clips = QDir(watch.filePath("clips")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(clips.size(), 1);
    const QDir clip(watch.filePath("clips/" + clips.front()));
    QVERIFY(!clip.exists("event.ser"));
    for (const char* name : {"event.txt", "00_overview.png", "02_event_peak.png", "flash-1.html"}) QVERIFY2(clip.exists(name), name);
    const auto readText = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString note = readText(clip.filePath("event.txt"));
    QVERIFY2(note.contains("\nvideo_not_saved: first_frame=60 last_frame=1"), qPrintable(note));
    QVERIFY(note.contains("complete: yes") && note.contains("flash_event.ser"));
    QVERIFY(!readText(clip.filePath("flash-1.html")).contains(">Open SER</a>"));
    const QString page = readText(watch.filePath("events/event-0001.html"));
    QVERIFY2(page.contains("no video saved: frames 60 to 1") && page.contains(" of flash_event.ser"), qPrintable(page));
    QVERIFY(readText(QDir(outputDir).filePath("batch_report.html")).contains("without clip videos"));

    QFile after(recording);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), original);
    // Clips with and without video do not mix in one batch.
    QCOMPARE(runCli(args + QStringList{"--resume"}, out, err), CliExitCode::Error);
    QVERIFY2(errText.contains("capture differs"), qPrintable(errText));
}

// Feature-106: a video is left out only when each of its frames is in the recording.
void CliTests::onlyFramesOfTheRecordingAreLeftThere()
{
    const auto clipOf = [](bool replayed) {
        EventClip clip;
        clip.captureSettings.recordingClipVideo = false;
        for (int i = 0; i < 3; ++i)
        {
            auto frame = std::make_shared<Frame>();
            frame->replayed = replayed;
            clip.frames.push_back(std::move(frame));
        }
        return clip;
    };
    QVERIFY(videoLeftInRecording(clipOf(true)));
    QVERIFY(!videoLeftInRecording(clipOf(false))); // A camera's frames are nowhere else.
    EventClip wanted = clipOf(true);
    wanted.captureSettings.recordingClipVideo = true;
    QVERIFY(!videoLeftInRecording(wanted));
    EventClip looped = clipOf(true);
    looped.stream.looped = true;
    QVERIFY(!videoLeftInRecording(looped));
    EventClip meteors = clipOf(true);
    meteors.meteorOnly = true;
    QVERIFY(!videoLeftInRecording(meteors));
    EventClip injected = clipOf(true);
    auto changed = std::make_shared<Frame>(*injected.frames[1]);
    changed->blip = BlipMark{};
    injected.frames[1] = changed;
    QVERIFY(!videoLeftInRecording(injected));
}

// Feature-105: a flash below the detector's reach is listed, one under the mask
// is not, and neither is counted as a candidate.
void CliTests::faintSearchListsWhatTheDetectorMisses()
{
    QTemporaryDir temp;
    const QString recording = temp.filePath("faint.ser");
    {
        QFile file(recording);
        QVERIFY(file.open(QIODevice::WriteOnly));
        Frame frame;
        frame.width = 320;
        frame.height = 240;
        frame.data.resize(320 * 240);
        SerWriter writer(file);
        QString error;
        QVERIFY2(writer.start(frame, "TestCam", error, true), qPrintable(error));
        const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1796200000});
        for (int f = 0; f < 200; ++f)
        {
            frame.timestamp = t0 + std::chrono::milliseconds{33 * f};
            for (int y = 0; y < 240; ++y)
                for (int x = 0; x < 320; ++x)
                {
                    double light = 0;
                    for (const QPoint at : {QPoint(100, 90), QPoint(220, 150)})
                        if (f == 120) light += 7 * std::exp(-2.7726 * ((x - at.x()) * (x - at.x()) + (y - at.y()) * (y - at.y())) / 30.0);
                    frame.data[static_cast<size_t>(y) * 320 + static_cast<size_t>(x)] = static_cast<uint8_t>(backgroundSample(x, y, f, 22) + std::lround(light));
                }
            QVERIFY2(writer.append(frame, error), qPrintable(error));
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    const QStringList args{"SeleneWatchCli", "scan", recording, "--k", "9", "--no-lunar-solve", "--faint-search"};
    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    const QString outputDir = temp.filePath("out"), maskedDir = temp.filePath("masked");
    QCOMPARE(runCli(args + QStringList{"--output", outputDir}, out, err), CliExitCode::Ok);
    QCOMPARE(runCli(args + QStringList{"--mask", "80,70 120,70 120,110 80,110", "--output", maskedDir}, out, err), CliExitCode::Ok);
    const auto rowOf = [](const QString& folder) {
        return readJsonFile(QDir(folder).filePath("batch_summary.json")).value("recordings").toArray().first().toObject();
    };
    const QJsonObject row = rowOf(outputDir);
    QCOMPARE(row.value("candidate_count").toInt(-1), 0);
    QCOMPARE(row.value("faint_count").toInt(-1), 2);
    QCOMPARE(rowOf(maskedDir).value("faint_count").toInt(-1), 1);
    QVERIFY2(outText.contains("faint=2") && outText.contains("2 possible faint flash(es)"), qPrintable(outText));
    // The list is kept although nothing triggered, and the batch report leads to it.
    const QString report = row.value("report_path").toString();
    QFile evidence(QDir(outputDir).filePath(report)), batch(QDir(outputDir).filePath("batch_report.html"));
    QVERIFY(evidence.open(QIODevice::ReadOnly) && batch.open(QIODevice::ReadOnly));
    QVERIFY(evidence.readAll().contains("id='faint'"));
    const QString batchPage = QString::fromUtf8(batch.readAll());
    QVERIFY(batchPage.contains(report + "#faint\""));
    // Every find that a card or an event page names leads to its entry in the recording's own report.
    const QDir watch(QDir(outputDir).filePath(row.value("watch_folder").toString()));
    QStringList pages{QDir(outputDir).filePath("batch_report.html"), watch.filePath("report.html")};
    for (const QString& name : QDir(watch.filePath("events")).entryList({"event-*.html"}, QDir::Files)) pages << watch.filePath("events/" + name);
    QVERIFY(pages.size() > 2);
    static const QRegularExpression faintLink("href='([^'#]*)#(faint-[0-9]+)'");
    for (const QString& page : pages)
    {
        QFile file(page);
        QVERIFY(file.open(QIODevice::ReadOnly));
        int links = 0;
        for (const auto& match : faintLink.globalMatch(QString::fromUtf8(file.readAll())))
        {
            QFile target(match.captured(1).isEmpty() ? page : QFileInfo(page).absoluteDir().filePath(match.captured(1)));
            QVERIFY2(target.open(QIODevice::ReadOnly), qPrintable(page + " leads to " + match.captured(1)));
            QVERIFY2(target.readAll().contains(("id='" + match.captured(2) + "'").toUtf8()), qPrintable(page + ": " + match.captured(0)));
            ++links;
        }
        QVERIFY2(links >= 2, qPrintable(page));
    }

    // The spots are 5.5 px wide: the search takes them for sensor hits when a point of light is said to be far wider.
    const QString wideDir = temp.filePath("wide");
    QCOMPARE(runCli(args + QStringList{"--point-width", "16", "--output", wideDir}, out, err), CliExitCode::Ok);
    QCOMPARE(readJsonFile(QDir(wideDir).filePath("batch_summary.json")).value("point_width_px").toDouble(), 16.0);
    QCOMPARE(rowOf(wideDir).value("faint_count").toInt(-1), 0);

    QCOMPARE(runCli(args + QStringList{"--scan-only"}, out, err), CliExitCode::Usage);
    QCOMPARE(runCli(args + QStringList{"--watch", "crossings"}, out, err), CliExitCode::Usage);
    QCOMPARE(runCli(args + QStringList{"--point-width", "0.2"}, out, err), CliExitCode::Usage);
}

// Feature-148: the same option finds faint meteors when the sky is watched.
void CliTests::faintSearchFindsMeteorsInTheSky()
{
    QTemporaryDir temp;
    const QString recording = temp.filePath("meteor.ser");
    {
        QFile file(recording);
        QVERIFY(file.open(QIODevice::WriteOnly));
        SerWriter writer(file);
        QString error;
        for (int i = 0; i < 240; ++i)
        {
            const Frame frame = picture(i, faintMeteor(150));
            if (i == 0) QVERIFY2(writer.start(frame, "TestCam", error, true), qPrintable(error));
            QVERIFY2(writer.append(frame, error), qPrintable(error));
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    const QString outputDir = temp.filePath("out");
    QVERIFY2(runCli({"SeleneWatchCli", "scan", recording, "--watch", "sky", "--k", "9", "--faint-search", "--output", outputDir}, out, err) == CliExitCode::Ok,
        qPrintable(errText));
    const QJsonObject row = readJsonFile(QDir(outputDir).filePath("batch_summary.json")).value("recordings").toArray().first().toObject();
    QCOMPARE(row.value("candidate_count").toInt(-1), 0);
    QCOMPARE(row.value("faint_count").toInt(-1), 1);
    QCOMPARE(row.value("clips_saved").toInt(-1), 1);
    QVERIFY2(outText.contains("1 possible faint meteor(s)"), qPrintable(outText));
    QFile evidence(QDir(outputDir).filePath(row.value("report_path").toString())), batch(QDir(outputDir).filePath("batch_report.html"));
    QVERIFY(evidence.open(QIODevice::ReadOnly) && batch.open(QIODevice::ReadOnly));
    QVERIFY(evidence.readAll().contains("id='faint-meteors'"));
    const QByteArray batchPage = batch.readAll();
    QVERIFY(batchPage.contains("Possible faint meteors") && batchPage.contains("#faint-meteors\""));
}

void CliTests::failedClipExportCanBeResumed()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString recording = temp.filePath("flash.ser");
    const QString outputDir = temp.filePath("output");
    QString error;
    QVERIFY2(writeSyntheticSer(recording, 320, 240, 240, 30.0, 22,
        {SyntheticPatch{210, 211, 100, 100, 5, 160}}, error), qPrintable(error));

    const QStringList args{"SeleneWatchCli", "scan", recording, "--k", "8", "--no-lunar-solve",
        "--disk-reserve-gib", "0", "--output", outputDir};
    bool blocked = false;
    QObject blockContext;
    // The timer runs in the CLI event loop after the session folder is created.
    // A file named clips makes the writer fail to create its clip directory.
    QTimer::singleShot(0, &blockContext, [&] {
        const QDir events(QDir(outputDir).filePath("events/moon"));
        const auto sessions = events.entryList({"session-*"}, QDir::Dirs);
        if (sessions.isEmpty()) return;
        QFile block(events.filePath(sessions.front() + "/clips"));
        blocked = block.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    });

    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    QCOMPARE(runCli(args, out, err), CliExitCode::Error);
    QVERIFY(blocked);
    const QString checkpoint = QDir(outputDir).filePath("batch_summary.json");
    const auto first = readJsonFile(checkpoint).value("recordings").toArray().first().toObject();
    QCOMPARE(first.value("status").toString(), QStringLiteral("error"));
    QCOMPARE(first.value("candidate_count").toInt(), 1);
    QCOMPARE(first.value("clips_saved").toInt(), 0);
    QCOMPARE(first.value("clips_not_saved").toInt(), 1);
    QVERIFY(first.value("error").toString().contains("could not create", Qt::CaseInsensitive));
    QVERIFY(QFileInfo::exists(QDir(outputDir).filePath(first.value("watch_folder").toString())));

    QCOMPARE(runCli(args + QStringList{"--resume"}, out, err), CliExitCode::Ok);
    const auto retried = readJsonFile(checkpoint).value("recordings").toArray();
    QCOMPARE(retried.size(), 1);
    QCOMPARE(retried.first().toObject().value("clips_saved").toInt(), 1);
}

void CliTests::crossingsDetectionAndObjectLimitsOnAvi()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString aviPath = temp.filePath(QStringLiteral("sunlit_crossing.avi"));
    // Bright sunlit background (~180 ADU) with a 6x6 (36 px) dark crossing at frames 90..92.
    QVERIFY(writeSyntheticY800Avi(aviPath, 128, 96, 120, 30, 180, {SyntheticPatch{90, 92, 60, 44, 6, -120}}));

    const QString outHit = temp.filePath(QStringLiteral("out_cross_hit"));
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", aviPath, "--watch", "crossings", "--scan-only",
            "--k", "12", "--min-pixels", "20", "--output", outHit
        }, out, err);
        QCOMPARE(rc, CliExitCode::Ok);
        const QJsonObject json = readJsonFile(QDir(outHit).filePath("batch_summary.json"));
        const QJsonObject rec = json.value("recordings").toArray().first().toObject();
        QVERIFY(rec.value("candidate_count").toInt() >= 1);
        const QJsonObject cand = rec.value("candidates").toArray().first().toObject();
        QCOMPARE(cand.value("change_kind").toString(), QStringLiteral("fall"));
        QCOMPARE(cand.value("trigger_frame_index").toInteger(), qint64{90});
    }

    // Tweaking --min-pixels above the 36-px object size filters out the shadow.
    const QString outFiltered = temp.filePath(QStringLiteral("out_cross_filtered"));
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", aviPath, "--watch", "crossings", "--scan-only",
            "--k", "12", "--min-pixels", "80", "--output", outFiltered
        }, out, err);
        QCOMPARE(rc, CliExitCode::Ok);
        const QJsonObject json = readJsonFile(QDir(outFiltered).filePath("batch_summary.json"));
        QCOMPARE(json.value("summary").toObject().value("candidates").toInt(), 0);
    }
}

void CliTests::autoTuneStaysJustAboveTheNoise()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QString error, outText, errText;
    QTextStream out(&outText), err(&errText);
    // Learning takes 3 s with --ref-time 1.0, which leaves 5 s of these 8 s for the measurement.
    const QString quiet = temp.filePath("quiet.ser"), flashing = temp.filePath("flashing.ser");
    QVERIFY2(writeSyntheticSer(quiet, 96, 72, 240, 30.0, 22, {}, error), qPrintable(error));
    std::vector<SyntheticPatch> flashes;
    for (int f = 100; f < 230; f += 15) flashes.push_back({f, f, 30 + f % 20, 25, 4, 200});
    QVERIFY2(writeSyntheticSer(flashing, 96, 72, 240, 30.0, 22, flashes, error), qPrintable(error));
    const auto run = [&](const QString& name, const QStringList& arguments) {
        outText.clear();
        errText.clear();
        const QString folder = temp.filePath(name);
        const int code = runCli(QStringList{"SeleneWatchCli"} + arguments + QStringList{"--ref-time", "1.0",
            "--auto-tune-seconds", "3.0", "--output", folder}, out, err);
        return std::pair{code, readJsonFile(QDir(folder).filePath("batch_summary.json"))};
    };
    const auto only = [](const QJsonObject& batch) { return batch.value("recordings").toArray().first().toObject(); };

    const auto [quietCode, quietBatch] = run("quiet", {"scan", quiet, "--scan-only", "--auto-tune-k"});
    QCOMPARE(quietCode, CliExitCode::Ok);
    const QJsonObject quietResult = only(quietBatch);
    QCOMPARE(quietResult.value("auto_tuned").toBool(), true);
    QCOMPARE(quietResult.value("used_min_pixels").toInt(), 8);
    QCOMPARE(quietResult.value("candidate_count").toInt(), 0);
    QCOMPARE(quietResult.value("noise_levels").toArray().size(), 5);
    const double k = quietResult.value("used_k").toDouble();
    QVERIFY2(k >= 3.5 && k < 6, qPrintable(QString::number(k)));

    // Flashes all through the measurement leave K where it is, and the scan finds every one of them.
    const auto [flashCode, flashBatch] = run("flashing", {"scan", flashing, "--scan-only", "--auto-tune-k"});
    QCOMPARE(flashCode, CliExitCode::Ok);
    const QJsonObject flashResult = only(flashBatch);
    QCOMPARE(flashResult.value("status").toString(), QStringLiteral("ok"));
    QVERIFY(std::abs(flashResult.value("used_k").toDouble() - k) <= 0.3);
    QCOMPARE(flashResult.value("candidate_count").toInt(), static_cast<int>(flashes.size()));

    // With the minimum patch, which is a choice for flashes only.
    const auto [patchCode, patchBatch] = run("patch", {"scan", flashing, "--scan-only", "--auto-tune-patch"});
    QCOMPARE(patchCode, CliExitCode::Ok);
    const QJsonObject patchResult = only(patchBatch);
    const int patch = patchResult.value("used_min_pixels").toInt();
    QVERIFY2(patch >= 4 && patch < 8, qPrintable(QString::number(patch)));
    QCOMPARE(patchResult.value("tuned_min_pixels").toInt(), patch);
    QCOMPARE(run("crossings", {"scan", quiet, "--watch", "crossings", "--auto-tune-patch"}).first, CliExitCode::Usage);

    // A later batch takes over both.
    const auto [reuseCode, reuseBatch] = run("reuse", {"scan", flashing, "--scan-only", "--auto-tune-patch", "--k", "20",
        "--k-from", QDir(temp.filePath("patch")).filePath("batch_summary.json")});
    QCOMPARE(reuseCode, CliExitCode::Ok);
    QCOMPARE(only(reuseBatch).value("reused_k").toBool(), true);
    QCOMPARE(only(reuseBatch).value("used_k"), patchResult.value("used_k"));
    QCOMPARE(only(reuseBatch).value("used_min_pixels").toInt(), patch);
    // The two belong together, also without the option that measured them, as the batch window asks for it.
    const QString patchSummary = QDir(temp.filePath("patch")).filePath("batch_summary.json");
    const auto [pairCode, pairBatch] = run("pair", {"scan", flashing, "--scan-only", "--min-pixels", "8", "--k-from", patchSummary});
    QCOMPARE(pairCode, CliExitCode::Ok);
    QCOMPARE(only(pairBatch).value("used_k"), patchResult.value("used_k"));
    QCOMPARE(only(pairBatch).value("used_min_pixels").toInt(), patch);
    QCOMPARE(only(pairBatch).value("candidate_count"), patchResult.value("candidate_count"));
    // A patch that the limits of this scan do not allow is told, not scanned.
    const auto [smallCode, smallBatch] = run("small", {"scan", flashing, "--scan-only", "--min-pixels", "2", "--max-pixels", "3", "--k-from", patchSummary});
    QCOMPARE(smallCode, CliExitCode::Error);
    QVERIFY2(only(smallBatch).value("error").toString().contains("larger than --max-pixels 3"), qPrintable(outText + errText));

    // The noise alone, without a scan.
    QCOMPARE(run("tune", {"tune", quiet}).first, CliExitCode::Ok);
    QVERIFY2(outText.contains("recommended K="), qPrintable(outText));

    // One recording measured for another.
    const QString flash = temp.filePath("flash.ser");
    QVERIFY2(writeSyntheticSer(flash, 96, 72, 120, 30.0, 22, {SyntheticPatch{90, 91, 40, 30, 5, 160}}, error), qPrintable(error));
    const auto [fromCode, fromBatch] = run("from", {"scan", flash, "--scan-only", "--tune-from", quiet, "--json"});
    QCOMPARE(fromCode, CliExitCode::Ok);
    QCOMPARE(only(fromBatch).value("used_k").toDouble(), k);
    const QJsonDocument parsed = QJsonDocument::fromJson(outText.toUtf8());
    QVERIFY2(parsed.isObject(), qPrintable(outText));
    QVERIFY(parsed.object().value("summary").toObject().value("candidates").toInt() >= 1);

    // Too short to measure: `tune` and --tune-from say so.
    const QString shortFile = temp.filePath("short.ser");
    QVERIFY2(writeSyntheticSer(shortFile, 96, 72, 120, 30.0, 22, {}, error), qPrintable(error));
    QCOMPARE(run("tune short", {"tune", shortFile}).first, CliExitCode::Error);
    QCOMPARE(run("from short", {"scan", flash, "--tune-from", shortFile}).first, CliExitCode::Error);
    QVERIFY2(errText.contains("at least 100 are needed"), qPrintable(errText));

    // --tune-once takes the first recording that can be measured, also when the batch is resumed before it came.
    QCOMPARE(run("once", {"scan", shortFile, "--scan-only", "--tune-once"}).first, CliExitCode::Ok);
    const auto [onceCode, onceBatch] = run("once", {"scan", shortFile, quiet, flashing, "--scan-only", "--tune-once", "--resume"});
    QVERIFY2(onceCode == CliExitCode::Ok, qPrintable(errText));
    QHash<QString, QJsonObject> once;
    for (const QJsonValue& row : onceBatch.value("recordings").toArray())
        once[QFileInfo(row["input_path"].toString()).baseName()] = row.toObject();
    QCOMPARE(once.size(), 3);
    QCOMPARE(once["short"].value("used_k").toDouble(), 6.0);
    QVERIFY(!once["short"].value("auto_tuned").toBool());
    const double shared = onceBatch.value("shared_calibration").toObject().value("chosen_k").toDouble();
    QVERIFY(shared >= 3.5 && shared < 6);
    for (const char* name : {"quiet", "flashing"}) QCOMPARE(once[name].value("used_k").toDouble(), shared);
}

void CliTests::recursiveBatchResumeAndCorruptFileResilience()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QDir inputRoot(temp.filePath(QStringLiteral("archive")));
    QVERIFY(inputRoot.mkpath("sub"));
    const QString outputDir = temp.filePath(QStringLiteral("batch_out"));

    QString serErr;
    QVERIFY2(writeSyntheticSer(inputRoot.filePath("quiet1.ser"), 96, 72, 100, 30.0, 22, {}, serErr), qPrintable(serErr));
    QVERIFY2(writeSyntheticSer(inputRoot.filePath("sub/flash1.ser"), 96, 72, 120, 30.0, 22,
        {SyntheticPatch{90, 91, 40, 30, 5, 160}}, serErr), qPrintable(serErr));
    {
        QFile bad(inputRoot.filePath("corrupt.ser"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("not a valid SER file");
    }

    // The bad recording sorts first, and the valid files still finish cleanly.
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", inputRoot.path(), "-r", "--watch", "flashes",
            "--scan-only", "--k", "8", "--output", outputDir
        }, out, err);
        QCOMPARE(rc, CliExitCode::Error);
        const QJsonObject json = readJsonFile(QDir(outputDir).filePath("batch_summary.json"));
        QCOMPARE(json.value("summary").toObject().value("ok").toInt(), 2);
        QCOMPARE(json.value("summary").toObject().value("errors").toInt(), 1);
        QVERIFY(json.value("summary").toObject().value("candidates").toInt() >= 1);
    }

    // Repair the first file. The completed rows that sort after it must be
    // present in the on-disk checkpoint as soon as the repaired row is written.
    QVERIFY2(writeSyntheticSer(inputRoot.filePath("corrupt.ser"), 96, 72, 100, 30.0, 22, {}, serErr), qPrintable(serErr));
    {
        QString outText, errText;
        QTextStream out(&outText), err(&errText);
        const int rc = runCli({
            "SeleneWatchCli", "scan", inputRoot.path(), "-r", "--watch", "flashes",
            "--scan-only", "--k", "8", "--resume", "--output", outputDir
        }, out, err);
        QCOMPARE(rc, CliExitCode::Ok);
        QVERIFY2(outText.contains("SKIP (resumed ok)"), qPrintable(outText));

        const QJsonObject json = readJsonFile(QDir(outputDir).filePath("batch_summary.json"));
        QCOMPARE(json.value("summary").toObject().value("recordings").toInt(), 3);
        QCOMPARE(json.value("summary").toObject().value("ok").toInt(), 3);
        QCOMPARE(json.value("summary").toObject().value("errors").toInt(), 0);
        // Candidates from the resumed sub/flash1.ser must still be preserved in the merged report!
        QVERIFY(json.value("summary").toObject().value("candidates").toInt() >= 1);
    }

    // An interruption after committing JSON can leave the other reports missing.
    const QDir output(outputDir);
    for (const QString& name : {QStringLiteral("batch_report.html"), QStringLiteral("batch_summary.csv"),
             QStringLiteral("batch_candidates.csv")})
        QVERIFY(QFile::remove(output.filePath(name)));
    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    QCOMPARE(runCli({"SeleneWatchCli", "scan", inputRoot.path(), "--recursive", "--scan-only", "--k", "8",
        "--resume", "--output", outputDir}, out, err), CliExitCode::Ok);
    QCOMPARE(outText.count("SKIP (resumed ok)"), 3);
    QVERIFY(output.exists("batch_report.html"));
    QVERIFY(output.exists("batch_summary.csv"));
    QVERIFY(output.exists("batch_candidates.csv"));
}

void CliTests::resumeRejectsDifferentSettingsAndRescansReplacedInput()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString recording = temp.filePath("flash.ser");
    const QString outputDir = temp.filePath("output");
    const QString summary = QDir(outputDir).filePath("batch_summary.json");
    QString error;
    QVERIFY2(writeSyntheticSer(recording, 96, 72, 120, 30.0, 22,
        {SyntheticPatch{90, 91, 40, 30, 5, 160}}, error), qPrintable(error));

    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    const QStringList args{"SeleneWatchCli", "scan", recording, "--output", outputDir};
    QCOMPARE(runCli(args + QStringList{"--scan-only", "--k", "8"}, out, err), CliExitCode::Ok);
    const QJsonObject original = readJsonFile(summary);
    QCOMPARE(original.value("summary").toObject().value("candidates").toInt(), 1);

    const std::vector<QStringList> incompatible{
        {"--k", "8", "--no-lunar-solve"},
        {"--scan-only", "--k", "8", "--watch", "crossings"},
        {"--scan-only", "--k", "9"},
        {"--scan-only", "--k", "8", "--fallback-fps", "12"}
    };
    for (const auto& flags : incompatible)
    {
        QCOMPARE(runCli(args + flags + QStringList{"--resume"}, out, err), CliExitCode::Error);
        QVERIFY(errText.contains("Use a new --output directory"));
        QCOMPARE(readJsonFile(summary), original);
    }

    // The replacement has the same size, so only its modification time differs.
    const QFileInfo originalInput(recording);
    const auto oldTime = originalInput.lastModified();
    const auto oldSize = originalInput.size();
    QVERIFY2(writeSyntheticSer(recording, 96, 72, 120, 30.0, 22, {}, error), qPrintable(error));
    QFile replaced(recording);
    QVERIFY(replaced.open(QIODevice::ReadWrite));
    QVERIFY(replaced.setFileTime(oldTime.addSecs(-60), QFileDevice::FileModificationTime));
    replaced.close();
    QCOMPARE(QFileInfo(recording).size(), oldSize);
    QCOMPARE(runCli(args + QStringList{"--scan-only", "--k", "8", "--resume"}, out, err), CliExitCode::Ok);
    const auto rescanned = readJsonFile(summary).value("summary").toObject();
    QCOMPARE(rescanned.value("recordings").toInt(), 1);
    QCOMPARE(rescanned.value("candidates").toInt(), 0);
    QVERIFY(!outText.contains("SKIP (resumed ok)"));
}

void CliTests::resumeReusesTuneOnceCalibration()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString quiet = temp.filePath("a_quiet.ser");
    const QString noisy = temp.filePath("b_noisy.ser");
    const QString outputDir = temp.filePath("output");
    const QString summary = QDir(outputDir).filePath("batch_summary.json");
    QString error;
    QVERIFY2(writeSyntheticSer(quiet, 96, 72, 240, 30.0, 22, {}, error), qPrintable(error));
    std::vector<SyntheticPatch> spikes;
    for (int frame = 100; frame < 230; frame += 15)
        spikes.push_back({frame, frame, 40, 30, 5, 160});
    QVERIFY2(writeSyntheticSer(noisy, 96, 72, 240, 30.0, 22, spikes, error), qPrintable(error));

    QString outText, errText;
    QTextStream out(&outText), err(&errText);
    const QStringList args{"SeleneWatchCli", "scan", quiet, "--scan-only", "--tune-once", "--ref-time", "1.0",
        "--auto-tune-seconds", "3.0", "--output", outputDir};
    QCOMPARE(runCli(args, out, err), CliExitCode::Ok);
    const auto calibration = readJsonFile(summary).value("shared_calibration").toObject();
    QVERIFY(calibration.value("chosen_k").toDouble() > 0);
    QVERIFY(!calibration.value("noise_levels").toArray().isEmpty());

    QCOMPARE(runCli(args + QStringList{noisy, "--resume"}, out, err), CliExitCode::Ok);
    const auto resumed = readJsonFile(summary);
    QCOMPARE(resumed.value("shared_calibration").toObject(), calibration);
    const auto results = resumed.value("recordings").toArray();
    QCOMPARE(results.size(), 2);
    const auto noisyResult = results.last().toObject();
    QCOMPARE(noisyResult.value("used_k"), calibration.value("chosen_k"));
    QCOMPARE(noisyResult.value("noise_levels"), calibration.value("noise_levels"));
    QVERIFY(noisyResult.value("candidate_count").toInt() > 0);

    QVERIFY2(writeSyntheticSer(quiet, 96, 72, 241, 30.0, 22, {}, error), qPrintable(error));
    QCOMPARE(runCli(args + QStringList{noisy, "--resume"}, out, err), CliExitCode::Error);
    QVERIFY(errText.contains("calibration recording changed"));
    QCOMPARE(readJsonFile(summary), resumed);
}

void CliTests::batchReportLinksSourceFilesAndKFromReusesPriorK()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString serPath = temp.filePath("a_flash.ser");
    const QString aviPath = temp.filePath("b_quiet.avi");
    QString error;
    QVERIFY2(writeSyntheticSer(serPath, 96, 72, 120, 30.0, 22,
        {SyntheticPatch{90, 91, 40, 30, 5, 160}}, error), qPrintable(error));
    QVERIFY(writeSyntheticY800Avi(aviPath, 96, 72, 60, 30, 22, {}));

    const QString pass1Out = temp.filePath("pass1");
    const QString pass2Out = temp.filePath("pass2");
    QString outText, errText;
    QTextStream out(&outText), err(&errText);

    // Pass 1: scan-only with explicit K=7.5.
    QCOMPARE(runCli({"SeleneWatchCli", "scan", serPath, aviPath, "--scan-only", "--k", "7.5",
        "--output", pass1Out}, out, err), CliExitCode::Ok);

    // Scan-only HTML report and per-recording pages link directly to the source SER/AVI files.
    auto readText = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString batchHtml = readText(QDir(pass1Out).filePath("batch_report.html"));
    QVERIFY(batchHtml.contains("Open SER"));
    QVERIFY(batchHtml.contains("Open AVI"));
    QVERIFY(batchHtml.contains("Show in folder"));
    QVERIFY(batchHtml.contains("data-batch=\"batch_summary.json\""));
    QVERIFY(batchHtml.contains("a.dataset.batch"));
    QString badLink;
    QVERIFY2(everyCliReportLinkOpensInNewTab(batchHtml, &badLink), qPrintable(badLink));

    const QDir recReports(QDir(pass1Out).filePath("recording-reports"));
    const QStringList pages = recReports.entryList({"*.html"}, QDir::Files);
    QCOMPARE(pages.size(), 2);
    for (const QString& page : pages)
    {
        const QString pageHtml = readText(recReports.filePath(page));
        QVERIFY(pageHtml.contains("data-batch=\"../batch_summary.json\""));
        QVERIFY(pageHtml.contains("Show in folder"));
        QVERIFY(pageHtml.contains("Open SER") || pageHtml.contains("Open AVI"));
        QVERIFY2(everyCliReportLinkOpensInNewTab(pageHtml, &badLink), qPrintable(badLink));
    }

    // Pass 2: reuse per-recording K from Pass 1 (skipping auto-tune even though --auto-tune-k is on,
    // and overriding the configured --k=15 for unchanged recordings).
    const QString pass1Summary = QDir(pass1Out).filePath("batch_summary.json");
    outText.clear();
    errText.clear();
    QCOMPARE(runCli({"SeleneWatchCli", "scan", serPath, "--no-lunar-solve", "--k", "15",
        "--auto-tune-k", "--auto-tune-seconds", "20", "--k-from", pass1Summary,
        "--output", pass2Out}, out, err), CliExitCode::Ok);
    const QJsonObject pass2 = readJsonFile(QDir(pass2Out).filePath("batch_summary.json"));
    const QJsonArray pass2Rows = pass2.value("recordings").toArray();
    QCOMPARE(pass2Rows.size(), 1);
    const QJsonObject row = pass2Rows.at(0).toObject();
    QCOMPARE(row.value("status").toString(), QStringLiteral("ok"));
    QCOMPARE(row.value("used_k").toDouble(), 7.5);
    QCOMPARE(row.value("reused_k").toBool(), true);
    QCOMPARE(row.value("auto_tuned").toBool(), false);
    QCOMPARE(row.value("candidate_count").toInt(), 1);
    QCOMPARE(row.value("clips_saved").toInt(), 1);
    QVERIFY(readText(QDir(pass2Out).filePath("batch_report.html")).contains("(reused)"));

    // Invalid --k-from usage is rejected cleanly.
    QCOMPARE(runCli({"SeleneWatchCli", "tune", serPath, "--k-from", pass1Summary}, out, err), CliExitCode::Usage);
    QCOMPARE(runCli({"SeleneWatchCli", "scan", serPath, "--scan-only", "--k-from", temp.filePath("missing.json"),
        "--output", temp.filePath("pass3")}, out, err), CliExitCode::Error);
}

void CliTests::batchSummarySharedRowsPreserveStatusAndIdentityRules()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString recPath = temp.filePath("sample.ser");
    QFile recFile(recPath);
    QVERIFY(recFile.open(QIODevice::WriteOnly));
    recFile.write("0123456789abcdef");
    recFile.close();

    const BatchFileIdentity id = batchFileIdentity(recPath);
    QCOMPARE(id.canonicalKey, normalizePathKey(recPath));
    QCOMPARE(id.sizeBytes, qint64{16});

    // 1. Dialog-written batch-k-from.json round-trips cleanly and checks size/mtime.
    const QString dialogJson = temp.filePath("batch-k-from.json");
    QString err;
    QVERIFY2(writeBatchKRows(dialogJson, {BatchKRow{recPath, id, 8.25, 5}}, err), qPrintable(err));

    std::map<QString, BatchKRow> loaded;
    QString sha;
    QVERIFY2(readBatchKRows(dialogJson, loaded, &sha, err, false), qPrintable(err));
    QVERIFY(!sha.isEmpty());
    QVERIFY(matchBatchKRow(loaded, id));
    QCOMPARE(matchBatchKRow(loaded, id)->usedK, 8.25);
    QCOMPARE(matchBatchKRow(loaded, id)->tunedMinPixels, 5);

    BatchFileIdentity changedSize = id;
    changedSize.sizeBytes += 1;
    QVERIFY(!matchBatchKRow(loaded, changedSize).has_value());

    BatchFileIdentity changedMtime = id;
    changedMtime.modifiedUtcMs += 1000;
    QVERIFY(!matchBatchKRow(loaded, changedMtime).has_value());

    // 2. Legacy row without a status field: CLI (--k-from, allowMissingStatus=true) accepts it,
    // while strict/dialog status=="ok" reading (allowMissingStatus=false) rejects it.
    const QString legacyJson = temp.filePath("legacy-k.json");
    {
        QFile f(legacyJson);
        QVERIFY(f.open(QIODevice::WriteOnly));
        const QJsonObject payload{{QStringLiteral("recordings"), QJsonArray{
            QJsonObject{
                {QStringLiteral("input_path"), recPath},
                {QStringLiteral("used_k"), 6.75},
            },
            QJsonObject{
                {QStringLiteral("input_path"), temp.filePath("failed.ser")},
                {QStringLiteral("status"), QStringLiteral("needs_manual_k")},
                {QStringLiteral("used_k"), 9.5},
            },
        }}};
        f.write(QJsonDocument(payload).toJson(QJsonDocument::Indented));
    }
    std::map<QString, BatchKRow> cliLegacy;
    QVERIFY2(readBatchKRows(legacyJson, cliLegacy, nullptr, err, /*allowMissingStatus=*/true), qPrintable(err));
    QCOMPARE(cliLegacy.size(), size_t{1});
    QVERIFY(matchBatchKRow(cliLegacy, id));
    QCOMPARE(matchBatchKRow(cliLegacy, id)->usedK, 6.75); // sizeBytes==-1 legacy row still matches by key.

    std::map<QString, BatchKRow> strictLegacy;
    QVERIFY2(readBatchKRows(legacyJson, strictLegacy, nullptr, err, /*allowMissingStatus=*/false), qPrintable(err));
    QVERIFY(strictLegacy.empty());

    // readBatchSummaryRows preserves the raw status string so BatchScanDialog only caches status=="ok".
    std::map<QString, BatchSummaryRow> summaryRows;
    QVERIFY2(readBatchSummaryRows(legacyJson, summaryRows, err), qPrintable(err));
    QCOMPARE(summaryRows.size(), size_t{2});
    QVERIFY(summaryRows.at(id.canonicalKey).status.isEmpty());
    QCOMPARE(summaryRows.at(normalizePathKey(temp.filePath("failed.ser"))).status, QStringLiteral("needs_manual_k"));
}

QTEST_MAIN(CliTests)
#include "cli_tests.moc"
