#include "recording/output_paths.h"
#include "settings/detection_profiles.h"
#include "settings/site_settings.h"
#include "settings/watch_settings.h"
#include "detection/target_defaults.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>
#include <QtTest/QtTest>

// Design-1: each watch's saved settings, kept by settings/watch_settings. Every
// test runs twice: in the per-user registry the program uses by default, where
// values keep their types, and in the portable SeleneWatch.ini, where they come
// back as text.
class WatchSettingsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void eachWatchKeepsItsOwnSettings_data() { formats(); }
    void eachWatchKeepsItsOwnSettings();
    void theKeysEarlierVersionsWroteAreRead_data() { formats(); }
    void theFlashesSolverStaysLocalUnlessChosen_data() { formats(); }
    void theFlashesSolverStaysLocalUnlessChosen();
    void theKeysEarlierVersionsWroteAreRead();
    void namedProfilesSaveTheSameFields_data() { formats(); }
    void namedProfilesSaveTheSameFields();
    void invalidValuesReadAsTheWatchsDefaults_data() { formats(); }
    void invalidValuesReadAsTheWatchsDefaults();
    void siteClockOutputAndLimbBoxRoundTrip_data() { formats(); }
    void siteClockOutputAndLimbBoxRoundTrip();

private:
    static void formats();
    QTemporaryDir ini_;
};

namespace {

constexpr Watch kWatches[] = {Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky, Watch::SkySlow};

// A valid detection setting that differs for each watch, each with its own
// mask (Feature-72: the Moon's watches keep one too).
DetectionSettings distinctDetection(Watch watch, double sigma)
{
    DetectionSettings settings = defaultDetectionSettings(watch);
    settings.sigma = sigma;
    settings.enhancedShadows = watch == Watch::MoonShadows;
    if (watch == Watch::MoonFlashes)
    {
        settings.enhancedFlashes = true;
        settings.minFlashScore = 17.75;
    }
    settings.minPixels = static_cast<int>(sigma);
    settings.referenceTimeConstantSeconds = sigma / 2;
    settings.mask = DetectionMask::fromText(std::to_string(static_cast<int>(sigma)) + ",10,40,30");
    if (watchTarget(watch) == Target::Sky)
    {
        settings.compensateStarDrift = watch == Watch::Sky;
        settings.releaseSeconds = sigma * 3;
    }
    else
    {
        settings.stabilizeDetection = true;
    }
    return settings;
}

} // namespace

void WatchSettingsTest::formats()
{
    QTest::addColumn<bool>("ini");
    QTest::newRow("registry") << false;
    QTest::newRow("ini") << true;
}

void WatchSettingsTest::init()
{
    QFETCH(bool, ini);
    QSettings::setDefaultFormat(ini ? QSettings::IniFormat : QSettings::NativeFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, ini_.path());
    QSettings().clear();
}

void WatchSettingsTest::cleanup()
{
    QSettings saved;
    saved.clear();
    saved.sync();
}

