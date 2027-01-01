#include "recording/ser_reader.h"
#include "session/session.h"
#include "session/star_watch.h"
#include "simulation/simulated_sky.h"
#include "sky/polar_alignment.h"
#include "sky/star_lookup.h"
#include "ui/occultation_dialog.h"
#include "ui/occultation_steps.h"
#include "ui/occultation_watch.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimeZone>
#include <QtGui/QFontDatabase>
#include <QtGui/QImage>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDateTimeEdit>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>

#include <cmath>
#include <functional>
#include <numbers>
#include <random>
#include <thread>

using namespace std::chrono_literals;
using Utc = std::chrono::system_clock;
using Clock = std::chrono::steady_clock;

namespace {

// The time as it passes, frame after frame, drawn by a function.
class DrawnSource final : public FrameSource
{
public:
    using Draw = std::function<void(Frame& frame, Clock::time_point end)>;
    DrawnSource(int width, int height, PixelFormat format, double exposure, Draw draw)
        : width_(width), height_(height), format_(format), exposure_(exposure), draw_(std::move(draw)) {}
    ~DrawnSource() override { stop(); }
    bool open(std::string&) override { return true; }
    [[nodiscard]] StreamInfo streamInfo() const override
    {
        StreamInfo info;
        info.source = "drawn stars";
        info.camera = "Drawn camera";
        info.liveExposureSeconds = exposure_;
        return info;
    }
    void start(FrameSourceListener& listener) override
    {
        thread_ = std::jthread([this, &listener](std::stop_token stop) {
            const auto step = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(exposure_));
            auto next = Clock::now() + step;
            for (uint64_t index = 1; !stop.stop_requested(); ++index, next += step)
            {
                std::this_thread::sleep_until(next);
                auto frame = std::make_shared<Frame>();
                frame->width = width_;
                frame->height = height_;
                frame->format = format_;
                frame->significantBits = format_ == PixelFormat::Mono16 ? 16 : 8;
                frame->frameIndex = index;
                frame->testSource = true;
                frame->data.resize(frameBytes(width_, height_, format_));
                const auto end = Clock::now();
                frame->steadyTimestamp = end;
                frame->timestamp = Utc::now();
                draw_(*frame, end);
                listener.onFrame(std::move(frame));
            }
        });
    }
    void stop() override
    {
        thread_.request_stop();
        if (thread_.joinable()) thread_.join();
    }

private:
    int width_, height_;
    PixelFormat format_;
    double exposure_;
    Draw draw_;
    std::jthread thread_;
};

struct Spot { double x, y, light; };

// Stars as small hills of light on an even sky with noise, 8 bits.
void drawSpots(Frame& frame, const std::vector<Spot>& stars, unsigned seed)
{
    std::mt19937 random(seed);
    std::normal_distribution<double> noise(20, 1.5);
    std::vector<double> light(static_cast<size_t>(frame.width) * frame.height);
    for (double& v : light) v = noise(random);
    for (const Spot& star : stars)
        for (int y = std::max(0, int(star.y) - 8); y < std::min(frame.height, int(star.y) + 9); ++y)
            for (int x = std::max(0, int(star.x) - 8); x < std::min(frame.width, int(star.x) + 9); ++x)
            {
                const double dx = x + 0.5 - star.x, dy = y + 0.5 - star.y;
                light[static_cast<size_t>(y) * frame.width + x] += star.light * std::exp(-(dx * dx + dy * dy) / (2 * 1.5 * 1.5));
            }
    for (size_t i = 0; i < light.size(); ++i) frame.data[i] = static_cast<uint8_t>(std::clamp(light[i], 0.0, 255.0));
}

const std::vector<Spot> kField{{100, 80, 150}, {40, 40, 120}, {170, 30, 90}, {60, 120, 140}, {150, 130, 100}};

std::shared_ptr<Frame> frameOf(const std::vector<Spot>& stars, uint64_t index)
{
    auto frame = std::make_shared<Frame>();
    frame->width = 200;
    frame->height = 160;
    frame->format = PixelFormat::Mono8;
    frame->significantBits = 8;
    frame->frameIndex = index;
    frame->data.resize(frameBytes(200, 160, PixelFormat::Mono8));
    frame->timestamp = Utc::now();
    frame->steadyTimestamp = Clock::now();
    drawSpots(*frame, stars, static_cast<unsigned>(index));
    return frame;
}

// The middle of the picture is the star at 100, 80.
constexpr double kRa = 83, kDec = 22;
KnownStar chosen()
{
    KnownStar star;
    star.name = "TYC 1310-02435-1";
    star.catalogue = "Gaia DR3 3400000000000000000";
    star.source = "a test";
    star.raDeg = kRa;
    star.decDeg = kDec;
    star.year = 2026;
    star.magnitude = 9.5;
    star.neighbours.emplace();
    return star;
}
StarWatch::Solved solvedField(bool drawn = true)
{
    const auto frame = frameOf(kField, 1);
    frame->testSource = drawn;
    return {frame, {kRa, kDec, 2.0, 0, false}, Utc::now(), 1};
}

