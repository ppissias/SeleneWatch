#include "drawn_meteor.h"
#include "watch_folders.h"

#include "recording/nightly_report.h"
#include "recording/output_paths.h"
#include "session/session.h"

#include <QtCore/QTemporaryDir>
#include <QtGui/QImage>
#include <QtTest/QtTest>

// Feature-148: the search for faint meteors in a whole watch, on drawn pictures with camera-like noise.
class FaintMeteorWatchTests : public QObject
{
    Q_OBJECT

private slots:
    void thePaceFollowsTheCameraAndTheComputer();
    void theLineSaysWhatIsSearched();
    void aWatchSavesAClipOfAFaintMeteor_data();
    void aWatchSavesAClipOfAFaintMeteor();
    void aMeteorThatTheDetectorSeesTooIsOneClip();
    void aLongLightIsOneClip();
    void twoMeteorsInOneClipAreNamedApart();
    void theWatchForSlowLightDoesNotSearch();
    void aBusyComputerSkipsFramesAndSaysSo();
    void aFindWhoseFramesAreGoneIsListed();
};

namespace {

using std::chrono::milliseconds;
using std::chrono::nanoseconds;

QString text(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).replace("\r\n", "\n") : QString();
}

// The line of a text that begins so, and a field of it.
QString lineOf(const QString& all, const QString& start)
{
    for (const QString& line : all.split('\n'))
        if (line.startsWith(start)) return line;
    return {};
}

QString field(const QString& line, const QString& name)
{
    return QRegularExpression(" " + name + "=(\\S+)").match(line).captured(1);
}

// The drawn pictures as a recording: each one waits for the search.
class DrawnRecording : public FrameSource
{
public:
    DrawnRecording(int frames, double fps, Light light) : frames_(frames), fps_(fps), light_(std::move(light)) {}
    ~DrawnRecording() override { stop(); }
    bool open(std::string&) override { return true; }
    StreamInfo streamInfo() const override
    {
        StreamInfo info;
        info.source = "TEST: drawn pictures";
        return info;
    }
    void start(FrameSourceListener& listener) override
    {
        worker_ = std::jthread([this, &listener](std::stop_token stop) {
            for (int i = 0; i < frames_ && !stop.stop_requested(); ++i)
            {
                auto frame = std::make_shared<Frame>(picture(i, light_, fps_));
                frame->replayed = true;
                listener.onFrame(std::move(frame));
            }
            listener.onEnded();
        });
    }
    void stop() override
    {
        worker_.request_stop();
        if (worker_.joinable()) worker_.join();
    }

private:
    int frames_;
    double fps_;
    Light light_;
    std::jthread worker_;
};

// What a whole watch on the drawn pictures left behind.
struct Watched
{
    QString folder, list, candidates, report, session;
    std::vector<ClipWriteResult> clips;
    FaintMeteorWatch::Status status;
    [[nodiscard]] QString event(size_t clip = 0) const { return clip < clips.size() ? text(clips[clip].folder + "/event.txt") : QString(); }
};

Watched watch(const QString& output, int frames, double fps, const Light& light, bool search = true, bool meteorOnly = false, Watch kind = Watch::Sky)
{
    Watched result;
    QObject context;
    bool ended = false, reported = false;
    {
        Session::Notifications notices;
        notices.clipWritten = [&](const ClipWriteResult& clip) { result.clips.push_back(clip); };
        notices.ended = [&] { ended = true; };
        notices.reportReady = [&](const QString&, const QString&) { reported = true; };
        Session session(&context, output, std::move(notices));
        session.setWatch(kind);
        session.setSource(std::make_unique<DrawnRecording>(frames, fps, light));
        CaptureSettings settings;
        settings.target = Target::Sky;
        settings.historySeconds = 1;
        settings.postSeconds = 1;
        session.setCaptureSettings(settings);
        session.setFaintMeteors(search);
        session.setMeteorOnly(meteorOnly);
        QString error;
        if (!session.start(error, Session::Mode::Monitoring)) { qWarning() << error; return result; }
        (void)QTest::qWaitFor([&] { return ended; }, 60000);
        session.stop();
        (void)QTest::qWaitFor([&] { return reported; }, 30000);
        result.status = session.faintMeteorStatus();
    }
    QCoreApplication::processEvents();
    result.folder = latestWatch(eventsFolder(output, Target::Sky));
    result.list = text(result.folder + "/faint_meteors.txt");
    result.candidates = text(result.folder + "/candidates.txt");
    result.report = text(result.folder + "/report.html");
    result.session = text(result.folder + "/session.txt");
    return result;
}

