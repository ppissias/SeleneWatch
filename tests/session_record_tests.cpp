#include "watch_folders.h"
#include <future>
#include "guiding/lock_tracker.h"
#include "session/clock_check.h"
#include "recording/metadata_text.h"
#include <algorithm>
#include "recording/clip_overview.h"
#include "recording/event_writer.h"
#include "recording/frame_timing.h"
#include "recording/flash_neighbours.h"
#include <QtCore/QJsonArray>
#include "recording/nightly_report.h"
#include "recording/output_paths.h"
#include "recording/recording_writer.h"
#include "recording/ser_reader.h"
#include "recording/ser_writer.h"
#include "recording/spot_checks.h"
#include "detection/target_defaults.h"
#include "detector_observation.h"
#include "session/session.h"
#include "sources/recording_source.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QScopeGuard>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimeZone>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <atomic>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <random>
#include <thread>
#include <tuple>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

namespace {

using namespace std::chrono;

constexpr uint64_t kGiB = uint64_t{1024} * 1024 * 1024;

// A sharpness limit taken from tonight's width, as a share of the light.
SharpnessLimit widthLimit(double share)
{
    SharpnessLimit limit;
    limit.share = share;
    limit.widthKnown = true;
    return limit;
}

system_clock::time_point timeOf(uint64_t index)
{
    return system_clock::time_point{} + seconds{1'790'000'000} + milliseconds{static_cast<int64_t>(index) * 33};
}

// A 64 x 48 Mono8 frame with noise, and a 3 x 3 flash when asked.
FramePtr makeFrame(uint64_t index, std::mt19937& random, bool flash = false)
{
    auto frame = std::make_shared<Frame>();
    frame->width = 64; frame->height = 48; frame->frameIndex = index;
    frame->timestamp = timeOf(index);
    frame->steadyTimestamp = steady_clock::time_point{} + milliseconds{static_cast<int64_t>(index) * 33};
    frame->testSource = true;
    std::normal_distribution<double> noise(0, 2);
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 64; ++x)
        {
            const double value = 100 + noise(random) + (flash && x >= 30 && x < 33 && y >= 20 && y < 23 ? 80 : 0);
            frame->data.push_back(static_cast<uint8_t>(std::clamp(std::lround(value), 0L, 255L)));
        }
    return frame;
}

// A SER file of count frames, a flash on flashFrame when it is not negative.
QString makeRecording(const QString& folder, int count, int flashFrame)
{
    const QString path = QDir(folder).filePath("input.ser");
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite)) return {};
    SerWriter writer(file);
    QString error;
    std::mt19937 random(41);
    for (int i = 0; i < count; ++i)
    {
        const auto frame = makeFrame(static_cast<uint64_t>(i), random, i == flashFrame);
        if (i == 0 && !writer.start(*frame, "TEST: constructed session record", error)) return {};
        if (!writer.append(*frame, error)) return {};
    }
    return writer.finish(error) ? path : QString();
}

QString contents(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll());
}

// The one recording folder under an output root.
QDir recordingFolder(const QString& outputRoot)
{
    const QDir recordings(QDir(outputRoot).filePath("recordings"));
    const QStringList names = recordings.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    return names.size() == 1 ? QDir(recordings.filePath(names.front())) : QDir();
}

#ifdef _WIN32
// An SNTP server on this computer whose clock runs offsetMs ahead of the PC's.
class TestNtpServer
{
public:
    explicit TestNtpServer(double offsetMs, uint8_t stratum = 2) : offsetMs_(offsetMs), stratum_(stratum)
    {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
        socket_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address));
        int length = sizeof(address);
        getsockname(socket_, reinterpret_cast<sockaddr*>(&address), &length);
        port_ = ntohs(address.sin_port);
        const DWORD wait = 200;
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof(wait));
        thread_ = std::jthread([this](std::stop_token stop) { serve(stop); });
    }
    ~TestNtpServer()
    {
        thread_.request_stop();
        thread_.join();
        closesocket(socket_);
        WSACleanup();
    }
    [[nodiscard]] uint16_t port() const { return port_; }

private:
    void serve(const std::stop_token& stop)
    {
        while (!stop.stop_requested())
        {
            uint8_t packet[48]{};
            sockaddr_in from{};
            int length = sizeof(from);
            const int received = recvfrom(socket_, reinterpret_cast<char*>(packet), sizeof(packet), 0,
                reinterpret_cast<sockaddr*>(&from), &length);
            if (received < 48) continue;
            uint8_t reply[48]{};
            reply[0] = 0x24; // Version 4, server.
            reply[1] = stratum_;
            std::copy_n(packet + 40, 8, reply + 24); // Their transmit time is our origin.
            const auto now = system_clock::now() + duration_cast<system_clock::duration>(duration<double, std::milli>(offsetMs_));
            const auto since = now.time_since_epoch();
            const auto whole = duration_cast<seconds>(since);
            const uint64_t value = ((static_cast<uint64_t>(whole.count()) + 2'208'988'800ULL) << 32)
                | static_cast<uint64_t>(duration<double>(since - whole).count() * 4294967296.0);
            for (int i = 0; i < 8; ++i) reply[32 + i] = reply[40 + i] = static_cast<uint8_t>(value >> (56 - 8 * i));
            sendto(socket_, reinterpret_cast<const char*>(reply), sizeof(reply), 0, reinterpret_cast<sockaddr*>(&from), length);
        }
    }
    double offsetMs_;
    uint8_t stratum_;
    SOCKET socket_{INVALID_SOCKET};
    uint16_t port_{0};
    std::jthread thread_;
};
#endif

} // namespace

// Feature-14: the full session record.
class SessionRecordTest : public QObject
{
    Q_OBJECT
private slots:
    void flashNeighboursFollowTheMoonAndExcludeTheTrigger()
    {
        std::mt19937 random(431);
        std::vector<FramePtr> frames;
        // A textured field translates one pixel to the right for the tail.
        // The trigger is much brighter than the companion.
        const std::array<int, 7> light{0, 7, 16, 110, 30, 15, 7};
        for (int d = -40; d <= 40; ++d)
        {
            auto f = std::make_shared<Frame>(*makeFrame(100 + d, random));
            const int dx = d >= 1 && d <= 3 ? 1 : 0;
            for (int y = 0; y < 48; ++y)
                for (int x = 0; x < 64; ++x)
                {
                    auto& sample = f->data[static_cast<size_t>(64 * y + x)];
                    const int u = x - dx - 31, v = y - 23;
                    if (std::abs(u) > 13 || std::abs(v) > 13)
                        sample += static_cast<uint8_t>(((x - dx + 65) * (y + 17) * 47) % 103);
                    if (std::abs(d) <= 3)
                        sample += static_cast<uint8_t>(light[d + 3] * std::exp(-0.31 * (u*u + v*v)));
                }
            frames.push_back(f);
        }
        ClipTrigger trigger;
        trigger.triggerFrameIndex = 100;
        trigger.peakX = 31;
        trigger.peakY = 23;
        const auto result = flashNeighbours(frames, trigger);
        QCOMPARE(result["support"].toString(), QString("bright"));
        QVERIFY(result["bump"].toBool());
        QVERIFY(result["fading"].toBool());
        QCOMPARE(result["controls"].toInt(), 68);
        const auto sequence = result["sequence"].toArray();
        QCOMPARE(sequence.size(), 7);
        QCOMPARE(sequence[4].toObject()["frame"].toString(), QString("101"));
        QVERIFY(std::abs(sequence[4].toObject()["dx"].toDouble() - 1) < 0.6);
        // The aligned surface row and its shared display range are stored too.
        const auto surface = result["surface"].toArray();
        QCOMPARE(surface.size(), 7);
        for (const QJsonValue& tile : surface)
            QCOMPARE(tile.toArray().size(), 289);
        QVERIFY(result["surfaceHigh"].toDouble() > result["surfaceLow"].toDouble());
        for (int side : {-1, 1})
        {
            const auto stack = result[side < 0 ? "before" : "after"].toArray();
            QCOMPARE(stack.size(), 289);
            for (int p = 0; p < stack.size(); ++p)
            {
                double mean = 0;
                for (int k = 1; k <= 3; ++k)
                    mean += sequence[3 + k * side].toObject()["tile"].toArray()[p].toDouble() / 3;
                QVERIFY(std::abs(stack[p].toDouble() - mean) < 0.101);
            }
        }
        trigger.peakX = 1;
        QCOMPARE(flashNeighbours(frames, trigger)["support"].toString(), QString("unavailable"));
        trigger.peakX = 31;
        frames.erase(frames.begin() + 42);
        QCOMPARE(flashNeighbours(frames, trigger)["support"].toString(), QString("unavailable"));
    }

    void processingTracksFrameBudgetAndRecovery();
    void processingSeparatesCameraLossAndUnpacedPlayback();
    void aRecordingKeepsTheLinesAboutGuiding();
    void anOccultationSaysWhatIsKnown();
    void theTermsOfTheTimeStaySeparate();
    void consecutiveRecordingsKeepTheirOwnWatch();
    void aScheduledRecordingTakesEveryFrameInItsSpan();
    void aStoppedScheduledRecordingStaysStopped_data();
    void aStoppedScheduledRecordingStaysStopped();
    void aRunningRecordingKeepsItsEnd_data();
    void aRunningRecordingKeepsItsEnd();
    void aScheduleCanBelongToPreview();
    void aRecordingStartedByTheObserverIsComplete();
    void finalizingSessionBlocksTheNextStart();
    void aSlowDiskStopsTheRecordingWithoutLosingFrames();
    void theDiskReserveStopsTheRecording();
    void aRecordingWithoutItsLogsIsNotComplete_data();
    void aRecordingWithoutItsLogsIsNotComplete();
    void aRecordingCanBeReadBeforeItIsFinished();
    void frameIntervalsAreMeasured();
    void theClockIsComparedWithAnNtpServer();
    void aFlashWatchIsWarnedAboutAnUncheckedClock();
    void aSpotIsMeasuredOnTheFramesAroundIt();
    void uncertainFlashEvidenceStaysVisible();
    void injectedFlashesByTheGlareAreNeverSensorHits();
    void theSiteIsRecordedEverywhere();
    void previewRecordingWithFrameLimitWritesExactFramesWithoutCandidates();
    void undatedReplayRecordingUsesCurrentUtcFolderAndLeavesSerUndated();
    void outputPathsAndValidationSeparateModesAndDetectIssues();
    void nightlyReportIncludesInlineAnimatedGifControls();
    void nightlyReportShowsSetupStreamHealthTimelapseAndMultiHourGuiding();
    void eventWriterPreviewFailureStillSavesEvidenceAndMarksComplete();
    void recordingWriterLocalLunarAtlasOverlayUsesLocalAttribution();
    void aRecoveredClipFollowsItsWatch();
    void everyOwnClipHasOneOutcome();
};

// Done-when items 1 and 2: by frame time, on a played file, with a clip in it.
void SessionRecordTest::processingTracksFrameBudgetAndRecovery()
{
    using Level = ProcessingReading::Level;
    ProcessingMonitor monitor;
    auto now = ProcessingMonitor::Clock::time_point{};
    auto feed = [&](int count, double work, int interval = 10) {
        for (int i = 0; i < count; ++i)
        {
            now += milliseconds(interval);
            monitor.record(now, {FrameCadence::Kind::Synthetic, 10}, {work, 1, 4, 1}, {});
        }
        return monitor.reading(now);
    };
    QCOMPARE(feed(60, 8).level, Level::Measuring);
    QCOMPARE(feed(100, 8).level, Level::High);
    const auto slow = feed(500, 11, 12);
    QVERIFY(slow.behind);
    QCOMPARE(slow.level, Level::Near);
    QCOMPARE(slow.loadPercent, 110.0);
    QCOMPARE(slow.p95Ms, 11.0);
    QCOMPARE(slow.mean.fits, 1.0);
    QCOMPARE(feed(550, 8.7).level, Level::Near);
    QCOMPARE(feed(550, 8).level, Level::High);
    QCOMPARE(feed(550, 3).level, Level::Normal);
    QVERIFY(monitor.totals().nearSeconds > 5);
    QCOMPARE(monitor.totals().peakPercent, 110.0);
    QCOMPARE(monitor.reading(now + seconds(4)).level, Level::Measuring);
    monitor.clearWindow();
    QCOMPARE(monitor.reading(now).level, Level::Measuring);
    QVERIFY(monitor.totals().frames > 0);
    monitor.reset();
    QCOMPARE(monitor.totals().frames, uint64_t{0});
}

void SessionRecordTest::processingSeparatesCameraLossAndUnpacedPlayback()
{
    using Level = ProcessingReading::Level;
    ProcessingMonitor monitor;
    auto now = ProcessingMonitor::Clock::time_point{};
    for (uint64_t drops : {12, 14, 0, 1})
    {
        now += seconds(3);
        monitor.record(now, {}, {2700}, drops);
    }
    const auto camera = monitor.reading(now);
    QCOMPARE(camera.level, Level::Near);
    QCOMPARE(camera.recentDrops, uint64_t{3});
    QCOMPARE(camera.loadPercent, 90.0);
    QVERIFY(!camera.behind);
    const double budget = monitor.totals().budgetMs;
    for (int i = 0; i < 10; ++i)
    {
        now += milliseconds(250);
        monitor.record(now, {FrameCadence::Kind::FastPlayback}, {250}, {});
    }
    QCOMPARE(monitor.reading(now).level, Level::Unpaced);
    QCOMPARE(monitor.reading(now).recentDrops, uint64_t{0});
    QCOMPARE(monitor.totals().budgetMs, budget);
    QCOMPARE(monitor.reading(now).mean.total, 250.0);
}

