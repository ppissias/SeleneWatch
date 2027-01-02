#include "fake_zwo_api.h"
#include "settings/watch_settings.h"
#include "ui/cameras/camera_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/focus_tab.h"
#include "ui/mainwindow.h"
#include "ui/measure_panel.h"
#include "ui/preview_widget.h"

#include <QtCore/QDir>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QSemaphore>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThreadPool>
#include <QtCore/QUuid>
#include <QtGui/QAction>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QToolButton>

#include <atomic>
#include <cmath>

// Features 147 and 149 in the real window. Only the sky's tab can borrow an exposure.

namespace {

// A camera with a lens. The sky has three stars, a hot pixel and a lamp near the edge.
struct Lens
{
    std::atomic<double> blur{4};
    std::atomic<double> dx{0}, dy{0};
};

std::shared_ptr<FakeZwoApi> cameraWith(const std::shared_ptr<Lens>& lens)
{
    auto api = std::make_shared<FakeZwoApi>();
    api->camera.width = 320;
    api->camera.height = 240;
    api->settings.width = 320;
    api->settings.height = 240;
    auto* camera = api.get();
    api->customFrame = [camera, lens, random = std::make_shared<std::mt19937>(3)](std::span<uint8_t> bytes, int width, int height, PixelFormat format) {
        double exposure = 0;
        for (const auto& c : camera->caps)
            if (c.kind == ZwoControl::Exposure) exposure = c.value / 1e6;
        // Real exposures take their time.
        std::this_thread::sleep_for(std::chrono::duration<double>(std::min(exposure, 0.06)));
        const double times = exposure / 0.1, sigma = std::hypot(2.0, lens->blur.load()) / 2.3548;
        std::normal_distribution<double> noise(0, 2.5);
        struct { double x, y, light; } const stars[] = {{150.4, 118.7, 900}, {60.2, 60.9, 420}, {255.6, 170.3, 380}};
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                double v = 20 + 10 * times + noise(*random);
                for (const auto& star : stars)
                {
                    const double a = x + 0.5 - star.x - lens->dx, b = y + 0.5 - star.y - lens->dy, r = a * a + b * b;
                    if (r < 36 * sigma * sigma) v += star.light * times * std::exp(-r / (2 * sigma * sigma)) / (6.2832 * sigma * sigma);
                }
                if (x == 200 && y == 60) v += 90 * times;
                const size_t i = size_t(y) * width + x;
                if (format == PixelFormat::Mono8) bytes[i] = uint8_t(std::clamp(std::lround(v), 0L, 255L));
                else
                {
                    const int word = int(std::clamp(std::lround(16 * v), 0L, 4095L)) << 4;
                    bytes[2 * i] = uint8_t(word & 255);
                    bytes[2 * i + 1] = uint8_t(word >> 8);
                }
            }
    };
    return api;
}

// The window with this camera in Preview, and the tab.
struct Night
{
    explicit Night(Watch watch = Watch::Sky, double exposureMs = 30)
    {
        QSettings().clear();
        api = cameraWith(lens);
        window = std::make_unique<MainWindow>(nullptr, output.path(), api);
        window->show();
        auto* source = window->findChild<QComboBox*>("sourceComboBox");
        source->setCurrentIndex(source->findData("zwo"));
        emit source->activated(source->currentIndex());
        choose(watch);
        camera = window->findChild<CameraPanel*>();
        camera->controls()->setControlValue(0, 1000 * exposureMs);
        panel = window->findChild<MeasurePanel*>();
        tab = panel->focusTab();
        preview = window->findChild<PreviewWidget*>("previewWidget");
    }
    ~Night()
    {
        if (!window) return;
        if (auto* stop = button("stopButton"); stop->isEnabled()) stop->click();
    }
    void choose(Watch watch) const
    {
        auto* choice = window->findChild<QComboBox*>("targetChoice");
        choice->setCurrentIndex(choice->findData(static_cast<int>(watch)));
    }
    void start() const
    {
        button("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(api->delivered > 5, 8000);
    }
    void openFocus() const
    {
        auto* measure = window->findChild<QToolButton*>("previewMeasure");
        if (!measure->isChecked()) measure->click();
        panel->openTab(MeasurePanel::Tab::Focus);
    }
    void openMeter() const
    {
        auto* measure = window->findChild<QToolButton*>("previewMeasure");
        if (!measure->isChecked()) measure->click();
        panel->openTab(MeasurePanel::Tab::Telescope);
    }
    bool released() const
    {
        return !preview->pointEditing() && !preview->starMark() && preview->limbPlaces().empty();
    }
    QString reading(const char* name) const { return panel->findChild<QLabel*>(name)->text(); }
    [[nodiscard]] QPushButton* button(const char* name) const { return window->findChild<QPushButton*>(name); }
    [[nodiscard]] QString text(const char* name) const { return tab->findChild<QLabel*>(name)->text(); }
    [[nodiscard]] double exposureMs() const
    {
        for (const auto& c : api->caps)
            if (c.kind == ZwoControl::Exposure) return c.value / 1000.0;
        return 0;
    }
    // The exposure in the camera's form.
    [[nodiscard]] double formMs() const { return *camera->controls()->controlValue(0) / 1000; }

    std::shared_ptr<Lens> lens = std::make_shared<Lens>();
    QTemporaryDir output;
    std::shared_ptr<FakeZwoApi> api;
    std::unique_ptr<MainWindow> window;
    CameraPanel* camera{nullptr};
    MeasurePanel* panel{nullptr};
    FocusTab* tab{nullptr};
    PreviewWidget* preview{nullptr};
};

} // namespace