QString contents(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).remove('\r') : QString();
}

OccultationFacts goodFacts()
{
    OccultationFacts f;
    f.now = Utc::now();
    f.star = chosen();
    f.predicted = f.now + 2h + 5min;
    f.from = *f.predicted - 2min;
    f.until = *f.predicted + 2min;
    f.height = 41;
    f.azimuth = 178;
    f.sunHeight = -40;
    f.preview = true;
    f.exposureSeconds = 0.04;
    f.framesPerSecond = 25;
    f.frameBytes = 4'000'000;
    f.freeBytes = 200'000'000'000;
    f.camera = "Camera";
    f.settings = "gain 300";
    f.stars.mark = StarMark{true, true};
    f.stars.place = QPointF(10, 10);
    f.stars.by = StarFollower::By::Others;
    f.stars.others = 5;
    f.stars.light = {20, 0, 0, 14.3, 0.42};
    f.clock = {"checked", 12.0, 24.0};
    f.clockAge = 60s;
    return f;
}

QString astap()
{
    const QString program = qEnvironmentVariable("ProgramFiles") + "/astap/astap_cli.exe";
    return QFileInfo(program).isFile() && QFileInfo(QFileInfo(program).path() + "/d50_0101.1476").isFile() ? program : QString();
}

} // namespace

// Feature-144: the preparations of an occultation, the follower of the star, and the run
// from the schedule in Preview to the finished files.
class OccultationTest : public QObject
{
    Q_OBJECT
private slots:
    void theStepsSayWhatWasMeasured();
    void theStepsSayWhatIsWrong();
    void theWindowOnlyShowsAndTells();
    void theStarIsFollowedAndMeasured();
    void aRunRecordsTheWholeTime();
    void aWaitingRecordingIsNotLostInSilence();
    void nothingIsRecordedWithoutItsNeeds();
    void aDelayBelongsToItsSettings();
    void aPictureOfAnotherCameraIsForgotten();
    void theDropIsInTheVideoAtItsTime();
};

void OccultationTest::theStepsSayWhatWasMeasured()
{
    using Step = OccultationSteps;
    using Mark = ReadyStep::Mark;
    OccultationFacts f = goodFacts();
    OccultationSteps s = judgeOccultation(f);
    const auto text = [&](Step::Step step) { return s.steps[step].text; };
    for (const auto step : {Step::Star, Step::Find, Step::Exposure, Step::Clock}) QVERIFY2(s.steps[step].mark == Mark::Done, qPrintable(text(step)));
    QVERIFY2(text(Step::Star).contains("in 2 h 5 min") && text(Step::Star).contains("41° high in the south") && text(Step::Star).contains("magnitude 9.5"), qPrintable(text(Step::Star)));
    QVERIFY2(text(Step::Find).contains("follows 5 other stars"), qPrintable(text(Step::Find)));
    QVERIFY2(text(Step::Exposure).contains("all of the last 20 frames") && text(Step::Exposure).contains("14 times its scatter") && text(Step::Exposure).contains("42 %")
        && text(Step::Exposure).contains("25 frames a second of 40 ms each, so the camera looks for 100 % of the time"), qPrintable(text(Step::Exposure)));
    QVERIFY2(text(Step::Clock).startsWith("60 s ago, this computer was 12 ms behind the time server, known to about 12 ms"), qPrintable(text(Step::Clock)));
    QVERIFY(s.steps[Step::Delay].need == ReadyStep::Need::Optional && s.steps[Step::Delay].mark == Mark::Open && text(Step::Delay).contains("Not measured for Camera"));
    QVERIFY2(text(Step::Record).contains("About 24 GB for 4 min"), qPrintable(text(Step::Record)));
    QCOMPARE(s.steps[Step::Record].button, QString("Record it"));

    f.clock.offsetMs = -8.0;
    f.delay = CameraDelay{15, 2, "", "gain 300", "2026-12-30"};
    f.state = OccultationWatch::State::Waiting;
    s = judgeOccultation(f);
    QVERIFY(text(Step::Clock).contains("8 ms ahead of the time server"));
    QVERIFY(s.steps[Step::Delay].mark == Mark::Done && text(Step::Delay).startsWith("15.0 ms, ± 2.0 ms, measured on 2026-12-30"));
    QVERIFY(text(Step::Record).contains("It starts in 2 h 3 min") && s.steps[Step::Record].button.startsWith("Cancel"));
    f.state = OccultationWatch::State::Done;
    f.result = "The whole time was recorded, 6000 frames.";
    s = judgeOccultation(f);
    QVERIFY(s.steps[Step::Record].mark == Mark::Done && s.steps[Step::Record].button == "Open the folder");
}