void WatchSettingsTest::eachWatchKeepsItsOwnSettings()
{
    double sigma = 7;
    for (const Watch watch : kWatches)
    {
        saveDetectionSettings(watch, distinctDetection(watch, sigma));
        sigma += 1;
    }
    CaptureSettings moon = defaultCaptureSettings(Watch::MoonFlashes);
    moon.historySeconds = 7;
    saveCaptureSettings(Watch::MoonShadows, moon);
    CaptureSettings sky = defaultCaptureSettings(Watch::Sky);
    sky.historySeconds = 4;
    saveCaptureSettings(Watch::Sky, sky);
    CaptureSettings slow = defaultCaptureSettings(Watch::SkySlow);
    slow.historySeconds = 30;
    slow.diskReserveBytes = uint64_t{3} * 1024 * 1024 * 1024;
    saveCaptureSettings(Watch::SkySlow, slow);
    SkyExtras fast;
    fast.follow = true;
    fast.maxExposureMs = 40;
    saveSkyExtras(Watch::Sky, fast);
    SkyExtras slowFollow;
    slowFollow.maxGain = 300;
    saveSkyExtras(Watch::SkySlow, slowFollow);
    saveLongestExposureMs(Watch::Sky, 33);
    saveLongestExposureMs(Watch::SkySlow, 1500);
    saveLongestExposureMs(Watch::MoonFlashes, 99);
    saveWatchTimelapse({true, 60});
    // Feature-112: the faint search is on until it is turned off.
    QVERIFY(savedFaintSearch());
    saveFaintSearch(false);
    saveWatch(Watch::SkySlow);

    sigma = 7;
    for (const Watch watch : kWatches)
    {
        const DetectionSettings read = savedDetectionSettings(watch);
        QCOMPARE(detectionFields(read, watch), detectionFields(distinctDetection(watch, sigma), watch));
        QCOMPARE(read.mask.text(), distinctDetection(watch, sigma).mask.text());
        sigma += 1;
    }
    // Both Moon watches share the Moon's capture settings; each sky watch has its own.
    QVERIFY(sameCaptureSettings(Watch::MoonFlashes, Watch::MoonShadows));
    QVERIFY(!sameCaptureSettings(Watch::Sky, Watch::SkySlow));
    QCOMPARE(savedCaptureSettings(Watch::MoonFlashes).historySeconds, 7.0);
    QCOMPARE(savedCaptureSettings(Watch::Sky).historySeconds, 4.0);
    QCOMPARE(savedCaptureSettings(Watch::SkySlow).historySeconds, 30.0);
    QCOMPARE(savedCaptureSettings(Watch::SkySlow).diskReserveBytes, slow.diskReserveBytes);
    QCOMPARE(savedSkyExtras(Watch::Sky), fast);
    QCOMPARE(savedSkyExtras(Watch::SkySlow).maxGain, 300.0);
    QCOMPARE(savedSkyExtras(Watch::MoonFlashes), fast); // The Moon has no follower of its own.
    QCOMPARE(savedLongestExposureMs(Watch::Sky), 33.0);
    QCOMPARE(savedLongestExposureMs(Watch::SkySlow), 1500.0);
    QCOMPARE(savedLongestExposureMs(Watch::MoonFlashes), defaultLongestExposureMs(Watch::MoonFlashes));
    QCOMPARE(savedWatchTimelapse(), (WatchTimelapse{true, 60}));
    QVERIFY(!savedFaintSearch());
    QCOMPARE(savedWatch(), Watch::SkySlow);
    saveWatch(Watch::MoonShadows);
    QCOMPARE(savedWatch(), Watch::MoonShadows);
}

// Feature-146: nothing but a saved choice sends a picture to SkySolver, and the Lunar Atlas keeps its own.
void WatchSettingsTest::theFlashesSolverStaysLocalUnlessChosen()
{
    using enum LunarAtlasSolverMode;
    const QString key = "flashes/lunarSolverMode", atlas = "lunarAtlas/solverMode";
    QSettings().setValue(atlas, static_cast<int>(SkySolverOnline));
    QCOMPARE(savedFlashesSolver(), LocalOffline);
    for (const auto mode : {LocalWithSkySolverFallback, SkySolverOnline, LocalOffline})
    {
        saveFlashesSolver(mode);
        QCOMPARE(QSettings().value(key).toInt(), static_cast<int>(mode)); // The key and the numbers of earlier versions.
        QCOMPARE(savedFlashesSolver(), mode);
    }
    QCOMPARE(QSettings().value(atlas).toInt(), static_cast<int>(SkySolverOnline));
    for (const QVariant& wrong : {QVariant(3), QVariant(-1), QVariant("online")})
    {
        QSettings().setValue(key, wrong);
        QCOMPARE(savedFlashesSolver(), LocalOffline);
    }
}