class FocusUiTests : public QObject
{
    Q_OBJECT
private slots:
    void onlyInTheWatchesOfTheSky();
    void focusAndBack();
    void aValueSetByHandStays();
    void aRecordingGetsTheObserversExposure();
    void monitoringGetsTheObserversExposure();
    void previewEndsMeanwhile();
    void theFollowerPauses();
    void oneFocusTab();
    void telescopeStars();
    void telescopeEdge();
    void telescopeResize();
    void slowMeter();
    void telescopePictures();
};

void FocusUiTests::onlyInTheWatchesOfTheSky()
{
    Night night(Watch::MoonFlashes);
    auto* tabs = night.panel->findChild<QTabWidget*>("measureTabs");
    QVERIFY(!tabs->isTabVisible(2));
    night.choose(Watch::Sky);
    QVERIFY(tabs->isTabVisible(2));
    night.openFocus();
    QCOMPARE(night.text("focusAdvice"), QString("Not now"));
    QVERIFY(!night.button("focusFind")->isEnabled());
    night.start();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    // Opening it changes nothing.
    QTest::qWait(600);
    QCOMPARE(night.exposureMs(), 30.0);
    QVERIFY(night.preview->pointEditing());
    night.choose(Watch::MoonFlashes);
    QTRY_VERIFY(!tabs->isTabVisible(2));
    QVERIFY(!night.preview->pointEditing());
}

void FocusUiTests::focusAndBack()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QCOMPARE(night.text("focusAdvice"), QString("Looking for a star…"));
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 20000);
    QVERIFY(night.exposureMs() > 30);
    QCOMPARE(night.formMs(), 30.0); // The form stays the observer's.
    QVERIFY2(night.text("focusExposure").contains("Yours, 30 ms, comes back"), qPrintable(night.text("focusExposure")));
    const auto mark = night.preview->starMark();
    QVERIFY(mark && std::hypot(mark->place.x() - 150.4, mark->place.y() - 118.7) < 1.5);
    QVERIFY(night.tab->findChild<QLabel*>("focusPicture")->isVisible());
    if (const QString folder = qEnvironmentVariable("SELENEWATCH_FOCUS_PICTURES"); !folder.isEmpty())
        QVERIFY(night.window->findChild<QDialog*>("measureWindow")->grab().save(QDir(folder).filePath("first.png")));

    const double exposure = night.exposureMs(); // It stays while the lens is turned.
    night.lens->blur = 2;
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Sharper: go on", qPrintable(night.text("focusAdvice")), 15000);
    // The drawn stars are 2 pixels wide at their best.
    const auto sharp = [](const QString& reading) { return reading.contains(QRegularExpression("Best seen (1\\.9|2\\.[0-3]) px")); };
    night.lens->blur = 0;
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Sharper: go on" && sharp(night.text("focusReading")),
        qPrintable(night.text("focusAdvice") + night.text("focusReading")), 15000);
    night.lens->blur = 3;
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Wider: turn back", qPrintable(night.text("focusAdvice")), 15000);
    if (const QString folder = qEnvironmentVariable("SELENEWATCH_FOCUS_PICTURES"); !folder.isEmpty())
    {
        QVERIFY(night.window->findChild<QDialog*>("measureWindow")->grab().save(QDir(folder).filePath("wider.png")));
        QVERIFY(night.window->grab().save(QDir(folder).filePath("window.png")));
    }
    night.lens->blur = 0;
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Close to best seen", qPrintable(night.text("focusAdvice") + night.text("focusReading") + night.text("focusExposure")), 15000);

    // Too far: the same star again, by a click.
    night.lens->dx = 45;
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Star lost", qPrintable(night.text("focusAdvice")), 15000);
    emit night.preview->pointClicked(QPoint(195, 118), 8);
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 15000);
    QVERIFY2(sharp(night.text("focusReading")), qPrintable(night.text("focusReading")));

    QCOMPARE(night.exposureMs(), exposure);
    night.button("focusDone")->click();
    QVERIFY(!night.window->findChild<QDialog*>("measureWindow")->isVisible());
    QTRY_COMPARE_WITH_TIMEOUT(night.exposureMs(), 30.0, 10000);
    QVERIFY(!night.preview->starMark());
    QVERIFY(!night.preview->pointEditing());
    QCOMPARE(night.formMs(), 30.0);
}