void OccultationTest::theStepsSayWhatIsWrong()
{
    using Step = OccultationSteps;
    using Mark = ReadyStep::Mark;
    const auto judged = [](const std::function<void(OccultationFacts&)>& change, Step::Step step) {
        OccultationFacts f = goodFacts();
        change(f);
        return judgeOccultation(f).steps[step];
    };
    const auto says = [&](const std::function<void(OccultationFacts&)>& change, Step::Step step, Mark mark, const QString& words) {
        const ReadyStep got = judged(change, step);
        const bool good = got.mark == mark && got.text.contains(words);
        if (!good) qWarning().noquote() << static_cast<int>(got.mark) << got.text;
        return good;
    };
    QVERIFY(says([](auto& f) { f.star.reset(); }, Step::Star, Mark::Open, "Type the star"));
    QVERIFY(says([](auto& f) { f.star.reset(); f.starProblem = "No star has this name."; }, Step::Star, Mark::Again, "No star has"));
    QVERIFY(says([](auto& f) { f.lookingUp = "Asking VizieR…"; }, Step::Star, Mark::Working, "Asking VizieR"));
    QVERIFY(says([](auto& f) { f.predicted.reset(); }, Step::Star, Mark::Again, "Enter the predicted time"));
    QVERIFY(says([](auto& f) { f.height = -3; }, Step::Star, Mark::Again, "below your horizon"));
    QVERIFY(says([](auto& f) { f.sunHeight = 5; }, Step::Star, Mark::Again, "The Sun is up"));
    QVERIFY(says([](auto& f) { f.sunHeight = -7; }, Step::Star, Mark::Done, "7° below the horizon"));
    QVERIFY(says([](auto& f) { f.star->neighbours = {{6.4, 11.2}}; }, Step::Star, Mark::Done, "magnitude 11.2 is only 6″ away"));
    QVERIFY(says([](auto& f) { f.stars = {}; }, Step::Find, Mark::Open, "Go to…"));
    QVERIFY(says([](auto& f) { f.stars.mark->identified = false; f.stars.mark->reason = "Two stars are there."; }, Step::Find, Mark::Again, "Only its calculated place is marked. Two stars"));
    QVERIFY(says([](auto& f) { f.stars.place.reset(); }, Step::Find, Mark::Again, "lost"));
    QVERIFY(says([](auto& f) { f.stars.light.overexposed = 1; }, Step::Exposure, Mark::Again, "Overexposed"));
    QVERIFY(says([](auto& f) { f.stars.light.notSeen = 7; }, Step::Exposure, Mark::Again, "in 7 of the last 20"));
    QVERIFY(says([](auto& f) { f.framesPerSecond = 10; }, Step::Exposure, Mark::Done, "looks for 40 % of the time"));
    QVERIFY(says([](auto&) {}, Step::Guiding, Mark::Open, "Connect your mount"));
    QVERIFY(says([](auto& f) { f.mount = true; }, Step::Guiding, Mark::Open, "the star of the event vanishes"));
    QVERIFY(says([](auto& f) { f.mount = true; f.guideStarProblem = "No star fits."; }, Step::Guiding, Mark::Again, "No star fits."));
    QVERIFY(says([](auto& f) { f.mount = f.lock = f.lockHolds = true; }, Step::Guiding, Mark::Open, "press Calibrate"));
    QVERIFY(says([](auto& f) { f.mount = f.lock = f.lockHolds = f.guiding = true; f.guidingError = 0.4; }, Step::Guiding, Mark::Done, "0.4 pixels"));
    QVERIFY(says([](auto& f) { f.mount = f.lock = f.guiding = true; }, Step::Guiding, Mark::Again, "lost"));
    QVERIFY(says([](auto& f) { f.clock.offsetMs.reset(); }, Step::Clock, Mark::Again, "did not answer"));
    QVERIFY(says([](auto& f) { f.clockAge = 2h; }, Step::Clock, Mark::Again, "2 h 0 min ago"));
    QVERIFY(says([](auto& f) { f.clock = {}; }, Step::Clock, Mark::Open, "Not compared yet"));
    QVERIFY(says([](auto& f) { f.delay = CameraDelay{15, 2, "", "gain 100", ""}; }, Step::Delay, Mark::Again, "with other settings (gain 100)"));
    QVERIFY(says([](auto& f) { f.freeBytes = 5'000'000'000; }, Step::Record, Mark::Open, "room for only 5.0 GB"));
    QVERIFY(says([](auto& f) { f.result = "The recording of the occultation is off."; }, Step::Record, Mark::Again, "is off"));
    QCOMPARE(judged([](auto& f) { f.recordProblem = "Start Preview first."; }, Step::Record).why, QString("Start Preview first."));
}

void OccultationTest::theWindowOnlyShowsAndTells()
{
    OccultationDialog dialog;
    dialog.show();
    QSignalSpy look(&dialog, &OccultationDialog::lookUpRequested), stop(&dialog, &OccultationDialog::stopLookUpRequested),
        edited(&dialog, &OccultationDialog::starEdited), times(&dialog, &OccultationDialog::timeEdited), pressed(&dialog, &OccultationDialog::stepPressed);
    QVERIFY(!dialog.predicted()); // The time in the field was not typed yet.
    dialog.setState(judgeOccultation({}), false, false, "Choose the star first.");
    auto* star = dialog.findChild<QLineEdit*>("occultationStar");
    auto* starButton = dialog.findChild<QPushButton*>("occultationButtonStar");
    QTest::keyClicks(star, " HIP 25428 ");
    QVERIFY(!edited.isEmpty());
    starButton->click();
    QCOMPARE(look.back()[0].toString(), QString("HIP 25428"));
    QVERIFY(!dialog.findChild<QPushButton*>("occultationGoTo")->isEnabled());

    auto* time = dialog.findChild<QDateTimeEdit*>("occultationTime");
    time->setDateTime(QDateTime(QDate(2027, 1, 5), QTime(20, 14, 33), QTimeZone::UTC));
    QVERIFY(!times.isEmpty() && dialog.predicted());
    QCOMPARE(std::chrono::duration_cast<std::chrono::seconds>(dialog.predicted()->time_since_epoch()).count(), time->dateTime().toSecsSinceEpoch());
    QCOMPARE(dialog.before(), 120s);

    OccultationFacts facts = goodFacts();
    facts.lookingUp = "Asking VizieR…";
    dialog.setState(judgeOccultation(facts), false, true, {});
    starButton->click();
    QCOMPARE(stop.size(), 1);
    QVERIFY(dialog.findChild<QPushButton*>("occultationGoTo")->isEnabled());
    dialog.findChild<QPushButton*>("occultationButtonRecord")->click();
    QCOMPARE(pressed.back()[0].value<OccultationSteps::Step>(), OccultationSteps::Record);
    // Switched on: the star and the time stay as they are.
    facts = goodFacts();
    facts.state = OccultationWatch::State::Waiting;
    dialog.setState(judgeOccultation(facts), true, false, {});
    QVERIFY(!star->isEnabled() && !time->isEnabled() && !starButton->isEnabled());
    QVERIFY(dialog.findChild<QPushButton*>("occultationButtonRecord")->isEnabled());
    // The whole of each text is shown, also a long one.
    QTest::qWait(50);
    for (const char* name : {"Star", "Find", "Exposure", "Guiding", "Clock", "Delay", "Record"})
    {
        const auto* label = dialog.findChild<QLabel*>(QString("occultationText%1").arg(name));
        QVERIFY2(label->height() >= label->heightForWidth(label->width()), name);
    }
    if (const QString pictures = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !pictures.isEmpty())
        dialog.grab().save(QDir(pictures).filePath("occultation window.png"));
}

void OccultationTest::theStarIsFollowedAndMeasured()
{
    StarWatch watch;
    watch.addFrame(frameOf(kField, 1), "a"); // Without a mark nothing is kept.
    QVERIFY(!watch.view().place);
    QTemporaryDir noDatabase;
    watch.mark(chosen(), solvedField(), noDatabase.path().toStdWString());
    QTRY_VERIFY_WITH_TIMEOUT(watch.view().mark && !watch.view().marking, 5000);
    QVERIFY(watch.view().mark->inPicture && !watch.view().mark->identified); // Nothing to compare with.
    const auto pass = [&](const std::vector<Spot>& stars, uint64_t index, const QString& settings) {
        watch.addFrame(frameOf(stars, index), settings);
        for (int i = 0; i < 2000 && watch.view().frame != index; ++i) QThread::msleep(1);
    };
    for (uint64_t i = 2; i < 30; ++i) pass(kField, i, "gain 1");
    auto view = watch.view();
    QCOMPARE(view.frame, uint64_t{29});
    QVERIFY(view.place && std::hypot(view.place->x() - 100, view.place->y() - 80) < 0.5);
    QCOMPARE(view.by, StarFollower::By::Others);
    QCOMPARE(view.light.frames, 20);
    QVERIFY2(view.light.notSeen == 0 && view.light.overexposed == 0 && view.light.ratio > 10 && view.light.peak > 0.5, qPrintable(QString::number(view.light.ratio)));
    // The star is gone. The mark stays, and it is counted.
    std::vector<Spot> without(kField.begin() + 1, kField.end());
    for (uint64_t i = 30; i < 35; ++i) pass(without, i, "gain 1");
    view = watch.view();
    QVERIFY(view.place && std::hypot(view.place->x() - 100, view.place->y() - 80) < 0.7);
    QCOMPARE(view.light.notSeen, 5);
    // With another gain the readings start anew.
    pass(kField, 35, "gain 2");
    QCOMPARE(watch.view().light.frames, 1);
    // The camera delivers the lower part only. Two other stars are not enough to know the field.
    const auto whole = frameOf(kField, 36);
    auto lower = std::make_shared<Frame>(*whole);
    lower->height = 110;
    lower->data.assign(whole->data.begin() + 50 * whole->width, whole->data.end());
    watch.addFrame(lower, "gain 2, 200 x 110");
    QTRY_COMPARE_WITH_TIMEOUT(watch.view().frame, uint64_t{36}, 3000);
    view = watch.view();
    QCOMPARE(view.height, 110);
    QVERIFY(!view.place);
    pass(kField, 37, "gain 2"); // The whole field is recognised at once.
    view = watch.view();
    QVERIFY(view.height == 160 && view.place && std::hypot(view.place->x() - 100, view.place->y() - 80) < 0.7);
    watch.forget();
    QVERIFY(!watch.view().mark && !watch.view().place);
}

void OccultationTest::aRunRecordsTheWholeTime()
{
    QTemporaryDir temp;
    QObject context;
    Session session(&context, temp.path(), {});
    session.setSource(std::make_unique<DrawnSource>(200, 160, PixelFormat::Mono8, 0.05, [](Frame& frame, Clock::time_point) {
        drawSpots(frame, kField, static_cast<unsigned>(frame.frameIndex));
    }));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    OccultationWatch watch(session);
    QSignalSpy finished(&watch, &OccultationWatch::finished), message(&watch, &OccultationWatch::message);
    const auto pass = [&] {
        if (const PreviewFrame packet = session.takePreview(); packet.frame) watch.addFrame(packet.frame, false, {"Drawn camera", "gain 300", true});
        watch.tick();
    };
    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.camera().live), 3000);
    watch.setStar(chosen());
    const auto predicted = Utc::now() + 3500ms;
    watch.setTime(predicted, 2s, 1s);
    watch.setDelay(CameraDelay{15, 2, "the middle", "gain 300", "2026-12-30"});
    QTemporaryDir noDatabase;
    watch.mark(solvedField(), noDatabase.path().toStdWString());
    QCOMPARE(watch.record(), QString());
    QCOMPARE(watch.state(), OccultationWatch::State::Waiting);
    // Locked from here on.
    watch.setStar({});
    watch.setTime({}, 1s, 1s);
    QVERIFY(watch.star() && watch.predicted() == predicted);
    QVERIFY(session.schedule() && session.schedule()->inPreview);
    // Nobody else takes the recorder now: a short test would get the notes of the event.
    QVERIFY(!session.requestRecording(true, 20));

    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.state() == OccultationWatch::State::Recording), 4000);
    QTRY_COMPARE_WITH_TIMEOUT((pass(), finished.size()), 1, 40000);
    QCOMPARE(watch.state(), OccultationWatch::State::Done);
    QVERIFY2(watch.result().startsWith("The whole time was recorded"), qPrintable(watch.result()));
    QCOMPARE(message.size(), 0);
    session.recordingWriter().waitIdle();
    const QDir folder(watch.folder());
    for (const char* name : {"recording.ser", "frames.txt", "recording.txt", "occultation.txt", "star.png", "star_marked.png"}) QVERIFY2(folder.exists(name), name);
    const QString text = contents(folder.filePath("occultation.txt"));
    QVERIFY2(text.startsWith("test: ") && text.contains("star: TYC 1310-02435-1") && text.contains("coverage: the whole time") && text.contains("only calculated"), qPrintable(text));
    QVERIFY2(!text.contains("follows after the recording") && !text.contains("clock_after: not made"), qPrintable(text));
    QVERIFY(text.contains("add_for_the_middle_of_the_exposure_ms: -25.0") && text.contains("add_for_the_camera_ms: -15.0") && text.contains("measured with the settings of this recording"));
    QCOMPARE(text.count("star_in_frame: "), 2);
    QVERIFY2(text.contains("light_before: "), qPrintable(text));
    QVERIFY(QFile::exists(folder.filePath("recording.txt")) && contents(folder.filePath("recording.txt")).contains("complete: yes"));
    QVERIFY(!session.schedule());

    // Another recording in the same Preview is an ordinary one.
    QVERIFY(session.requestRecording(true, 5));
    QTRY_VERIFY_WITH_TIMEOUT((pass(), session.recordingStatus().endReason == "reached frame limit"), 4000);
    QVERIFY(!QFile::exists(QDir(session.recordingStatus().parentFolder).filePath(session.recordingStatus().name + "/occultation.txt")));
    QCOMPARE(watch.state(), OccultationWatch::State::Done);
    session.stop();
}