namespace {
OccultationNote exampleNote()
{
    using namespace std::chrono;
    OccultationNote note;
    note.star.name = "UCAC4 380-168166";
    note.star.catalogue = "Gaia DR3 6825871562325364608";
    note.star.source = "VizieR";
    note.star.raDeg = 325.1;
    note.star.decDeg = -14.1;
    note.star.year = 2016;
    note.star.magnitude = 12.25;
    note.star.neighbours = {{6.5, 14.2}};
    note.predicted = sys_days{year{2026} / 12 / 31} + hours{22};
    note.from = *note.predicted - minutes{2};
    note.until = *note.predicted + minutes{2};
    note.exposureSeconds = 0.08;
    note.settings = "gain 300, 640 x 480";
    return note;
}
}

// Feature-144: what is known about an occultation stands beside its video from the first frame on.
void SessionRecordTest::anOccultationSaysWhatIsKnown()
{
    QTemporaryDir temp;
    std::vector<RecordingWriter::Status> ended;
    RecordingWriter writer([&](const RecordingWriter::Status& status) { ended.push_back(status); });
    std::mt19937 random(7);
    RecordingWriter::Start start;
    start.folder = temp.path();
    start.queueBytes = 1 << 20;
    start.occultation = exampleNote();
    start.occultation->test = true;
    writer.setOccultation(exampleNote()); // Nothing runs: nothing happens.
    QVERIFY(writer.start(start, makeFrame(1, random)));
    writer.waitIdle();
    QTRY_VERIFY(!writer.status().name.isEmpty());
    const QDir folder(temp.filePath(writer.status().name));
    QTRY_VERIFY(folder.exists("occultation.txt"));
    const QString early = contents(folder.filePath("occultation.txt"));
    QVERIFY(early.startsWith("test: ") && early.contains("star: UCAC4 380-168166") && early.contains("star_magnitude: 12.25"));
    QVERIFY(early.contains("6.5 arcsec away, magnitude 14.2") && early.contains("the star was not looked for in the picture"));
    QVERIFY(!early.contains("coverage:"));

    // Marked during the recording, and still a test.
    OccultationNote marked = exampleNote();
    marked.field = makeFrame(2, random);
    marked.solution = StarSolution{325.1, -14.1, 1.5, 90, false};
    marked.solvedAt = *marked.predicted;
    marked.solvedExposure = 1;
    marked.place = {8, 6};
    marked.identified = true;
    marked.compared = 12;
    marked.seen = {{2, {8, 6}, "the other stars"}};
    marked.exposureSeconds = 99; // The recording keeps its own.
    writer.setOccultation(marked);
    QVERIFY(writer.push(makeFrame(2, random)));
    writer.stop("the scheduled end");
    writer.waitIdle();
    QCOMPARE(ended.size(), size_t{1});
    QVERIFY(ended[0].occultationProblem.isEmpty());
    const QString text = contents(folder.filePath("occultation.txt"));
    QVERIFY2(text.contains("mark: identified") && text.contains("stars_compared: 12") && text.contains("star_in_frame: 2 x 8.0 y 6.0"), qPrintable(text));
    QVERIFY(text.startsWith("test: ") && text.contains("ended: the scheduled end") && text.contains("add_for_the_middle_of_the_exposure_ms: -40.0"));
    const QImage plain(folder.filePath("star.png")), withMark(folder.filePath("star_marked.png"));
    QVERIFY(!plain.isNull() && plain.size() == withMark.size());
    QVERIFY(plain.convertToFormat(QImage::Format_RGB32) != withMark.convertToFormat(QImage::Format_RGB32));

    // Without a note nothing is added, and a later note does not make one of it.
    start.occultation.reset();
    QVERIFY(writer.start(start, makeFrame(1, random)));
    writer.setOccultation(exampleNote());
    writer.stop("done");
    writer.waitIdle();
    QVERIFY(!QFile::exists(QDir(temp.filePath(ended[1].name)).filePath("occultation.txt")));

    // The whole time, or not.
    const OccultationNote note = exampleNote();
    RecordedSpan span{*note.from, *note.until, 3000, 0, {}, "the scheduled end"};
    span.timing.meanMs = 80;
    span.timing.maxMs = 90;
    QVERIFY2(coverageProblem(note, span).isEmpty(), qPrintable(coverageProblem(note, span)));
    QVERIFY(occultationText(note, span).contains("coverage: the whole time that was asked for"));
    span.last = *note.predicted - std::chrono::seconds(1);
    QVERIFY(coverageProblem(note, span).contains("predicted time is not in the recording") && coverageProblem(note, span).contains("ended 121.0 s early"));
    span.last = note.until;
    span.missing = 3;
    span.timing.maxMs = 900;
    QVERIFY(coverageProblem(note, span).contains("3 frames are missing") && coverageProblem(note, span).contains("longest gap is 900 ms"));
    QVERIFY(!coverageProblem(note, {}).isEmpty());
    span.first.reset();
    QVERIFY(coverageProblem(note, span).contains("not known"));
}

// The PC 10 ms behind the server, 15 ms from the end of the exposure to the time of the frame,
// 80 ms exposure: the middle of the exposure is 45 ms before the time in the file.
void SessionRecordTest::theTermsOfTheTimeStaySeparate()
{
    OccultationNote note = exampleNote();
    QVERIFY(!timeTerms(note).sumMs());
    QVERIFY(occultationText(note, {}).contains("sum_ms: unknown"));
    note.before = {"before", 8.0, 20.0};
    note.after = {"after", 12.0, 30.0};
    QVERIFY(!timeTerms(note).sumMs()); // The delay is not known, and is not taken as zero.
    note.delay = CameraDelay{15, 2, "the middle row", note.settings, "2026-12-30"};
    const TimeTerms terms = timeTerms(note);
    QCOMPARE(*terms.clockMs, 10.0);
    QCOMPARE(*terms.delayMs, -15.0);
    QCOMPARE(*terms.exposureMs, -40.0);
    QCOMPARE(*terms.sumMs(), -45.0);
    QCOMPARE(terms.uncertaintyMs, 15.0 + 2.0 + 2.0);
    const RecordedSpan done{*note.from, *note.until, 3000, 0, {}, "the scheduled end"};
    QString text = occultationText(note, done);
    QVERIFY2(text.contains("sum_ms: -45.0 from") && text.contains("measured with the settings of this recording") && !text.contains("NOT measured"), qPrintable(text));
    note.settings = "gain 100, 640 x 480";
    text = occultationText(note, done);
    QVERIFY(text.contains("NOT measured with the settings of this recording") && text.contains("if the delay is the same with these settings"));
    note.exposureSeconds = 0;
    QVERIFY(!timeTerms(note).sumMs());
}

// Feature-144: what guiding did during a recording in Preview stands beside its video.
void SessionRecordTest::aRecordingKeepsTheLinesAboutGuiding()
{
    QTemporaryDir temp;
    std::vector<RecordingWriter::Status> ended;
    RecordingWriter writer([&](const RecordingWriter::Status& status) { ended.push_back(status); });
    std::mt19937 random(7);
    RecordingWriter::Start start;
    start.folder = temp.path();
    start.queueBytes = 1 << 20;
    writer.logGuiding("before\n");
    QVERIFY(writer.start(start, makeFrame(1, random)));
    writer.logGuiding("first pulse\n");
    QVERIFY(writer.push(makeFrame(2, random)));
    writer.logGuiding("second pulse\n");
    writer.stop("done");
    writer.logGuiding("after\n");
    writer.waitIdle();
    QVERIFY(writer.start(start, makeFrame(1, random))); // Without guiding.
    writer.stop("done");
    writer.waitIdle();
    QCOMPARE(ended.size(), size_t{2});
    const QDir guided(temp.filePath(ended[0].name)), plain(temp.filePath(ended[1].name));
    QCOMPARE(contents(guided.filePath("guiding.txt")), QString("first pulse\nsecond pulse\n"));
    QVERIFY(contents(guided.filePath("recording.txt")).contains("guiding_log: guiding.txt"));
    QVERIFY(contents(guided.filePath("recording.txt")).contains("complete: yes"));
    QVERIFY(!QFile::exists(plain.filePath("guiding.txt")));
    QVERIFY(!contents(plain.filePath("recording.txt")).contains("guiding_log"));
}

void SessionRecordTest::consecutiveRecordingsKeepTheirOwnWatch()
{
    QTemporaryDir temp;
    std::vector<RecordingWriter::Status> ended;
    bool secondStillActive = false;
    // The end callback runs outside the writer's lock, so it may read the
    // writer's status; it reaches the writer through a pointer set after
    // construction (a lambda cannot name the object it initializes).
    RecordingWriter* self = nullptr;
    RecordingWriter writer([&](const RecordingWriter::Status& status) {
        ended.push_back(status);
        if (ended.size() == 1) secondStillActive = self->status().active;
    });
    self = &writer;
    std::promise<void> release;
    auto gate = release.get_future();
    writer.afterQueued([&] { gate.wait(); });
    std::mt19937 random(7);
    RecordingWriter::Start start;
    start.folder = temp.filePath("first/recordings");
    const bool first = writer.start(start, makeFrame(1, random));
    writer.stop("first watch ended");
    start.folder = temp.filePath("second/recordings");
    const bool second = writer.start(start, makeFrame(2, random));
    writer.stop("second watch ended");
    release.set_value();
    writer.waitIdle();
    QVERIFY(first && second);
    QCOMPARE(ended.size(), size_t{2});
    QVERIFY(secondStillActive);
    QCOMPARE(ended[0].parentFolder, temp.filePath("first/recordings"));
    QCOMPARE(ended[1].parentFolder, temp.filePath("second/recordings"));
    for (const auto& result : ended)
        QVERIFY(contents(QDir(result.parentFolder).filePath(result.name + "/recording.txt")).contains("complete: yes"));
}

void SessionRecordTest::aScheduledRecordingTakesEveryFrameInItsSpan()
{
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 120, 60);
    QVERIFY(!input.isEmpty());
    const QString output = QDir(directory.path()).filePath("events");
    QObject context;
    bool ended = false;
    Session::Notifications notices;
    notices.ended = [&] { ended = true; };
    Session session(&context, output, notices);
    session.setDetectorWarmupEnabled(false);
    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));
    CaptureSettings capture;
    capture.historySeconds = 0.5; capture.postSeconds = 0.3; capture.maxPostSeconds = 1;
    session.setCaptureSettings(capture);
    // From frame 40's time for 1.5 s: frames 40 to 85 (85 x 33 ms is the
    // last before 40 x 33 + 1500).
    session.scheduleRecording({timeOf(40), timeOf(40) + milliseconds{1500}});
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ended, 10000);
    session.stop();
    session.recordingWriter().waitIdle();
    QVERIFY(!session.schedule());

    const QDir folder = recordingFolder(latestWatch(eventsFolder(output, Target::Moon)));
    QVERIFY(folder.exists());
    const QString note = contents(folder.filePath("recording.txt"));
    QVERIFY2(note.contains("started_by: a schedule from ") && note.contains("first_frame_index: 40\n")
        && note.contains("last_frame_index: 85\n") && note.contains("frames_written: 46\n")
        && note.contains("ended: the scheduled end\n") && note.endsWith("complete: yes\n"), qPrintable(note));
    SerReader reader;
    std::string readError;
    QVERIFY(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, readError));
    QCOMPARE(reader.frameCount(), 46);
    SerReader original;
    QVERIFY(original.open(std::filesystem::path(input.toStdWString()), 30, readError));
    for (int i = 0; i < 46; ++i)
    {
        Frame recorded, played;
        recorded.data.resize(reader.frameBytes());
        played.data.resize(original.frameBytes());
        QVERIFY(reader.readFrame(i, recorded, readError));
        QVERIFY(original.readFrame(40 + i, played, readError));
        QCOMPARE(recorded.data, played.data);
        QVERIFY(reader.frameTime(i) == timeOf(static_cast<uint64_t>(40 + i)));
    }
    const QString report = latestWatch(eventsFolder(output, Target::Moon)) + "/report.html";
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(report), 10000);
    QVERIFY(contents(report).contains("recordings/" + folder.dirName() + "/recording.ser"));
    QVERIFY(contents(report).contains("46 frames"));
    const QStringList frames = contents(folder.filePath("frames.txt")).split('\n', Qt::SkipEmptyParts);
    QCOMPARE(frames.size(), qsizetype{46});
    QVERIFY(frames.front().startsWith("0 40 ") && frames.back().startsWith("45 85 "));

    const QString moonEvents = latestWatch(eventsFolder(output, Target::Moon));
    QTRY_VERIFY2_WITH_TIMEOUT(([&] {
        const QString log = contents(QDir(moonEvents).filePath("candidates.txt"));
        return log.contains(" recording_start name=" + folder.dirName() + " first_frame_index=40")
            && log.contains(" recording_stop name=" + folder.dirName() + " frames=46");
    })(), qPrintable(contents(QDir(moonEvents).filePath("candidates.txt"))), 10000);
    // The flash on frame 60 made a clip that names the recording.
    const QStringList clips = QDir(moonEvents + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    bool named = false;
    for (const QString& clip : clips)
        named = named || contents(QDir(QDir(moonEvents + "/clips").filePath(clip)).filePath("event.txt")).contains("during_recording: " + folder.dirName() + "\n");
    QVERIFY(named);
}