// The keys an observer's settings already hold, written by earlier versions,
// read unchanged. The slow sky's longest exposure is under skySlow/ (Design-1).
void WatchSettingsTest::theKeysEarlierVersionsWroteAreRead()
{
    {
        QSettings saved;
        saved.setValue("detection/sigma", 7.5);
        saved.setValue("moonShadows/detection/sigma", 8.5);
        saved.setValue("sky/detection/sigma", 9.5);
        saved.setValue("sky/detection/mask", "1,2,30,40");
        saved.setValue("skySlow/detection/sigma", 10.5);
        saved.setValue("capture/history", 6.0);
        saved.setValue("sky/capture/history", 2.0);
        saved.setValue("skySlow/capture/history", 25.0);
        saved.setValue("capture/memoryMiB", 1024);
        saved.setValue("capture/diskReserveGiB", 5);
        saved.setValue("sky/follow/enabled", true);
        saved.setValue("sky/follow/maxExposureMs", 2000.0);
        saved.setValue("skySlow/follow/maxGain", 250.0);
        saved.setValue("skySlow/timelapse/enabled", true);
        saved.setValue("skySlow/timelapse/intervalSeconds", 45);
        saved.setValue("sky/autotune/longestExposureMs", 30.0);
        saved.setValue("skySlow/autotune/longestExposureMs", 1800.0);
        saved.setValue("target", 1);
        saved.setValue("sky/watch", "fast");
    }
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).sigma, 7.5);
    QCOMPARE(savedDetectionSettings(Watch::MoonShadows).sigma, 8.5);
    QCOMPARE(savedDetectionSettings(Watch::Sky).sigma, 9.5);
    QCOMPARE(savedDetectionSettings(Watch::Sky).mask.text(), DetectionMask::fromText("1,2,30,40").text());
    QCOMPARE(savedDetectionSettings(Watch::SkySlow).sigma, 10.5);
    QCOMPARE(savedCaptureSettings(Watch::MoonShadows).historySeconds, 6.0);
    QCOMPARE(savedCaptureSettings(Watch::MoonFlashes).memoryBytes, size_t{1024} * 1024 * 1024);
    QCOMPARE(savedCaptureSettings(Watch::MoonFlashes).diskReserveBytes, uint64_t{5} * 1024 * 1024 * 1024);
    QCOMPARE(savedCaptureSettings(Watch::Sky).historySeconds, 2.0);
    QCOMPARE(savedCaptureSettings(Watch::SkySlow).historySeconds, 25.0);
    QVERIFY(savedSkyExtras(Watch::Sky).follow);
    QCOMPARE(savedSkyExtras(Watch::Sky).maxExposureMs, 2000.0);
    QCOMPARE(savedSkyExtras(Watch::SkySlow).maxGain, 250.0);
    QCOMPARE(savedSkyExtras(Watch::SkySlow).maxExposureMs, defaultLongestExposureMs(Watch::SkySlow));
    QCOMPARE(savedWatchTimelapse(), (WatchTimelapse{true, 45}));
    QCOMPARE(savedLongestExposureMs(Watch::Sky), 30.0);
    QCOMPARE(savedLongestExposureMs(Watch::SkySlow), 1800.0);
    QCOMPARE(savedWatch(), Watch::Sky);
    QSettings().setValue("sky/watch", "slow");
    QCOMPARE(savedWatch(), Watch::SkySlow);
    QSettings().setValue("target", 0);
    QSettings().setValue("moon/watch", "shadows");
    QCOMPARE(savedWatch(), Watch::MoonShadows);

    // Feature-49: shadows settings saved before one frame became the default
    // hold the old default (off) and start with one frame; one saved since
    // keeps the observer's choice, on or off. The flashes' value is untouched.
    QSettings().setValue("moonShadows/detection/oneFrame", false);
    QSettings().setValue("detection/oneFrame", false);
    QVERIFY(savedDetectionSettings(Watch::MoonShadows).oneFrame);
    QVERIFY(!savedDetectionSettings(Watch::MoonFlashes).oneFrame);
    DetectionSettings unticked = savedDetectionSettings(Watch::MoonShadows);
    unticked.oneFrame = false;
    saveDetectionSettings(Watch::MoonShadows, unticked);
    QVERIFY(!savedDetectionSettings(Watch::MoonShadows).oneFrame);
    QVERIFY(defaultDetectionSettings(Watch::MoonShadows).oneFrame);

    // Feature-79: Flashes start with an 8 px glare margin, but settings saved
    // before the margin existed keep none; one saved since keeps its value.
    QCOMPARE(defaultDetectionSettings(Watch::MoonFlashes).ignoreMarginPixels, 8);
    QCOMPARE(defaultDetectionSettings(Watch::Sky).ignoreMarginPixels, 0);
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).ignoreMarginPixels, 0);
    DetectionSettings flashes = savedDetectionSettings(Watch::MoonFlashes);
    flashes.ignoreMarginPixels = 12;
    saveDetectionSettings(Watch::MoonFlashes, flashes);
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).ignoreMarginPixels, 12);
    QSettings().remove("detection");
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).ignoreMarginPixels, 8);

    // Feature-85: a new Shadows setup leaves lunar artifacts out. Settings saved
    // before the choice existed, or with "keep", stay as they were.
    QVERIFY(defaultDetectionSettings(Watch::MoonShadows).filterLunarArtifacts);
    QSettings().remove("moonShadows/detection/filterLunarArtifacts");
    QVERIFY(!savedDetectionSettings(Watch::MoonShadows).filterLunarArtifacts);
    DetectionSettings shadows = savedDetectionSettings(Watch::MoonShadows);
    saveDetectionSettings(Watch::MoonShadows, shadows);
    QVERIFY(!savedDetectionSettings(Watch::MoonShadows).filterLunarArtifacts);
    QSettings().remove("moonShadows/detection");
    QVERIFY(savedDetectionSettings(Watch::MoonShadows).filterLunarArtifacts);
}