void OccultationTest::aWaitingRecordingIsNotLostInSilence()
{
    QTemporaryDir temp;
    QObject context;
    Session session(&context, temp.path(), {});
    const auto source = [] {
        return std::make_unique<DrawnSource>(200, 160, PixelFormat::Mono8, 0.05, [](Frame& frame, Clock::time_point) { drawSpots(frame, kField, 1); });
    };
    session.setSource(source());
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    OccultationWatch watch(session);
    QSignalSpy message(&watch, &OccultationWatch::message);
    watch.addFrame(frameOf(kField, 1), false, {"Drawn camera", "gain 300", true});
    watch.setStar(chosen());
    watch.setTime(Utc::now() + 1h, 60s, 60s);
    QCOMPARE(watch.record(), QString());
    watch.tick();
    QCOMPARE(message.size(), 0);
    // Taken back by the observer: nothing to say.
    watch.cancel();
    QVERIFY(watch.state() == OccultationWatch::State::Off && !session.schedule());
    QCOMPARE(message.size(), 0);
    // Preview ends.
    QCOMPARE(watch.record(), QString());
    session.stop();
    watch.tick();
    QCOMPARE(message.size(), 1);
    QVERIFY(message[0][0].toString().contains("Preview ended"));
    QCOMPARE(watch.state(), OccultationWatch::State::Off);
}