// Feature-95, fix 4: a clip recovered for a partner respects Disk reserve and
// goes only into the watch that is open.
void SessionRecordTest::aRecoveredClipFollowsItsWatch()
{
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 180, -1);
    QObject context;
    std::vector<ClipWriteResult> written;
    Session::Notifications notifications;
    notifications.clipWritten = [&](const ClipWriteResult& result) { written.push_back(result); };
    Session session(&context, directory.filePath("events"), std::move(notifications));
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    CaptureSettings capture;
    capture.diskReserveBytes = uint64_t{1} << 60; // More than any drive has.
    session.setCaptureSettings(capture);
    const auto recovered = [] {
        std::mt19937 random(3);
        EventClip clip;
        clip.collabOrigin = "recovery event_id=1001";
        clip.frames = {makeFrame(20, random), makeFrame(21, random)};
        ClipTrigger trigger;
        trigger.onsetFrameIndex = trigger.triggerFrameIndex = 21;
        trigger.triggerTime = timeOf(21);
        clip.triggers.push_back(trigger);
        return clip;
    };
    QVERIFY(!session.promoteCollabRecoveryClip(recovered(), {}));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(!session.activeWatchFolder().isEmpty(), 3000);
    QVERIFY(session.promoteCollabRecoveryClip(recovered(), {}));
    QTRY_COMPARE_WITH_TIMEOUT(written.size(), size_t{1}, 5000);
    QVERIFY(written.front().folder.isEmpty());
    QVERIFY2(written.front().notSaved.contains("reserve"), qPrintable(written.front().notSaved));
    session.stop();
    QVERIFY(!session.promoteCollabRecoveryClip(recovered(), {}));
}

void SessionRecordTest::everyOwnClipHasOneOutcome()
{
    QTemporaryDir directory;
    QObject context;
    int written = 0;
    std::vector<FlashSolveOutcome> outcomes;
    EventWriter writer(&context, directory.path(), 16 * 1024 * 1024, [&](const ClipWriteResult&) { ++written; });
    writer.setFlashSolveEnabled(false);
    writer.setFlashSolveFinished([&](const FlashSolveOutcome& outcome) { outcomes.push_back(outcome); });
    std::mt19937 random(5);
    for (const uint64_t number : {uint64_t{3}, uint64_t{0}, uint64_t{4}}) // 0 is a recovered clip.
    {
        EventClip clip;
        clip.number = number;
        clip.frames = {makeFrame(20, random), makeFrame(21, random)};
        ClipTrigger trigger;
        trigger.onsetFrameIndex = trigger.triggerFrameIndex = 21;
        trigger.triggerTime = timeOf(21);
        if (number == 4) trigger.change = ChangeKind::Fall; // Nothing to solve, yet its notice must end.
        clip.triggers.push_back(trigger);
        writer.submit(std::move(clip));
    }
    QTRY_COMPARE_WITH_TIMEOUT(written, 3, 5000);
    writer.shutdown();
    QCoreApplication::processEvents();
    QCOMPARE(outcomes.size(), size_t{2});
    QCOMPARE(outcomes[0].clipNumber, uint64_t{3});
    QCOMPARE(outcomes[1].clipNumber, uint64_t{4});
    QCOMPARE(outcomes[0].flashes.size(), size_t{1});
    QVERIFY(!outcomes[0].flashes[0].solved);
    QVERIFY(outcomes[1].flashes.empty());
}

void SessionRecordTest::aStoppedScheduledRecordingStaysStopped_data()
{
    QTest::addColumn<bool>("lowDiskSpace");
    QTest::newRow("recording Stop button") << false;
    QTest::newRow("disk reserve") << true;
}

// Feature-144: clearing or replacing the schedule does not touch the recording that it started.
void SessionRecordTest::aRunningRecordingKeepsItsEnd_data()
{
    QTest::addColumn<bool>("replaced");
    QTest::newRow("cleared") << false;
    QTest::newRow("replaced") << true;
}

void SessionRecordTest::aRunningRecordingKeepsItsEnd()
{
    QFETCH(bool, replaced);
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 120, -1);
    const QString output = directory.filePath("events");
    QObject context;
    Session session(&context, output, {});
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    session.scheduleRecording({timeOf(1), timeOf(30)});
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames >= 4, 3000);
    if (replaced) session.scheduleRecording({timeOf(100), timeOf(110)});
    else session.cancelSchedule();
    QTRY_COMPARE_WITH_TIMEOUT(session.recordingStatus().endReason, std::string("the scheduled end"), 5000);
    const auto status = session.recordingStatus();
    QCOMPARE(status.frames, uint64_t{29});
    QVERIFY(status.firstTime == timeOf(1) && status.lastTime == timeOf(29));
    QCOMPARE(status.missing, uint64_t{0});
    QCOMPARE(session.schedule().has_value(), replaced); // The next one still waits.
    if (replaced)
    {
        QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().firstTime == timeOf(100) && !session.recordingStatus().active, 8000);
        QVERIFY(session.recordingStatus().lastTime == timeOf(109));
    }
    session.stop();
}

void SessionRecordTest::aScheduleCanBelongToPreview()
{
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 120, -1);
    QObject context;
    Session session(&context, directory.filePath("root"), {});
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    session.scheduleRecording({timeOf(20), timeOf(50), true});
    QVERIFY(session.cameraSettingsEditable()); // Free until it starts.
    QVERIFY(!session.requestMonitoring(true));
    QVERIFY(!session.startTimeLapse(defaultTimelapseSettings(TimelapsePreset::Moon), error));
    QVERIFY2(error.contains("waits for its time"), qPrintable(error));
    QTRY_COMPARE_WITH_TIMEOUT(session.recordingStatus().endReason, std::string("the scheduled end"), 6000);
    QCOMPARE(session.recordingStatus().frames, uint64_t{30});
    QCOMPARE(session.recordingStatus().sessionMode, std::string("preview"));
    QVERIFY(!session.schedule());
    // It ends with its Preview; one for Monitoring stays.
    session.scheduleRecording({timeOf(500), timeOf(600), true});
    session.stop();
    QVERIFY(!session.schedule());
    session.scheduleRecording({timeOf(500), timeOf(600)});
    QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 5000);
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    session.stop();
    QVERIFY(session.schedule().has_value());
}

void SessionRecordTest::aStoppedScheduledRecordingStaysStopped()
{
    QFETCH(bool, lowDiskSpace);
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 180, -1);
    QVERIFY(!input.isEmpty());
    const QString output = directory.filePath("events");
    QObject context;
    Session session(&context, output, {});
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    if (lowDiskSpace)
    {
        CaptureSettings capture;
        capture.diskReserveBytes = 10 * kGiB;
        session.setCaptureSettings(capture);
        session.recordingWriter().setFreeSpace([](const QString&) { return std::optional<uint64_t>{kGiB}; });
    }
    session.scheduleRecording({timeOf(1), timeOf(170)});

    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames >= 5, 3000);
    if (!lowDiskSpace) QVERIFY(session.requestRecording(false));
    const std::string reason = lowDiskSpace ? "disk reserve:" : "stopped by the observer";
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().endReason.starts_with(reason), 3000);

    // Keep replaying frames inside the original schedule after the stop.
    const auto framesAfterStop = session.acquiredFrames() + 8;
    QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= framesAfterStop, 1500);
    QVERIFY(framesAfterStop < 170);
    QCOMPARE(session.mode(), Session::Mode::Monitoring);
    QVERIFY(!session.recordingStatus().active);
    QVERIFY(!session.schedule());

    session.stop();
    session.recordingWriter().waitIdle();
    const QDir recordings(QDir(session.lastWatchFolder()).filePath("recordings"));
    const auto folders = recordings.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(folders.size(), 1);
    const QString note = contents(recordings.filePath(folders.front() + "/recording.txt"));
    QVERIFY2(note.contains("ended: " + QString::fromStdString(reason)) && note.endsWith("complete: yes\n"),
        qPrintable(note));
}

// Done-when item 1, by the observer's request, while a file plays in real time.
void SessionRecordTest::aRecordingStartedByTheObserverIsComplete()
{
    QTemporaryDir directory;
    // Ten seconds of frames, so a slow start still leaves room to record.
    const QString input = makeRecording(directory.path(), 300, -1);
    const QString output = QDir(directory.path()).filePath("events");
    QObject context;
    int changes = 0;
    Session::Notifications notices;
    notices.recordingChanged = [&] { ++changes; };
    Session session(&context, output, notices);
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    QString error;
    QVERIFY(session.start(error, Session::Mode::Monitoring));
    QVERIFY(session.requestRecording(true));
    QTRY_VERIFY2_WITH_TIMEOUT(session.recordingStatus().frames >= 20, qPrintable(QString("frames=%1 active=%2 acquired=%3 end=%4")
        .arg(session.recordingStatus().frames).arg(session.recordingStatus().active).arg(session.acquiredFrames())
        .arg(QString::fromStdString(session.recordingStatus().endReason))), 5000);
    QVERIFY(session.requestRecording(false));
    QTRY_VERIFY_WITH_TIMEOUT(!session.recordingStatus().active, 5000);
    session.stop();
    session.recordingWriter().waitIdle();
    QTRY_VERIFY_WITH_TIMEOUT(changes >= 2, 3000);
    const QString note = contents(recordingFolder(latestWatch(eventsFolder(output, Target::Moon))).filePath("recording.txt"));
    QVERIFY2(note.contains("started_by: the observer\n") && note.contains("ended: stopped by the observer\n")
        && note.contains("dropped_frame_gaps: 0 missing_frames=0\n") && note.endsWith("complete: yes\n"), qPrintable(note));
    // Recording needs Monitoring.
    QVERIFY(!session.requestRecording(true));
}

void SessionRecordTest::finalizingSessionBlocksTheNextStart()
{
    QTemporaryDir dir;
    const auto input = makeRecording(dir.path(), 300, -1);
    QObject context;
    Session session(&context, dir.filePath("output"), {});
    session.recordingWriter().setWriteDelay(milliseconds{50});
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QVERIFY(session.requestRecording(true));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().active, 4000);
    session.stop();
    QVERIFY(!session.finishingWork().isEmpty());
    QVERIFY(!session.start(error, Session::Mode::Preview));
    QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 12000);
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    session.stop();
}

// Done-when item 3: the queue fills, the recording stops and says why, and
// what it holds is contiguous and complete.
void SessionRecordTest::aSlowDiskStopsTheRecordingWithoutLosingFrames()
{
    QTemporaryDir directory;
    std::vector<RecordingWriter::Status> ended;
    RecordingWriter writer([&](const RecordingWriter::Status& status) { ended.push_back(status); });
    writer.setWriteDelay(milliseconds{20});
    std::mt19937 random(42);
    RecordingWriter::Start start;
    start.folder = QDir(directory.path()).filePath("recordings");
    start.startedBy = "a test";
    start.queueBytes = 10 * 64 * 48;
    QVERIFY(writer.start(start, makeFrame(0, random)));
    uint64_t accepted = 1;
    for (uint64_t i = 1; i < 200; ++i)
    {
        if (!writer.push(makeFrame(i, random))) break;
        ++accepted;
    }
    QVERIFY(accepted < 200);
    QVERIFY(!writer.push(makeFrame(500, random)));
    writer.waitIdle();
    QCOMPARE(ended.size(), size_t{1});
    QVERIFY2(ended[0].endReason.starts_with("disk too slow"), ended[0].endReason.c_str());
    QVERIFY(ended[0].failed);
    QCOMPARE(ended[0].frames, accepted);
    const QDir folder = recordingFolder(directory.path());
    QVERIFY(contents(folder.filePath("recording.txt")).endsWith("complete: yes\n"));
    SerReader reader;
    std::string error;
    QVERIFY(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, error));
    QCOMPARE(static_cast<uint64_t>(reader.frameCount()), accepted);
    QVERIFY(reader.frameTime(static_cast<int>(accepted - 1)) == timeOf(accepted - 1));
}

// Done-when item 4.
void SessionRecordTest::theDiskReserveStopsTheRecording()
{
    QTemporaryDir directory;
    RecordingWriter writer;
    writer.setFreeSpace([](const QString&) { return std::optional<uint64_t>{kGiB}; });
    std::mt19937 random(43);
    RecordingWriter::Start start;
    start.folder = QDir(directory.path()).filePath("recordings");
    start.diskReserveBytes = 10 * kGiB;
    start.queueBytes = 64 * 1024 * 1024;
    QVERIFY(writer.start(start, makeFrame(0, random)));
    // The free space is checked once a second.
    bool stopped = false;
    for (uint64_t i = 1; i < 300 && !stopped; ++i)
    {
        stopped = !writer.push(makeFrame(i, random));
        std::this_thread::sleep_for(milliseconds{10});
    }
    QVERIFY(stopped);
    writer.waitIdle();
    QVERIFY2(writer.status().endReason.starts_with("disk reserve: 1.0 GiB free"), writer.status().endReason.c_str());
    QVERIFY(writer.status().failed);
}

