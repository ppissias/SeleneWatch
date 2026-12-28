#include "watch_folders.h"
#include "capture/event_capture.h"
#include "recording/event_writer.h"
#include "recording/ser_reader.h"
#include "recording/nightly_report.h"
#include "recording/output_paths.h"
#include "recording/clip_overview.h"
#include "recording/flash_photometry.h"
#include "recording/flash_light_curve.h"
#include "recording/report_links.h"
#include "session/session.h"

#include <QtCore/QBuffer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUrl>
#include <QtGui/QColor>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <condition_variable>
#include <algorithm>
#include <deque>
#include <future>
#include <thread>
#include <stdexcept>
#include <tuple>

namespace {
FramePtr sample(uint64_t n, PixelFormat format=PixelFormat::Mono8, BitAlignment alignment=BitAlignment::Low)
{
    auto f=std::make_shared<Frame>();
    f->width=64; f->height=48; f->frameIndex=n;
    f->timestamp=std::chrono::system_clock::time_point{}+std::chrono::milliseconds{static_cast<int64_t>(n)*100};
    f->format=format; f->alignment=alignment; f->significantBits=format==PixelFormat::Mono16?12:8;
    f->bayer=format==PixelFormat::Mono16?BayerPattern::RGGB:BayerPattern::None;
    f->testSource=true;
    for (int i=0;i<64*48;++i)
    {
        const int value=100+i%20;
        if (format==PixelFormat::Mono16)
        {
            const int word=value*16 << (alignment==BitAlignment::High?4:0);
            f->data.push_back(static_cast<uint8_t>(word&255)); f->data.push_back(static_cast<uint8_t>(word>>8));
        }
        else
        {
            f->data.push_back(static_cast<uint8_t>(value));
            if (format==PixelFormat::RGB888) { f->data.push_back(value+1); f->data.push_back(value+2); }
        }
    }
    return f;
}
FramePtr flash(uint64_t n)
{
    auto f=std::make_shared<Frame>(*sample(n));
    for (int y=10;y<13;++y) for (int x=10;x<13;++x) f->data[static_cast<size_t>(y)*64+x]+=40;
    return f;
}
QString read(const QString& path)
{
    QFile f(path); return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString{};
}

// Feature-88: the report and every event page beside it, without the pages'
// Previous / Next bars, which stay in the same tab on purpose.
QString readWithPages(const QString& reportPath)
{
    QString all = read(reportPath);
    const QDir pages(QFileInfo(reportPath).absoluteDir().filePath("events"));
    for (const QString& page : pages.entryList({"event-*.html"}, QDir::Files, QDir::Name))
        all += read(pages.filePath(page)).remove(QRegularExpression("<nav class='evnav'>.*?</nav>"));
    return all;
}

// Feature-86: every link to another page or file opens in a new tab; only
// in-page #anchors stay in the same tab.
bool everyPageLinkOpensInNewTab(const QString& html, QString* problem = nullptr)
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

// A real worker, advanced explicitly by each test. This makes pending requests
// at Stop/EOF/failure/loop boundaries deterministic without timing sleeps.
class ControlledSource : public FrameSource
{
public:
    ~ControlledSource() override { stop(); }
    bool open(std::string&) override { return true; }
    StreamInfo streamInfo() const override { StreamInfo info; info.source="TEST: controlled manual capture"; return info; }
    void start(FrameSourceListener& listener) override
    {
        listener_=&listener;
        worker_=std::jthread([this](std::stop_token stop) {
            while (true)
            {
                std::packaged_task<void()> task;
                {
                    std::unique_lock lock(mutex_);
                    ready_.wait(lock,[&]{ return stop.stop_requested() || !commands_.empty(); });
                    if (commands_.empty()) return;
                    task=std::move(commands_.front()); commands_.pop_front();
                }
                task();
            }
        });
    }
    void stop() override { if (worker_.joinable()) { worker_.request_stop(); ready_.notify_all(); worker_.join(); } }
    void frame(uint64_t n, bool bright=false)
    {
        publish(n, bright, false, false);
    }
    void transitFrame(uint64_t n, bool dark=false)
    {
        publish(n, false, dark, true);
    }
    void idle() { command([this] { listener_->onIdle(); }); }
    void disk(uint64_t n, int cx)
    {
        command([this, n, cx] {
            auto f = std::make_shared<Frame>(*sample(n));
            for (int y = 0; y < f->height; ++y)
                for (int x = 0; x < f->width; ++x)
                    f->data[y * f->width + x] = (x-cx)*(x-cx) + (y-24)*(y-24) <= 100 ? 200 : 10;
            listener_->onFrame(std::move(f));
        });
    }
    void settingsChanged()
    {
        command([this] { auto info=streamInfo(); info.gain="42"; listener_->onSettingsChanged(info,std::chrono::duration<double>{0}); });
    }
    void boundary(int kind) { command([this,kind] {
        if (kind==1) listener_->onEnded();
        else if (kind==2) listener_->onFailed("controlled failure");
        else listener_->onDiscontinuity();
    }); }
private:
    void publish(uint64_t n, bool bright, bool dark, bool textured)
    {
        command([this,n,bright,dark,textured] {
            auto f=pool_.acquire(64*48);
            f->width=64; f->height=48; f->format=PixelFormat::Mono8; f->significantBits=8;
            f->alignment=BitAlignment::Low; f->bayer=BayerPattern::None;
            f->frameIndex=n;
            f->timestamp=std::chrono::system_clock::time_point{}+std::chrono::milliseconds{static_cast<int64_t>(n)*100};
            f->steadyTimestamp=textured
                ? std::chrono::steady_clock::time_point{}+std::chrono::milliseconds{1000+static_cast<int64_t>(n)*100}
                : std::chrono::steady_clock::time_point{};
            f->testSource=true; f->syntheticFlash=false; f->blip.reset();
            std::fill(f->data.begin(),f->data.end(),uint8_t{100});
            if (textured)
                for (size_t i=0; i<f->data.size(); ++i) f->data[i] += static_cast<uint8_t>((i*i + 13*i) % 80);
            if (bright)
                for (int y=10;y<13;++y) for (int x=10;x<13;++x) f->data[static_cast<size_t>(y)*64+x]+=40;
            if (dark)
                for (int y=16; y<24; ++y) for (int x=21; x<29; ++x) f->data[static_cast<size_t>(y)*64+x]=18;
            listener_->onFrame(std::move(f));
        });
    }
    void command(std::function<void()> call)
    {
        std::packaged_task<void()> task(std::move(call)); auto done=task.get_future();
        { std::lock_guard lock(mutex_); commands_.push_back(std::move(task)); }
        ready_.notify_one();
        if (done.wait_for(std::chrono::seconds{5})!=std::future_status::ready) throw std::runtime_error("controlled source timed out");
        done.get();
    }
    FrameSourceListener* listener_{nullptr};
    std::mutex mutex_; std::condition_variable ready_;
    std::deque<std::packaged_task<void()>> commands_;
    std::jthread worker_;
};
}