// Everything that can change the delay makes another line of the settings.
void OccultationTest::aDelayBelongsToItsSettings()
{
    const auto frame = frameOf(kField, 1);
    StreamInfo info;
    info.roi = "x=320 y=240 width=200 height=160 at bin 1, SDK readback";
    info.liveExposureSeconds = 0.05;
    info.usbBandwidth = "30 (QHY USB traffic units)";
    info.transferSpeed = "1 (QHY transfer-speed units)";
    const QString line = cameraSettingsText(*frame, info, 300);
    QCOMPARE(line, QString("200 x 160 pixels from x 320, y 240, Mono8, exposure 50.000 ms, gain 300, USB 30 (QHY USB traffic units), transfer speed 1 (QHY transfer-speed units)"));
    const auto other = [&](const std::function<void(StreamInfo&)>& change) {
        StreamInfo changed = info;
        change(changed);
        return cameraSettingsText(*frame, changed, 300) != line;
    };
    QVERIFY(other([](StreamInfo& i) { i.transferSpeed = "2 (QHY transfer-speed units)"; }));
    QVERIFY(other([](StreamInfo& i) { i.roi = "x=320 y=480 width=200 height=160 at bin 1, SDK readback"; }));
    QVERIFY(other([](StreamInfo& i) { i.usbBandwidth = "31 (QHY USB traffic units)"; }));
    QVERIFY(other([](StreamInfo& i) { i.highSpeed = "1"; }));
    QVERIFY(other([](StreamInfo& i) { i.liveExposureSeconds = 0.1; }));
    QVERIFY(cameraSettingsText(*frame, info, 301) != line);
    QCOMPARE(cameraSettingsText(*frame, {}, {}), QString("200 x 160 pixels, Mono8")); // A camera that tells nothing else.
}