// Draws the same path across the sky at every frame rate. The sky and the noise of a shorter
// exposure stay as they are, and the light of the meteor is shared among more frames.
Light meteorAt(double fps, double atSeconds, double x = 80, double y = 60)
{
    const double times = fps / 30;
    return meteor(static_cast<int>(std::lround(atSeconds * fps)), static_cast<int>(std::lround(6 * times)),
        x, y, 10.4 / times, 6 / times, 110 / std::sqrt(times));
}

} // namespace

void FaintMeteorWatchTests::thePaceFollowsTheCameraAndTheComputer()
{
    StreakPace pace;
    uint64_t frame = 0;
    nanoseconds time{};
    // So many seconds of frames, each of which takes this share of its time to search. How often the pace changed.
    const auto run = [&](double fps, double seconds, double busy) {
        int changes = 0;
        for (int i = 0; i < fps * seconds; ++i)
        {
            const nanoseconds step(static_cast<int64_t>(1e9 / fps));
            time += step;
            changes += pace.add(frame++, time, nanoseconds(static_cast<int64_t>(busy * static_cast<double>(step.count()))));
        }
        return changes;
    };
    QCOMPARE(run(30, 0.4, 0.1), 0);
    QCOMPARE(pace.framesTogether(), 0);
    QCOMPARE(run(30, 30, 0.1), 1);
    QCOMPARE(pace.framesTogether(), 1);
    QVERIFY(std::abs(pace.framesPerSecond() - 30) < 0.1);

    // A camera at a border does not change its mind again and again.
    for (int i = 0; i < 4; ++i) QCOMPARE(run(i % 2 ? 49 : 51, 20, 0.1), 0);
    QCOMPARE(run(120, 20, 0.1), 1);
    QCOMPARE(pace.framesTogether(), 4);

    // One slow moment changes nothing. Ten slow seconds do, for the rest of the watch.
    QCOMPARE(run(120, 2, 2.0), 0);
    QCOMPARE(run(120, 18, 0.2), 0);
    QCOMPARE(pace.cellPixels(), 2);
    QCOMPARE(run(120, 20, 0.95), 1);
    QCOMPARE(pace.cellPixels(), 3);
    QCOMPARE(run(120, 30, 0.1), 0);
    QCOMPARE(pace.cellPixels(), 3);

    // Too few frames to see a short meteor three times.
    QCOMPARE(run(5, 30, 0.1), 1);
    QCOMPARE(pace.framesTogether(), 0);
}

void FaintMeteorWatchTests::theLineSaysWhatIsSearched()
{
    FaintMeteorWatch::Status status;
    QVERIFY(faintMeteorLine(status).contains("waiting"));
    status.framesPerSecond = 30;
    status.framesTogether = 1;
    status.frames = 1000;
    status.finds = 2;
    QCOMPARE(faintMeteorLine(status), QString("Faint meteors: 2 found. Every frame is searched."));
    status.skipped = 3;
    QCOMPARE(faintMeteorLine(status), QString("Faint meteors: 2 found. 3 of 1000 frames were not searched."));
    status.skipped = 120;
    status.cellPixels = 3;
    QVERIFY(faintMeteorLine(status).contains("12% of the frames are not searched. Use a smaller camera area or a longer exposure. It looks less finely"));
    status = {true, 0, 1000, 0, 60, 2};
    QVERIFY(faintMeteorLine(status).contains("At 60 frames a second, 2 are added together. An exposure of 33 ms"));
    status = {true, 0, 1000, 0, 5, 0};
    QVERIFY(faintMeteorLine(status).contains("not searched. The camera gives 5.0 frames a second"));
    status.problem = "Could not write.";
    QCOMPARE(faintMeteorLine(status), QString("Could not write."));
}

void FaintMeteorWatchTests::aWatchSavesAClipOfAFaintMeteor_data()
{
    QTest::addColumn<double>("fps");
    QTest::addColumn<int>("together");
    QTest::newRow("30") << 30.0 << 1;
    QTest::newRow("60") << 60.0 << 2;
    QTest::newRow("120") << 120.0 << 4;
}