// Feature-146: the video alone does not make a recording complete.
void SessionRecordTest::aRecordingWithoutItsLogsIsNotComplete_data()
{
    QTest::addColumn<QString>("blocked");
    QTest::newRow("healthy") << "";
    QTest::newRow("the frame log") << "frames.txt";
    QTest::newRow("the summary") << "recording.txt";
}

void SessionRecordTest::aRecordingWithoutItsLogsIsNotComplete()
{
#ifndef _WIN32
    QSKIP("It locks a part of a file as Windows does.");
#else
    QFETCH(QString, blocked);
    QTemporaryDir directory;
    RecordingWriter writer;
    std::mt19937 random(45);
    RecordingWriter::Start start;
    start.folder = QDir(directory.path()).filePath("recordings");
    start.queueBytes = 64 * 1024 * 1024;
    QVERIFY(writer.start(start, makeFrame(4, random)));
    writer.waitIdle();
    const QDir folder = recordingFolder(directory.path());
    // Nothing can be written behind what the file holds now.
    HANDLE file = INVALID_HANDLE_VALUE;
    const auto release = qScopeGuard([&] { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); });
    if (!blocked.isEmpty())
    {
        const QString path = QDir::toNativeSeparators(folder.filePath(blocked));
        file = CreateFileW(reinterpret_cast<const wchar_t*>(path.utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(file != INVALID_HANDLE_VALUE);
        OVERLAPPED at{};
        at.Offset = static_cast<DWORD>(QFileInfo(path).size());
        QVERIFY(LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1 << 20, 0, &at));
    }
    auto marked = std::make_shared<Frame>(*makeFrame(6, random));
    marked->syntheticFlash = true;
    QVERIFY(writer.push(marked));
    if (blocked == "frames.txt")
    {
        // The recording ends by itself, and not a second later.
        writer.waitIdle();
        QVERIFY(!writer.push(makeFrame(7, random)));
    }
    else QVERIFY(writer.stop("the observer stopped it"));
    writer.waitIdle();
    if (file != INVALID_HANDLE_VALUE) CloseHandle(std::exchange(file, INVALID_HANDLE_VALUE));

    const RecordingWriter::Status status = writer.status();
    const QString note = contents(folder.filePath("recording.txt")), frames = contents(folder.filePath("frames.txt"));
    QCOMPARE(status.failed, !blocked.isEmpty());
    QCOMPARE(note.contains("complete: yes"), blocked.isEmpty());
    QCOMPARE(QString::fromStdString(status.endReason), blocked == "frames.txt" ? QString("write error; frames.txt is incomplete")
        : blocked.isEmpty() ? QString("the observer stopped it") : QString("the observer stopped it; recording.txt is incomplete"));
    QCOMPARE(note.contains("frame_log: failed, lines are missing in frames.txt\n"), blocked == "frames.txt");
    QCOMPARE(frames.contains("gap: after=4 before=6 missing=1\n1 6 ") && frames.contains(" synthetic_flash"), blocked != "frames.txt");
    // The video is finished in each case, with the times of its frames.
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, error), error.c_str());
    QCOMPARE(reader.frameCount(), 2);
    QVERIFY(reader.hasFrameTimes() && reader.frameTime(1) == timeOf(6));
#endif
}

// Done-when item 5: after a second the header holds the frames so far.
void SessionRecordTest::aRecordingCanBeReadBeforeItIsFinished()
{
    QTemporaryDir directory;
    RecordingWriter writer;
    std::mt19937 random(44);
    RecordingWriter::Start start;
    start.folder = QDir(directory.path()).filePath("recordings");
    start.queueBytes = 64 * 1024 * 1024;
    QVERIFY(writer.start(start, makeFrame(0, random)));
    for (uint64_t i = 1; i < 130; ++i)
    {
        QVERIFY(writer.push(makeFrame(i, random)));
        std::this_thread::sleep_for(milliseconds{10});
    }
    QTest::qWait(300);
    // Not finished: no trailer, no completion marker, but readable.
    const QDir folder = recordingFolder(directory.path());
    QVERIFY(!contents(folder.filePath("recording.txt")).contains("complete: yes"));
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, error), error.c_str());
    QVERIFY(reader.frameCount() >= 50);
    Frame frame;
    frame.data.resize(reader.frameBytes());
    QVERIFY(reader.readFrame(reader.frameCount() - 1, frame, error));
    writer.stop("the test ended");
    writer.waitIdle();
}

// Done-when item 6.
void SessionRecordTest::frameIntervalsAreMeasured()
{
    std::vector<FramePtr> frames;
    const int steady[] = {0, 10, 21, 30, 39, 50};
    for (int i = 0; i < 6; ++i)
    {
        auto frame = std::make_shared<Frame>();
        frame->steadyTimestamp = steady_clock::time_point{} + milliseconds{steady[i]};
        // The PC clock is put forward by 500 ms before the fourth frame.
        frame->timestamp = system_clock::time_point{} + seconds{1'790'000'000} + milliseconds{steady[i] + (i >= 3 ? 500 : 0)};
        frames.push_back(frame);
    }
    const FrameTiming camera = measureFrameTiming(frames, true);
    QCOMPARE(camera.intervals, size_t{5});
    QVERIFY(std::abs(camera.meanMs - 10) < 1e-9);
    QVERIFY(std::abs(camera.minMs - 9) < 1e-9 && std::abs(camera.maxMs - 11) < 1e-9);
    QVERIFY(std::abs(camera.sdMs - std::sqrt(4.0 / 4)) < 1e-9);
    QVERIFY(camera.largestClockStepMs && std::abs(*camera.largestClockStepMs - 500) < 1e-9);
    const FrameTiming file = measureFrameTiming(frames, false);
    QVERIFY(std::abs(file.maxMs - 509) < 1e-9);
    QVERIFY(!file.largestClockStepMs);
    QVERIFY(timingText(camera).startsWith("clock=\"host monotonic clock\" intervals=5 mean_ms=10.000"));
}

// Done-when item 7.
void SessionRecordTest::theClockIsComparedWithAnNtpServer()
{
#ifdef _WIN32
    {
        TestNtpServer server(2500);
        const NtpResult result = queryNtp("127.0.0.1", server.port(), 4, milliseconds{500});
        QVERIFY2(result.answered, result.error.c_str());
        QVERIFY2(std::abs(result.offsetMs - 2500) < 5, qPrintable(QString::number(result.offsetMs)));
        QVERIFY(result.roundTripMs < 50);
        const std::string text = clockCheckText("status: test", &result, system_clock::now());
        QVERIFY(text.find("ntp_server=127.0.0.1 server_minus_pc_ms=25") != std::string::npos);
    }
    // Feature-144: with Meinberg's program the service of Windows is off, and that is no fault.
    {
        const std::string off = "unavailable: the service has not been started";
        TestNtpServer keeper(0);
        const std::string kept = timeServiceStatus(off, keeper.port());
        QVERIFY2(kept.starts_with("status: an NTP program") && kept.ends_with(off), kept.c_str());
        QCOMPARE(clockWarning(clockCheckText(kept, nullptr, system_clock::now())).find("Windows Time"), std::string::npos);
        QCOMPARE(timeServiceStatus("status: Windows keeps it", keeper.port()), std::string("status: Windows keeps it"));
        // One that has no right time itself does not count.
        TestNtpServer lost(0, 16);
        QCOMPARE(timeServiceStatus(off, lost.port()), off);
        QCOMPARE(queryNtp("127.0.0.1", lost.port(), 1, milliseconds{300}).error, std::string("the server's own clock is not synchronized"));
    }
    // Nothing listens on this port any more.
    TestNtpServer gone(0);
    const uint16_t port = gone.port();
    const NtpResult silent = queryNtp("127.0.0.1", static_cast<uint16_t>(port == 65535 ? 65534 : port + 1), 2, milliseconds{200});
    QVERIFY(!silent.answered);
    QVERIFY(!silent.error.empty());
    QVERIFY(clockCheckText("status: test", nullptr, system_clock::now()).ends_with(" ntp=off"));
#else
    QSKIP("SNTP is built for Windows only");
#endif
}

// Feature-79: the spot check measures the frames around a trigger, and the
// label follows only from what it measured.
void SessionRecordTest::uncertainFlashEvidenceStaysVisible()
{
    FlashDetector detector(defaultDetectionSettings(Watch::MoonFlashes));
    std::vector<FramePtr> frames;
    for (uint64_t i = 0; i < 32; ++i)
    {
        auto f = std::make_shared<Frame>();
        f->frameIndex = i;
        f->timestamp += std::chrono::milliseconds(i * 33);
        f->width = 64;
        f->height = 48;
        f->data.assign(64 * 48, 50);
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x)
            {
                const int radius = std::max(std::abs(x), std::abs(y));
                auto& v = f->data[(20 + y) * 64 + 30 + x];
                if (i == 30) v = radius == 0 ? 66 : radius == 1 ? 56 : 46;
                if (i == 31 && radius <= 1) v = 62;
            }
        frames.push_back(f);
        detector.analyze(*f);
        if (i == 30)
        {
            QCOMPARE(detector.candidates().size(), size_t{1});
            QCOMPARE(detector.candidates().front().peakAdu, 16.);
        }
        detector.updateReference(*f);
    }
    const auto cancelled = checkSpot(frames,30,30,20);
    QCOMPARE(cancelled.positiveAdu, 64.);
    QCOMPARE(cancelled.netAdu, 0.);
    QCOMPARE(cancelled.framesLit, 0);
    QCOMPARE(judgeSpot(cancelled,1,0).label, SpotLabel::None);
    QCOMPARE(judgeSpot(cancelled,2,1).label, SpotLabel::None);
    const auto finalFrame = checkSpot(frames,31,30,20);
    QCOMPARE(finalFrame.framesLit, 1);
    QVERIFY(!finalFrame.adjacentFramesAvailable);
    QCOMPARE(judgeSpot(finalFrame,1,1).label, SpotLabel::None);
    QVERIFY(judgeSpot(finalFrame,1,1).facts.contains("adjacent frame unavailable"));
}