void FocusUiTests::aValueSetByHandStays()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 20000);
    night.camera->controls()->setControlValue(0, 80000);
    QTRY_COMPARE_WITH_TIMEOUT(night.exposureMs(), 80.0, 10000);
    QTRY_VERIFY2_WITH_TIMEOUT(!night.text("focusExposure").contains("Yours"), qPrintable(night.text("focusExposure")), 5000);
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") != "Wait", qPrintable(night.text("focusAdvice")), 15000);
    night.button("focusDone")->click();
    QTest::qWait(1500);
    QCOMPARE(night.exposureMs(), 80.0);
    // And it can begin again.
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 20000);
    night.button("focusDone")->click();
    QTRY_COMPARE_WITH_TIMEOUT(night.exposureMs(), 80.0, 10000);
}

void FocusUiTests::aRecordingGetsTheObserversExposure()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 20000);
    QVERIFY(night.exposureMs() != 30);
    auto* record = night.window->findChild<QPushButton*>("recordButton");
    QVERIFY(record && record->isEnabled());
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusDetail") == "Stop the recording first.", qPrintable(night.text("focusDetail")), 5000);
    const auto recordings = [&] { return QDir(night.output.path() + "/recordings").entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot); };
    QTRY_VERIFY_WITH_TIMEOUT(!recordings().isEmpty(), 10000);
    QCOMPARE(night.exposureMs(), 30.0);
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 10000); // It is off while the recording starts.
    record->click();
    QTRY_VERIFY_WITH_TIMEOUT(night.button("focusFind")->isEnabled(), 10000);
    QCOMPARE(night.exposureMs(), 30.0);
}