// Practice with drawn stars, and then the sky: the drawn field is not that of the video.
void OccultationTest::aPictureOfAnotherCameraIsForgotten()
{
    QTemporaryDir temp, noDatabase;
    QObject context;
    Session session(&context, temp.path(), {});
    OccultationWatch watch(session);
    watch.setStar(chosen());
    uint64_t index = 1;
    const auto show = [&](const QString& camera, bool drawn, bool live = true) {
        const auto frame = frameOf(kField, ++index);
        frame->testSource = drawn;
        watch.addFrame(frame, false, {live ? camera : QString(), "gain 300", live});
    };
    const auto solve = [&](bool drawn) {
        watch.mark(solvedField(drawn), noDatabase.path().toStdWString());
        return QTest::qWaitFor([&] { return watch.stars().mark && !watch.stars().marking; }, 5000);
    };
    show("A camera", true);
    QVERIFY(solve(true));
    show("A camera", true);
    show({}, false, false); // A recording that is played in between says nothing about the camera.
    show("A camera", true);
    QVERIFY(watch.stars().mark);
    show("A camera", false); // The same name, but the sky.
    QVERIFY(!watch.stars().mark && !watch.stars().solved);
    QVERIFY(watch.star()); // The choice stays.
    QVERIFY(solve(false));
    show("A camera", false);
    QVERIFY(watch.stars().mark);
    show("Another camera", false);
    QVERIFY(!watch.stars().mark);

    // And the saved picture says by itself that it was drawn.
    for (const bool drawn : {false, true})
    {
        OccultationNote note;
        note.star = chosen();
        auto field = frameOf(kField, 1);
        field->testSource = drawn;
        note.field = field;
        note.solvedAt = Utc::from_time_t(1'798'000'000);
        QDir(temp.path()).mkdir(drawn ? "drawn" : "sky");
        QString problem;
        QVERIFY2(saveOccultation(QDir(temp.path()).filePath(drawn ? "drawn" : "sky"), note, {}, true, problem), qPrintable(problem));
    }
    QVERIFY(QImage(temp.filePath("drawn/star_marked.png")) != QImage(temp.filePath("sky/star_marked.png")));
    QCOMPARE(QImage(temp.filePath("drawn/star.png")), QImage(temp.filePath("sky/star.png")));
}

void OccultationTest::nothingIsRecordedWithoutItsNeeds()
{
    QTemporaryDir temp;
    QObject context;
    Session session(&context, temp.path(), {});
    OccultationWatch watch(session);
    QVERIFY(watch.record().contains("Choose the star"));
    watch.setStar(chosen());
    QVERIFY(watch.record().contains("predicted time"));
    watch.setTime(Utc::now() - 1h, 60s, 60s);
    QVERIFY(watch.record().contains("passed"));
    watch.setTime(Utc::now() + 1h, 60s, 60s);
    QVERIFY(watch.record().contains("Start Preview"));
    session.setSource(std::make_unique<DrawnSource>(200, 160, PixelFormat::Mono8, 0.05, [](Frame& frame, Clock::time_point) { drawSpots(frame, kField, 1); }));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    QVERIFY(watch.record().contains("needs a camera")); // Nothing says yet that these frames are live.
    watch.addFrame(frameOf(kField, 1), false, {"Drawn camera", "gain 300", true});
    session.scheduleRecording({Utc::now() + 1h, Utc::now() + 2h});
    QVERIFY(watch.record().contains("Another recording is scheduled"));
    session.cancelSchedule();
    QCOMPARE(watch.record(), QString());
    watch.cancel();
    session.stop();
}

// The whole way with drawn stars of the database: solved, named, recorded, and in the video the
// star is gone at the predicted time.
void OccultationTest::theDropIsInTheVideoAtItsTime()
{
    if (astap().isEmpty()) QSKIP("This needs ASTAP with the D50 database.");
    const std::filesystem::path database = QFileInfo(astap()).path().toStdWString();
    const SimulatedSensor sensor = simulatedAsi120();
    SimulatedSkySettings settings;
    settings.picture = SimulatedPicture::Stars;
    settings.focalLengthMm = 1000;
    settings.apertureMm = 200;
    // Always the same field, which has enough stars, 10 degrees past the meridian of an invented place.
    constexpr double kLatitude = 50, kFieldRa = 10, kFieldDec = 55;
    const double kLongitude = std::remainder(kFieldRa + 10 - greenwichSiderealDeg(Utc::now()), 360.0);
    const MountStance stance{kFieldRa, kFieldDec, kLongitude, false, Clock::now() - 1h};
    SimulatedSky sky(nullptr);
    sky.setSettings(settings);
    sky.setCatalogue(database);
    sky.setPlace(kLatitude, kLongitude);
    sky.setStance([stance] { return stance; });
    sky.setCamera(sensor, {0, 0, sensor.width, sensor.height});
    QTRY_VERIFY_WITH_TIMEOUT(sky.ready() || !sky.problem().empty(), 10000);
    QVERIFY2(sky.ready(), sky.problem().c_str());

    // One long exposure is solved.
    auto field = std::make_shared<Frame>();
    field->width = sensor.width;
    field->height = sensor.height;
    field->format = PixelFormat::Mono16;
    field->significantBits = 16;
    field->testSource = true;
    field->data.resize(frameBytes(sensor.width, sensor.height, PixelFormat::Mono16));
    const auto expose = [&] {
        sky.draw(field->data, {2, 0.0 + sensor.startGain, 0.0 + sensor.startOffset, 1, PixelFormat::Mono16}, Clock::now());
        field->timestamp = Utc::now();
        field->steadyTimestamp = Clock::now();
    };
    QTRY_VERIFY_WITH_TIMEOUT((expose(), measureStarField(*field).peaks >= 20), 15000);
    const auto pose = skyPose(stance, settings.axis, kLatitude, kLongitude, Utc::now());
    QVERIFY(pose);
    const StarPosition looks = placeOf(pose->centre);
    const double scale = SimulatedSky::arcsecPerPixel(settings, sensor);
    SolveOptions options{StarSolver::Astap, astap(), sensor.height * scale / 3600};
    options.centre = looks;
    const std::atomic_bool cancel{false};
    const SolveResult result = solveStarField(field, options, {}, cancel);
    QVERIFY2(result.solution, qPrintable(result.message));

    // A star near the middle, as somebody would have looked it up.
    KnownStar star;
    double best = 99;
    for (const CatalogueStar& s : StarCatalogue(database).around(pose->centre, 0.07))
        if (s.magnitude > 9 && s.magnitude < best && arcsecBetween(placeOf(s.direction), looks) < 250) best = s.magnitude, star.raDeg = placeOf(s.direction).raDeg, star.decDeg = placeOf(s.direction).decDeg;
    QVERIFY(best < 99);
    star.name = "The star";
    star.year = 2025;
    star.magnitude = best;

    QTemporaryDir temp;
    QObject context;
    Session session(&context, temp.path(), {});
    constexpr double kExposure = 0.1;
    session.setSource(std::make_unique<DrawnSource>(sensor.width, sensor.height, PixelFormat::Mono16, kExposure, [&](Frame& frame, Clock::time_point end) {
        sky.draw(frame.data, {kExposure, 0.0 + sensor.startGain, 0.0 + sensor.startOffset, 1, PixelFormat::Mono16}, end);
    }));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    OccultationWatch watch(session);
    const auto pass = [&] {
        if (const PreviewFrame packet = session.takePreview(); packet.frame) watch.addFrame(packet.frame, false, {"Drawn camera", "gain", true});
        watch.tick();
    };
    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.camera().live), 3000);
    watch.setStar(star);
    watch.mark({field, *result.solution, field->timestamp, 2}, database);
    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.stars().mark && !watch.stars().marking), 8000);
    qInfo("in the picture %d, identified %d: %s", watch.stars().mark->inPicture, watch.stars().mark->identified, qPrintable(watch.stars().mark->reason));
    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.stars().light.frames >= 10), 8000);
    QVERIFY2(watch.stars().mark->identified, qPrintable(watch.stars().mark->reason));
    qInfo("magnitude %.1f, %.1f times its scatter, brightest pixel at %.0f %%", best, watch.stars().light.ratio, 100 * watch.stars().light.peak);

    const auto predicted = Utc::now() + 4s;
    sky.occult(SimulatedSky::Occultation{vectorTo(placeOf(star, predicted)), predicted - 1s, predicted + 1s});
    watch.setTime(predicted, 3s, 3s);
    QCOMPARE(watch.record(), QString());
    QTRY_VERIFY_WITH_TIMEOUT((pass(), watch.state() == OccultationWatch::State::Done), 45000);
    session.stop();
    session.recordingWriter().waitIdle();
    QVERIFY2(watch.result().startsWith("The whole time"), qPrintable(watch.result()));

    // As a program for occultations would: the light at the star's place in each frame.
    const QDir folder(watch.folder());
    const QString text = contents(folder.filePath("occultation.txt"));
    QVERIFY2(text.contains("mark: identified"), qPrintable(text));
    const QRegularExpression at("star_in_frame: \\d+ x ([\\d.]+) y ([\\d.]+)");
    const auto place = at.match(text);
    QVERIFY(place.hasMatch());
    SerReader video;
    std::string problem;
    QVERIFY2(video.open(folder.filePath("recording.ser").toStdWString(), 30, problem), problem.c_str());
    std::vector<std::pair<double, double>> light; // Seconds from the predicted time, at the end of the exposure.
    for (int i = 0; i < video.frameCount(); ++i)
    {
        Frame frame;
        frame.data.resize(video.frameBytes());
        QVERIFY(video.readFrame(i, frame, problem));
        const auto here = lightAt(frame, {place.captured(1).toDouble(), place.captured(2).toDouble()});
        QVERIFY(here);
        light.emplace_back(std::chrono::duration<double>(video.frameTime(i) - predicted).count(), here->light);
    }
    double open = 0, count = 0;
    for (const auto& [t, value] : light) if (t < -1.2) open += value, ++count;
    open /= count;
    double gone = 99, back = 99;
    for (const auto& [t, value] : light)
    {
        if (gone == 99 && t > -1.5 && value < open / 2) gone = t;
        else if (gone != 99 && back == 99 && value > open / 2) back = t;
    }
    qInfo("gone at %+.3f s, back at %+.3f s, with exposures of %.1f s", gone, back, kExposure);
    // The first frame below half ends within one exposure after the light went out.
    QVERIFY2(gone > -1 && gone < -1 + 1.6 * kExposure, qPrintable(QString::number(gone)));
    QVERIFY2(back > 1 && back < 1 + 1.6 * kExposure, qPrintable(QString::number(back)));
    if (const QString pictures = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !pictures.isEmpty())
        QFile::copy(folder.filePath("star_marked.png"), QDir(pictures).filePath("star_marked.png")), QFile::copy(folder.filePath("occultation.txt"), QDir(pictures).filePath("occultation.txt"));
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    // The offscreen platform has no fonts of its own.
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    OccultationTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "occultation_tests.moc"