// Exercises manual save and capture mode transitions at controlled frame boundaries.
class ManualCaptureTest : public QObject
{
    Q_OBJECT
private slots:
    void confidenceRequiresBothChecksOnTheSameTrigger()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("clips/mixed")));
        QFile log(dir.filePath("candidates.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.close();
        QFile metadata(dir.filePath("clips/mixed/event.txt"));
        const auto report = [&](QByteArray support, QByteArray test) -> QString {
            if (!metadata.open(QIODevice::WriteOnly)) return {};
            metadata.write("mode: moon\ncomplete: yes\ncontains_test_signal: " + test + "\n"
                "trigger: trigger_time=2026-12-13T21:00:00.000Z peak=(100,100) spot_label=strong\n"
                "trigger: trigger_time=2026-12-13T21:00:01.000Z peak=(180,100) spot_label=none\n"
                "flash_support_1: " + support + "\nflash_support_2: bright\n");
            metadata.close();
            QString error;
            return readWithPages(writeNightlyReport(dir.path(), error));
        };
        const auto weak = report("weak", "no");
        QVERIFY(weak.contains("High confidence <b>0</b>"));
        QVERIFY(weak.contains("Review neighbouring light <b>1</b>"));
        QVERIFY(weak.contains("Other events <b>0</b>"));
        QVERIFY(!weak.contains("<select id='filter'"));
        QVERIFY(!weak.contains("id='confidence'"));
        QVERIFY(weak.contains("data-views='review'"));
        QVERIFY(weak.contains("weak neighbouring light</b>"));
        QVERIFY(!weak.contains("high-confidence candidate</b>"));
        const auto mixed = report("bright", "no");
        QCOMPARE(mixed.count("high-confidence candidate · strong neighbouring light</b>"), 1);
        QVERIFY(mixed.contains("data-views='high review'"));
        QVERIFY(mixed.contains("All events <b>1</b>"));
        const auto strongTest = report("bright", "yes");
        QVERIFY(!strongTest.contains("high-confidence candidate"));
        QVERIFY(strongTest.contains("data-views='review'"));
        QVERIFY(strongTest.contains("strong neighbouring light · test signal</b>"));
        QVERIFY(report("unregistered", "no").contains("limited flash evidence (alignment failed)</b>"));
        QVERIFY(report("unavailable", "no").contains("limited flash evidence (unavailable)</b>"));
        QVERIFY(report("low", "no").contains("neighbouring light below 2 σ</b>"));
    }

    void flashViewsUniteTracksAndMovingEvents()
    {
        QTemporaryDir dir;
        QFile log(dir.filePath("candidates.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.close();
        const auto clip = [&](int minute, QByteArray label, QByteArray extra) {
            const QString folder = dir.filePath("clips/" + QString::number(minute));
            QVERIFY(QDir().mkpath(folder));
            QFile meta(folder + "/event.txt");
            QVERIFY(meta.open(QIODevice::WriteOnly));
            meta.write("mode: moon\ncomplete: yes\ntrigger: trigger_time=2026-12-13T21:0" + QByteArray::number(minute)
                + ":00.000Z kind=automatic peak=(60,187) spot_label=" + label + "\n" + extra);
        };
        clip(1, "none", "overview: 00_overview.png main_frame_index=149 sigma=77.4 active_frames=51 changed_pixels=153 run_frames=51 run_seconds=1.67 run_moved_px=880\n");
        clip(2, "moving_track", "");
        clip(3, "sensor_hit", "flash_support_1: weak\n");
        clip(4, "none", "flash_support_1: low\n");
        QString error;
        const auto html = read(writeNightlyReport(dir.path(), error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(html.contains("All events <b>4</b>"));
        QVERIFY(html.contains("Moving objects <b>2</b>"));
        QCOMPARE(html.count("data-views='moving'"), 2);
        QVERIFY(html.contains("Review neighbouring light <b>1</b>"));
        QVERIFY(html.contains("Other events <b>1</b>"));
        QVERIFY(!html.contains("<details class='folded'>"));
    }

    void reportAssociatesEachLabelWithItsTrigger()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("clips/mixed")));
        QFile log(dir.filePath("candidates.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.close();
        QFile metadata(dir.filePath("clips/mixed/event.txt"));
        QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write("mode: moon\ncomplete: yes\n"
            "trigger: trigger_time=2026-12-13T21:00:00.000Z peak=(100,100) peak_sigma=20 spot_label=strong\n"
            "trigger: trigger_time=2026-12-13T21:00:01.000Z peak=(115,100) peak_sigma=18 spot_label=sensor_hit sensor_offset=(15,0)\n"
            "trigger: trigger_time=2026-12-13T21:00:02.000Z peak=(130,100) peak_sigma=16 spot_label=none stabilization_state=locked shift=(30.0,0.0)\n");
        metadata.close();
        QString error;
        const QString html = readWithPages(writeNightlyReport(dir.path(), error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        // Feature-92: the card counts each trigger's own verdict; the tags
        // keep what the clip shows as a whole.
        QVERIFY(html.contains("data-tags=\"other\""));
        QVERIFY(html.contains("3 flash triggers: 1 strong candidate · 1 looks like a sensor hit · 1 unclassified"));
        QVERIFY(html.contains("strong candidate</b> 13 Dec 2026, 21:00:00.000 UTC"));
        QVERIFY(html.contains("looks like a sensor hit</b> 13 Dec 2026, 21:00:01.000 UTC"));
        QVERIFY(html.contains("unclassified</b> 13 Dec 2026, 21:00:02.000 UTC"));
    }

    // Feature-92: flashes on one line across separate clips are a moving
    // track, each keeping its own spot check; a strong flash at a sensor pixel
    // that fired before is reviewed; the selections count triggers too.
    void reportFindsLinesAcrossClipsAndCountsTriggers()
    {
        QTemporaryDir dir;
        QFile log(dir.filePath("candidates.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.close();
        const auto clip = [&](const QString& name, const QByteArray& body) {
            QVERIFY(QDir().mkpath(dir.filePath("clips/" + name)));
            QFile meta(dir.filePath("clips/" + name + "/event.txt"));
            QVERIFY(meta.open(QIODevice::WriteOnly));
            meta.write("mode: moon\ncomplete: yes\ncontains_test_signal: no\n" + body);
        };
        clip("a", "trigger: trigger_time=2026-12-13T21:00:00.000Z kind=automatic peak=(500,300) spot_label=strong\n"
                  "flash_support_1: bright\n");
        clip("b", "trigger: trigger_time=2026-12-13T21:00:01.000Z kind=automatic peak=(488,300) spot_label=none\n");
        clip("c", "trigger: trigger_time=2026-12-13T21:00:02.000Z kind=automatic peak=(476,300) spot_label=strong\n"
                  "trigger: trigger_time=2026-12-13T21:00:02.500Z kind=automatic peak=(100,600) spot_label=strong "
                  "pixel_fired_before=2\nflash_support_1: bright\nflash_support_2: bright\n");
        QString error;
        const QString html = readWithPages(writeNightlyReport(dir.path(), error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(html.count("<article id="), 3);
        const QString line = "3 triggers on one straight line from (500, 300) to (476, 300) at 12 px/s, 1.0 s apart, "
            "over 2.0 s; the detector saw nothing on the line in the recorded frames between them";
        QVERIFY2(html.contains("Along one line across the watch: " + line + " (1 of them in this event)"), qPrintable(html));
        QCOMPARE(html.count("On one line across the watch: " + line + "."), 3);
        QCOMPARE(html.count("Its own spot check: strong candidate."), 2);
        QCOMPARE(html.count("Its own spot check: unclassified."), 1);
        QVERIFY(html.contains("All events <b>3</b> <small>4 triggers</small>"));
        QVERIFY(html.contains("High confidence <b>0</b> <small>0 triggers</small>"));
        QVERIFY(html.contains("Review neighbouring light <b>1</b> <small>1 trigger</small>"));
        QVERIFY(html.contains("Moving objects <b>3</b> <small>3 triggers</small>"));
        QVERIFY(html.contains("Other events <b>0</b> <small>0 triggers</small>"));
        QVERIFY(html.contains("Review: 1 strong neighbouring light"));
        QVERIFY(html.contains("data-views='review moving'"));
        QVERIFY(html.contains("repeats at one place</b>"));
        QVERIFY(html.contains("2 flash triggers: 1 strong candidate · 1 on a moving track; 1 repeats at one place"));
        QVERIFY(!html.contains("Flash worksheets:"));
    }

    void reportSeparatesAMovingTrackFromAnIndependentFlash()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("clips/mixed")));
        QFile log(dir.filePath("candidates.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.close();
        QFile metadata(dir.filePath("clips/mixed/event.txt"));
        QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write("mode: moon\ncomplete: yes\n"
            "trigger: trigger_time=2026-12-13T21:00:00.000Z kind=automatic peak=(100,100) spot_label=strong\n"
            "trigger: trigger_time=2026-12-13T21:00:01.000Z kind=automatic peak=(120,100) spot_label=sensor_hit\n"
            "trigger: trigger_time=2026-12-13T21:00:02.000Z kind=automatic peak=(140,100)\n"
            "trigger: trigger_time=2026-12-13T21:00:03.000Z kind=automatic peak=(160,100) spot_label=none\n"
            "trigger: trigger_time=2026-12-13T21:00:04.000Z kind=automatic peak=(180,100) spot_label=strong\n"
            "trigger: trigger_time=2026-12-13T21:00:04.100Z kind=automatic peak=(145,130) spot_label=strong\n"
            "contains_test_signal: no\nflash_support_1: bright\nflash_support_6: bright\n");
        metadata.close();
        const QString original = read(metadata.fileName());
        QString error;
        const QString html = readWithPages(writeNightlyReport(dir.path(), error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(html.contains("data-views='high moving'"));
        QCOMPARE(html.count("<article id="), 1);
        QVERIFY(html.contains("Moving objects <b>1</b>"));
        QVERIFY(html.contains("High confidence <b>1</b>"));
        QCOMPARE(html.count("high-confidence candidate · strong neighbouring light</b>"), 1);
        QCOMPARE(html.count("moving track</b>"), 5);
        QCOMPARE(html.count("strong candidate</b>"), 1);
        QVERIFY(html.contains("strong candidate</b> 13 Dec 2026, 21:00:04.100 UTC"));
        QCOMPARE(read(metadata.fileName()), original);
    }

    void flashWorksheetMeasuresTheNativeFrames()
    {
        QTemporaryDir dir;
        EventClip clip;
        clip.frames = {sample(0),flash(1),sample(3)};
        ClipTrigger trigger;
        trigger.peakX = 11;
        trigger.peakY = 11;
        trigger.onsetFrameIndex = trigger.triggerFrameIndex = 1;
        clip.triggers = {trigger};
        clip.site.site = "station </script>";
        clip.site.focalLengthMm = 2000.0;
        clip.site.pixelSizeUm = 3.75;
        clip.stream.serial = "SN-123";
        clip.stream.offset = "10";
        clip.stream.sensorBits = "12";
        clip.stream.sampleLayout = "12-bit low-aligned";
        clip.clockRecord = "at=2026-12-28T13:11:19.000Z windows_time='status: localized-dump ReferenceId: 198.51.100.9' ntp_server=198.51.100.9 server_minus_pc_ms=35.2 round_trip_ms=210.3";
        const auto worksheetFile = [&](const QString& fileName) {
            const QString html = read(dir.filePath(fileName));
            const QString json = html.section("<script id=\"data\" type=\"application/json\">",1).section("</script>",0,0);
            return QJsonDocument::fromJson(json.toUtf8()).object();
        };
        const auto worksheet = [&] {
            const QString note = writeFlashPhotometry(QDir(dir.path()),clip);
            if (!note.contains("flash analys")) return QJsonObject{};
            return worksheetFile("flash-1.html");
        };
        // The worksheet leads to the video only when the clip has one.
        worksheet();
        QVERIFY(!read(dir.filePath("flash-1.html")).contains(">Open SER</a>"));
        QFile video(dir.filePath("event.ser"));
        QVERIFY(video.open(QIODevice::WriteOnly));
        video.close();
        const auto data = worksheet();
        const QString htmlText = read(dir.filePath("flash-1.html"));
        QVERIFY(!htmlText.contains("<form"));
        QVERIFY(htmlText.contains("Download candidate CSV"));
        QVERIFY(htmlText.contains("Flash evidence"));
        QVERIFY(htmlText.contains("Aligned background removed · shared ±7σ stretch"));
        QVERIFY(htmlText.contains("Aligned lunar surface · shared stretch"));
        QVERIFY(htmlText.contains("Compare with the background"));
        QCOMPARE(data["neighbours"].toObject()["support"].toString(), QString("unavailable"));
        QVERIFY(htmlText.contains("id=\"evidence\" open>")); // Feature-135: nobody has to unfold it.
        QVERIFY(!data.contains("faint_search"));
        {
            // The search's own readings are there although the neighbours cannot be compared.
            QTemporaryDir faintDir;
            EventClip faintClip = clip;
            ClipTrigger& find = faintClip.triggers.front();
            find.kind = TriggerKind::Faint;
            find.faint = {.id = 16, .frameIndex = 1, .x = 11, .y = 11, .score = 8.0, .framesSummed = 3, .widthPixels = 2.3,
                .readings = {{0, 4.7F}, {1, 5.2F}, {3, -0.1F}}, .searchWidthPixels = 3.32};
            const auto search = [&] {
                (void)writeFlashPhotometry(QDir(faintDir.path()), faintClip);
                const QString json = read(faintDir.filePath("flash-1.html")).section("<script id=\"data\" type=\"application/json\">",1).section("</script>",0,0);
                return QJsonDocument::fromJson(json.toUtf8()).object();
            };
            const auto first = search();
            QCOMPARE(first["neighbours"].toObject()["support"].toString(), QString("unavailable"));
            const auto measured = first["faint_search"].toObject();
            QCOMPARE(measured["id"].toInt(), 16);
            QCOMPARE(measured["search_width_px"].toDouble(), 3.32);
            QVERIFY(measured["frames_used"].toArray().isEmpty()); // One of the three is not known.
            QCOMPARE(measured["readings"].toArray().size(), 3);
            QCOMPARE(measured["readings"].toArray()[1].toObject()["frame"].toString(), QString("1"));
            QCOMPARE(measured["readings"].toArray()[1].toObject()["sigma"].toDouble(), 5.2);
            find.faint.framesSummed = 1;
            QCOMPARE(search()["faint_search"].toObject()["frames_used"].toArray(), QJsonArray{"1"});
        }
        QVERIFY(htmlText.contains("Download light curve CSV"));
        QVERIFY(htmlText.contains("Solve lunar position (SkySolver)"));
        QVERIFY(htmlText.contains("skysolver.app/api/v1/solve/moon"));
        QVERIFY(htmlText.contains("<a data-open='open'") && htmlText.contains("href=\"event.ser\">Open SER</a>"));
        QVERIFY(htmlText.contains("<a data-open='show'"));
        QVERIFY(htmlText.contains("a.href='selenewatch:'+a.dataset.open+'?file='"));
        // Feature-86: the worksheet's back link opens the nightly report in a new tab.
        QVERIFY(htmlText.contains("<a href=\"../../report.html\" target=\"_blank\" rel=\"noopener\">← Nightly report</a>"));
        QString badWorksheetLink;
        QVERIFY2(everyPageLinkOpensInNewTab(htmlText, &badWorksheetLink), qPrintable(badWorksheetLink));
        QVERIFY(htmlText.contains("--bg:#101822"));
        QVERIFY(!htmlText.contains("@@BASE_STYLE@@") && !htmlText.contains("@@OPEN_LINKS_JS@@"));
        const QString solveJson = htmlText.section("<script id=\"solve_images\" type=\"application/json\">",1).section("</script>",0,0);
        const auto solveImgs = QJsonDocument::fromJson(solveJson.toUtf8()).object();
        QCOMPARE(solveImgs["width"].toInt(), 64);
        QCOMPARE(solveImgs["height"].toInt(), 48);
        QCOMPARE(solveImgs["stacked_frames"].toInt(), 3);
        QVERIFY(!QByteArray::fromBase64(solveImgs["clahe"].toString().toLatin1()).isEmpty());
        QCOMPARE(data["site"].toString(),QString::fromStdString(clip.site.site));
        QCOMPARE(data["significant_bits"].toInt(),8);
        QCOMPARE(data["bit_alignment"].toString(),QString("low"));
        QCOMPARE(data["code_ceiling"].toInt(),255);
        QCOMPARE(data["camera_serial"].toString(),QString("SN-123"));
        QCOMPARE(data["camera_offset"].toString(),QString("10"));
        QCOMPARE(data["clock_check"].toString(), QString("Checked at 13:11:19 UTC · server minus PC +35.2 ms · round trip 210.3 ms"));
        QVERIFY(!htmlText.contains("198.51.100.9") && !htmlText.contains("localized-dump"));
        QCOMPARE(data["sensor_adc_bits"].toString(),QString("12"));
        QCOMPARE(data["sample_layout_policy"].toString(),QString("12-bit low-aligned"));
        QCOMPARE(data["stabilization"].toString(),QString("off"));
        QVERIFY(data["arcsec_per_pixel"].toDouble() > 0.3 && data["arcsec_per_pixel"].toDouble() < 0.45);
        QVERIFY(data["test_data"].toBool());
        auto frames = data["frames"].toArray();
        QCOMPARE(frames.size(),3);
        const auto band = [&](int frame,int channel) { return frames[frame].toObject()["bands"].toArray()[channel].toObject(); };
        QCOMPARE(band(1,0)["pixels"].toInt(),29);
        QCOMPARE(band(1,0)["aperture_at_ceiling"].toBool(),false);
        QCOMPARE(band(1,0)["annulus_at_ceiling"].toBool(),false);
        QCOMPARE(band(1,0)["net_adu"].toDouble()-band(0,0)["net_adu"].toDouble(),360.);
        QVERIFY(band(1,0)["background_sigma_adu"].toDouble()>0);
        QCOMPARE(frames[2].toObject()["frame"].toString(),"3");
        // Feature-88: the light curve is stored with the measurements.
        const auto stored = data["photometry"].toObject()["channels"].toArray();
        QCOMPARE(stored.size(), 1);
        QCOMPARE(stored[0].toObject()["baseline_frames"].toInt(), 1);
        QCOMPARE(stored[0].toObject()["flash_excess_adu"].toArray()[1].toDouble(), 360.);
        QVERIFY(htmlText.contains("const photometry=data.photometry;"));

        // A hot pixel at ceiling in the annulus must be flagged separately and sigma-clipped,
        // without flagging aperture saturation or biasing the flash excess.
        auto hot0 = std::make_shared<Frame>(*sample(0));
        auto hot1 = std::make_shared<Frame>(*flash(1));
        hot0->data[static_cast<size_t>(11) * 64 + 17] = 255; // r = 6 (inside annulus 5..8)
        hot1->data[static_cast<size_t>(11) * 64 + 17] = 255;
        auto sat2 = std::make_shared<Frame>(*sample(2));
        sat2->data[static_cast<size_t>(11) * 64 + 11] = 255; // r = 0 (inside aperture)
        clip.frames = {hot0, hot1, sat2};
        frames = worksheet()["frames"].toArray();
        QCOMPARE(band(0,0)["aperture_at_ceiling"].toBool(),false);
        QCOMPARE(band(0,0)["annulus_at_ceiling"].toBool(),true);
        QVERIFY(band(0,0)["sky_used_pixels"].toInt() < band(0,0)["sky_pixels"].toInt());
        QCOMPARE(band(1,0)["net_adu"].toDouble()-band(0,0)["net_adu"].toDouble(),360.);
        QCOMPARE(band(2,0)["aperture_at_ceiling"].toBool(),true);
        QCOMPARE(band(2,0)["annulus_at_ceiling"].toBool(),false);

        // A later trigger whose onset precedes the first trigger's onset must not include
        // its own onset frame in its pre-onset baseline.
        ClipTrigger earlier;
        earlier.peakX = 25;
        earlier.peakY = 25;
        earlier.onsetFrameIndex = 1;
        earlier.triggerFrameIndex = 2;
        clip.triggers[0].onsetFrameIndex = clip.triggers[0].triggerFrameIndex = 2;
        clip.triggers.push_back(earlier);
        QCOMPARE(writeFlashPhotometry(QDir(dir.path()),clip), QString("2 flash analyses"));
        QCOMPARE(worksheetFile("flash-2.html")["baseline_before_frame"].toString(), QString("1"));
        clip.triggers.resize(1);
        clip.triggers[0].onsetFrameIndex = clip.triggers[0].triggerFrameIndex = 1;

        clip.frames = {sample(0,PixelFormat::Mono16,BitAlignment::High),sample(1,PixelFormat::Mono16)};
        const auto mono16Data = worksheet();
        QCOMPARE(mono16Data["significant_bits"].toInt(),12);
        QCOMPARE(mono16Data["bit_alignment"].toString(),QString("high"));
        QCOMPARE(mono16Data["code_ceiling"].toInt(),4095);
        frames = mono16Data["frames"].toArray();
        QCOMPARE(frames.size(),2);
        for (int c=0;c<3;++c) QCOMPARE(band(0,c),band(1,c));
        clip.frames = {sample(1,PixelFormat::RGB888)};
        frames = worksheet()["frames"].toArray();
        QCOMPARE(band(0,2)["background_adu_per_pixel"].toDouble()-band(0,0)["background_adu_per_pixel"].toDouble(),2.);
        auto& broad = clip.triggers.front();
        broad.boxX = broad.peakX-4;
        broad.boxY = broad.peakY-3;
        broad.boxWidth = 9;
        broad.boxHeight = 7;
        const auto scaled = worksheet();
        QCOMPARE(scaled["aperture_radius_px"].toInt(),7);
        QCOMPARE(scaled["annulus_inner_px"].toInt(),10);
        QCOMPARE(scaled["annulus_outer_px"].toInt(),13);
        QVERIFY(scaled["edge"].toBool());
        clip.captureSettings.target=Target::Sky;
        QVERIFY(writeFlashPhotometry(QDir(dir.path()),clip).isEmpty());
    }

    // Feature-88: the worksheet's light curve and headline numbers, worked
    // out once in C++ and stored in the worksheet.
    void flashLightCurveGivesTheHeadlineNumbers()
    {
        const auto input = [](std::vector<std::pair<qint64, double>> values, qint64 trigger, qint64 before) {
            FlashCurveInput in;
            in.triggerFrame = trigger;
            in.baselineBeforeFrame = before;
            for (const auto& [frame, net] : values)
                in.frames.push_back({frame, "t" + QString::number(frame), std::nullopt, {{net, 2.0, false, false}}});
            return in;
        };
        // Five baseline frames with mean 10, then a flash over frames 6 and 7.
        FlashCurveInput in = input({{0, 10}, {1, 12}, {2, 8}, {3, 10}, {4, 10}, {5, 11}, {6, 110}, {7, 60}, {8, 12}, {9, 10}}, 6, 5);
        FlashCurve curve = flashCurve(in, 0);
        QCOMPARE(curve.baselineFrames, 5);
        QCOMPARE(*curve.baselineAdu, 10.0);
        QVERIFY(std::abs(*curve.baselineTemporalRmsAdu - std::sqrt(2.0)) < 1e-12);
        // A baseline frame's own noise is part of the mean: 4 * (1 - 2/5) + 4/5.
        QVERIFY(std::abs(*curve.excessSigmaAdu[0] - std::sqrt(3.2)) < 1e-12);
        QVERIFY(std::abs(*curve.excessSigmaAdu[6] - std::sqrt(4.8)) < 1e-12);
        QCOMPARE(*curve.excessAdu[6], 100.0);
        QCOMPARE(*curve.rangeFirst, size_t(6));
        QCOMPARE(*curve.rangeLast, size_t(7));
        QCOMPARE(*curve.peak, size_t(6));
        QCOMPARE(curve.peakBasis, QString("photometric 3-sigma interval"));
        QCOMPARE(*curve.integratedExcessAdu, 150.0);
        QVERIFY(std::abs(*curve.excessSnr[6] - 100 / std::sqrt(4.8)) < 1e-12);
        QVERIFY(std::abs(*curve.peakTemporalSnr - 100 / std::sqrt(2.0)) < 1e-12);
        QCOMPARE(*curve.rangeApertureAtCeiling, false);
        QVERIFY(!curve.containsGap);

        // The stored form gives the same numbers back.
        const QJsonObject stored = flashPhotometryJson(in);
        QCOMPARE(stored["gap_before"].toArray().size(), 10);
        const FlashCurve back = storedFlashCurve(stored["channels"].toArray().first().toObject());
        QCOMPARE(stored["channels"].toArray().first().toObject()["channel"].toString(), QString("mono"));
        QCOMPARE(back.excessAdu, curve.excessAdu);
        QCOMPARE(back.excessSigmaAdu, curve.excessSigmaAdu);
        QCOMPARE(back.rangeFirst, curve.rangeFirst);
        QCOMPARE(back.rangeLast, curve.rangeLast);
        QCOMPARE(back.peak, curve.peak);
        QCOMPARE(back.integratedExcessAdu, curve.integratedExcessAdu);
        QCOMPARE(back.peakTemporalSnr, curve.peakTemporalSnr);

        // A saturated baseline frame stays out of the baseline; one in the
        // range is flagged.
        in.frames[1].bands[0].apertureAtCeiling = true;
        in.frames[7].bands[0].apertureAtCeiling = true;
        curve = flashCurve(in, 0);
        QCOMPARE(curve.baselineFrames, 4);
        QCOMPARE(*curve.baselineAdu, 9.5);
        QCOMPARE(*curve.rangeApertureAtCeiling, true);
        QVERIFY(curve.anyApertureAtCeiling);

        // The range never bridges a gap: frame 7 is missing.
        in = input({{0, 10}, {1, 10}, {2, 10}, {3, 10}, {4, 10}, {5, 10}, {6, 110}, {8, 110}, {9, 10}}, 8, 5);
        curve = flashCurve(in, 0);
        QVERIFY(curve.containsGap);
        QCOMPARE(*curve.rangeFirst, size_t(7));
        QCOMPARE(*curve.rangeLast, size_t(7));
        // A change in the source's dropped-frame count is a gap too.
        in = input({{0, 10}, {1, 10}, {2, 10}, {3, 10}, {4, 10}, {5, 10}, {6, 110}, {7, 110}, {8, 10}}, 7, 5);
        in.frames[6].sourceDrops = "0";
        in.frames[7].sourceDrops = "2";
        curve = flashCurve(in, 0);
        QCOMPARE(*curve.rangeFirst, size_t(7));
        // Below 3σ at the trigger: no range; the peak is the whole clip's.
        in = input({{0, 10}, {1, 10}, {2, 10}, {3, 10}, {4, 10}, {5, 13}, {6, 40}}, 5, 5);
        curve = flashCurve(in, 0);
        QVERIFY(!curve.rangeFirst && !curve.integratedExcessAdu && !curve.rangeApertureAtCeiling);
        QCOMPARE(*curve.peak, size_t(6));
        QCOMPARE(curve.peakBasis, QString("full clip (flash_excess_adu)"));
        // At the image edge there is no photometric range.
        in = input({{0, 10}, {1, 10}, {2, 10}, {3, 10}, {4, 10}, {5, 110}}, 5, 5);
        in.edge = true;
        QVERIFY(!flashCurve(in, 0).rangeFirst);
        // A continuation clip has no baseline: the peak is in background-removed counts.
        in.edge = false;
        in.continuation = true;
        curve = flashCurve(in, 0);
        QVERIFY(!curve.baselineAdu && !curve.excessAdu[5] && !curve.rangeFirst && !curve.peakTemporalSnr);
        QCOMPARE(*curve.peak, size_t(5));
        QCOMPARE(curve.peakBasis, QString("full clip (net_adu)"));
        // A channel the frames lack gives nothing.
        QVERIFY(flashCurve(in, 1).excessAdu.empty());
    }

    void lunarTimeLapseWatchesTheGapsAndFinishesAnOpenClip()
    {
        QTemporaryDir dir;
        QObject context;
        int candidates=0;
        std::vector<ClipWriteResult> clips;
        std::optional<TimelapseFinishResult> finished;
        Session::Notifications notices;
        notices.candidateStarted=[&] { ++candidates; };
        notices.clipWritten=[&](const auto& result) { clips.push_back(result); };
        notices.timeLapseFinished=[&](const auto& result) { finished=result; };
        Session session(&context, dir.path(), std::move(notices));
        session.setDetectorWarmupEnabled(false);
        auto source=std::make_unique<ControlledSource>();
        auto* controlled=source.get();
        session.setSource(std::move(source));
        CaptureSettings capture;
        capture.historySeconds=0.6;
        capture.postSeconds=0.3;
        session.setCaptureSettings(capture);
        TimelapseSettings lapse;
        lapse.intervalSeconds=3;
        lapse.captureWindowSeconds=0.5;
        lapse.watchTransits=true;
        QString error;
        QVERIFY2(session.startTimeLapse(lapse, error), qPrintable(error));
        const auto folder=session.timeLapseStatus().sessionDir;

        // The first crossing is wholly inside the first burst.
        for (uint64_t n=0; n<=5; ++n) controlled->transitFrame(n, n>=2 && n<=3);
        QTRY_COMPARE(session.timeLapseStatus().stacksCompleted, 1);
        QCOMPARE(candidates, 0);
        for (uint64_t n=6; n<=30; ++n) controlled->transitFrame(n, n>=28);
        QTRY_COMPARE(candidates, 1);
        QCOMPARE(session.timeLapseStatus().transitWatch, TransitWatchState::Saving);
        for (uint64_t n=31; n<=34; ++n) controlled->transitFrame(n);
        QTRY_COMPARE(clips.size(), size_t{1});
        QVERIFY2(clips.front().notSaved.isEmpty(), qPrintable(clips.front().notSaved));
        QVERIFY(clips.front().folder.startsWith(folder + "/transits/clips/"));
        SerReader reader;
        std::string readError;
        QVERIFY(reader.open(std::filesystem::path((clips.front().folder + "/event.ser").toStdWString()), 10, readError));
        QVERIFY(reader.frameTime(0) < std::chrono::system_clock::time_point{} + std::chrono::milliseconds{2800});
        QVERIFY(reader.frameTime(reader.frameCount()-1) >= std::chrono::system_clock::time_point{} + std::chrono::milliseconds{3300});
        QVERIFY(read(clips.front().folder + "/event.txt").contains("kind=darkening"));

        uint64_t next=35;
        for (; next<40 && session.timeLapseStatus().transitWatch != TransitWatchState::Capturing; ++next)
            controlled->transitFrame(next);
        QCOMPARE(session.timeLapseStatus().transitWatch, TransitWatchState::Capturing);
        for (; next<=46; ++next) controlled->transitFrame(next);
        QTRY_COMPARE(session.timeLapseStatus().stacksCompleted, 2);
        const auto coverage=read(folder + "/transits/session.txt");
        QCOMPARE(coverage.count("transit_pause"), 2);
        QVERIFY(coverage.contains("transit_resume"));
        const auto candidatesBeforeStop=read(folder + "/transits/candidates.txt");
        QCOMPARE(candidatesBeforeStop.count("candidate_pending"), 1);

        // A manual stop still hands the available part of a new clip to the writer.
        for (uint64_t n=47; n<=53; ++n) controlled->transitFrame(n, n>=52);
        QTRY_COMPARE(candidates, 2);
        session.stopTimeLapse();
        controlled->idle();
        QTRY_VERIFY(finished.has_value());
        QCOMPARE(clips.size(), size_t{2});
        QCOMPARE(finished->transitFolder, folder + "/transits");
        QVERIFY(read(clips.back().folder + "/event.txt").contains("complete: yes"));
        QVERIFY(read(folder + "/transits/session.txt").contains("transit_end"));
        const auto report = read(folder + "/transits/report.html");
        QVERIFY(report.contains("Time-lapse transit watch"));
        QVERIFY(report.contains("2 monitoring intervals"));
        QVERIFY(report.contains("2 clips"));
        QCOMPARE(session.mode(), Session::Mode::Preview);
    }

    void sourceEndingBeforeFirstBurstStillProducesAnEmptyTransitReport()
    {
        QTemporaryDir dir;
        QObject context;
        QString reportPath;
        Session::Notifications notices;
        notices.reportReady = [&](QString path, QString) { reportPath = path; };
        Session session(&context, dir.path(), std::move(notices));
        auto source = std::make_unique<ControlledSource>();
        auto* controlled = source.get();
        session.setSource(std::move(source));
        TimelapseSettings settings;
        settings.watchTransits = true;
        QString error;
        QVERIFY2(session.startTimeLapse(settings, error), qPrintable(error));
        const QString folder = session.timeLapseStatus().sessionDir;
        controlled->boundary(1);
        QTRY_COMPARE(reportPath, folder + "/transits/report.html");
        const QString report = read(reportPath);
        QVERIFY(report.contains("0 monitoring intervals"));
        QVERIFY(report.contains("No saved clips"));
    }

    void previewNeverWritesAndArmingReconfirmsAnOngoingPatch()
    {
        QTemporaryDir dir; QObject context;
        int candidates=0;
        std::vector<ClipWriteResult> results;
        {
            Session::Notifications notices;
            notices.candidateStarted=[&]{++candidates;};
            notices.clipWritten=[&](const auto& r){results.push_back(r);};
            Session session(&context,dir.path(),std::move(notices));
            session.setDetectorWarmupEnabled(false);
            auto source=std::make_unique<ControlledSource>(); auto* controlled=source.get();
            session.setSource(std::move(source));
            QString error; QVERIFY(session.start(error));
            QCOMPARE(session.mode(),Session::Mode::Preview);
            controlled->frame(0); controlled->frame(1,true); controlled->frame(2,true);
            QCoreApplication::processEvents();
            const auto packet=session.takePreview(); QVERIFY(packet.detection);
            QVERIFY(packet.detection->summary.triggered); QVERIFY(!packet.detection->monitoring);
            QCOMPARE(candidates,0); QVERIFY(!session.requestManualSave());
            QCOMPARE(QDir(dir.path()).entryList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot).size(),0);
            QVERIFY(session.requestMonitoring(true)); QVERIFY(session.modeChangePending());
            controlled->frame(3,true); QCoreApplication::processEvents();
            QCOMPARE(session.mode(),Session::Mode::Monitoring); QCOMPARE(candidates,1);
            QVERIFY(session.requestMonitoring(false));
            controlled->frame(4,true); QCoreApplication::processEvents();
            QCOMPARE(session.mode(),Session::Mode::Preview); QVERIFY(session.isRunning());
            QCOMPARE(session.acquiredFrames(),uint64_t{5});
            controlled->frame(5); controlled->frame(6,true);
            QCoreApplication::processEvents(); QCOMPARE(candidates,1);
            session.stop();
        }
        QCoreApplication::processEvents(); QCOMPARE(results.size(),size_t{1});
        QVERIFY(results[0].notSaved.isEmpty());
        const auto note=read(results[0].folder+"/event.txt");
        QVERIFY(note.contains("collection_end: monitoring stopped"));
        QVERIFY(note.contains("onset_frame_index=3"));
        SerReader reader; std::string error;
        QVERIFY(reader.open(std::filesystem::path((results[0].folder+"/event.ser").toStdWString()),10,error));
        QCOMPARE(reader.frameCount(),4); // Preview history 0–2 and the armed frame 3, never disarm frame 4.
    }
    void armingRequiresFreshTwoFramePersistenceWithoutLosingTheReference()
    {
        DetectionSettings settings; settings.oneFrame=false;
        std::vector<EventClip> clips;
        EventCapture capture({5,3,10},[]{},[&](EventClip c){clips.push_back(std::move(c));},settings);
        capture.setMonitoring(false);
        capture.onFrame(sample(0)); capture.onFrame(flash(1)); capture.onFrame(flash(2));
        QVERIFY(capture.detectionSummary().firing); QVERIFY(!capture.saveNow({}));
        capture.setMonitoring(true); capture.onFrame(flash(3));
        QVERIFY(capture.detectionSummary().passed); QVERIFY(!capture.detectionSummary().firing);
        capture.onFrame(flash(4)); QVERIFY(capture.detectionSummary().triggered);
        capture.setMonitoring(false);
        QCOMPARE(clips.size(),size_t{1}); QCOMPARE(clips[0].triggers[0].onsetFrameIndex,uint64_t{3});
        QCOMPARE(clips[0].triggers[0].triggerFrameIndex,uint64_t{4}); QCOMPARE(clips[0].frames.size(),size_t{5});
    }
    void settingsAndTimeLapseResetTheRegistrationOrigin()
    {
        QTemporaryDir dir;
        QObject context;
        Session session(&context, dir.path(), {});
        auto source = std::make_unique<ControlledSource>();
        auto* controlled = source.get();
        session.setSource(std::move(source));
        DetectionSettings settings;
        settings.stabilizeDetection = true;
        session.setDetectionSettings(settings);
        QString error;
        QVERIFY2(session.start(error), qPrintable(error));
        const auto checkOrigin = [&] {
            const auto view = session.takePreview().detection;
            QVERIFY(view);
            QCOMPARE(view->summary.stabilizationState, StabilizationState::Locked);
            QCOMPARE(view->summary.stabilizationDx, 0.0);
        };
        controlled->disk(0, 27);
        checkOrigin();
        controlled->settingsChanged(); // Zero settling time.
        controlled->disk(1, 30);
        checkOrigin();

        TimelapseSettings lapse;
        lapse.watchTransits = false;
        QVERIFY2(session.startTimeLapse(lapse, error), qPrintable(error));
        controlled->disk(2, 33);
        session.stopTimeLapse();
        controlled->idle();
        QTRY_COMPARE(session.mode(), Session::Mode::Preview);
        QTest::qWait(60); // The next preview packet is due after 50 ms.
        controlled->disk(3, 35);
        checkOrigin();
        session.stop();
    }
    void monitoringPreparesStorageBeforeArmingAndReusesItOnResume()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QObject context;
        Session session(&context, dir.path(), {});
        auto source = std::make_unique<ControlledSource>();
        auto* controlled = source.get();
        session.setSource(std::move(source));
        QString error;
        QVERIFY(session.start(error));
        QFile blocker(dir.filePath("events"));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(!session.requestMonitoring(true));
        QVERIFY(!session.modeChangePending());
        controlled->frame(0);
        QCOMPARE(session.mode(), Session::Mode::Preview);
        QVERIFY(blocker.remove());

        QVERIFY(session.requestMonitoring(true));
        const QString root = eventsFolder(dir.path(), Target::Moon);
        const QString folder = latestWatch(root);
        QVERIFY(QDir(folder).exists());
        QVERIFY(!QFile::exists(QDir(folder).filePath("session.txt")));
        QCOMPARE(session.mode(), Session::Mode::Preview);
        controlled->frame(1);
        QCOMPARE(session.mode(), Session::Mode::Monitoring);
        session.stop("camera restart", true);
        QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
        session.stop();
        QCOMPARE(session.lastWatchFolder(), folder);
        QCOMPARE(QDir(root).entryList({"session-*"}, QDir::Dirs).size(), 1);
    }

    void stoppingBeforeTheFirstFrameReleasesTheUnusedWatchFolder()
    {
        QTemporaryDir dir;
        QObject context;
        Session session(&context, dir.path(), {});
        session.setSource(std::make_unique<ControlledSource>());
        QString error;
        QVERIFY(session.start(error));
        QVERIFY(session.requestMonitoring(true));
        const QString folder = latestWatch(eventsFolder(dir.path(), Target::Moon));
        QVERIFY(QDir(folder).exists());
        session.stop();
        QVERIFY(!QDir(folder).exists());
    }

    void liveCameraReadbacksInvalidatePreviewHistoryAndRequireAReopen()
    {
        QTemporaryDir dir; QObject context; Session session(&context,dir.path(),{});
        auto source=std::make_unique<ControlledSource>(); auto* controlled=source.get();
        session.setSource(std::move(source)); QString error; QVERIFY(session.start(error));
        controlled->frame(0); controlled->frame(1,true); QCOMPARE(session.bufferSize(),size_t{2});
        QVERIFY(session.requestMonitoring(true)); // A live edit can race with an already queued arm request.
        const QString unused = latestWatch(eventsFolder(dir.path(), Target::Moon));
        QVERIFY(QDir(unused).exists());
        controlled->settingsChanged(); QCOMPARE(session.bufferSize(),size_t{0});
        QCOMPARE(session.streamInfo().gain,std::string("42"));
        QVERIFY(!session.requestMonitoring(true)); // Buffered live data cannot acquire a fixed evidence snapshot.
        controlled->frame(2); QCOMPARE(session.bufferSize(),size_t{1});
        QCOMPARE(session.mode(),Session::Mode::Preview); QVERIFY(!session.modeChangePending());
        QTRY_VERIFY(!QDir(unused).exists());
        session.stop(); QVERIFY(session.start(error,Session::Mode::Monitoring));
        controlled->frame(3); QVERIFY(session.requestManualSave()); session.stop();
    }
    void retainsHistoryAndTheSourceTimeTail()
    {
        std::vector<EventClip> clips;
        EventCapture capture({.5,.3,1},[]{},[&](EventClip c){clips.push_back(std::move(c));});
        QVERIFY(!capture.saveNow({}));
        for (uint64_t i=0;i<=10;++i) capture.onFrame(sample(i));
        const auto host=std::chrono::system_clock::now();
        QVERIFY(capture.saveNow(host));
        for (uint64_t i=11;i<=13;++i) capture.onFrame(sample(i));
        QCOMPARE(clips.size(),size_t{1});
        const auto& c=clips[0];
        QCOMPARE(c.frames.front()->frameIndex,uint64_t{5}); QCOMPARE(c.frames.back()->frameIndex,uint64_t{13});
        QCOMPARE(c.framesBefore,5); QCOMPARE(c.framesAfter,3);
        QCOMPARE(c.triggers.size(),size_t{1}); QCOMPARE(c.triggers[0].kind,TriggerKind::Manual);
        QVERIFY(c.triggers[0].requestedAt==host);
        QVERIFY(c.triggers[0].triggerTime==sample(10)->timestamp);
        QVERIFY(c.triggers[0].requestSourceTime==sample(10)->timestamp);
        QCOMPARE(c.endReason,std::string("post-event interval complete"));
    }
    void manualAndAutomaticRequestsShareAClipWithoutStoppingDetection()
    {
        std::vector<EventClip> clips; int automatic=0;
        EventCapture capture({.5,1,2},[&]{++automatic;},[&](EventClip c){clips.push_back(std::move(c));});
        for (uint64_t i=0;i<=20;++i)
        {
            capture.onFrame(i==3 || i==10 ?flash(i):sample(i));
            if (i==8) QVERIFY(capture.saveNow(std::chrono::system_clock::now()));
        }
        QCOMPARE(automatic,2); QCOMPARE(clips.size(),size_t{1});
        QCOMPARE(clips[0].triggers.size(),size_t{3});
        QCOMPARE(clips[0].triggers[1].kind,TriggerKind::Manual);
        QCOMPARE(clips[0].triggers[2].triggerFrameIndex,uint64_t{10});
        QCOMPARE(clips[0].frames.back()->frameIndex,uint64_t{20});
    }
    // Feature-104, Feature-126: the faint search decides after the flash. Its clip is
    // the one that a live trigger on the flash's own frame would have begun.
    void aFaintFindGetsTheClipOfItsMoment()
    {
        std::vector<EventClip> clips; int automatic=0;
        EventCapture capture({.8,.3,5},[&]{++automatic;},[&](EventClip c){clips.push_back(std::move(c));});
        capture.setLookBack(10);
        const auto at=[](int id,uint64_t frame,int x,int y) {
            return FaintFind{.id=id, .frameIndex=frame, .timestamp=sample(frame)->timestamp, .x=x, .y=y, .score=9, .heightAdu=6,
                .backgroundAdu=110, .widthPixels=5.5};
        };
        QCOMPARE(capture.saveFaint(at(7,28,30,20)).result,FaintClipAnswer::Result::Gone); // Nothing seen yet.
        for (uint64_t i=0;i<=35;++i) capture.onFrame(sample(i));
        const FaintClipAnswer own=capture.saveFaint(at(7,28,30,20));
        QCOMPARE(own.result,FaintClipAnswer::Result::Own);
        QCOMPARE(own.clipFrame,uint64_t{28}); QVERIFY(own.clipTime==sample(28)->timestamp);
        QVERIFY(own.trigger && own.trigger->faint.id==7);
        // A second find in the open clip joins it and makes it longer. The same frame number of another lap does not.
        const FaintClipAnswer joined=capture.saveFaint(at(8,30,50,1));
        QCOMPARE(joined.result,FaintClipAnswer::Result::Joined); QCOMPARE(joined.clipFrame,uint64_t{28});
        FaintFind otherLap=at(8,30,50,1); otherLap.timestamp+=std::chrono::hours{1};
        QCOMPARE(capture.saveFaint(otherLap).result,FaintClipAnswer::Result::Gone);
        QVERIFY(clips.empty());
        // The clip ends three frames after the last flash. A find after that begins the next one.
        QCOMPARE(capture.saveFaint(at(9,34,50,1)).result,FaintClipAnswer::Result::Own);
        QCOMPARE(clips.size(),size_t{1}); QCOMPARE(automatic,0);
        const auto& c=clips[0];
        QVERIFY(fromFaintSearchOnly(c));
        QCOMPARE(c.frames.front()->frameIndex,uint64_t{20}); QCOMPARE(c.frames.back()->frameIndex,uint64_t{33});
        QCOMPARE(c.framesBefore,8); QCOMPARE(c.framesAfter,5);
        QCOMPARE(c.payloadBytes,c.frames.size()*c.frames[0]->data.capacity());
        QCOMPARE(c.availableHistorySeconds,.8);
        QCOMPARE(c.endReason,std::string("post-event interval complete"));
        QCOMPARE(c.triggers.size(),size_t{2});
        const ClipTrigger& first=c.triggers[0];
        QCOMPARE(first.kind,TriggerKind::Faint); QCOMPARE(first.faint.id,7);
        QCOMPARE(first.onsetFrameIndex,uint64_t{28}); QCOMPARE(first.triggerFrameIndex,uint64_t{28});
        QVERIFY(first.triggerTime==sample(28)->timestamp && first.testFlash==false);
        QCOMPARE(QPoint(first.peakX,first.peakY),QPoint(30,20));
        QCOMPARE(QRect(first.boxX,first.boxY,first.boxWidth,first.boxHeight),QRect(27,17,7,7));
        QCOMPARE(QRect(c.triggers[1].boxX,c.triggers[1].boxY,c.triggers[1].boxWidth,c.triggers[1].boxHeight),QRect(47,0,7,5));
        QVERIFY(!c.peak.ready);
        // Half a second apart or less is one moment, of which a group hears once.
        QCOMPARE(first.momentFrame,uint64_t{28}); QCOMPARE(c.triggers[1].momentFrame,uint64_t{28});
        // It waits as long as the search may still find something in its last frames.
        for (uint64_t i=36;i<=46;++i) capture.onFrame(sample(i));
        QCOMPARE(clips.size(),size_t{1});
        capture.onFrame(sample(47));
        QCOMPARE(clips.size(),size_t{2});
        QCOMPARE(clips[1].frames.front()->frameIndex,uint64_t{26}); QCOMPARE(clips[1].frames.back()->frameIndex,uint64_t{37});
        QCOMPARE(clips[1].triggers[0].momentFrame,uint64_t{34});
        for (uint64_t i=48;i<=80;++i) capture.onFrame(sample(i));
        QCOMPARE(capture.saveFaint(at(10,34,50,1)).result,FaintClipAnswer::Result::Gone);
        QCOMPARE(clips.size(),size_t{2});
    }
    // The frames that only wait for the faint search are in no clip, and a find among a
    // live clip's last frames lets it go on as a live trigger there would.
    void aLiveClipIsTheSameWithTheFaintSearch()
    {
        const auto run=[](size_t lookBack,int find) {
            std::vector<EventClip> clips;
            EventCapture capture({1,.5,5},[]{},[&](EventClip c){clips.push_back(std::move(c));});
            for (uint64_t i=0;i<=60;++i)
            {
                capture.setLookBack(lookBack);
                capture.onFrame(i==20 || i==21?flash(i):sample(i));
                if (find && i==static_cast<uint64_t>(find)+8)
                    (void)capture.saveFaint({.id=1, .frameIndex=i-8, .timestamp=sample(i-8)->timestamp, .x=45, .y=30, .widthPixels=5});
            }
            return clips;
        };
        const auto without=run(0,0), waiting=run(12,0), longer=run(12,24), after=run(12,29);
        QCOMPARE(without.size(),size_t{1}); QCOMPARE(waiting.size(),size_t{1});
        for (const auto* c : {&without[0],&waiting[0]})
        {
            QCOMPARE(c->frames.front()->frameIndex,uint64_t{10}); QCOMPARE(c->frames.back()->frameIndex,uint64_t{26});
            QCOMPARE(c->framesBefore,10); QCOMPARE(c->framesAfter,6);
            QCOMPARE(c->endReason,without[0].endReason);
            QCOMPARE(c->peak.frameIndex,without[0].peak.frameIndex);
            QCOMPARE(c->patches.size(),without[0].patches.size());
            QCOMPARE(c->releases.size(),without[0].releases.size());
        }
        QCOMPARE(longer.size(),size_t{1});
        QCOMPARE(longer[0].triggers.size(),size_t{2}); QCOMPARE(longer[0].frames.back()->frameIndex,uint64_t{29});
        QCOMPARE(longer[0].triggers[1].momentFrame,longer[0].triggers[0].momentFrame);
        QCOMPARE(after.size(),size_t{2});
        QCOMPARE(after[0].frames.back()->frameIndex,uint64_t{26}); QCOMPARE(after[1].frames.back()->frameIndex,uint64_t{34});
    }
    // With a short history the clip that is open now can have begun after the flash.
    void aFindFromBeforeTheOpenClipIsAddedInFront()
    {
        std::vector<EventClip> clips;
        EventCapture capture({.2,.5,5},[]{},[&](EventClip c){clips.push_back(std::move(c));});
        capture.setLookBack(12);
        for (uint64_t i=0;i<=20;++i) capture.onFrame(i==18?flash(i):sample(i));
        const FaintClipAnswer answer=capture.saveFaint({.id=1, .frameIndex=12, .timestamp=sample(12)->timestamp, .x=45, .y=30, .widthPixels=5});
        QCOMPARE(answer.result,FaintClipAnswer::Result::Joined); QCOMPARE(answer.clipFrame,uint64_t{18});
        capture.finishPartial("stopped");
        QCOMPARE(clips.size(),size_t{1});
        QCOMPARE(clips[0].frames.size(),size_t{11});
        for (size_t i=0;i<clips[0].frames.size();++i) QCOMPARE(clips[0].frames[i]->frameIndex,uint64_t{10}+i);
        QCOMPARE(clips[0].framesBefore,8); QCOMPARE(clips[0].framesAfter,2);
        QCOMPARE(clips[0].triggers[1].momentFrame,uint64_t{12});
    }
    void aFlashThatBothFindHasOneClip()
    {
        std::vector<EventClip> clips; int automatic=0;
        EventCapture capture({2,.5,5},[&]{++automatic;},[&](EventClip c){clips.push_back(std::move(c));});
        for (uint64_t i=0;i<=12;++i) capture.onFrame(i==10?flash(i):sample(i));
        QCOMPARE(automatic,1);
        FaintFind find{.id=1, .frameIndex=10, .timestamp=sample(10)->timestamp, .x=13, .y=11, .widthPixels=3};
        const FaintClipAnswer answer=capture.saveFaint(find);
        QCOMPARE(answer.result,FaintClipAnswer::Result::Held); QCOMPARE(answer.clipFrame,uint64_t{10});
        QVERIFY(!answer.trigger);
        // Another spot on the same frame is another find.
        find.id=2; find.x=45; find.y=30;
        const FaintClipAnswer other=capture.saveFaint(find);
        QCOMPARE(other.result,FaintClipAnswer::Result::Joined); QCOMPARE(other.clip,answer.clip);
        for (uint64_t i=13;i<=20;++i) capture.onFrame(sample(i));
        QCOMPARE(clips.size(),size_t{1}); QCOMPARE(clips[0].triggers.size(),size_t{2});
        QCOMPARE(answer.clip,clips[0].number);
        // The clip has ended. Its flash is still its own, and a later find begins the next one.
        find.id=3; find.x=13; find.y=11;
        QCOMPARE(capture.saveFaint(find).result,FaintClipAnswer::Result::Held);
        // Its brightest frame can come later than the live detection's trigger.
        find.frameIndex=18; find.timestamp=sample(18)->timestamp; find.litBefore=std::chrono::milliseconds{400};
        QCOMPARE(capture.saveFaint(find).result,FaintClipAnswer::Result::Held);
        find.litBefore={};
        QCOMPARE(capture.saveFaint(find).result,FaintClipAnswer::Result::Own);
        QCOMPARE(clips.size(),size_t{1});
        QVERIFY(!fromFaintSearchOnly(clips[0]));
        QCOMPARE(clips[0].triggers[1].faint.id,2);
        QCOMPARE(clips[0].peak.frameIndex,uint64_t{10});
        QCOMPARE(clips[0].frames.back()->frameIndex,uint64_t{15});
    }
    void faintClipsLeaveTheLiveDetectionAlone()
    {
        const auto run=[](bool faint) {
            std::vector<std::tuple<uint64_t,int,int,double,uint64_t>> triggers; int automatic=0;
            EventCapture capture({1,.5,2},[&]{++automatic;},[&](EventClip c){
                for (const ClipTrigger& t : c.triggers)
                    if (t.kind==TriggerKind::Automatic) triggers.emplace_back(t.triggerFrameIndex,t.peakX,t.peakY,t.peakSigma,t.momentFrame);
            });
            for (uint64_t i=0;i<=80;++i)
            {
                capture.onFrame(i==14 || i==40 || i==62?flash(i):sample(i));
                if (faint && (i==12 || i==60))
                {
                    const FaintClipAnswer answer=capture.saveFaint({.id=1, .frameIndex=i-4, .timestamp=sample(i-4)->timestamp,
                        .x=45, .y=30, .widthPixels=5});
                    if (answer.result!=FaintClipAnswer::Result::Own) return decltype(triggers){};
                }
            }
            capture.finishPartial("stopped");
            triggers.emplace_back(0,automatic,0,0,0);
            return triggers;
        };
        const auto without=run(false);
        QCOMPARE(without.size(),size_t{4});
        QVERIFY(run(true)==without);
    }
    void aManualTailContinuesAcrossAnExistingClipCap()
    {
        std::vector<EventClip> clips;
        EventCapture capture({.5,1,2},[]{},[&](EventClip c){clips.push_back(std::move(c));});
        for (uint64_t i=0;i<=31;++i)
        {
            capture.onFrame(i>=3 && i<=20?flash(i):sample(i));
            if (i==21) QVERIFY(capture.saveNow({}));
        }
        QCOMPARE(clips.size(),size_t{2});
        QCOMPARE(clips[0].endReason,std::string("maximum post-event interval"));
        QCOMPARE(clips[1].triggers[0].kind,TriggerKind::Manual);
        QVERIFY(clips[1].triggers[0].continuesPreviousClip);
        QCOMPARE(clips[1].triggers[0].onsetFrameIndex,uint64_t{21});
        QVERIFY(clips[1].triggers[0].requestSourceTime==sample(21)->timestamp);
        QCOMPARE(clips[1].frames.back()->frameIndex,uint64_t{31});
        QCOMPARE(clips[1].endReason,std::string("post-event interval complete"));
    }
    void pendingRequestsAreHandledAtBoundaries()
    {
        for (int boundary=0;boundary<4;++boundary)
        {
            QTemporaryDir dir; QObject context; std::vector<ClipWriteResult> results; std::vector<bool> handled;
            {
                Session::Notifications notices;
                notices.manualSaveHandled=[&](bool ok){handled.push_back(ok);};
                notices.clipWritten=[&](const auto& r){results.push_back(r);};
                Session session(&context,dir.path(),std::move(notices));
                auto source=std::make_unique<ControlledSource>(); auto* control=source.get();
                session.setSource(std::move(source));
                QVERIFY(!session.requestManualSave());
                QString error; QVERIFY2(session.start(error, Session::Mode::Monitoring),qPrintable(error));
                control->frame(0); control->frame(1);
                QVERIFY(session.requestManualSave()); QVERIFY(!session.requestManualSave());
                if (boundary) control->boundary(boundary);
                session.stop();
                QVERIFY(!session.manualSavePending()); QVERIFY(!session.requestManualSave());
            }
            QCoreApplication::processEvents();
            QCOMPARE(handled.size(),size_t{1}); QVERIFY(handled[0]);
            QCOMPARE(results.size(),size_t{1}); QVERIFY2(results[0].notSaved.isEmpty(),qPrintable(results[0].notSaved));
            const auto note=read(QDir(results[0].folder).filePath("event.txt"));
            QVERIFY(note.contains("kind=manual")); QVERIFY(note.contains("complete: yes"));
            const QString ending=boundary==0?"stopped":boundary==1?"source ended":boundary==2?"source failure: controlled failure":"playback loop boundary";
            QVERIFY(note.contains("collection_end: "+ending));
        }
    }
    void anEmptySourceRejectsAPendingRequestExplicitly()
    {
        QTemporaryDir dir; QObject context; std::vector<bool> handled;
        {
            Session::Notifications notices; notices.manualSaveHandled=[&](bool ok){handled.push_back(ok);};
            Session session(&context,dir.path(),std::move(notices));
            session.setSource(std::make_unique<ControlledSource>());
            QString error; QVERIFY(session.start(error, Session::Mode::Monitoring)); QVERIFY(session.requestManualSave()); session.stop();
        }
        QCoreApplication::processEvents();
        QCOMPARE(handled.size(),size_t{1}); QVERIFY(!handled[0]);
        const QString watch = latestWatch(eventsFolder(dir.path(), Target::Moon));
        QVERIFY(QFileInfo::exists(watch + "/report.html"));
        QVERIFY(read(watch + "/session.txt").contains(" monitoring_stop "));
        QVERIFY(read(watch + "/report.html").contains("No saved clips"));
        QVERIFY(watchClips(eventsFolder(dir.path(), Target::Moon)).isEmpty());
    }
    void reportReconcilesEachTriggerAndKeepsUnknownCoverage()
    {
        QTemporaryDir temp;
        const QString folder = temp.filePath("sky/session-example");
        QVERIFY(QDir().mkpath(folder));
        QFile file(folder + "/candidates.txt");
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray start = "2026-11-20T20:30:00.000Z ";
        file.write(start + "session_start camera=\"A&B <camera>\"\n");
        // Multiple triggers share one record_id. Only one has a final outcome.
        for (int index : {10, 11})
            file.write(start + "candidate_pending trigger_frame_index=" + QByteArray::number(index) + " kind=automatic record_id=shared\n");
        file.write(start + "trigger_frame_index=10 kind=automatic record_id=shared not_saved=disk reserve\n");
        file.close();
        QString error;
        const QString path = writeNightlyReport(folder, error);
        QVERIFY2(!path.isEmpty(), qPrintable(error));
        const auto html = read(path);
        QVERIFY(html.contains("<strong>2</strong>Automatic triggers logged"));
        QVERIFY(!html.contains("Manual saves"));
        QVERIFY(html.contains("<strong>2</strong>Unsaved or unresolved triggers"));
        QVERIFY(html.contains("outcome unknown") && html.contains("disk reserve"));
        QVERIFY(html.contains("A&amp;B &lt;camera&gt;"));
        QVERIFY(html.contains("<strong>Unknown</strong>Monitoring time"));
    }

    // Feature-46: the report groups clips again from event.txt, puts the
    // clips of one crossing together, and links their files through
    // SeleneWatch instead of letting the browser download them.
    void reportShowsEventsGroupedByWhatWasMeasured()
    {
        QTemporaryDir temp;
        const QString folder = temp.filePath("sky/session-example");
        QVERIFY(QDir().mkpath(folder));
        QFile journal(folder + "/candidates.txt");
        QVERIFY(journal.open(QIODevice::WriteOnly));
        journal.write("2026-11-20T22:11:00.000Z session_start camera=\"Test\"\n");
        journal.close();
        // An aircraft's blinks along a line over two clips of 10 s, the first
        // cut at its limit, then a lone meteor-like trigger an hour later.
        const QDateTime base = QDateTime::fromString("2026-11-20T22:12:00.000Z", Qt::ISODateWithMs);
        const auto trigger = [&base](int second, int millisecond, int x, int y) {
            return QString("trigger: onset_frame_index=1 trigger_frame_index=%1 bright_pixel_count=40 sigma=13.9 min_pixels=20 "
                           "max_pixels=3000 one_frame=yes peak_sigma=55.5 noise_floor_adu=4.2 peak=(%2,%3) box=(%4,%5,7,9) "
                           "kind=automatic active_patches=1 trigger_time=%6\n")
                .arg(second * 30 + millisecond / 33).arg(x).arg(y).arg(x - 3).arg(y - 4)
                .arg(base.addMSecs(second * 1000LL + millisecond).toString(Qt::ISODateWithMs));
        };
        const auto clip = [&](const QString& name, const QString& body) {
            QVERIFY(QDir().mkpath(folder + "/clips/" + name));
            QFile file(folder + "/clips/" + name + "/event.txt");
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(("frame_size: 1280x960\n" + body + "complete: yes\n").toUtf8());
            file.close();
            QFile ser(folder + "/clips/" + name + "/event.ser");
            QVERIFY(ser.open(QIODevice::WriteOnly));
            ser.write("SER");
        };
        QString first, second;
        for (int s = 0; s < 10; ++s) first += trigger(s, 0, 1000 - 20 * s, 100 + 8 * s);
        for (int s = 10; s < 20; ++s) second += trigger(s, 100, 1000 - 20 * s - 2, 100 + 8 * s + 1);
        clip("20261120-221200-000", first + "collection_end: maximum post-event interval\n"
             "0300 300 2026-11-20T22:12:09.990Z\n");
        clip("20261120-221210-100", second + "collection_end: post-event interval complete\n");
        clip("20261120-231500-000", trigger(3780, 0, 540, 230)
             + "overview: 00_overview.png main_frame_index=1 sigma=13.9 active_frames=2 changed_pixels=55 run_frames=2 run_seconds=0.033 run_moved_px=0.0; display only, not evidence\n");
        QFile overview(folder + "/clips/20261120-231500-000/00_overview.png");
        QVERIFY(overview.open(QIODevice::WriteOnly));
        overview.close();

        QString error;
        const QString path = writeNightlyReport(folder, error);
        QVERIFY2(!path.isEmpty(), qPrintable(error));
        const QString html = read(path);
        QVERIFY2(html.contains("<p class='summary'>2 events in 3 clips: <a href='#group-brief'>1 brief</a> · <a href='#group-moving'>1 moving</a></p>"),
            qPrintable(html.section("<header>", 1).left(900)));
        QVERIFY(html.contains("<strong>2</strong>Events") && html.contains("<strong>3</strong>Clips"));
        // The crossing, one event of two clips, with all its triggers.
        QVERIFY2(html.contains("20 triggers on 20 frames over 19.1 s, along a straight line from (1000, 100) to"),
            qPrintable(html.section("<article id='event-0'", 1).left(1500)));
        QVERIFY(html.contains("2 clips, 22:12:00 – 22:12:19 UTC"));
        // The brief one, with its run, and always its whole overview (Feature-88).
        QVERIFY(html.contains("1 trigger, 40 px in a 7 × 9 box at (540, 230), active on 2 frames over 0.033 s, strongest 55.5 σ"));
        QVERIFY(html.contains("<a class='overview' href='clips/20261120-231500-000/00_overview.png' target='_blank' rel='noopener'"));
        QVERIFY(!html.contains("aspect-ratio"));
        // Its files open through SeleneWatch, and the report stays read-only without star/follow-up state.
        QVERIFY(html.contains("<a data-open='open'") && html.contains("clips/20261120-231500-000/event.ser\">Open SER</a>"));
        QVERIFY(html.contains("<a data-open='show'"));
        QVERIFY(html.contains("a.href='selenewatch:'+a.dataset.open+'?file='"));
        QVERIFY(!html.contains("Keep follow-up marks"));
        QVERIFY(!html.contains("saveMarks"));
        QVERIFY(!html.contains("localStorage"));
        QVERIFY(!html.contains("class='mark'"));
    }

    // Feature-46: a selenewatch: link opens only a known kind of file inside
    // a monitoring session folder, whatever page made it.
    void reportLinksOpenOnlyASessionsFiles()
    {
        QTemporaryDir temp;
        const QString session = temp.filePath("sky/session-example");
        QVERIFY(QDir().mkpath(session + "/clips/20261120-221200-000"));
        const auto make = [](const QString& path) { QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("x"); };
        make(session + "/candidates.txt");
        make(session + "/clips/20261120-221200-000/event.ser");
        make(session + "/clips/20261120-221200-000/event.avi");
        make(session + "/clips/20261120-221200-000/run.bat");
        make(temp.filePath("elsewhere.ser"));
        const auto linkTo = [](const QString& action, const QString& path) {
            return "selenewatch:" + action + "?file=" + QString::fromLatin1(QUrl::toPercentEncoding(QUrl::fromLocalFile(path).toString()));
        };
        QString error;
        const auto ser = reportLinkTarget(linkTo("open", session + "/clips/20261120-221200-000/event.ser"), error);
        QVERIFY2(ser, qPrintable(error));
        QCOMPARE(ser->action, ReportLinkAction::Open);
        QCOMPARE(ser->path, QFileInfo(session + "/clips/20261120-221200-000/event.ser").canonicalFilePath());
        const auto show = reportLinkTarget(linkTo("show", session + "/candidates.txt"), error);
        QVERIFY2(show && show->action == ReportLinkAction::Show, qPrintable(error));
        // Feature-89: selenewatch:view opens a SER in SeleneWatch's viewer only.
        const auto viewSer = reportLinkTarget(linkTo("view", session + "/clips/20261120-221200-000/event.ser"), error);
        QVERIFY2(viewSer && viewSer->action == ReportLinkAction::View, qPrintable(error));
        QCOMPARE(viewSer->path, QFileInfo(session + "/clips/20261120-221200-000/event.ser").canonicalFilePath());
        QVERIFY(!reportLinkTarget(linkTo("view", session + "/clips/20261120-221200-000/event.avi"), error));
        QVERIFY2(error.contains("only SER files"), qPrintable(error));

        QVERIFY(!reportLinkTarget(linkTo("open", session + "/clips/20261120-221200-000/run.bat"), error));
        QVERIFY2(error.contains("only SER, AVI"), qPrintable(error));
        QVERIFY(!reportLinkTarget(linkTo("open", temp.filePath("elsewhere.ser")), error));
        QVERIFY2(error.contains("inside a monitoring session folder"), qPrintable(error));
        QVERIFY(!reportLinkTarget(linkTo("open", session + "/clips/20261120-221200-000/missing.ser"), error));
        QVERIFY(!reportLinkTarget(linkTo("run", session + "/candidates.txt"), error));
        QVERIFY(!reportLinkTarget("selenewatch:open?file=https%3A%2F%2Fexample.com%2Fa.ser", error));
        QVERIFY(!reportLinkTarget("https://example.com/?file=a.ser", error));

        // Batch report links may open/show SER and AVI files listed in that batch's summary.
        const QString batchDir = temp.filePath("batch-out");
        QVERIFY(QDir().mkpath(batchDir));
        const QString listedSer = temp.filePath("archive/moon.ser");
        const QString listedAvi = temp.filePath("archive/moon.avi");
        const QString unlistedSer = temp.filePath("archive/other.ser");
        const QString listedTxt = temp.filePath("archive/notes.txt");
        QVERIFY(QDir().mkpath(temp.filePath("archive")));
        make(listedSer);
        make(listedAvi);
        make(unlistedSer);
        make(listedTxt);
        const QString summaryPath = batchDir + "/batch_summary.json";
        {
            QFile summary(summaryPath);
            QVERIFY(summary.open(QIODevice::WriteOnly));
            const QJsonObject json{
                {"checkpoint_version", 1},
                {"recordings", QJsonArray{
                    QJsonObject{{"input_path", listedSer}},
                    QJsonObject{{"input_path", listedAvi}},
                    QJsonObject{{"input_path", listedTxt}},
                }},
            };
            summary.write(QJsonDocument(json).toJson());
        }
        const auto batchLinkTo = [&](const QString& action, const QString& path, const QString& batchFile) {
            return linkTo(action, path) + "&batch="
                + QString::fromLatin1(QUrl::toPercentEncoding(QUrl::fromLocalFile(batchFile).toString()));
        };
        const auto batchSer = reportLinkTarget(batchLinkTo("open", listedSer, summaryPath), error);
        QVERIFY2(batchSer, qPrintable(error));
        QCOMPARE(batchSer->action, ReportLinkAction::Open);
        QCOMPARE(batchSer->path, QFileInfo(listedSer).canonicalFilePath());
        const auto batchAvi = reportLinkTarget(batchLinkTo("show", listedAvi, summaryPath), error);
        QVERIFY2(batchAvi && batchAvi->action == ReportLinkAction::Show, qPrintable(error));
        const auto batchView = reportLinkTarget(batchLinkTo("view", listedSer, summaryPath), error);
        QVERIFY2(batchView && batchView->action == ReportLinkAction::View, qPrintable(error));
        QVERIFY(!reportLinkTarget(batchLinkTo("view", listedAvi, summaryPath), error));
        QVERIFY2(error.contains("only SER files"), qPrintable(error));
        QVERIFY(!reportLinkTarget(batchLinkTo("open", unlistedSer, summaryPath), error));
        QVERIFY2(error.contains("listed in that batch summary"), qPrintable(error));
        QVERIFY(!reportLinkTarget(batchLinkTo("open", listedTxt, summaryPath), error));
        QVERIFY2(error.contains("only SER and AVI"), qPrintable(error));
        QVERIFY(!reportLinkTarget(batchLinkTo("open", listedSer, batchDir + "/missing.json"), error));
    }

    // Feature-86, reworked by Feature-88: a compact card in the report and the
    // event's page with every evidence item; every evidence link opens a new tab.
    void reportCardsShowThumbnailsEvidenceAndNewTabLinks()
    {
        QTemporaryDir temp;
        const QString watch = temp.filePath("events/moon/session-20261216-160350-191");
        const QString clip = "20261216-160429-973";
        const QString clipDir = watch + "/clips/" + clip;
        QVERIFY(QDir().mkpath(clipDir));
        { QFile log(watch + "/candidates.txt"); QVERIFY(log.open(QIODevice::WriteOnly)); }
        const auto writeBytes = [](const QString& path, const QByteArray& bytes) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto image = [](int w, int h, const QColor& color) {
            QImage img(w, h, QImage::Format_RGB32);
            img.fill(color);
            return img;
        };
        { QImage img = image(640, 600, QColor(20, 30, 40)); QVERIFY(img.save(clipDir + "/00_overview.png")); }
        for (const char* name : {"/01_baseline.png", "/02_event_peak.png", "/03_diff_annotated.png"})
        {
            QImage img = image(640, 480, QColor(30, 40, 50));
            QVERIFY(img.save(clipDir + name));
        }
        for (const int frame : {1188, 2000, 2001, 2002, 2003, 2004, 2005, 2006})
        {
            QImage img = image(640, 258, QColor(40, 50, 60));
            QVERIFY(img.save(clipDir + QString("/comparison-%1.png").arg(frame)));
        }
        { QImage img = image(160, 120, QColor(70, 80, 90)); QVERIFY(img.save(clipDir + "/04_event_preview.gif", "PNG")); }
        QByteArray markedPng;
        {
            QImage img = image(160, 120, QColor(120, 110, 100));
            QBuffer buffer(&markedPng);
            QVERIFY(buffer.open(QIODevice::WriteOnly));
            QVERIFY(img.save(&buffer, "PNG"));
        }
        const QByteArray sheetHtml = "<!doctype html><section id=\"trigger\"><img id=\"image\" src=\"data:image/png;base64,"
            + markedPng.toBase64() + "\" alt=\"Trigger frame\"></section><details id=\"evidence\">"
            "<summary>Flash evidence</summary></details><section id=\"lightcurve\"></section>"
            "<section id=\"location\"></section><section id=\"summarySection\"></section>";
        QVERIFY(writeBytes(clipDir + "/flash-1.html", sheetHtml));
        QVERIFY(writeBytes(clipDir + "/event.ser", QByteArray("SER-DATA")));
        QVERIFY(writeBytes(clipDir + "/event.txt",
            "mode: moon\ncomplete: yes\ncontains_test_signal: no\nframe_size: 640x480\nframes_before: 1\nframes_after: 1\n"
            "overview: 00_overview.png main_frame_index=1188 sigma=12.9 active_frames=1 changed_pixels=40\n"
            "trigger: onset_frame_index=1188 trigger_frame_index=1188 bright_pixel_count=20 sigma=12.9 peak_sigma=50.26 "
            "kind=automatic peak=(100,120) box=(96,116,8,8) stabilization_state=locked stabilization_method=feature_lock "
            "shift=(-8.091,-19.131) during_mount_correction=yes flash_method=standard spot_label=none "
            "trigger_time=2026-12-16T16:04:29.973Z\n"
            "flash_support_1: low\n"
            "0000 1187 2026-12-16T16:04:29.940Z ser_utc_ticks=1\n"
            "0001 1188 2026-12-16T16:04:29.973Z ser_utc_ticks=2\n"
            "0002 1189 2026-12-16T16:04:30.006Z ser_utc_ticks=3\n"));
        QByteArray overviewBefore;
        {
            QFile file(clipDir + "/00_overview.png");
            QVERIFY(file.open(QIODevice::ReadOnly));
            overviewBefore = file.readAll();
        }

        QString error;
        const QString reportPath = writeNightlyReport(watch, error);
        QVERIFY2(!reportPath.isEmpty(), qPrintable(error));
        const QString html = read(reportPath);
        QString badLink;
        QVERIFY2(everyPageLinkOpensInNewTab(html, &badLink), qPrintable(badLink));
        // Findings index jumps to the card in the same tab.
        QVERIFY(html.contains("class='indexTable'"));
        QVERIFY(html.contains("class='indexJump' href='#event-0'"));
        QVERIFY(html.contains("All events <b>1</b>"));
        QVERIFY(html.contains("<b>Brief</b>") || html.contains(">Brief</span>"));
        QVERIFY(html.contains("50.3"));
        // The card: its overview as a display copy linking the original, one
        // summary line, the event page and the clip's own files.
        QVERIFY(html.contains("<a class='overview' href='clips/" + clip + "/00_overview.png' target='_blank' rel='noopener'"));
        QVERIFY(html.contains("src='thumbs/" + clip + "__00_overview_card.jpg'"));
        QVERIFY(html.contains("1 detector trigger · detector peak 50.3 σ · 3 frames (0.1 s) · complete"));
        QVERIFY(html.contains("<a class='detailsBtn' href=\"events/event-0001.html\" target='_blank' rel='noopener'"));
        for (const QString& title : {QString("Open in SeleneWatch"), QString("Open SER"), QString("Show in folder"),
                 QString("Clip metadata")})
            QVERIFY2(html.contains(">" + title + "</a>"), qPrintable(title));
        QVERIFY(html.contains("data-open='view'") && html.contains("href=\"clips/" + clip + "/event.ser\">Open in SeleneWatch</a>"));
        QVERIFY(!html.contains("class='thumbs'"));

        // The event page holds the evidence.
        const QString page = read(watch + "/events/event-0001.html");
        QString evidence = page;
        evidence.remove(QRegularExpression("<nav class='evnav'>.*?</nav>"));
        QVERIFY2(everyPageLinkOpensInNewTab(evidence, &badLink), qPrintable(badLink));
        QVERIFY(page.contains("<a href=\"../report.html\">← Observing report</a>"));
        // Pictures: display thumbnails of the clip's pictures and of the
        // comparisons that belong to no trigger.
        QVERIFY(page.contains("Pictures (11)"));
        for (const QString& file : {QString("01_baseline.png"), QString("02_event_peak.png"), QString("03_diff_annotated.png"),
                 QString("comparison-2000.png"), QString("comparison-2006.png"), QString("04_event_preview.gif")})
        {
            const QString href = "../clips/" + clip + "/" + file;
            const QString thumb = clip + "__" + QFileInfo(file).completeBaseName() + ".jpg";
            const QRegularExpression linkRe("<a href=\"" + QRegularExpression::escape(href)
                + "\" target=\"_blank\" rel=\"noopener\" title=\"[^\"]*\"><img loading=\"lazy\" src=\"../thumbs/"
                + QRegularExpression::escape(thumb) + "\"");
            QVERIFY2(linkRe.match(page).hasMatch(), qPrintable(file + " thumbnail link missing"));
        }
        // The trigger frame at full size, its trigger, and its Flash Analysis.
        QVERIFY(page.contains("<div class='fcap'>Frame 1188 · 1 trigger</div>"));
        QVERIFY(page.contains("<a href=\"../clips/" + clip + "/comparison-1188.png\" target=\"_blank\" rel=\"noopener\" "
            "title=\"Open frame 1188 full size\"><img loading='lazy' alt='Before, during and after frame 1188' src=\"../clips/"
            + clip + "/comparison-1188.png\">"));
        QVERIFY(page.contains("<div class='wsHead'>Flash Analysis 1</div>"));
        QVERIFY(page.contains("href='../clips/" + clip + "/flash-1.html#trigger' target='_blank' rel='noopener'"));
        QVERIFY(page.contains("src='../thumbs/" + clip + "__flash-1_page.jpg'"));
        QVERIFY(page.contains("<span class='v sup low'>below 2 σ</span>"));
        for (const QString& anchor : {QString(""), QString("#evidence"), QString("#lightcurve"),
                 QString("#location"), QString("#summarySection")})
            QVERIFY2(page.contains("href=\"../clips/" + clip + "/flash-1.html" + anchor + "\" target=\"_blank\" rel=\"noopener\""),
                qPrintable(anchor));
        // Measurements carry the event.txt context.
        QVERIFY(page.contains("threshold 12.9 σ"));
        QVERIFY(page.contains("standard pass"));
        QVERIFY(page.contains("stabilizer shift (-8.091,-19.131) px (locked)"));
        QVERIFY(page.contains("mount correction: yes"));
        // Recording and file sizes; the SER opens through SeleneWatch, not the browser.
        QVERIFY(page.contains("Recording · 3 frames (0.1 s) · complete"));
        QVERIFY(page.contains("Clip <code>" + clip + "</code> · 3 frames (0.1 s; 1 before, 1 after) · complete · SER 1 KB"));
        QVERIFY(page.contains("All files ("));
        QVERIFY(page.contains("data-open='view'") && page.contains("href=\"../clips/" + clip + "/event.ser\">Open in SeleneWatch</a>"));
        QVERIFY(page.contains("<li><code>event.ser</code>"));
        QVERIFY(page.contains("href=\"../clips/" + clip + "/event.txt\" target=\"_blank\" rel=\"noopener\">event.txt</a>"));
        // Generated display copies are JPEGs; originals are untouched.
        const QDir thumbs(watch + "/thumbs");
        QVERIFY(thumbs.exists());
        const QImage card(thumbs.filePath(clip + "__00_overview_card.jpg"));
        QCOMPARE(card.width(), 640);
        QCOMPARE(card.height(), 600);
        QVERIFY(QFileInfo(thumbs.filePath(clip + "__flash-1_page.jpg")).isFile());
        QVERIFY(QFileInfo(thumbs.filePath(clip + "__flash-1.json")).isFile());
        QVERIFY(QFileInfo(thumbs.filePath(clip + "__comparison-2006.jpg")).isFile());
        for (const QString& file : thumbs.entryList({"*.jpg"}, QDir::Files))
            QVERIFY2(QFileInfo(thumbs.filePath(file)).size() < (file.contains("_card") || file.contains("_page") ? 200000 : 60000),
                qPrintable(file));
        QByteArray overviewAfter;
        {
            QFile file(clipDir + "/00_overview.png");
            QVERIFY(file.open(QIODevice::ReadOnly));
            overviewAfter = file.readAll();
        }
        QCOMPARE(overviewAfter, overviewBefore);

        // A shadows night: artifact tags, detector pass, stabilizer shift and mount correction.
        QTemporaryDir shadowsTemp;
        const QString shadows = shadowsTemp.filePath("moon/session-shadows");
        QVERIFY(QDir().mkpath(shadows + "/clips/20261216-200000-000"));
        { QFile log(shadows + "/candidates.txt"); QVERIFY(log.open(QIODevice::WriteOnly)); }
        {
            QFile session(shadows + "/session.txt");
            QVERIFY(session.open(QIODevice::WriteOnly));
            session.write("2026-12-16T19:00:00.000Z monitoring_start target=moon watch=moon_shadows\n");
        }
        {
            QFile metadata(shadows + "/clips/20261216-200000-000/event.txt");
            QVERIFY(metadata.open(QIODevice::WriteOnly));
            metadata.write("mode: moon\ncomplete: yes\ncontains_test_signal: no\nframe_size: 640x480\n"
                "trigger: trigger_time=2026-12-16T20:00:00.000Z trigger_frame_index=10 kind=darkening "
                "bright_pixel_count=40 sigma=12 peak_sigma=31.5 peak=(320,240) box=(300,220,20,20) "
                "shadow_method=motion motion_k=6 motion_min_pixels=6 path_px_s=1395.4 enhanced_shadows=yes fresh_reference=yes "
                "ground_motion=yes lunar_artifacts=keep during_mount_correction=yes stabilization_state=grace_hold "
                "shift=(1.500,-2.500) shift_step=(0.250,-1.100) sensor_offset=(2,-3)\n");
        }
        error.clear();
        const QString shadowsHtml = readWithPages(writeNightlyReport(shadows, error));
        QVERIFY2(!shadowsHtml.isEmpty(), qPrintable(error));
        QVERIFY(shadowsHtml.contains("<h1>Moon (or Sun) shadows watch</h1>"));
        QVERIFY(shadowsHtml.contains("<select id='filter'"));
        QVERIFY(shadowsHtml.contains("Enhanced shadow (motion)"));
        QVERIFY(shadowsHtml.contains("Newly exposed strip"));
        QVERIFY(shadowsHtml.contains("guide pulse"));
        QVERIFY(shadowsHtml.contains("Enhanced shadows motion pass (K 6, 6 px)"));
        QVERIFY(shadowsHtml.contains("threshold 12 σ"));
        QVERIFY(shadowsHtml.contains("path over frames 8 → 9 → 10 at 1395 px/s"));
        QVERIFY(shadowsHtml.contains("Moving ground"));
        QVERIFY(shadowsHtml.contains("Lunar edge artifacts were kept.</b> 1 of the 1 dark patches"));
        QVERIFY(shadowsHtml.contains("stabilizer shift (1.500,-2.500) px (grace_hold), moved (0.250,-1.100) px since the frame before"));
        QVERIFY(shadowsHtml.contains("sensor offset (2,-3) px"));
        QVERIFY(shadowsHtml.contains("mount correction: yes"));
        QVERIFY2(everyPageLinkOpensInNewTab(shadowsHtml, &badLink), qPrintable(badLink));

        // Sky and time-lapse transit reports obey the same link rule.
        for (const auto& [name, mode, kind] : {std::tuple{"sky/session-sky", "sky", "automatic"},
                 std::tuple{"transits", "moon", "darkening"}})
        {
            QTemporaryDir other;
            const QString root = other.filePath(name);
            QVERIFY(QDir().mkpath(root + "/clips/20261216-210000-000"));
            {
                QFile log(root + "/candidates.txt");
                QVERIFY(log.open(QIODevice::WriteOnly));
            }
            {
                QFile metadata(root + "/clips/20261216-210000-000/event.txt");
                QVERIFY(metadata.open(QIODevice::WriteOnly));
                metadata.write(QByteArray("mode: ") + mode + "\ncomplete: yes\n"
                    "trigger: trigger_time=2026-12-16T21:00:00.000Z kind=" + kind
                    + " peak_sigma=25.0 bright_pixel_count=10 peak=(50,60) box=(45,55,8,8)\n");
            }
            error.clear();
            const QString otherHtml = readWithPages(writeNightlyReport(root, error));
            QVERIFY2(!otherHtml.isEmpty(), qPrintable(error));
            if (QString(mode) == "sky") QVERIFY(otherHtml.contains("<h1>Sky watch</h1>"));
            else QVERIFY(otherHtml.contains("<h1>Time-lapse transit watch</h1>"));
            QVERIFY2(everyPageLinkOpensInNewTab(otherHtml, &badLink), qPrintable(badLink));
        }
    }

    void nativeManualEvidenceAndRefusedRequestsStayOnRecord()
    {
        for (auto format:{PixelFormat::Mono8,PixelFormat::Mono16,PixelFormat::RGB888})
            for (auto alignment:{BitAlignment::Low,BitAlignment::High})
            {
                if (format!=PixelFormat::Mono16 && alignment==BitAlignment::High) continue;
                QTemporaryDir dir; QObject context; std::vector<ClipWriteResult> results;
                EventClip clip;
                EventCapture capture({.5,.3,1},[]{},[&](EventClip c){clip=std::move(c);});
                for (uint64_t i=0;i<=5;++i) capture.onFrame(sample(i,format,alignment));
                QVERIFY(capture.saveNow(std::chrono::system_clock::now()));
                capture.finishPartial("stopped");
                const auto originals=clip.frames;
                EventWriter writer(&context,dir.path(),1024*1024,[&](const auto& r){results.push_back(r);});
                writer.submit(clip); writer.shutdown(); QCoreApplication::processEvents();
                QCOMPARE(results.size(),size_t{1}); QVERIFY(results[0].notSaved.isEmpty());
                std::string error; SerReader reader;
                QVERIFY2(reader.open(std::filesystem::path((results[0].folder+"/event.ser").toStdWString()),10,error),qPrintable(QString::fromStdString(error)));
                for (int i=0;i<reader.frameCount();++i)
                {
                    Frame actual; actual.data.resize(reader.frameBytes()); QVERIFY(reader.readFrame(i,actual,error));
                    QCOMPARE(actual.data,originals[static_cast<size_t>(i)]->data);
                    QVERIFY(reader.frameTime(i)==originals[static_cast<size_t>(i)]->timestamp);
                }
                const auto note=read(results[0].folder+"/event.txt");
                QVERIFY(note.contains("kind=manual requested_host_utc="));
                QVERIFY(note.contains("peak_preview_role: capture request frame"));
                const QString refused=dir.path()+"/refused";
                EventWriter busy(&context,refused,1,[&](const auto& r){results.push_back(r);});
                busy.submit(std::move(clip)); busy.shutdown(); QCoreApplication::processEvents();
                QCOMPARE(results.size(),size_t{2}); QVERIFY(!results[1].notSaved.isEmpty());
                const auto log=read(refused+"/candidates.txt");
                QVERIFY(log.contains("manual_pending")); QVERIFY(log.contains("kind=manual")); QVERIFY(log.contains("not_saved=writer busy"));
            }
    }

    void mixedClipEventPageAndFeature134Checks()
    {
        const auto writeBytes = [](const QString& path, const QByteArray& bytes) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QTemporaryDir temp;
        const QString watch = temp.filePath("moon/session-mixed");
        const QString clip = "20261228-132451-319";
        const QString clipDir = watch + "/clips/" + clip;
        const QString secondClip = "20261228-132500-000";
        const QString secondDir = watch + "/clips/" + secondClip;
        QVERIFY(QDir().mkpath(clipDir));
        QVERIFY(QDir().mkpath(secondDir));
        QVERIFY(QDir().mkpath(watch + "/faint"));
        QVERIFY(QDir().mkpath(watch + "/thumbs"));

        // Faint find 016 opens the clip before the automatic trigger arrives; 017 has no strip (disk reserve);
        // 018 is held on clip 1; 019 is held on secondClip's recovered trigger.
        QVERIFY(writeBytes(watch + "/faint/016.png", QByteArray("PNG-STRIP")));
        QVERIFY(writeBytes(watch + "/faint/faint.txt",
            "2026-12-28T13:24:50.900Z possible id=016 frame=3462 x=120 y=140 score=8.0 frames_summed=3 height_adu=2.7 background_adu=22 width_px=2.3 same_place=0 png=016.png\n"
            "2026-12-28T13:24:50.900Z clip id=016 result=own clip_frame=3462 clip_time=2026-12-28T13:24:50.900Z\n"
            "2026-12-28T13:24:50.900Z possible id=017 frame=3462 x=300 y=240 score=7.1 frames_summed=3 height_adu=2.0 background_adu=22 width_px=5.0 same_place=0\n"
            "2026-12-28T13:24:50.900Z clip id=017 result=joined clip_frame=3462 clip_time=2026-12-28T13:24:50.900Z\n"
            "2026-12-28T13:24:51.319Z possible id=018 frame=3473 x=200 y=200 score=11.5 frames_summed=1 height_adu=16.4 background_adu=22 width_px=3.3 same_place=0\n"
            "2026-12-28T13:24:51.319Z clip id=018 result=held clip_frame=3462 clip_time=2026-12-28T13:24:50.900Z\n"
            "2026-12-28T13:25:00.000Z possible id=019 frame=3700 x=100 y=100 score=9.0 frames_summed=1 height_adu=15.0 background_adu=22 width_px=3.3 same_place=0\n"
            "2026-12-28T13:25:00.000Z clip id=019 result=held clip_frame=3700 clip_time=2026-12-28T13:25:00.000Z\n"
            "2026-12-28T13:26:00.000Z end searched_frames=500 skipped_frames=0 disturbed_frames=0 sharp=0 irregular=0 satellites=0 lasting=0 reason=stopped\n"));

        const QString rawClock1 = "at=2026-12-28T13:11:19.000Z windows_time='status: localized-dump ReferenceId: 198.51.100.7' ntp_server=198.51.100.7 server_minus_pc_ms=35.2 round_trip_ms=210.3";
        const QString rawClock2 = "at=2026-12-28T13:22:56.000Z windows_time='status: localized-dump ReferenceId: 198.51.100.8' ntp_server=198.51.100.8 server_minus_pc_ms=-4.5 round_trip_ms=42.0";
        QVERIFY(writeBytes(watch + "/candidates.txt",
            ("2026-12-28T13:22:53.193Z session_start camera=\"TestCam\" exposure=\"34000 us\" roi=\"ROI x=601 y=603 width=1880 height=1812 in output pixels after binning\" clock_check=\"" + rawClock1 + "\"\n"
             "2026-12-28T13:23:10.000Z session_start camera=\"TestCam\" exposure=\"34000 us\" clock_check=\"" + rawClock2 + "\"\n"
             "2026-12-28T13:24:51.319Z record_id=1 trigger_frame_index=3473 kind=automatic clip=" + clip + "\n"
             "2026-12-28T13:25:00.000Z candidate_pending record_id=2 trigger_frame_index=3700 kind=manual\n").toUtf8()));

        const QByteArray eventTxt =
            "mode: moon\ncomplete: yes\ncontains_test_signal: yes\n"
            "trigger: trigger_time=2026-12-28T13:24:50.900Z trigger_frame_index=3462 kind=faint faint_id=016 faint_score=8.0 faint_height_adu=2.7 faint_background_adu=22 faint_width_px=2.3 peak=(120,140)\n"
            "trigger: trigger_time=2026-12-28T13:24:50.900Z trigger_frame_index=3462 kind=faint faint_id=017 faint_score=7.1 faint_height_adu=2.0 faint_background_adu=22 faint_width_px=5.0 peak=(300,240)\n"
            "trigger: trigger_time=2026-12-28T13:24:51.319Z trigger_frame_index=3473 kind=automatic peak_sigma=7.06273 bright_pixel_count=8 peak=(200,200) spot_label=strong\n"
            "flash_support_1: low\nflash_support_2: low\nflash_support_3: bright\n"
            "0000 3460 2026-12-28T13:24:50.834Z\n0001 3473 2026-12-28T13:24:51.319Z\n";
        QVERIFY(writeBytes(clipDir + "/event.txt", eventTxt));
        QVERIFY(writeBytes(clipDir + "/00_overview.png", QByteArray("PNG-OV")));
        QVERIFY(writeBytes(clipDir + "/comparison-3462.png", QByteArray("PNG-C1")));
        QVERIFY(writeBytes(clipDir + "/comparison-3473.png", QByteArray("PNG-C2")));
        const QByteArray sheetNoRange =
            "<!doctype html><script id=\"data\" type=\"application/json\">"
            "{\"trigger_frame\":\"3462\",\"width_px\":400,\"height_px\":300,\"x\":120,\"y\":140,"
            "\"photometry\":{\"channels\":[{\"flash_excess_adu\":[3.2],\"excess_sigma_adu\":[1.0],\"excess_snr\":[3.2],"
            "\"peak_index\":0,\"range_first_index\":null,\"range_last_index\":null}]},"
            "\"frames\":[{\"frame\":\"3389\",\"bands\":[{\"net_adu\":3.2}]}]}"
            "</script><script id=\"solve_images\" type=\"application/json\">{}</script>";
        const QByteArray sheetLive =
            "<!doctype html><script id=\"data\" type=\"application/json\">"
            "{\"trigger_frame\":\"3473\",\"width_px\":400,\"height_px\":300,\"x\":200,\"y\":200,"
            "\"photometry\":{\"channels\":[{\"flash_excess_adu\":[7.6],\"excess_sigma_adu\":[1.0],\"excess_snr\":[7.6],"
            "\"peak_index\":0,\"range_first_index\":0,\"range_last_index\":0}]},"
            "\"frames\":[{\"frame\":\"3473\",\"bands\":[{\"net_adu\":7.6}]}]}"
            "</script><script id=\"solve_images\" type=\"application/json\">"
            "{\"local_solve_status\":\"solved\",\"local_solve\":{\"is_local\":true,\"path\":\"local-locked\","
            "\"scale_km_px\":1.0,\"view\":{\"cx\":200,\"cy\":150,\"R\":120,\"rho\":0,\"par\":1,\"lon0\":0,\"lat0\":0}}}</script>";
        QVERIFY(writeBytes(clipDir + "/flash-1.html", sheetNoRange));
        QVERIFY(writeBytes(clipDir + "/flash-2.html", sheetNoRange));
        QVERIFY(writeBytes(clipDir + "/flash-3.html", sheetLive));

        // Second clip with two automatic triggers and a held-only faint link (019), plus a stale v2 thumbs cache on clip 1.
        QVERIFY(writeBytes(secondDir + "/event.txt",
            "mode: moon\ncomplete: yes\ncontains_test_signal: no\n"
            "trigger: trigger_time=2026-12-28T13:25:00.000Z trigger_frame_index=3700 kind=automatic peak_sigma=12.0 bright_pixel_count=10 peak=(100,100) spot_label=strong\n"
            "trigger: trigger_time=2026-12-28T13:25:00.066Z trigger_frame_index=3702 kind=automatic peak_sigma=9.0 bright_pixel_count=9 peak=(120,120) spot_label=strong\n"
            "flash_support_1: bright\nflash_support_2: low\n"
            "0000 3700 2026-12-28T13:25:00.000Z\n0001 3702 2026-12-28T13:25:00.066Z\n"));
        QVERIFY(writeBytes(watch + "/thumbs/" + clip + "__flash-3.json",
            "{\"version\":2,\"lunar\":\"The worksheet shows the crater names on the picture: check that they fit.\",\"peak_snr\":7.6}"));
        QVERIFY(writeBytes(watch + "/collab_summary.json",
            ("{\"group_name\":\"TestGroup\",\"nickname\":\"A\",\"station_id\":\"s1\",\"site_group\":\"G1\",\"role\":\"observer\","
             "\"counts\":{\"confirmed_multi_site\":1,\"faint_recovery\":0,\"my_reports\":1,\"my_checks\":0},"
             "\"clips\":[{\"clip_name\":\"" + clip + "\",\"event_id\":\"1\",\"tier_label\":\"Confirmed\",\"stations\":\"A\","
             "\"analysis_path\":\"" + clipDir + "/flash-3.html\"}]}").toUtf8()));

        const QByteArray eventBefore = read(clipDir + "/event.txt").toUtf8();
        const QByteArray sheetBefore = read(clipDir + "/flash-3.html").toUtf8();
        const QByteArray ovBefore = read(clipDir + "/00_overview.png").toUtf8();

        QString error;
        const QString reportPath = writeNightlyReport(watch, error);
        QVERIFY2(!reportPath.isEmpty(), qPrintable(error));
        const QString report = read(reportPath);
        const QString evPage = read(watch + "/events/event-0001.html");

        // Second regeneration reuses refreshed v3 cache and leaves originals untouched.
        QVERIFY(!writeNightlyReport(watch, error).isEmpty());
        QCOMPARE(read(clipDir + "/event.txt").toUtf8(), eventBefore);
        QCOMPARE(read(clipDir + "/flash-3.html").toUtf8(), sheetBefore);
        QCOMPARE(read(clipDir + "/00_overview.png").toUtf8(), ovBefore);
        const QString cached = read(watch + "/thumbs/" + clip + "__flash-3.json");
        QVERIFY2(cached.contains("\"version\":3") && cached.contains("Flash Analysis") && !cached.contains("worksheet"), qPrintable(cached));

        // Feature-134: clock summary, exposure/ROI polish, counts, faint prose, no raw IP/dump, no visible "worksheet".
        QVERIFY(report.contains("28 Dec 2026, 13:22:53 &nbsp;·&nbsp; UTC"));
        QVERIFY(report.contains("Checked at 13:11:19 UTC · server minus PC +35.2 ms · round trip 210.3 ms"));
        QVERIFY(report.contains("Checked at 13:22:56 UTC · server minus PC -4.5 ms · round trip 42.0 ms"));
        QVERIFY(!report.contains("198.51.100.") && !report.contains("localized-dump"));
        QVERIFY(report.contains("34.0 ms") && report.contains("1880 × 1812 at (601, 603)"));
        QVERIFY(report.contains("<strong>1</strong>Automatic trigger logged"));
        QVERIFY(report.contains("<strong>1</strong>Unsaved or unresolved trigger"));
        QVERIFY(report.contains("<strong>4</strong>Faint finds with a clip"));
        QVERIFY(report.contains("Faint search <b>1</b> <small>2 separate finds</small>"));
        QVERIFY(report.contains("Look under <a href='#findings'>Events</a> for saved clips. Several finds can share one clip."));
        QVERIFY(report.contains("Open Flash Analysis") && report.contains("<th>Analysis</th>"));
        QVERIFY(report.contains("1 detector trigger · detector peak 7.1 σ · 2 separate faint finds, best score 8.0"));
        QVERIFY(!report.contains("best worksheet peak"));

        // Feature-133 Part B: mixed event page splits live open vs faint folded, strip link, missing strip safe, held wording.
        QVERIFY(evPage.contains("<details class='sec' open><summary>Triggers &amp; evidence · 1 trigger on 1 frame · detector peak 7.1 σ</summary>"));
        QVERIFY(evPage.contains("<details class='sec'><summary>Also found in this clip by the faint search (2): 016, 017</summary>"));
        QVERIFY(evPage.contains("7-frame strip (Faint ID 016)") && evPage.contains("../faint/016.png"));
        QVERIFY(evPage.contains("Flash Analysis 2") && evPage.contains("Flash Analysis 3"));
        QVERIFY(evPage.contains("Full-clip peak (frame 3389)"));
        QVERIFY(evPage.contains("already covered by this clip"));
        QVERIFY(evPage.contains("strong neighbouring light · test signal"));
        QVERIFY(evPage.contains("3389 (full-clip peak; no 3σ range at trigger frame 3462)") && !evPage.contains("frame 3389 (full-clip peak"));
        const QString evPage2 = read(watch + "/events/event-0002.html");
        QVERIFY(evPage2.contains("already covered by this clip"));
        QVERIFY(!evPage2.contains("Also found in this clip by the faint search"));
        QString visibleReport = report;
        visibleReport.remove(QRegularExpression("<style>.*?</style>", QRegularExpression::DotMatchesEverythingOption));
        QVERIFY2(!visibleReport.contains("worksheet", Qt::CaseInsensitive), "Visible worksheet word leaked in report");
        QString visibleEv = evPage;
        visibleEv.remove(QRegularExpression("<style>.*?</style>", QRegularExpression::DotMatchesEverythingOption));
        visibleEv.remove("class='worksheet'");
        QVERIFY2(!visibleEv.contains("worksheet", Qt::CaseInsensitive), "Visible worksheet word leaked in event page");
    }

    // Save now has no Flash Analysis of its own. A faint find in the same clip then gives the card
    // its place on the Moon. Beside a live trigger with an analysis, the faint find's place stays out.
    void theCardShowsThePlaceOfTheAnalysisThatThereIs()
    {
        const QByteArray faint = "trigger: trigger_time=2026-12-28T13:24:50.900Z trigger_frame_index=3462 kind=faint faint_id=016 faint_score=8.0 "
            "faint_height_adu=2.7 faint_background_adu=22 faint_width_px=2.3 peak=(200,200)\n";
        const QByteArray manual = "trigger: trigger_time=2026-12-28T13:24:50.000Z trigger_frame_index=3440 kind=manual\n";
        const QByteArray live = "trigger: trigger_time=2026-12-28T13:24:50.000Z trigger_frame_index=3440 kind=automatic peak_sigma=7.1 "
            "bright_pixel_count=8 peak=(120,140) spot_label=strong\n";
        const auto sheet = [](const QByteArray& solve) {
            return "<!doctype html><script id=\"data\" type=\"application/json\">"
                "{\"trigger_frame\":\"3462\",\"width_px\":400,\"height_px\":300,\"x\":200,\"y\":200,"
                "\"photometry\":{\"channels\":[{\"flash_excess_adu\":[7.6],\"excess_sigma_adu\":[1.0],\"excess_snr\":[7.6],"
                "\"peak_index\":0,\"range_first_index\":0,\"range_last_index\":0}]},"
                "\"frames\":[{\"frame\":\"3462\",\"bands\":[{\"net_adu\":7.6}]}]}"
                "</script><script id=\"solve_images\" type=\"application/json\">" + solve + "</script>";
        };
        const QByteArray solved = "{\"local_solve_status\":\"solved\",\"local_solve\":{\"is_local\":true,\"path\":\"local-locked\","
            "\"scale_km_px\":1.0,\"view\":{\"cx\":200,\"cy\":150,\"R\":120,\"rho\":0,\"par\":1,\"lon0\":0,\"lat0\":0}}}";
        const auto report = [&](const QByteArray& first, bool firstHasAnalysis) {
            QTemporaryDir temp;
            const QString watch = temp.filePath("moon/session-place"), folder = watch + "/clips/20261228-132450-000";
            const auto writeBytes = [](const QString& path, const QByteArray& bytes) {
                QFile file(path);
                return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
            };
            if (!QDir().mkpath(folder) || !writeBytes(watch + "/candidates.txt", "2026-12-28T13:22:53.193Z session_start camera=\"TestCam\"\n")
                || !writeBytes(folder + "/event.txt", "mode: moon\ncomplete: yes\n" + first + faint
                    + "0000 3440 2026-12-28T13:24:50.000Z\n0001 3462 2026-12-28T13:24:50.900Z\n")
                || (firstHasAnalysis && !writeBytes(folder + "/flash-1.html", sheet("{}")))
                || !writeBytes(folder + "/flash-2.html", sheet(solved))) return QString();
            QString error;
            return read(writeNightlyReport(watch, error));
        };
        const QString saved = report(manual, false), detected = report(live, true);
        QVERIFY2(saved.contains("1 manual save · 1 separate faint find, score 8.0 · 2 frames (0.9 s) · complete · aperture peak 7.6 σ · at "), qPrintable(saved));
        QVERIFY(detected.contains("1 detector trigger · detector peak 7.1 σ · 1 separate faint find, score 8.0 · 2 frames (0.9 s) · complete<"));
    }
};
int main(int argc,char** argv) { QGuiApplication app(argc,argv); ManualCaptureTest test; return QTest::qExec(&test,argc,argv); }
#include "manual_capture_tests.moc"