void FocusUiTests::monitoringGetsTheObserversExposure()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(night.text("focusAdvice") == "Try a small turn", qPrintable(night.text("focusAdvice")), 20000);
    night.button("monitoringButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(night.button("monitoringButton")->text(), QString("Stop monitoring"), 10000);
    QCOMPARE(night.exposureMs(), 30.0);
    QTRY_COMPARE(night.text("focusAdvice"), QString("Not now"));
    QTest::qWait(800);
    QCOMPARE(night.exposureMs(), 30.0);
    night.button("monitoringButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(night.button("monitoringButton")->text(), QString("Start monitoring"), 20000);
}

void FocusUiTests::previewEndsMeanwhile()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    night.button("focusFind")->click();
    QTest::qWait(400);
    night.button("stopButton")->click();
    QTRY_COMPARE(night.text("focusDetail"), QString("Start Preview first."));
    night.button("focusDone")->click();
    QTRY_VERIFY_WITH_TIMEOUT(night.button("startButton")->isEnabled(), 10000);
    night.button("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(night.exposureMs() == 30.0, 8000);
    QCOMPARE(night.formMs(), 30.0);
}

void FocusUiTests::theFollowerPauses()
{
    Night night;
    night.start();
    night.openFocus();
    QTRY_VERIFY(night.button("focusFind")->isEnabled());
    auto* follow = night.window->findChild<QCheckBox*>("followSky");
    QVERIFY(follow);
    follow->setChecked(true);
    auto* readout = night.window->findChild<QLabel*>("followReading");
    QVERIFY(readout);
    QTRY_VERIFY2_WITH_TIMEOUT(readout->text().startsWith("Paused while Measure"), qPrintable(readout->text()), 8000);
    QCOMPARE(night.exposureMs(), 30.0);
}

void FocusUiTests::oneFocusTab()
{
    Night night(Watch::MoonFlashes);
    auto* tabs = night.panel->findChild<QTabWidget*>("measureTabs");
    for (const char* name : {"workspaceFlashesButton", "workspaceShadowsButton", "workspaceTimelapseButton"})
    {
        night.window->findChild<QToolButton*>(name)->click();
        QVERIFY(tabs->isTabVisible(3));
        QVERIFY(!tabs->isTabVisible(2));
    }
    night.window->findChild<QToolButton*>("workspaceAtlasButton")->click();
    QVERIFY(!tabs->isTabVisible(2) && !tabs->isTabVisible(3));
    night.window->findChild<QToolButton*>("workspaceSkyButton")->click();
    for (auto watch : {Watch::Sky, Watch::SkySlow})
    {
        night.choose(watch);
        QVERIFY(tabs->isTabVisible(2));
        QVERIFY(!tabs->isTabVisible(3));
    }
}

void FocusUiTests::telescopeStars()
{
    Night night(Watch::MoonFlashes, 100);
    night.openMeter();
    QCOMPARE(night.reading("meterHeadline"), QString("Not now"));
    QVERIFY(night.released());
    night.panel->openTab(MeasurePanel::Tab::Area);
    night.start();
    const auto requests = night.api->calls;
    const auto before = night.api->caps;
    night.openMeter();
    QTRY_VERIFY_WITH_TIMEOUT(night.preview->starMark(), 8000);
    QVERIFY(night.preview->pointEditing());
    const auto at = [&](double x) { return night.preview->starMark() && std::abs(night.preview->starMark()->place.x() - x) < 2; };
    QVERIFY(at(150));
    QTRY_VERIFY(night.reading("meterBest").contains("px"));
    emit night.preview->pointClicked({60, 60}, 8);
    QTRY_VERIFY(at(60));
    QVERIFY(night.reading("meterBest").contains("px"));
    if (const QString folder = qEnvironmentVariable("SELENEWATCH_FOCUS_PICTURES"); !folder.isEmpty())
    {
        night.window->findChild<QAction*>("themeNightRedAction")->trigger();
        QVERIFY(night.window->findChild<QDialog*>("measureWindow")->grab().save(QDir(folder).filePath("telescope-red.png")));
        night.window->findChild<QAction*>("themeDarkAction")->trigger();
    }
    emit night.preview->pointClicked({20, 20}, 8);
    QTRY_COMPARE(night.reading("meterHeadline"), QString("No star here"));
    QVERIFY(at(60));
    night.button("meterRestart")->click();
    QVERIFY(!night.preview->starMark());
    QVERIFY(!night.reading("meterBest").contains("px"));
    QTRY_VERIFY(at(150));
    night.window->findChild<QDialog*>("measureWindow")->close();
    QTRY_VERIFY(night.released());
    QVERIFY(requests == night.api->calls);
    for (size_t i = 0; i < before.size(); ++i) QCOMPARE(night.api->caps[i].value, before[i].value);
    QCOMPARE(night.formMs(), 100.);
    night.openMeter();
    QTRY_VERIFY(at(150));
    auto* record = night.button("recordButton");
    record->click();
    QTRY_VERIFY_WITH_TIMEOUT(!QDir(night.output.path() + "/recordings").entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 10000);
    QTRY_VERIFY(night.reading("meterNow").contains("px"));
    QVERIFY(at(150));
    record->click();
    night.panel->openTab(MeasurePanel::Tab::Area);
    QTRY_VERIFY(night.released());
    night.openMeter();
    QTRY_VERIFY(at(150));
    night.choose(Watch::MoonShadows);
    QTRY_VERIFY(night.released());
    night.openMeter();
    QTRY_VERIFY(at(150));
    night.choose(Watch::Sky);
    QTRY_VERIFY(night.released());
}

void FocusUiTests::telescopeEdge()
{
    Night night(Watch::MoonFlashes);
    night.api->customFrame = [](std::span<uint8_t> bytes, int width, int height, PixelFormat format) {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const double r = std::hypot(x - 160., y - 120.);
                const double d = std::hypot(x - 40., y - 40.);
                const uint8_t level = uint8_t(10 + 70 * (1 + std::erf((85 - r) / 2)) + 65 * std::exp(-d * d / 6));
                const int i = y * width + x;
                if (format == PixelFormat::Mono8) bytes[i] = level;
                else { bytes[2*i] = 0; bytes[2*i+1] = level; }
            }
    };
    night.start();
    night.openMeter();
    QTRY_VERIFY(!night.preview->limbPlaces().empty());
    QCOMPARE(night.reading("meterHeadline"), QString("Measuring the edge"));
    QVERIFY(!night.window->currentPointWidth().known());
    night.panel->openTab(MeasurePanel::Tab::Seeing);
    night.button("measureLimb")->click();
    night.openMeter();
    QTRY_VERIFY_WITH_TIMEOUT(night.window->currentPointWidth().known(), 20000);
    const auto seeing = night.window->currentPointWidth().fwhmPixels;
    QTRY_VERIFY(!night.preview->limbPlaces().empty());
    emit night.preview->pointClicked({40, 40}, 8);
    QTRY_VERIFY(night.preview->starMark());
    QVERIFY(night.preview->limbPlaces().empty());
    QCOMPARE(night.window->currentPointWidth().fwhmPixels, seeing);
    night.button("meterEdge")->click();
    QVERIFY(!night.preview->starMark());
    QTRY_VERIFY(!night.preview->limbPlaces().empty());
    night.button("monitoringButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(night.button("monitoringButton")->text(), QString("Stop monitoring"), 10000);
    QTRY_VERIFY(night.released());
    QCOMPARE(night.reading("meterHeadline"), QString("Not now"));
    night.button("monitoringButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(night.button("monitoringButton")->text(), QString("Start monitoring"), 20000);
}

void FocusUiTests::telescopeResize()
{
    Night night(Watch::MoonFlashes, 100);
    night.start();
    night.openMeter();
    QTRY_VERIFY_WITH_TIMEOUT(night.reading("meterBest").contains("px"), 8000);
    const int starts = night.api->starts;
    night.camera->findChild<QToolButton*>("cameraDrawRoi")->click();
    emit night.preview->regionSelected(QRect(0, 0, 256, 192));
    QTRY_COMPARE(night.api->starts.load(), starts + 1);
    QCOMPARE(night.camera->profile().current.width, 256);
    QVERIFY(!night.reading("meterBest").contains("px"));
    QTRY_VERIFY(night.preview->starMark());
}

void FocusUiTests::slowMeter()
{
    Night night(Watch::MoonFlashes, 100);
    night.start();
    // Hold the only worker until the window is gone. Bound even a failing test.
    auto* pool = QThreadPool::globalInstance();
    const int count = pool->maxThreadCount();
    pool->setMaxThreadCount(1);
    auto gate = std::make_shared<QSemaphore>();
    auto resume = qScopeGuard([&] { gate->release(); pool->setMaxThreadCount(count); });
    pool->start([gate] { gate->tryAcquire(1, 6000); });
    night.openMeter();
    QTRY_VERIFY(night.preview->pointEditing());
    QTest::qWait(400);
    QCOMPARE(night.reading("meterHeadline"), QString("Looking…"));
    QElapsedTimer elapsed;
    elapsed.start();
    night.window->findChild<QDialog*>("measureWindow")->close();
    QVERIFY(night.released());
    night.window.reset();
    QVERIFY(elapsed.elapsed() < 1500);
}

void FocusUiTests::telescopePictures()
{
    const QString folder = qEnvironmentVariable("SELENEWATCH_FOCUS_PICTURES");
    if (folder.isEmpty()) return;
    for (const QString name : {"copernicus.ser", "Mars_222831.avi"})
    {
        const QString path = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/") + name;
        if (!QFileInfo::exists(path)) continue;
        QSettings().clear();
        QTemporaryDir output;
        MainWindow window(nullptr, output.path());
        window.selectRecording(path);
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("frames"), 8000);
        window.findChild<QToolButton*>("workspaceFlashesButton")->click();
        window.findChild<QCheckBox*>("loopCheckBox")->setChecked(true);
        window.findChild<QPushButton*>("startButton")->click();
        window.findChild<QToolButton*>("previewMeasure")->click();
        window.findChild<MeasurePanel*>()->openTab(MeasurePanel::Tab::Telescope);
        auto* now = window.findChild<QLabel*>("meterNow");
        QTRY_VERIFY_WITH_TIMEOUT(now->text().contains("px"), 15000);
        for (int i = 0; i < 6; ++i)
        {
            QTest::qWait(4500);
            qInfo() << name << now->text() << window.findChild<QLabel*>("meterBest")->text();
        }
        QCOMPARE(window.findChild<QLabel*>("meterHeadline")->text(), QString("Measuring the edge"));
        QVERIFY(window.findChild<QDialog*>("measureWindow")->grab().save(QDir(folder).filePath(name + ".png")));
        window.findChild<QPushButton*>("stopButton")->click();
    }
}

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Focus-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) application.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    FocusUiTests tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings().clear();
    return result;
}

#include "focus_ui_tests.moc"