void SessionRecordTest::aSpotIsMeasuredOnTheFramesAroundIt()
{
    std::mt19937 random(79);
    std::normal_distribution<double> noise(0, 2);
    // 30 frames of earthshine at 20 ADU with noise; each frame can add light.
    using Spots = std::vector<std::tuple<int, int, int, double>>; // frame, x, y, ADU
    const auto clip = [&](const Spots& spots, bool streak = false) {
        std::vector<FramePtr> frames;
        for (int i = 0; i < 30; ++i)
        {
            auto frame = std::make_shared<Frame>();
            frame->width = 64; frame->height = 48; frame->frameIndex = 100 + static_cast<uint64_t>(i);
            frame->data.resize(64 * 48);
            for (auto& v : frame->data) v = static_cast<uint8_t>(std::clamp(20 + noise(random), 0.0, 255.0));
            const auto add = [&](int x, int y, double value) {
                auto& v = frame->data[static_cast<size_t>(y) * 64 + x];
                v = static_cast<uint8_t>(std::clamp(v + value, 0.0, 255.0));
            };
            for (const auto& [at, x, y, adu] : spots)
            {
                if (at != i) continue;
                if (streak) for (int d = -3; d <= 3; ++d) add(x + d, y + d, adu);
                else // a point blurred to about 2 px
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) add(x + dx, y + dy, adu * std::exp(-(dx * dx + dy * dy) / 1.44));
            }
            frames.push_back(frame);
        }
        return frames;
    };
    // A flash at frame 120 fading over three frames: strong.
    auto frames = clip({{20, 30, 20, 120}, {21, 30, 20, 80}, {22, 30, 20, 40}});
    auto altered = frames;
    auto wrong = std::make_shared<Frame>(*frames[18]);
    wrong->alignment = BitAlignment::High;
    altered[18] = wrong;
    QVERIFY(!checkSpot(altered, 120, 30, 20).measured);
    wrong->alignment = frames[18]->alignment;
    wrong->data.pop_back();
    QVERIFY(!checkSpot(altered, 120, 30, 20).measured);
    altered[18].reset();
    QVERIFY(!checkSpot(altered, 120, 30, 20).measured);
    auto shortTrigger = std::make_shared<Frame>(*frames[20]);
    shortTrigger->data.clear();
    altered[20] = shortTrigger;
    QVERIFY(!checkSpot(altered, 120, 30, 20).measured);
    SpotCheck check = checkSpot(frames, 120, 30, 20);
    QVERIFY2(check.measured, qPrintable(check.unmeasured));
    QCOMPARE(check.framesLit, 3);
    QVERIFY(!check.litBefore && check.litAfter);
    QVERIFY2(check.drift < 0.5, qPrintable(QString::number(check.drift)));
    QVERIFY2(check.peakShare > 0.1 && check.peakShare < 0.35, qPrintable(QString::number(check.peakShare)));
    QVERIFY(check.elongation < 1.5);
    SpotVerdict verdict = judgeSpot(check, 1, 0);
    QCOMPARE(verdict.label, SpotLabel::Strong);
    QVERIFY2(verdict.facts.contains("3 consecutive frames") && verdict.facts.contains("fading"), qPrintable(verdict.facts));
    QVERIFY(verdict.facts.contains("sharpness not tested"));
    QCOMPARE(check.saturatedPixels, 0);
    QVERIFY(!verdict.facts.contains("full scale"));
    // Feature-92: the same at a sensor pixel that fired before keeps its
    // label; the repeat is reported.
    verdict = judgeSpot(check, 1, 1);
    QCOMPARE(verdict.label, SpotLabel::Strong);
    QVERIFY2(verdict.facts.contains("the same sensor pixel fired 1 time earlier"), qPrintable(verdict.facts));
    // Brightest on its second frame (it began late in the first): strong.
    frames = clip({{20, 30, 20, 60}, {21, 30, 20, 120}, {22, 30, 20, 40}});
    check = checkSpot(frames, 120, 30, 20);
    QCOMPARE(check.framesLit, 3);
    QCOMPARE(judgeSpot(check, 1, 0).label, SpotLabel::Strong);
    // Light that rises over several frames, as seeing brings it: not strong.
    frames = clip({{18, 30, 20, 40}, {19, 30, 20, 60}, {20, 30, 20, 90}, {21, 30, 20, 120}, {22, 30, 20, 60}});
    check = checkSpot(frames, 120, 30, 20);
    QVERIFY2(check.framesLit >= 4, qPrintable(QString::number(check.framesLit)));
    verdict = judgeSpot(check, 1, 0);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("brightening over 3 frames before its peak"), qPrintable(verdict.facts));

    // One frame, a point of light: a candidate, with no label.
    frames = clip({{20, 30, 20, 120}});
    check = checkSpot(frames, 120, 30, 20);
    QCOMPARE(check.framesLit, 1);
    verdict = judgeSpot(check, 1, 0);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY(verdict.facts.startsWith("one frame above the box threshold"));
    // Feature-92: a second spot on the frame or a repeat pixel is reported,
    // and is no reason by itself; neither is a width it fits within.
    verdict = judgeSpot(check, 2, 2);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("2 separate spots on the same frame")
        && verdict.facts.contains("fired 2 times earlier"), qPrintable(verdict.facts));
    QCOMPARE(judgeSpot(check, 1, 0, widthLimit(0.5)).label, SpotLabel::None);
    // With no width and no optics, a point of light is at least 1 px wide.
    ObservingSite site;
    const SharpnessLimit onePixel = sharpnessLimit({}, site);
    QVERIFY(onePixel.share && !onePixel.widthKnown && !onePixel.diffraction);
    QVERIFY(std::abs(*onePixel.share - 0.580) < 0.005);
    verdict = judgeSpot(check, 1, 0, onePixel);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("no sharper than a point of light 1 px wide (no seeing width)"), qPrintable(verdict.facts));

    // A single bright pixel: sharper than the blurred point, and than any
    // point of light 1 px wide.
    frames = clip({});
    std::const_pointer_cast<Frame>(frames[20])->data[20 * 64 + 30] = 200;
    check = checkSpot(frames, 120, 30, 20);
    QVERIFY2(check.peakShare > 0.6, qPrintable(QString::number(check.peakShare)));
    QCOMPARE(judgeSpot(check, 1, 0, widthLimit(0.35)).label, SpotLabel::SensorHit);
    verdict = judgeSpot(check, 2, 0, onePixel);
    QCOMPARE(verdict.label, SpotLabel::SensorHit);
    QVERIFY2(verdict.facts.contains("sharper than any point of light 1 px wide or more (at most 58% in one pixel"),
        qPrintable(verdict.facts));
    // Without a sharpness test, a second spot alone is no sensor hit.
    QCOMPARE(judgeSpot(check, 2, 1).label, SpotLabel::None);
    // Full scale is counted, and reported.
    std::const_pointer_cast<Frame>(frames[20])->data[20 * 64 + 30] = 255;
    std::const_pointer_cast<Frame>(frames[20])->data[20 * 64 + 31] = 255;
    check = checkSpot(frames, 120, 30, 20);
    QCOMPARE(check.saturatedPixels, 2);
    QVERIFY(judgeSpot(check, 1, 0, onePixel).facts.contains("2 pixels at full scale"));

    // A streak on one frame.
    frames = clip({{20, 30, 20, 90}}, true);
    check = checkSpot(frames, 120, 30, 20);
    QVERIFY2(check.elongation >= kStreakElongation, qPrintable(QString::number(check.elongation)));
    QCOMPARE(judgeSpot(check, 1, 0).label, SpotLabel::SensorHit);

    // With tonight's width: a point blurred to 2 px is a point of light; a
    // single hot pixel is sharper than one can be.
    QVERIFY(std::abs(sharpestShare(2.0) - 0.198) < 0.005);
    QVERIFY(std::abs(sharpestShare(1.0) - 0.580) < 0.005);
    const SharpnessLimit typed = sharpnessLimit({2.0, "typed", "2.0 arcsec at 1.00 arcsec per pixel"}, site);
    QVERIFY(typed.share && !typed.diffraction && typed.widthKnown);
    QCOMPARE(typed.fwhmPixels, kWidthAllowance * 2.0);
    // 200 mm at 2000 mm with 2.9 um pixels: 0.30" per pixel, and diffraction
    // (0.53") is 1.78 px, wider than 0.7 x 2 px.
    site.apertureMm = 200; site.focalLengthMm = 2000; site.pixelSizeUm = 2.9;
    QVERIFY(std::abs(*diffractionPixels(site) - 1.776) < 0.01);
    const SharpnessLimit floor = sharpnessLimit({2.0, "typed", ""}, site);
    QVERIFY(floor.diffraction && floor.widthKnown && std::abs(floor.fwhmPixels - 1.776) < 0.01);
    // Feature-92: with no width, the optics alone set the limit.
    const SharpnessLimit optics = sharpnessLimit({}, site);
    QVERIFY(optics.diffraction && !optics.widthKnown && std::abs(optics.fwhmPixels - 1.776) < 0.01);
    frames = clip({{20, 30, 20, 120}});
    check = checkSpot(frames, 120, 30, 20);
    verdict = judgeSpot(check, 1, 0, typed);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("no sharper than a point of light tonight"), qPrintable(verdict.facts));
    QVERIFY2(judgeSpot(check, 1, 0, optics).facts.contains("no sharper than the telescope's focus allows (no seeing width)"),
        qPrintable(judgeSpot(check, 1, 0, optics).facts));
    frames = clip({});
    std::const_pointer_cast<Frame>(frames[20])->data[20 * 64 + 30] = 200;
    verdict = judgeSpot(checkSpot(frames, 120, 30, 20), 1, 0, typed);
    QCOMPARE(verdict.label, SpotLabel::SensorHit);
    QVERIFY2(verdict.facts.contains("sharper than a point of light tonight (at most"), qPrintable(verdict.facts));
    verdict = judgeSpot(checkSpot(frames, 120, 30, 20), 1, 0, optics);
    QCOMPARE(verdict.label, SpotLabel::SensorHit);
    QVERIFY2(verdict.facts.contains("sharper than the telescope can focus a point of light"), qPrintable(verdict.facts));

    // Next to glare above the ceiling: measured, and not marked strong.
    frames = clip({{20, 30, 20, 120}, {21, 30, 20, 80}, {22, 30, 20, 40}});
    for (auto& f : frames)
        for (int y = 0; y < 48; ++y)
            for (int x = 36; x < 64; ++x) std::const_pointer_cast<Frame>(f)->data[static_cast<size_t>(y) * 64 + x] = 240;
    check = checkSpot(frames, 120, 30, 20, 0.2);
    QVERIFY(check.glareDistance && *check.glareDistance == 6);
    verdict = judgeSpot(check, 1, 0);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("6 px from glare above Ignore brighter than"), qPrintable(verdict.facts));
    QVERIFY(!checkSpot(frames, 120, 30, 20, 0).glareDistance); // No ceiling, no test.
    // Light that moves across the box, as a passing object's does.
    frames = clip({{20, 28, 20, 120}, {21, 30, 20, 120}, {22, 32, 20, 120}});
    check = checkSpot(frames, 120, 28, 20);
    QVERIFY2(check.framesLit >= 2 && check.drift > kMaxDriftPixels, qPrintable(QString::number(check.drift)));
    verdict = judgeSpot(check, 1, 0);
    QCOMPARE(verdict.label, SpotLabel::None);
    QVERIFY2(verdict.facts.contains("the light moved"), qPrintable(verdict.facts));

    // Not measured: no frames before it, or too close to the edge.
    QVERIFY(!checkSpot(frames, 101, 30, 20).measured);
    QVERIFY(!checkSpot(frames, 120, 1, 20).measured);
    QCOMPARE(judgeSpot(checkSpot(frames, 120, 1, 20), 3, 3).label, SpotLabel::None);
}

// Feature-79, validation: flashes of several widths and durations, injected
// at several distances from a crescent's glare and in the earthshine, run
// through the detector and the spot checks. A flash beyond the margin always
// triggers; none is ever called a sensor hit; one that lasts is strong once it
// is away from the glare, and a one-frame flash carries no label.
void SessionRecordTest::injectedFlashesByTheGlareAreNeverSensorHits()
{
    constexpr int kWidth = 96, kHeight = 64, kSunlitTo = 30;
    std::mt19937 random(1279);
    std::normal_distribution<double> noise(0, 2);
    // The sunlit crescent at 220 up to x = 29, its glare falling off into
    // earthshine at 20. Above 51 ADU (0.2 of full scale) up to x = 31.
    const auto background = [](int x) {
        return x < kSunlitTo ? 220.0 : 20 + 200 * std::exp(-(x - kSunlitTo + 1) / 1.5);
    };
    int glareTo = 0;
    while (background(glareTo + 1) > 0.2 * 255) ++glareTo;
    QCOMPARE(glareTo, 31);
    struct Flash { double fwhm; int frames; int distance; };
    // A point of 400 ADU in all, spread by the seeing (a peak of 157 ADU at
    // 1.5 px, 22 ADU at 4 px), on the first frame; fading by a third.
    const auto clip = [&](const Flash& flash) {
        std::vector<FramePtr> frames;
        const double s = flash.fwhm / 2.3548200450309493;
        const int cx = glareTo + flash.distance, cy = kHeight / 2;
        for (int i = 0; i < 160; ++i)
        {
            auto frame = std::make_shared<Frame>();
            frame->width = kWidth; frame->height = kHeight;
            frame->frameIndex = 1000 + static_cast<uint64_t>(i);
            frame->timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{33 * i};
            frame->testSource = true;
            frame->data.resize(static_cast<size_t>(kWidth) * kHeight);
            const int lit = i - 120;
            const double peak = lit >= 0 && lit < flash.frames ? 400.0 / (2 * std::numbers::pi * s * s) * (3 - lit) / 3 : 0;
            for (int y = 0; y < kHeight; ++y)
                for (int x = 0; x < kWidth; ++x)
                {
                    const double r2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                    const double value = background(x) + noise(random) + peak * std::exp(-r2 / (2 * s * s));
                    frame->data[static_cast<size_t>(y) * kWidth + x] = static_cast<uint8_t>(std::clamp(std::round(value), 0.0, 255.0));
                }
            frames.push_back(frame);
        }
        return frames;
    };
    for (const double fwhm : {1.5, 2.5, 4.0})
        for (const int lit : {1, 3})
            for (const int distance : {3, 6, 12, 20})
                for (const int margin : {0, 8})
                {
                    const Flash flash{fwhm, lit, distance};
                    const QString what = QString("FWHM %1 px, %2 frames, %3 px from the glare, margin %4")
                        .arg(fwhm).arg(lit).arg(distance).arg(margin);
                    const auto frames = clip(flash);
                    DetectionSettings settings = defaultDetectionSettings(Watch::MoonFlashes);
                    settings.sigma = 8;
                    settings.minPixels = 2;
                    settings.ignoreAboveShare = 0.2;
                    settings.ignoreMarginPixels = margin;
                    FlashDetector detector(settings);
                    std::optional<DetectionSummary> trigger;
                    for (const FramePtr& frame : frames)
                        if (observe(detector, *frame) && !trigger) trigger = detector.summary();
                    // Beyond the margin it always triggers; inside, never.
                    QVERIFY2(trigger.has_value() == (distance > margin), qPrintable(what));
                    if (!trigger) continue;
                    QVERIFY2(trigger->frameIndex == 1120, qPrintable(what));
                    QVERIFY2(std::abs(trigger->peakX - (glareTo + distance)) <= 1, qPrintable(what));
                    // Measured as the event writer does, with tonight's width.
                    const SpotCheck check = checkSpot(frames, trigger->frameIndex, trigger->peakX, trigger->peakY, 0.2);
                    QVERIFY2(check.measured, qPrintable(what + ": " + check.unmeasured));
                    const SpotVerdict verdict = judgeSpot(check, 1, 0, widthLimit(sharpestShare(kWidthAllowance * fwhm)));
                    QVERIFY2(verdict.label != SpotLabel::SensorHit, qPrintable(what + ": " + verdict.facts));
                    const bool strong = lit >= 2 && distance > kGlareMarginPixels;
                    QVERIFY2((verdict.label == SpotLabel::Strong) == strong, qPrintable(what + ": " + verdict.facts));
                }
}