// A named profile stores the same fields as the watch's settings, and reads back as it was saved.
void WatchSettingsTest::namedProfilesSaveTheSameFields()
{
    for (const Watch watch : kWatches)
    {
        SavedDetectionProfile profile;
        profile.name = "Night one";
        profile.watch = watch;
        profile.settings = distinctDetection(watch, 9);
        profile.hasMask = true;
        profile.mask = profile.settings.mask;
        saveNamedDetectionProfile(profile);

        const auto profiles = loadSavedDetectionProfiles(watch);
        QCOMPARE(profiles.size(), size_t{1});
        QCOMPARE(detectionFields(profiles.front().settings, watch), detectionFields(profile.settings, watch));
        QCOMPARE(profiles.front().mask.text(), profile.mask.text());

        QSettings saved;
        const QJsonObject stored = QJsonDocument::fromJson(
            saved.value(detectionProfilesGroup(watch) + "/Night_one/json").toByteArray()).object();
        QCOMPARE(stored["settings"].toObject().keys(), detectionFields(profile.settings, watch).keys());
        removeNamedDetectionProfile(watch, profile.name);
        QVERIFY(loadSavedDetectionProfiles(watch).empty());
    }
    // The profiles saved before the Moon had two watches are the flashes'.
    QCOMPARE(detectionProfilesGroup(Watch::MoonFlashes), QString("detection/profiles/moon"));
}

void WatchSettingsTest::invalidValuesReadAsTheWatchsDefaults()
{
    QSettings().setValue("skySlow/detection/sigma", -3.0);
    QSettings().setValue("sky/capture/history", -1.0);
    QSettings().setValue("skySlow/timelapse/intervalSeconds", 99999);
    QCOMPARE(detectionFields(savedDetectionSettings(Watch::SkySlow), Watch::SkySlow),
        detectionFields(defaultDetectionSettings(Watch::SkySlow), Watch::SkySlow));
    QCOMPARE(savedCaptureSettings(Watch::Sky).historySeconds, defaultCaptureSettings(Watch::Sky).historySeconds);
    QCOMPARE(savedWatchTimelapse().intervalSeconds, 3600);
    // Darkening is the shadows' alone, whatever was saved.
    QSettings().setValue("detection/darkening", true);
    QVERIFY(!savedDetectionSettings(Watch::MoonFlashes).darkening);
    QVERIFY(savedDetectionSettings(Watch::MoonShadows).darkening);
    // Feature-116: stabilization starts on for flashes and off for shadows; an earlier
    // choice stays. Feature-50: it is always off on fixed-camera Sky watches.
    QVERIFY(defaultDetectionSettings(Watch::MoonFlashes).stabilizeDetection);
    QVERIFY(savedDetectionSettings(Watch::MoonFlashes).stabilizeDetection);
    QSettings().setValue("detection/stabilizeDetection", false);
    QVERIFY(!savedDetectionSettings(Watch::MoonFlashes).stabilizeDetection);
    QVERIFY(!defaultDetectionSettings(Watch::MoonShadows).stabilizeDetection);
    QSettings().setValue("sky/detection/stabilizeDetection", true);
    QSettings().setValue("skySlow/detection/stabilizeDetection", true);
    QVERIFY(!savedDetectionSettings(Watch::Sky).stabilizeDetection);
    QVERIFY(!savedDetectionSettings(Watch::SkySlow).stabilizeDetection);
}