void FaintMeteorWatchTests::aWatchSavesAClipOfAFaintMeteor()
{
    QFETCH(double, fps);
    QFETCH(int, together);
    QTemporaryDir temp, without;
    const int frames = static_cast<int>(7 * fps);
    const Light light = meteorAt(fps, 4);
    // Without the search nobody sees it, and nothing says that there was one.
    const Watched off = watch(without.path(), frames, fps, light, false);
    QCOMPARE(off.clips.size(), size_t{0});
    QVERIFY(off.list.isEmpty() && !off.report.contains("faint-meteors"));

    // Only keep meteors keeps the video, though no single frame shows a track.
    const Watched result = watch(temp.path(), frames, fps, light, true, true);
    QCOMPARE(result.clips.size(), size_t{1});
    QCOMPARE(result.status.finds, 1);
    QCOMPARE(result.status.skipped, uint64_t{0});
    QCOMPARE(result.status.framesTogether, together);
    const QString event = result.event();
    QVERIFY2(event.contains("meteor_result: Likely") || event.contains("search for faint meteors"), qPrintable(lineOf(event, "meteor_result")));
    QVERIFY(QFile::exists(result.clips[0].folder + "/event.ser"));

    const QString trigger = lineOf(event, "trigger: ");
    QCOMPARE(field(trigger, "kind"), QString("streak"));
    QCOMPARE(field(trigger, "streak_id"), QString("001"));
    QCOMPARE(field(trigger, "streak_frames_together").toInt(), together);
    QVERIFY(field(trigger, "streak_pictures").toInt() >= 5);
    QVERIFY(field(trigger, "streak_sigma").toDouble() > 11);
    QVERIFY(std::abs(field(trigger, "streak_px_s").toDouble() - 360) < 40);
    QVERIFY(!trigger.contains("bright_pixel_count"));
    // Each place, with its frames.
    const qsizetype places = event.count("\nstreak_place: ");
    QCOMPARE(places, field(trigger, "streak_pictures").toLongLong());
    const QString first = lineOf(event, "streak_place: ");
    QCOMPARE(field(first, "last_frame").toInt() - field(first, "first_frame").toInt() + 1, together);
    QCOMPARE(field(first, "first_frame"), field(trigger, "trigger_frame_index"));
    QVERIFY(std::abs(field(first, "first_frame").toInt() - 1000 - 4 * fps) <= 2 * together);

    // What was seen, in words and pictures.
    QVERIFY(event.contains("group: moving") || event.contains("group=moving"));
    QVERIFY2(event.contains("found only by the search for faint meteors: a faint light on"), qPrintable(event));
    QVERIFY(event.contains("peak_preview_role: strongest picture of the light"));
    for (const char* name : {"00_overview.png", "01_baseline.png", "02_event_peak.png", "03_diff_annotated.png"})
        QVERIFY2(!QImage(result.clips[0].folder + "/" + name).isNull(), name);
    if (!qEnvironmentVariableIsEmpty("SELENEWATCH_KEEP_PICTURES"))
        for (const char* name : {"00_overview.png", "03_diff_annotated.png", "04_event_preview.gif"})
            QFile::copy(result.clips[0].folder + "/" + name, qEnvironmentVariable("SELENEWATCH_KEEP_PICTURES") + QString("/%1-").arg(fps) + name);

    // The list, the journal and the report.
    const QString find = result.list.section(" find id=001", 1);
    QVERIFY2(find.contains(" result=own clip_frame="), qPrintable(result.list));
    QVERIFY(result.list.contains(QString("frames_together=%1 ").arg(together)));
    QVERIFY(result.list.contains(" end searched_s=") && result.list.contains(" skipped_frames=0 finds=1 "));
    QVERIFY(result.session.contains(" faint_meteors_start "));
    QVERIFY(result.candidates.contains(" streak_pending ") && result.candidates.contains(" kind=streak "));
    QVERIFY(result.report.contains("<section id='faint-meteors'>") && result.report.contains("Every frame was searched."));
    QVERIFY(result.report.contains("<strong>0</strong>Automatic triggers logged"));
    const QDir pages(result.folder + "/events");
    const QString page = text(pages.filePath(pages.entryList({"event-*.html"}).value(0)));
    QVERIFY(page.contains("Faint meteor 001") && page.contains("found by the search for faint meteors"));
    QVERIFY(!result.report.contains("outcome unknown"));
}

void FaintMeteorWatchTests::aMeteorThatTheDetectorSeesTooIsOneClip()
{
    QTemporaryDir temp;
    const Watched result = watch(temp.path(), 210, 30, meteor(120, 6, 80, 60, 10.4, 6, 1500));
    QCOMPARE(result.clips.size(), size_t{1});
    const QString event = result.event();
    QVERIFY(event.contains(" kind=automatic ") && event.contains(" kind=streak "));
    QVERIFY(event.count("\ntrigger: ") >= 2);
    QVERIFY2(event.contains("; the search for faint meteors saw a faint light on"), qPrintable(event));
    QVERIFY(event.contains("group: moving") || event.contains("group=moving"));
    QCOMPARE(result.status.finds, 1);
}