// Feature-79: the clock warning reads what a check recorded, in either
// quoting, and says nothing when the clock was checked and close.
void SessionRecordTest::aFlashWatchIsWarnedAboutAnUncheckedClock()
{
    // 13 December 2026, as a clip recorded it: no service, no comparison.
    const std::string night = "at=2026-12-13T16:21:40.411Z windows_time=\"unavailable: The following error occurred: "
        "The service has not been started. (0x80070426)\" ntp=off";
    const std::string both = clockWarning(night);
    QVERIFY(both.find("Windows Time service is not running") != std::string::npos);
    QVERIFY(both.find("If no other time program does") != std::string::npos);
    QVERIFY(both.find("not compared with a time server") != std::string::npos);
    // The session start's field, whose inner quotes are single.
    std::string single = night;
    std::replace(single.begin(), single.end(), '"', '\'');
    QCOMPARE(clockWarning(single), both);
    const std::string checked = "at=2026-12-14T01:00:00.000Z windows_time=\"status: Leap Indicator: 0(no warning)\" "
        "ntp_server=pool.ntp.org server_minus_pc_ms=%1 round_trip_ms=30.0 (the true offset is within half the round trip, if the server is right)";
    QVERIFY(clockWarning(QString::fromStdString(checked).arg("12.5").toStdString()).empty());
    const std::string behind = clockWarning(QString::fromStdString(checked).arg("250.0").toStdString());
    QVERIFY2(behind.find("250 ms behind the time server") != std::string::npos, behind.c_str());
    QVERIFY(behind.find("Windows Time") == std::string::npos);
    QVERIFY(clockWarning("at=2026-12-14T01:00:00.000Z windows_time=\"status: ok\" ntp_server=pool.ntp.org "
        "ntp=\"no answer\"").find("did not answer") != std::string::npos);
    const std::string wrongServer = "at=2026-12-14T01:00:00.000Z windows_time=\"status: ok\" ntp_server=pool.ntp.org "
        "ntp=\"the server's own clock is not synchronized\"";
    QVERIFY(clockWarning(wrongServer).find("The time server is not synchronized itself") != std::string::npos);
    QVERIFY(clockCheckSummary(wrongServer).ends_with("time server is not synchronized itself"));
    QVERIFY(clockWarning({}).empty());

    // Feature-134: structured clock-check summary never exposes localized w32tm text or server IP.
    const std::string withIp = "at=2026-12-28T13:11:19.400Z windows_time='status: localized-text ReferenceId: 192.0.2.55' "
        "ntp_server=192.0.2.55 server_minus_pc_ms=35.2 round_trip_ms=210.3";
    const std::string sum = clockCheckSummary(withIp);
    QCOMPARE(sum, std::string("Checked at 13:11:19 UTC · server minus PC +35.2 ms · round trip 210.3 ms"));
    QVERIFY(sum.find("192.0.2.55") == std::string::npos);
    QVERIFY(sum.find("localized-text") == std::string::npos);
    QVERIFY(clockCheckSummary(night).find("time-server check off") != std::string::npos);
    QVERIFY(clockCheckSummary(night).find("Windows Time service unavailable") != std::string::npos);
    QVERIFY(clockCheckSummary("at=2026-12-14T01:00:00.000Z windows_time=\"status: ok\" ntp_server=192.0.2.55 ntp=\"no answer\"")
        .find("time server did not answer") != std::string::npos);
    QCOMPARE(clockCheckSummary("NTP +1.2 ms"), std::string("NTP +1.2 ms"));
    QCOMPARE(clockCheckSummary("not made"), std::string("Not made"));
    QCOMPARE(clockCheckSummary({}), std::string{});
}

// Done-when item 8: the site on session_start, in event.txt, in
// recording.txt, in the SER header, and speeds in degrees per second.
void SessionRecordTest::theSiteIsRecordedEverywhere()
{
    ObservingSite site;
    site.observer = "A. Observer";
    site.site = "Test field";
    site.latitudeDeg = 37.98;
    site.longitudeDeg = 23.73;
    site.heightM = 100;
    site.telescope = "C9.25";
    site.apertureMm = 235;
    site.focalLengthMm = 2350;
    site.pixelSizeUm = 3.75;
    QVERIFY(std::abs(*site.arcsecPerPixel() - 0.32914) < 1e-4);

    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 90, 50);
    const QString output = QDir(directory.path()).filePath("events");
    QObject context;
    bool ended = false;
    Session::Notifications notices;
    notices.ended = [&] { ended = true; };
    Session session(&context, output, notices);
    session.setDetectorWarmupEnabled(false);
    session.setSite(site);
    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));
    CaptureSettings capture;
    capture.historySeconds = 0.5; capture.postSeconds = 0.3; capture.maxPostSeconds = 1;
    session.setCaptureSettings(capture);
    session.scheduleRecording({timeOf(10), timeOf(80)});
    QString error;
    QVERIFY(session.start(error, Session::Mode::Monitoring));
    QTRY_VERIFY_WITH_TIMEOUT(ended, 10000);
    session.stop();
    session.recordingWriter().waitIdle();

    const QString moonEvents = latestWatch(eventsFolder(output, Target::Moon));
    QTRY_VERIFY2_WITH_TIMEOUT(([&] {
        return contents(QDir(moonEvents).filePath("candidates.txt"))
            .contains(" observer=\"A. Observer\" site=\"Test field\" latitude_deg=37.98000 longitude_deg=23.73000 height_m=100 telescope=\"C9.25\"");
    })(), qPrintable(contents(QDir(moonEvents).filePath("candidates.txt"))), 10000);
    const QDir folder = recordingFolder(latestWatch(eventsFolder(output, Target::Moon)));
    const QString note = contents(folder.filePath("recording.txt"));
    QVERIFY(note.contains("observer: A. Observer\n") && note.contains("image_scale_arcsec_per_pixel: 0.329\n"));
    QFile ser(folder.filePath("recording.ser"));
    QVERIFY(ser.open(QIODevice::ReadOnly));
    QCOMPARE(QByteArray(ser.read(178).constData() + 122), QByteArray("C9.25"));
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        for (const QString& clip : QDir(moonEvents + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (contents(QDir(QDir(moonEvents + "/clips").filePath(clip)).filePath("event.txt")).contains("telescope: C9.25\n"))
                return true;
        return false;
    })(), 10000);

    // The overview gives the speed in degrees per second.
    std::mt19937 random(45);
    std::vector<FramePtr> frames;
    for (uint64_t i = 0; i < 70; ++i)
    {
        auto frame = std::const_pointer_cast<Frame>(makeFrame(i, random));
        if (i >= 35 && i < 60)
            for (int y = 20; y < 23; ++y)
                for (int x = 2 * static_cast<int>(i - 35); x < 2 * static_cast<int>(i - 35) + 3; ++x)
                    frame->data[static_cast<size_t>(y) * 64 + x] = 220;
        frames.push_back(frame);
    }
    OverviewRequest request;
    request.onsetFrameIndex = 36;
    request.arcsecPerPixel = site.arcsecPerPixel();
    const ClipOverview overview = makeClipOverview(frames, request);
    QVERIFY2(overview.activity.contains("°/s)"), qPrintable(overview.activity));
}

// Feature-17: manual recording in Preview works with an optional frame limit,
// writes complete SER evidence, and never touches candidates.txt.
void SessionRecordTest::previewRecordingWithFrameLimitWritesExactFramesWithoutCandidates()
{
    QTemporaryDir directory;
    const QString input = makeRecording(directory.path(), 40, -1);
    const QString root = QDir(directory.path()).filePath("root");
    QDir().mkpath(root);
    QObject context;
    Session session(&context, root, {});
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    QVERIFY(session.requestRecording(true, 10));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames == 10 && !session.recordingStatus().active, 5000);
    session.recordingWriter().waitIdle();
    session.stop();

    const QDir folder = recordingFolder(root);
    QVERIFY(folder.exists());
    const QString note = contents(folder.filePath("recording.txt"));
    QVERIFY2(note.contains("session_mode: preview\n") && note.contains("frame_limit: 10\n")
        && note.contains("frames_written: 10\n") && note.contains("ended: reached frame limit\n")
        && note.endsWith("complete: yes\n"), qPrintable(note));
    SerReader reader;
    std::string readError;
    QVERIFY2(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, readError), readError.c_str());
    QCOMPARE(reader.frameCount(), 10);
    QVERIFY(!QFile::exists(QDir(eventsFolder(root, Target::Moon)).filePath("candidates.txt")));
}

void SessionRecordTest::undatedReplayRecordingUsesCurrentUtcFolderAndLeavesSerUndated()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    // Build an undated SER file (8 fps = 125 ms/frame) so we verify both the
    // host-UTC folder stamp and preservation of the source's exact frame rate.
    const QString input = QDir(directory.path()).filePath("undated_input.ser");
    {
        QFile file(input);
        QVERIFY(file.open(QIODevice::WriteOnly));
        SerWriter writer(file);
        QString err;
        std::mt19937 random(77);
        Frame layout = *makeFrame(0, random);
        layout.timestamp = std::chrono::system_clock::time_point{};
        layout.timestampKnown = false;
        QVERIFY2(writer.start(layout, "undated source", err), qPrintable(err));
        for (int i = 0; i < 20; ++i)
        {
            Frame frame = *makeFrame(static_cast<uint64_t>(i), random);
            frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{i * 125};
            frame.timestampKnown = false;
            QVERIFY2(writer.append(frame, err), qPrintable(err));
        }
        QVERIFY2(writer.finish(err), qPrintable(err));
    }

    const QString root = QDir(directory.path()).filePath("root");
    QDir().mkpath(root);
    QObject context;
    Session session(&context, root, {});
    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    QVERIFY(session.requestRecording(true, 6));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames == 6 && !session.recordingStatus().active, 5000);
    session.recordingWriter().waitIdle();
    session.stop();

    const QDir folder = recordingFolder(root);
    QVERIFY(folder.exists());
    const QString year = QDateTime::currentDateTimeUtc().toString("yyyy");
    QVERIFY2(!folder.dirName().startsWith("1970"), qPrintable(folder.dirName()));
    QVERIFY2(folder.dirName().startsWith(year), qPrintable(folder.dirName()));

    const QString note = contents(folder.filePath("recording.txt"));
    QVERIFY2(note.contains("recorded_at_utc: " + year + "-"), qPrintable(note));
    QVERIFY2(note.contains("first_frame_utc: unknown\n"), qPrintable(note));
    QVERIFY2(note.contains("ser_timestamps: relative intervals anchored at recorded_at_utc (capture UTC unknown)\n"),
        qPrintable(note));
    QVERIFY2(note.contains("last_frame_utc: unknown\n"), qPrintable(note));
    QVERIFY2(!note.contains("1970-01-01"), qPrintable(note));
    QVERIFY2(note.endsWith("complete: yes\n"), qPrintable(note));

    const QString framesText = contents(folder.filePath("frames.txt"));
    QVERIFY2(framesText.contains(" unknown relative_s="), qPrintable(framesText));
    QVERIFY2(!framesText.contains("1970-01-01"), qPrintable(framesText));
    QVERIFY2(!framesText.contains("ser_utc_ticks="), qPrintable(framesText));

    // Verify both DateTime (offset 162) and DateTime_UTC (offset 170) are
    // populated and equal so external SER players honor the trailer FPS.
    QFile rawSer(folder.filePath("recording.ser"));
    QVERIFY(rawSer.open(QIODevice::ReadOnly));
    const QByteArray header = rawSer.read(178);
    QCOMPARE(header.size(), 178);
    QCOMPARE(header.mid(162, 8), header.mid(170, 8));
    QVERIFY(header.mid(162, 8) != QByteArray(8, '\0'));
    rawSer.close();

    SerReader reader;
    std::string readError;
    QVERIFY2(reader.open(std::filesystem::path(folder.filePath("recording.ser").toStdWString()), 30, readError),
        readError.c_str());
    QCOMPARE(reader.frameCount(), 6);
    QVERIFY(reader.hasFrameTimes());
    QCOMPARE(reader.frameTime(1) - reader.frameTime(0), std::chrono::milliseconds{125});
    QVERIFY(!reader.startTime().has_value());
    QVERIFY(!reader.hasAbsoluteTime());
}