void WatchSettingsTest::siteClockOutputAndLimbBoxRoundTrip()
{
    // Active site with full position round-trips and maps site label to site/name.
    ObservingSite active;
    active.observer = "Observer One";
    active.site = "Mount Parnon";
    active.latitudeDeg = 37.28;
    active.longitudeDeg = 22.62;
    active.heightM = 1420.0;
    active.telescope = "C11";
    active.apertureMm = 279.0;
    active.focalLengthMm = 2800.0;
    active.pixelSizeUm = 2.9;
    saveObservingSite(active);
    QCOMPARE(QSettings().value("site/name").toString(), QString("Mount Parnon"));
    const ObservingSite readActive = savedObservingSite();
    QCOMPARE(readActive, active);

    // Clearing coordinates removes site/latitude, site/longitude, and site/height.
    ObservingSite noCoords = active;
    noCoords.latitudeDeg.reset();
    noCoords.longitudeDeg.reset();
    noCoords.heightM.reset();
    saveObservingSite(noCoords);
    QVERIFY(!QSettings().contains("site/latitude"));
    QVERIFY(!QSettings().contains("site/longitude"));
    QVERIFY(!QSettings().contains("site/height"));
    const ObservingSite readNoCoords = savedObservingSite();
    QVERIFY(!readNoCoords.hasPosition());
    QCOMPARE(readNoCoords.focalLengthMm, 2800.0);
    QCOMPARE(readNoCoords.pixelSizeUm, 2.9);

    // Named site presets share the same field schema while mapping preset label to
    // "name" and site label to "site", including missing coordinates.
    saveSitePreset({QStringLiteral("Home Roof"), active});
    saveSitePreset({QStringLiteral("Dark Travel"), noCoords});
    const auto presets = loadSitePresets();
    QCOMPARE(presets.size(), size_t{2});
    QCOMPARE(presets[0].name, QStringLiteral("Dark Travel"));
    QVERIFY(!presets[0].site.hasPosition());
    QCOMPARE(presets[0].site.site, std::string("Mount Parnon"));
    QCOMPARE(presets[1].name, QStringLiteral("Home Roof"));
    QCOMPARE(presets[1].site, active);
    QCOMPARE(QSettings().value("site/presets/Home_Roof/name").toString(), QString("Home Roof"));
    QCOMPARE(QSettings().value("site/presets/Home_Roof/site").toString(), QString("Mount Parnon"));
    removeSitePreset(QStringLiteral("Home Roof"));
    QCOMPARE(loadSitePresets().size(), size_t{1});

    // NTP clock check defaults and round-trip.
    const ClockCheckSettings defaultClock = savedClockCheckSettings();
    QVERIFY(!defaultClock.ntpEnabled);
    QCOMPARE(defaultClock.ntpServer, QStringLiteral("pool.ntp.org"));
    saveClockCheckSettings({true, QStringLiteral("time.nist.gov")});
    QCOMPARE(savedClockCheckSettings(), (ClockCheckSettings{true, QStringLiteral("time.nist.gov")}));
    QCOMPARE(QSettings().value("time/ntp").toBool(), true);
    QCOMPARE(QSettings().value("time/ntpServer").toString(), QString("time.nist.gov"));

    // Output folder & legacy notice keys preserve exact QSettings key names.
    QVERIFY(savedOutputFolder().isEmpty());
    saveOutputFolder(QStringLiteral("D:/AstroOutput"));
    QCOMPARE(savedOutputFolder(), QStringLiteral("D:/AstroOutput"));
    QCOMPARE(QSettings().value("settingsVersion").toInt(), kCurrentSettingsVersion);
    QVERIFY(!legacyOutputNoticeShown());
    markLegacyOutputNoticeShown();
    QVERIFY(legacyOutputNoticeShown());
    QSettings().setValue("output/legacyRecordingFolder", "C:/OldRecs");
    QCOMPARE(savedLegacyRecordingFolder(), QStringLiteral("C:/OldRecs"));

    // Limb box round-trip and removal.
    QVERIFY(!savedLimbBox().has_value());
    saveLimbBox(QRect(12, 34, 56, 78));
    QCOMPARE(savedLimbBox(), std::optional<QRect>(QRect(12, 34, 56, 78)));
    saveLimbBox(std::nullopt);
    QVERIFY(!savedLimbBox().has_value());
    QVERIFY(!QSettings().contains("autotune/limbBox"));
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("WatchSettings-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    WatchSettingsTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "watch_settings_tests.moc"