// An aircraft, for two seconds: the clip goes on as long as the light does, and the find grows in it.
void FaintMeteorWatchTests::aLongLightIsOneClip()
{
    QTemporaryDir temp;
    const Watched result = watch(temp.path(), 300, 30, meteor(100, 60, 10, 20, 4.8, 3.2, 100));
    QCOMPARE(result.clips.size(), size_t{1});
    QCOMPARE(result.status.finds, 1);
    const QString event = result.event(), trigger = lineOf(event, "trigger: ");
    QVERIFY2(field(trigger, "streak_pictures").toInt() > 50, qPrintable(trigger));
    QVERIFY(lineOf(event, "frames_after: ").section(' ', 1).toInt() >= 85);
    QVERIFY(result.list.contains(QString(" pictures=%1 ").arg(field(trigger, "streak_pictures"))));
}

void FaintMeteorWatchTests::twoMeteorsInOneClipAreNamedApart()
{
    QTemporaryDir temp;
    const Watched result = watch(temp.path(), 230, 30, [](int i, int x, int y) {
        return meteor(120, 6, 80, 60, 10.4, 6, 110)(i, x, y) + meteor(135, 6, 250, 200, -9, -5, 120)(i, x, y);
    });
    QCOMPARE(result.clips.size(), size_t{1});
    const QString event = result.event();
    QVERIFY(event.contains(" streak_id=001 ") && event.contains(" streak_id=002 "));
    QVERIFY(event.contains("streak_place: streak=001 ") && event.contains("streak_place: streak=002 "));
    QVERIFY(result.list.contains("find id=002") && result.list.contains(" result=joined "));
}

void FaintMeteorWatchTests::theWatchForSlowLightDoesNotSearch()
{
    QTemporaryDir temp;
    const Watched result = watch(temp.path(), 150, 30, meteorAt(30, 4), true, false, Watch::SkySlow);
    QVERIFY(result.list.isEmpty());
}

void FaintMeteorWatchTests::aBusyComputerSkipsFramesAndSaysSo()
{
    QTemporaryDir temp;
    FaintMeteorWatch watch;
    watch.setSearchDelay(milliseconds{20});
    watch.start(temp.path(), {});
    const auto begun = std::chrono::steady_clock::now();
    for (int i = 0; i < 300; ++i) watch.offer(std::make_shared<Frame>(picture(i, {}, 100)));
    const auto drawing = std::chrono::steady_clock::now() - begun;
    watch.finish("stopped");
    watch.waitIdle();
    const FaintMeteorWatch::Status status = watch.status();
    QCOMPARE(status.frames, uint64_t{300});
    QVERIFY2(status.skipped > 0, qPrintable(QString::number(std::chrono::duration<double>(drawing).count())));
    const QString list = text(temp.filePath("faint_meteors.txt"));
    QVERIFY2(list.contains(QString(" frames=300 skipped_frames=%1 ").arg(status.skipped)), qPrintable(list));

    QFile journal(temp.filePath("candidates.txt"));
    QVERIFY(journal.open(QIODevice::WriteOnly));
    journal.write("2027-01-02T17:00:00.000Z session_start camera=\"Test\"\n");
    journal.close();
    QString error;
    const QString html = text(writeNightlyReport(temp.path(), error));
    QVERIFY2(html.contains(QString("%1 of 300 frames").arg(status.skipped)) && html.contains("the computer was busy"), qPrintable(error));
}

void FaintMeteorWatchTests::aFindWhoseFramesAreGoneIsListed()
{
    QTemporaryDir temp;
    FaintMeteorWatch watch;
    watch.start(temp.path(), {});
    int taken = 0;
    for (int i = 0; i < 180; ++i)
    {
        auto frame = std::make_shared<Frame>(picture(i, meteorAt(30, 3)));
        frame->replayed = true;
        watch.offer(frame);
        for (const FaintStreak& find : watch.takeFinds())
        {
            ++taken;
            watch.clipAnswered(find.id, {});
        }
    }
    watch.finish("stopped");
    watch.waitIdle();
    QVERIFY2(taken >= 3, qPrintable(QString::number(taken))); // It asks again while it goes on.
    QCOMPARE(watch.status().finds, 1);
    const QString list = text(temp.filePath("faint_meteors.txt"));
    QCOMPARE(list.count(" find id="), 1);
    QVERIFY2(list.contains(" result=none reason=left_memory"), qPrintable(list));
}

QTEST_MAIN(FaintMeteorWatchTests)

#include "faint_meteor_watch_tests.moc"