void SessionRecordTest::outputPathsAndValidationSeparateModesAndDetectIssues()
{
    QTemporaryDir dir;
    const QString root = QDir(dir.path()).filePath("astro");
    QCOMPARE(eventsFolder(root, Target::Moon), QDir(root).filePath("events/moon"));
    QCOMPARE(eventsFolder(root, Target::Sky), QDir(root).filePath("events/sky"));
    QCOMPARE(recordingsFolder(root), QDir(root).filePath("recordings"));
    QCOMPARE(timelapsesFolder(root), QDir(root).filePath("timelapses"));

    QVERIFY(!isCloudSyncedPath(defaultOutputFolder()));
    QVERIFY(isCloudSyncedPath("C:/Users/Test/OneDrive/Pictures/SeleneWatch"));

    const OutputFolderCheck missing = checkOutputFolder(root, 0, false);
    QVERIFY(!missing.ok && missing.folderMissing && !missing.mountMissing);

    const OutputFolderCheck created = checkOutputFolder(root, 0, true);
    QVERIFY(created.ok && !created.belowReserve);

    // ensureOutputFolder and createUniqueOutputFolder preserve suffixes and retry collisions.
    const QString nested = QDir(root).filePath("nested/journals");
    QVERIFY(ensureOutputFolder(nested));
    QVERIFY(ensureOutputFolder(nested)); // Existing parent succeeds cleanly.
    QString folderErr;
    const QString first = createUniqueOutputFolder(nested, "run_v1", folderErr);
    const QString second = createUniqueOutputFolder(nested, "run_v1", folderErr);
    const QString third = createUniqueOutputFolder(nested, "run_v1", folderErr);
    QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("run_v1"));
    QCOMPARE(QFileInfo(second).fileName(), QStringLiteral("run_v1-2"));
    QCOMPARE(QFileInfo(third).fileName(), QStringLiteral("run_v1-3"));

    // A regular file blocking the parent causes both helpers to fail cleanly.
    const QString blockingFile = QDir(root).filePath("not-a-dir");
    QFile parentBlocker(blockingFile);
    QVERIFY(parentBlocker.open(QIODevice::WriteOnly));
    parentBlocker.write("file");
    parentBlocker.close();
    QVERIFY(!ensureOutputFolder(blockingFile));
    QVERIFY(createUniqueOutputFolder(blockingFile, "child", folderErr).isEmpty());
    QVERIFY(!folderErr.isEmpty());

    const OutputFolderCheck lowSpace = checkOutputFolder(root, 10 * kGiB, false,
        [](const QString&) { return std::optional<uint64_t>{kGiB}; });
    QVERIFY(lowSpace.ok && lowSpace.belowReserve);

    QFile blocker(QDir(dir.path()).filePath("blocker"));
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.close();
    const OutputFolderCheck blocked = checkOutputFolder(QDir(dir.path()).filePath("blocker/out"), 0, true);
    QVERIFY(!blocked.ok && blocked.notWritable);

    const OutputFolderCheck missingDrive = checkOutputFolder("Z:/DefinitelyMissingDriveXYZ/SeleneWatch", 0, true);
    QVERIFY(!missingDrive.ok && missingDrive.mountMissing);
}

void SessionRecordTest::nightlyReportIncludesInlineAnimatedGifControls()
{
    QTemporaryDir dir;
    const QString watchDir = dir.path();
    QVERIFY(QDir(watchDir).mkpath("clips/20261123-010203-000"));

    // Write a minimal candidates.txt, event.txt (brief event), and a dummy 04_event_preview.gif.
    {
        QFile f(QDir(watchDir).filePath("candidates.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("2026-11-23T01:00:00.000Z session_start target=sky source=\"Test\"\n");
        f.write("2026-11-23T01:02:03.000Z record_id=1 trigger_frame_index=10 kind=flash clip=20261123-010203-000\n");
    }
    {
        QFile f(QDir(watchDir).filePath("clips/20261123-010203-000/event.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("mode: sky\nframe_size: 640x480\n");
        f.write("trigger: trigger_time=2026-11-23T01:02:03.000Z trigger_frame_index=10 kind=flash peak_sigma=20.0 bright_pixel_count=15 peak=(100,100)\n");
        f.write("overview: 00_overview.png active_frames=2 run_frames=2 run_seconds=0.05 run_moved_px=0\n");
        f.write("complete: yes\n");
    }
    {
        QFile gif(QDir(watchDir).filePath("clips/20261123-010203-000/04_event_preview.gif"));
        QVERIFY(gif.open(QIODevice::WriteOnly));
        gif.write("GIF89a");
    }
    {
        QFile overview(QDir(watchDir).filePath("clips/20261123-010203-000/00_overview.png"));
        QVERIFY(overview.open(QIODevice::WriteOnly));
        overview.write("PNG");
    }
    {
        QFile diff(QDir(watchDir).filePath("clips/20261123-010203-000/03_diff_annotated.png"));
        QVERIFY(diff.open(QIODevice::WriteOnly));
        diff.write("PNG");
    }

    QString err;
    const QString reportPath = writeNightlyReport(watchDir, err);
    QVERIFY2(!reportPath.isEmpty(), qPrintable(err));
    const QString html = contents(reportPath);
    // Feature-86: the page-wide "Play all GIFs" button was removed at the
    // observer's request; each card keeps its own GIF toggle.
    QVERIFY(!html.contains("id='toggleAllGifs'"));
    QVERIFY(!html.contains("Play all GIFs"));
    QVERIFY(html.contains("class='gifToggle'"));
    // Feature-88: the GIF plays in place of the card's overview.
    QVERIFY(html.contains("<span hidden class='gifSrc' data-src='clips/20261123-010203-000/04_event_preview.gif'></span>"));
    QVERIFY(html.contains("img.src=show?src.dataset.src:img.dataset.still;"));
    // The overview stays until the observer plays the GIF.
    QVERIFY(!html.contains("briefGifs"));
    // Clicking the card's overview or file links opens them in a new tab so
    // closing the preview does not close the report.
    QVERIFY2(html.contains("class='overview' href='clips/20261123-010203-000/00_overview.png' target='_blank' rel='noopener'"),
        qPrintable(html));
    QVERIFY(html.contains("href=\"clips/20261123-010203-000/event.txt\" target=\"_blank\" rel=\"noopener\">Clip metadata</a>"));
    const QString page = contents(QDir(watchDir).filePath("events/event-0001.html"));
    QVERIFY(page.contains("href=\"../clips/20261123-010203-000/03_diff_annotated.png\" target=\"_blank\" rel=\"noopener\""));
    QVERIFY(page.contains("class='gifToggle'"));

    // A shadows watch under events/moon labels its report for Moon (or Sun),
    // while a lunar impact-flash watch keeps "Moon watch".
    const QString moonShadowsDir = QDir(dir.path()).filePath("events/moon/session-shadows");
    const QString moonFlashesDir = QDir(dir.path()).filePath("events/moon/session-flashes");
    QVERIFY(QDir().mkpath(moonShadowsDir) && QDir().mkpath(moonFlashesDir));
    for (const auto& [folder, watchName, expectedHeading] : {
             std::tuple{moonShadowsDir, "moon_shadows", "<h1>Moon (or Sun) shadows watch</h1>"},
             std::tuple{moonFlashesDir, "moon_flashes", "<h1>Moon watch</h1>"}})
    {
        {
            QFile cand(QDir(folder).filePath("candidates.txt"));
            QVERIFY(cand.open(QIODevice::WriteOnly | QIODevice::Text));
            cand.write("2026-11-24T14:57:32.000Z session_start target=moon source=\"Test\"\n");
        }
        {
            QFile sess(QDir(folder).filePath("session.txt"));
            QVERIFY(sess.open(QIODevice::WriteOnly | QIODevice::Text));
            sess.write(QString("2026-11-24T14:57:32.000Z monitoring_start target=moon watch=%1\n").arg(watchName).toUtf8());
        }
        QString reportErr;
        const QString p = writeNightlyReport(folder, reportErr);
        QVERIFY2(!p.isEmpty(), qPrintable(reportErr));
        const QString reportHtml = contents(p);
        QVERIFY2(reportHtml.contains(expectedHeading), qPrintable(reportHtml));
    }
}

void SessionRecordTest::nightlyReportShowsSetupStreamHealthTimelapseAndMultiHourGuiding()
{
    QTemporaryDir dir;
    const QString watchDir = QDir(dir.path()).filePath("events/moon/session-20261126-010000-000");
    QVERIFY(QDir().mkpath(watchDir + "/timelapse"));

    // 0-clip watch: detector config, camera/optics, timing, stream health,
    // multi-hour guiding (~7 hours / 25,200 1 Hz lines), timelapse and autotune.
    {
        QFile cand(QDir(watchDir).filePath("candidates.txt"));
        QVERIFY(cand.open(QIODevice::WriteOnly | QIODevice::Text));
        cand.write(
            "2026-11-26T01:00:00.000Z session_start camera=\"ASI678MM\" sensor_adc_bits=\"12\" "
            "sdk=\"1.35\" serial=\"abc\" exposure=\"20 ms\" gain=\"150\" offset=\"10\" binning=\"1\" roi=\"1920x1080\" "
            "sample_layout=\"Raw16\" usb_bandwidth=\"80\" high_speed=\"on\" frame_time=\"host UTC\" frame_index=\"source\" "
            "observer=\"Test Observer\" site=\"Test Site\" telescope=\"C11\" aperture_mm=279 focal_length_mm=2800 "
            "pixel_size_um=2.00 image_scale_arcsec_per_pixel=0.147 software=\"SeleneWatch 2026.11-01\" "
            "testing_tools=\"off\" clock_check=\"NTP +1.2 ms\" source=\"ZWO ASI678MM\"\n");
    }
    {
        QFile sess(QDir(watchDir).filePath("session.txt"));
        QVERIFY(sess.open(QIODevice::WriteOnly | QIODevice::Text));
        sess.write(
            "2026-11-26T01:00:00.000Z monitoring_start target=moon watch=moon_flashes\n"
            "2026-11-26T01:00:00.001Z detector_config sigma=6.5 min_pixels=4 max_pixels=400 one_frame=no "
            "ref_s=2.5 min_noise_adu=2 max_box_ratio=0.35 darkening=no ignore_above_share=0.55 mask_shapes=2 "
            "stabilize=yes history_s=5 post_s=3 max_post_s=10\n"
            "2026-11-26T02:30:00.000Z detector_change sigma=7.0 min_pixels=5 max_pixels=400 one_frame=no "
            "ref_s=2.5 min_noise_adu=2 max_box_ratio=0.35 darkening=no stabilize=yes\n"
            "2026-11-26T01:00:00.002Z timelapse_start interval_s=30 folder=timelapse\n"
            "2026-11-26T08:00:00.000Z timelapse_stop frames=840 skipped=2 video=timelapse/timelapse.mp4 reason=\"monitoring stopped\"\n"
            "2026-11-26T08:00:00.000Z monitoring_stop seconds=25200.000 frames=755990 fps=30.00 frame_gaps=10 source_drops=3 "
            "stab_active=755000 stab_fallback=990 processing_frames=100 processing_ms=250 processing_paced_ms=230 "
            "processing_budget_ms=500 processing_peak_pct=93.5 processing_near_s=12 limited_search_frames=7 reason=monitoring stopped\n"
            "2026-11-26T02:31:00.000Z processing_near_start\n"
            "2026-11-26T02:31:12.000Z processing_near_end\n");
    }
    {
        QFile tlVideo(QDir(watchDir).filePath("timelapse/timelapse.mp4"));
        QVERIFY(tlVideo.open(QIODevice::WriteOnly));
        tlVideo.write("MP4");
        QFile tlMeta(QDir(watchDir).filePath("timelapse/timelapse.txt"));
        QVERIFY(tlMeta.open(QIODevice::WriteOnly | QIODevice::Text));
        tlMeta.write("frames: 840\n");
        QFile at(QDir(watchDir).filePath("autotune.txt"));
        QVERIFY(at.open(QIODevice::WriteOnly | QIODevice::Text));
        at.write("2026-11-26T00:55:00.000Z autotune_k target=moon k_from=6.0 k_to=6.5\n");
    }
    // 7-hour guiding.txt at 1 Hz (25,200 offset lines) with a brief lock loss and guide pulses.
    {
        QFile gf(QDir(watchDir).filePath("guiding.txt"));
        QVERIFY(gf.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&gf);
        out << "2026-11-26T01:00:00.000Z guide_config mount=\"ASCOM EQMod\" calibrated=yes "
               "west_px_per_s=12.500,-0.400 north_px_per_s=0.300,12.200 tolerance_px=8.0 give_up_px=30.0 "
               "gain=0.7 max_pulse_ms=1000 settle_s=0.5\n";
        // Mixed log: calibration pulses must stay excluded from guide pulse count and duration.
        out << "2026-11-26T00:59:10.000Z guide_pulse purpose=calibration direction=West ms=500 estimate=+0.00,+0.00 found=+6.25,-0.20\n";
        out << "2026-11-26T00:59:20.000Z guide_pulse purpose=calibration direction=East ms=500 estimate=+0.00,+0.00 found=-6.25,+0.20\n";
        out << "2026-11-26T00:59:30.000Z guide_pulse purpose=calibration direction=North ms=500 estimate=+0.00,+0.00 found=+0.15,+6.10\n";
        out << "2026-11-26T00:59:40.000Z guide_pulse purpose=calibration direction=South ms=500 estimate=+0.00,+0.00 found=-0.15,-6.10\n";
        const qint64 baseMs = QDateTime::fromString("2026-11-26T01:00:00.000Z", Qt::ISODateWithMs).toMSecsSinceEpoch();
        for (int s = 0; s < 25200; ++s)
        {
            const QString ts = QDateTime::fromMSecsSinceEpoch(baseMs + int64_t{s} * 1000, QTimeZone::utc()).toString(Qt::ISODateWithMs);
            // The names come from guiding itself, so the report cannot read others (Feature-85).
            if (s == 10000)
                out << ts << " guide_state state=\"" << lockStateName(LockState::Searching) << "\" frame=300000 reason=\"cloud\"\n";
            if (s == 10060)
                out << ts << " guide_state state=\"" << lockStateName(LockState::Locked) << "\" frame=301800 reason=\"\"\n";
            if (s >= 10000 && s < 10060)
            {
                out << ts << " guide_offset state=\"" << lockStateName(LockState::Searching) << "\" mode=guiding frame=" << (s * 30)
                    << " region=10,10,64,64 binning=1 dx=+0.00 dy=+0.00 score=0.100 valid=no estimate=none samples=0\n";
                continue;
            }
            const double dx = 1.5 * std::sin(s * 0.01);
            const double dy = -1.0 * std::cos(s * 0.007);
            out << ts << " guide_offset state=\"" << lockStateName(LockState::Locked) << "\" mode=guiding frame=" << (s * 30)
                << " region=10,10,64,64 binning=1 dx=" << QString::number(dx, 'f', 2)
                << " dy=" << QString::number(dy, 'f', 2) << " score=0.950 valid=yes estimate_dx=0.00 estimate_dy=0.00 samples=10\n";
            if (s > 0 && s % 300 == 0)
                out << ts << " guide_pulse purpose=guiding direction=West ms=120 estimate=+1.00,+0.00 found=+1.00,+0.00\n";
        }
    }

    QString err;
    const QString reportPath = writeNightlyReport(watchDir, err);
    QVERIFY2(!reportPath.isEmpty(), qPrintable(err));
    const QString html = contents(reportPath);

    // Camera/optics, detector (even with 0 clips), mid-watch change, timing, stream health.
    QVERIFY(html.contains("ASI678MM"));
    QVERIFY(html.contains("0.147″/px"));
    QVERIFY(html.contains("Moon impact flashes"));
    QVERIFY(html.contains("6.5 σ"));
    QVERIFY(html.contains("4 – 400 px"));
    QVERIFY(html.contains("2 shapes"));
    QVERIFY(html.contains("5 s pre · 3–10 s post"));
    QVERIFY(html.contains("1 mid-watch change"));
    QVERIFY(html.contains("NTP +1.2 ms"));
    QVERIFY(html.contains("755990"));
    QVERIFY(html.contains("Frame gaps</th><td class='warn'>10</td>"));
    QVERIFY(html.contains("Camera drops</th><td class='warn'>3</td>"));
    QVERIFY(html.contains("Stabilizer lock"));
    QVERIFY(html.contains("2.50 ms/frame"));
    QVERIFY(html.contains("46.0%"));
    QVERIFY(html.contains("93.5%"));
    QVERIFY(html.contains("12.0 s near capacity"));
    QVERIFY(html.contains("Frames with limited patch searches"));
    QVERIFY(html.contains("Processing near capacity"));
    QVERIFY(html.contains("Processing warning ended"));

    // Guiding config, stats (excluding calibration pulses), and multi-hour bounded SVG chart.
    QVERIFY(html.contains("ASCOM EQMod"));
    QVERIFY(html.contains("8.0 px (give up 30.0 px)"));
    QVERIFY(html.contains("25140 locked, 60 lost"));
    QVERIFY(html.contains("RMS error (total)"));
    QVERIFY(html.contains("Peak excursion"));
    QVERIFY(html.contains("83 (9960 ms total)"));
    QVERIFY(html.contains("Lock losses</th><td class='warn'>1</td>"));
    QVERIFY(html.contains("<div class='guideChart'><svg"));
    const qsizetype svgStart = html.indexOf("<div class='guideChart'><svg");
    const qsizetype svgEnd = html.indexOf("</svg>", svgStart);
    QVERIFY(svgStart > 0 && svgEnd > svgStart);
    const qsizetype svgBytes = svgEnd - svgStart;
    // Multi-hour guiding SVG must stay compact (bucketed to <= 300 bins), not 25,200 points.
    QVERIFY2(svgBytes < 30000, qPrintable(QString("SVG too large: %1 bytes").arg(svgBytes)));

    // Watch time-lapse section and autotune.txt link.
    QVERIFY(html.contains("id='timelapse'"));
    QVERIFY(html.contains("1 frame every 30 s"));
    QVERIFY(html.contains("840 (2 skipped)"));
    QVERIFY(html.contains("timelapse/timelapse.mp4"));
    QVERIFY(html.contains("href=\"autotune.txt\" target=\"_blank\" rel=\"noopener\">Auto-tune log</a>"));

    // Verify Session::logAutoTune never writes top-level .txt files outside session folders.
    const QString rootOut = QDir(dir.path()).filePath("live_out");
    QObject ctx;
    Session session(&ctx, rootOut, {});
    CaptureSettings cap;
    cap.target = Target::Sky;
    session.setCaptureSettings(cap);
    session.logAutoTune("2026-11-26T00:50:00.000Z autotune_k target=sky k_from=10.0 k_to=9.0\n");
    session.logRecord("2026-11-26T00:51:00.000Z exposure_change exposure_ms=10 to 20 gain=1 to 1 reason=\"preview\"\n");
    QVERIFY(QDir(eventsFolder(rootOut, Target::Sky)).entryList({"*.txt"}, QDir::Files).isEmpty());
}

void SessionRecordTest::eventWriterPreviewFailureStillSavesEvidenceAndMarksComplete()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // Budget holds the two 64x48 Mono8 frames (6,144 B) plus tiny overhead, but
    // refuses any 64x48 Grayscale8 (3,072 B) or RGB32 (12,288 B) preview image.
    MemoryBudget tightBudget(7000);
    auto makeBudgetFrame = [&](uint64_t idx, uint8_t fill) {
        auto f = std::make_shared<Frame>();
        f->width = 64;
        f->height = 48;
        f->frameIndex = idx;
        f->timestamp = timeOf(idx);
        f->steadyTimestamp = steady_clock::time_point{} + milliseconds{static_cast<int64_t>(idx) * 33};
        f->testSource = true;
        f->data = BudgetVector<uint8_t>(BudgetAllocator<uint8_t>(tightBudget));
        f->data.assign(64 * 48, fill);
        return f;
    };

    QObject context;
    std::vector<ClipWriteResult> results;
    {
        EventWriter writer(&context, dir.path(), 16 * 1024 * 1024,
            [&](const ClipWriteResult& r) { results.push_back(r); });
        writer.setFlashSolveEnabled(false);
        writer.setFreeSpace([](const QString&) -> std::optional<uint64_t> { return kGiB; });

        // 1. Display PNG allocation fails under RAM limit after event.ser is written:
        // evidence must remain saved and complete, with preview notes in event.txt.
        EventClip clip(tightBudget);
        clip.stream.source = "TEST tight budget";
        clip.stream.camera = "TEST camera";
        clip.frames.push_back(makeBudgetFrame(10, 90));
        clip.frames.push_back(makeBudgetFrame(11, 140));
        ClipTrigger trigger;
        trigger.onsetFrameIndex = 11;
        trigger.triggerFrameIndex = 11;
        trigger.triggerTime = timeOf(11);
        trigger.peakSigma = 9.5;
        trigger.peakAdu = 50.0;
        trigger.brightPixelCount = 9;
        trigger.peakX = 31;
        trigger.peakY = 21;
        trigger.boxX = 30;
        trigger.boxY = 20;
        trigger.boxWidth = 3;
        trigger.boxHeight = 3;
        clip.triggers.push_back(trigger);
        clip.peak.ready = true;
        clip.peak.frameIndex = 11;
        clip.peak.peakSigma = 9.5;
        clip.peak.peakAdu = 50.0;
        clip.peak.brightPixels = 9;
        clip.peak.peakX = 31;
        clip.peak.peakY = 21;
        clip.peak.boxX = 30;
        clip.peak.boxY = 20;
        clip.peak.boxWidth = 3;
        clip.peak.boxHeight = 3;
        writer.submit(std::move(clip));

        // 2. Evidence write failure (mismatched layout inside event.ser) still logs not_saved=.
        EventClip badClip;
        badClip.stream.source = "TEST bad ser";
        badClip.stream.camera = "TEST camera";
        std::mt19937 rng(7);
        badClip.frames.push_back(makeFrame(20, rng));
        auto mismatched = std::make_shared<Frame>();
        mismatched->width = 32;
        mismatched->height = 32;
        mismatched->frameIndex = 21;
        mismatched->timestamp = timeOf(21);
        mismatched->steadyTimestamp = steady_clock::time_point{} + milliseconds{21 * 33};
        mismatched->testSource = true;
        mismatched->data.assign(32 * 32, 100);
        badClip.frames.push_back(std::move(mismatched));
        ClipTrigger badTrigger;
        badTrigger.onsetFrameIndex = 20;
        badTrigger.triggerFrameIndex = 20;
        badTrigger.triggerTime = timeOf(20);
        badTrigger.peakSigma = 8.0;
        badClip.triggers.push_back(badTrigger);
        writer.submit(std::move(badClip));

        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{2}, 5000);
        writer.shutdown();
    }

    // Clip 1: saved and marked complete despite missing PNG previews.
    QVERIFY2(!results[0].folder.isEmpty(), qPrintable(results[0].notSaved));
    QVERIFY(results[0].notSaved.isEmpty());
    QVERIFY(!QFileInfo::exists(QDir(results[0].folder).filePath("01_baseline.png")));
    QVERIFY(!QFileInfo::exists(QDir(results[0].folder).filePath("02_event_peak.png")));
    QVERIFY(!QFileInfo::exists(QDir(results[0].folder).filePath("03_diff_annotated.png")));
    const QString eventNote = contents(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY2(eventNote.contains("complete: yes"), qPrintable(eventNote));
    QVERIFY2(eventNote.contains("baseline_preview: not written: RAM limit reached"), qPrintable(eventNote));
    QVERIFY2(eventNote.contains("peak_preview: not written: RAM limit reached"), qPrintable(eventNote));
    QVERIFY2(eventNote.contains("difference_preview: not written: RAM limit reached"), qPrintable(eventNote));
    SerReader reader;
    std::string serErr;
    QVERIFY2(reader.open(std::filesystem::path(QDir(results[0].folder).filePath("event.ser").toStdWString()), 30, serErr), serErr.c_str());
    QCOMPARE(reader.frameCount(), 2);

    // Clip 2: SER write failed -> not saved.
    QVERIFY(results[1].folder.isEmpty());
    QVERIFY(!results[1].notSaved.isEmpty());

    const QString candidates = contents(QDir(dir.path()).filePath("candidates.txt"));
    QVERIFY2(candidates.contains("saved="), qPrintable(candidates));
    QVERIFY2(candidates.contains("not_saved="), qPrintable(candidates));
}

void SessionRecordTest::recordingWriterLocalLunarAtlasOverlayUsesLocalAttribution()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    LunarView localView;
    localView.valid = true;
    localView.solved = true;
    localView.verdict = QStringLiteral("local_fit");
    localView.path = QStringLiteral("local_full_disk");
    localView.variant = QStringLiteral("as_is");
    localView.confidence = 0.91;
    localView.runnerUp = 0.42;
    localView.cx = 160.0;
    localView.cy = 120.0;
    localView.radiusPx = 90.0;
    localView.scaleKmPerPx = 2.5;
    localView.phaseFraction = 0.65;
    localView.phaseName = QStringLiteral("Waxing Gibbous");
    QVERIFY(localView.isLocalSolve());
    QCOMPARE(localView.solverShortName(), QStringLiteral("Local offline"));
    QVERIFY(localView.solverAttribution().contains(QStringLiteral("NASA LROC WAC / LOLA")));

    LunarView remoteView;
    remoteView.path = QStringLiteral("remote_full_disk");
    QVERIFY(!remoteView.isLocalSolve());
    QCOMPARE(remoteView.solverShortName(), QStringLiteral("SkySolver"));
    QCOMPARE(remoteView.solverAttribution(), QStringLiteral("SkySolver (https://skysolver.app)"));

    LunarAtlasRecordingSnapshot snap;
    snap.baseImage = QImage(320, 240, QImage::Format_RGB32);
    snap.baseImage.fill(QColor(24, 24, 28));
    snap.overlay.view = localView;

    RecordingWriter::Status ended;
    RecordingWriter writer([&](const RecordingWriter::Status& s) { ended = s; });
    writer.setFreeSpace([](const QString&) -> std::optional<uint64_t> { return kGiB; });

    std::mt19937 rng(19);
    auto first = makeFrame(0, rng);
    RecordingWriter::Start start;
    start.folder = dir.path();
    start.stream.source = "TEST local atlas";
    start.stream.camera = "TEST camera";
    start.startedBy = "test";
    start.startedAtUtc = first->timestamp;
    start.queueBytes = 4 * 1024 * 1024;
    start.lunarAtlas = snap;

    QVERIFY(writer.start(std::move(start), first));
    QVERIFY(writer.stop("test complete"));
    writer.waitIdle();

    QVERIFY(ended.lunarAtlasSaved);
    const QDir recDir(QDir(dir.path()).filePath(ended.name));
    const QString atlasTxt = contents(recDir.filePath("lunar_atlas.txt"));
    QVERIFY2(atlasTxt.contains("solver: SeleneWatch Local Offline Solver (NASA LROC WAC / LOLA, public domain)"),
        qPrintable(atlasTxt));
    QVERIFY2(atlasTxt.contains("catalog: IAU / USGS Gazetteer of Planetary Nomenclature (public domain)"),
        qPrintable(atlasTxt));

    const QJsonDocument doc = QJsonDocument::fromJson(contents(recDir.filePath("lunar_atlas.json")).toUtf8());
    QVERIFY(doc.isObject());
    const QJsonObject attr = doc.object().value("attribution").toObject();
    QCOMPARE(attr.value("solver").toString(), localView.solverAttribution());
    QCOMPARE(attr.value("catalog").toString(), QStringLiteral("IAU / USGS Gazetteer of Planetary Nomenclature (public domain)"));

    const QImage overlayPng(recDir.filePath("lunar_atlas_overlay.png"));
    QVERIFY(!overlayPng.isNull());
    QVERIFY(overlayPng.width() >= 320 && overlayPng.height() >= 240);
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    SessionRecordTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "session_record_tests.moc"
