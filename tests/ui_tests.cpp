#include "watch_folders.h"
#include "ui/detection_panel.h"
#include "ui/batch_scan_dialog.h"
#include "ui/capture_storage_dialog.h"
#include "ui/display_panel.h"
#include "ui/widgets/clip_timeline.h"
#include "ui/widgets/timelapse_stack_strip.h"
#include "ui/cameras/camera_panel.h"
#include "ui/measure_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/widgets/control_help.h"
#include "ui/widgets/elided_label.h"
#include "ui/widgets/workspace_mode.h"
#include "ui/guiding_panel.h"
#include "mounts/simulated_mount.h"
#include "ui/session_end_dialog.h"
#include "fake_zwo_api.h"
#include "fake_qhy_api.h"
#include "fake_playerone_api.h"
#include "fake_touptek_api.h"
#include "ui/cameras/qhy_camera_panel.h"
#include "ui/cameras/playerone_camera_panel.h"
#include "ui/cameras/touptek_camera_panel.h"
#include "ui/cameras/camera_support_dialog.h"
#include "ui/cameras/runtime_chooser.h"
#include "ui/mainwindow.h"
#include "ui/acknowledgements_dialog.h"
#include "settings/gaia_account.h"
#include "ui/gaia_account_dialog.h"
#include "ui/manual_dialog.h"
#include "ui/preview_widget.h"
#include "ui/remote_status_dialog.h"
#include "ui/site_dialog.h"
#include "settings/site_settings.h"
#include "ui/startup_tips.h"
#include "ui/tips_dialog.h"
#include "detection/target_defaults.h"
#include "ui/release_checker.h"
#include "recording/output_paths.h"
#include "display/lunar_atlas.h"
#include "recording/ser_reader.h"
#include "recording/ser_writer.h"
#include "settings/watch_settings.h"
#include "sources/synthetic_scene.h"

#include "drawn_planet.h"
#include "ui/planet_exposure_dialog.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtGui/QAction>
#include <QtGui/QDesktopServices>
#include <QtGui/QFontDatabase>
#include <QtGui/QHelpEvent>
#include <QtGui/QImageReader>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLayout>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QDateTimeEdit>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTimeEdit>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QWhatsThis>
#include <QtWidgets/QStyleFactory>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include <random>

namespace {
QString text(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll());
}
// Chooses a Source entry by its key ("synthetic", "recording", "zwo", ...).
void chooseSource(MainWindow& window, const QString& key)
{
    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    const int index = source->findData(key);
    QVERIFY2(index > 0, qPrintable(key));
    source->setCurrentIndex(index);
}
// Feature-31: chooses what is watched, by its value in the Watching list.
void chooseWatch(QWidget& root, Watch watch)
{
    auto* choice = root.findChild<QComboBox*>("targetChoice");
    choice->setCurrentIndex(choice->findData(static_cast<int>(watch)));
}
// Answers the next modal message box with this object name: its accept-role
// button, or Cancel. Retries until the box is up (it opens inside exec()).
void answerMessageBox(const QString& objectName, bool accept, int attempts = 200)
{
    QTimer::singleShot(10, [objectName, accept, attempts] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box || box->objectName() != objectName)
        {
            if (attempts > 0) answerMessageBox(objectName, accept, attempts - 1);
            return;
        }
        const auto role = accept ? QMessageBox::AcceptRole : QMessageBox::RejectRole;
        for (QAbstractButton* button : box->buttons())
        {
            if (box->buttonRole(button) == role)
            {
                button->click();
                return;
            }
        }
    });
}
// Most window tests run on the synthetic source, which the testing tools offer.
void useSynthetic(MainWindow& window)
{
    window.setTestingTools(true);
    chooseSource(window, "synthetic");
}
}

#include "recording/output_paths.h"
#include "ui/resharpen_dialog.h"
#include "ui/collab_dialog.h"
#include "ui/histogram_plot.h"
#include "ui/widgets/stack_quality_plot.h"
#include "ui/clip_viewer_dialog.h"
#include "ui/widgets/clip_timeline.h"
#include "timelapse/timelapse_session.h"
#include "timelapse/timelapse_settings.h"
#include "ui/timelapse_panel.h"

class ReleaseUrlReceiver : public QObject
{
    Q_OBJECT
public:
    QUrl opened;
public slots:
    void open(const QUrl& url) { opened = url; }
};

// Drives the offscreen window to check controls, saved preferences and capture workflows.
class UiTest : public QObject
{
    Q_OBJECT
private slots:
    void init() { QSettings saved; saved.clear(); saved.sync(); }
    void controlsPreserveValidSizeLimits();
    void detectionPanelExplainsPatchRejections();
    void detectionControlsDoNotCoverEachOther();
    void watchTogetherWarnsThatItIsExperimental();
    void theFineBarMovesKInSmallSteps();
    void theMeasuredNoiseOffersKAndTheMinimumPatch();
    void theNoiseLevelIsMeasuredInPreview();
    void readoutsKeepTheControlsBelowInPlace();
    void eachTargetKeepsItsOwnSettings();
    void watchesCanChangeInPreviewAndTransitControlsFollowTheMoon();
    void diskReserveStartsAtTenGiBAndIsRemembered();
    void theSlowSkyKeepsATimelapseWhileMonitoring();
    void theSearchForFaintMeteorsIsABoxOfTheFastSkyWatch();
    void theFaintSearchWritesItsListWhileMonitoring();
    void everyControlFitsOnASmallLaptopScreen();
    void darkeningIsForTheMoonOnly();
    void batchScansOnlyTheSelectedRecordings();
    void batchRerunsCandidatesWithReusedKAndFreshFolder();
    void shadowsUseTheLimitsAtTheTop();
    void everyControlHasHelp();
    void determineLunarCoordsButtonVisibilityAndInitialState();
    void aFailedStartClearsTheLunarCoordinates();
    void aLunarSolveDoesNotStopTheWindow();
    void escapeCancelsAnAviExport();
    void thePhoneStatusPageIsOffUntilAsked();
    void numberBoxesFitTheirWidestValue();
    void cameraSlidersSetTheBoxAndReachTheCameraOnce();
    void measureKeepsAnIndependentPolygon();
    void measureOnARealCrescentShowsTheEarthshineHistogram();
    void measureSharpnessStartsOffAndChecksOptics();
    void theLimbIsMeasuredOnLiveFrames();
    void theLimbWidthIsAlsoShownInArcseconds();
    void theEarthlitLimbIsMeasuredWhenTheBrightOneFails();
    void liveCameraPreservesMeasureAndLimbBoxValidation();
    void aDragDrawsOnlyWhatWasChosen();
    void sitePresetsSaveLoadAndDelete();
    void siteAndRecordingControls();
    void exposureFollower();
    void aSessionEndsByItselfAndStopsTheMountsTracking();
    void theDiskReserveEndsMonitoring();
    void lostGuidingEndsTheSession();
    void theEndsDialogShowsWhenEachConditionIsMet();
    void theReleaseIsShown();
    void theGaiaAccountIsKept();
    void aNewReleaseAppearsAtTheTopRight();
    void aMaskShapeIsDrawnOnThePreview();
    void statusMessagesHaveTheirOwnLine();
    void captureLabelChangesWithoutWaitingForANewExposure()
    {
        DetectionPanel panel;
        DetectionView view; view.summary.ready=true; view.summary.passed=true; view.summary.firing=true;
        panel.setView(view);
        auto* state=panel.findChild<QLabel*>("detectionState");
        QVERIFY(state->text().contains("Would trigger — event clips off"));
        panel.setMonitoring(true); QVERIFY(state->text().contains("Candidate — event clips on"));
        panel.setMonitoring(false); QVERIFY(state->text().contains("Would trigger — event clips off"));
    }
    void onePixelBeyondKIsShownButIsNoCandidate();
    void theBadgeNamesEventClipsAndTheRecording();
    void reportOffersAndTheAgentLineDoNotWidenTheWindow();
    void aTestFlashDoesNotExcludeItsOwnPixel();
    void previewShowsWouldTriggerWithoutSaving();
    void dragLocksOnAFeatureAndClickStillSelects();
    void livePanelInjectionEvidenceAndSavedSettings();
    void stretchARecordingWhileCapturingThenRestoreSettings();
    void saveARecordingManuallyThroughTheWindow();
    void cameraReadbacksRestartAndDisconnectKeepSeparateEvidence();
    void qhyRuntimeOverridePersistsAndRecovers();
    void qhyReadbacksBayerEvidenceAndUnknownDrops();
    void playerOneAndToupTekInTheWindow();
    void cameraSupportShowsEachFamily();
    void testingToolsAndConnectAtStartup();
    void outputFolderSafetyAndMigration();
    void timelapsePanelAndResharpenWorkflow();
    void rawSerNeedsConfirmationAndIsNotRemembered();
    void burstTilesAreForTheMoonAndCanRunWithTheTransitWatch();
    void aSecondExposureIsForAPlanetAndALiveCamera();
    void stacksAreRebuiltFromRawSerInTheWindow();
    void bothExposuresAreCombinedInTheWindow();
    void theHelperFindsTheTwoExposures();
    void theHelperGivesTheExposureBack();
    void closingDuringTimelapseWaitsForTheCaptureLog();
    void closingDuringALongBurst();
    void userManualAndStartupTipsWorkflow();
    void recreateFolderWhilePreviewRunningAndWheelGuard();
    void detectionProfilesSaveLoadAndOptionalMask();
    void previewZoomControlsSyncWithWidget();
    void cameraRoiDrawingPresetsAndAutoRounding();
    void guiLayoutThemesFocusViewAndPersistence();
    void menuSeparatorsRemainVisibleAcrossThemes();
    void moonAndSkyEndToEndInjectionsRecordOnDisk();
    void stabilizeDetectionCheckboxIsForMoonOnlyAndShowsStatus();
    void lunarAtlasUsesCameraFramingAndGuidingDock();
    void observationWorkspacesSyncWatchDocksAndPrimaryAction();
    void detectorLearningPeriodSuppressesFeedbackAndKeepsControlsEditable();
    void guidingInstrumentHeaderBullseyePlotAndAdvancedSection();
    void cameraToolToggleResetLayoutAndRecordingPreviewFirst();
    void recordingContinuousLoopControlsAndPlayback();
    void pendingPlaybackStartIsCancelledBySourceSelection();
    void recordingLocksTheLiveCamera();
    void closingMainWindowClosesModelessDialogsAndFloatingDocks();
    void toolTipsWrapMultiLineAcrossAppAndPreview();
    void workspaceModesHaveDistinctVisualsAndHeaders();
    void histogramKeepsCompactDefaultAndPerModeResizedHeight();
    void excludedMaskAvailabilityNoiseLegendAndLockControls();
    void resharpenWaveletsAsinhAndDualRegionControls();
    void resharpenDialogSharesFitsBoundsRamAndProbesOffGuiThread();
    void resharpenAutoReferenceAtApply_data();
    void resharpenAutoReferenceAtApply();
    void resharpenCancelWhileChoosingReference();
    void resharpenQualityGraphAlignmentPointsAndHistogram();
    void resharpenAlignmentPointsAndZones();
    void clipViewerPlaysStretchesCropsAndExportsGif();
    void clipTimelineTrianglePrefersCurrentOverCoincidentHandles();
    void clipPlaybackPacerTracksRecordedRateAndWarnsWhenSlow();
    void clipViewerPlaybackKeepsRecordedFpsAndShowsSlowWarning();
};

// No source at start; View → Testing tools offers the synthetic source and the
// test flash, recorded on session_start; Connect at startup chooses a camera
// family when the window opens.
void UiTest::testingToolsAndConnectAtStartup()
{
    QTemporaryDir dir;
    auto zwo = std::make_shared<FakeZwoApi>();
    {
        MainWindow window(nullptr, dir.path(), zwo);
        window.show();
        auto* source = window.findChild<QComboBox*>("sourceComboBox");
        auto* start = window.findChild<QPushButton*>("startButton");
        auto* stop = window.findChild<QPushButton*>("stopButton");
        auto* connect = window.findChild<QCheckBox*>("connectAtStartup");
        auto* tools = window.findChild<QAction*>("testingToolsAction");
        // Nothing chosen, no testing tools, no camera opened.
        QVERIFY(source->currentData().toString().isEmpty());
        QCOMPARE(source->findData("synthetic"), -1);
        QVERIFY(source->findData("recording") > 0);
        QVERIFY(!start->isEnabled());
        QVERIFY(!tools->isChecked());
        QVERIFY(window.findChild<QGroupBox*>("blipGroupBox")->isHidden());
        QVERIFY(window.findChild<QPushButton*>("injectFlashButton")->isHidden());
        QVERIFY(window.findChild<QLabel*>("testingToolsBadge")->isHidden());
        QVERIFY(!connect->isEnabled());
        QCOMPARE(zwo->opened.load(), 0);

        // Testing tools on: the synthetic source and the test flash, remembered and recorded.
        tools->trigger();
        QVERIFY(QSettings().value("testing/tools").toBool());
        QVERIFY(!window.findChild<QGroupBox*>("blipGroupBox")->isHidden());
        QVERIFY(!window.findChild<QLabel*>("testingToolsBadge")->isHidden());
        chooseSource(window, "synthetic");
        QVERIFY(start->isEnabled());
        QVERIFY(!connect->isEnabled()); // only camera families connect at startup
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("monitoringButton")->isEnabled(), 3000);
        QVERIFY(!tools->isEnabled());
        window.setTestingTools(false); // refused while running
        QVERIFY(tools->isChecked());
        window.findChild<QPushButton*>("monitoringButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(text(latestWatch(eventsFolder(dir.path(), Target::Moon)) + "/candidates.txt").contains(" testing_tools=\"on\" "), 3000);
        stop->click();
        QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 3000);
        // Off again: the synthetic source goes, and nothing is chosen.
        QTRY_VERIFY_WITH_TIMEOUT(tools->isEnabled(), 5000);
        tools->trigger();
        QVERIFY(source->currentData().toString().isEmpty());
        QCOMPARE(source->findData("synthetic"), -1);
        QVERIFY(!start->isEnabled());

        // Connect at startup, for the chosen camera family.
        chooseSource(window, "zwo");
        QVERIFY(connect->isEnabled() && !connect->isChecked());
        connect->setChecked(true);
        QCOMPARE(QSettings().value("startup/camera").toString(), QString("zwo"));
    }
    {
        // The next start chooses the camera family and finds its camera, ready for Start.
        MainWindow window(nullptr, dir.path(), zwo);
        auto* source = window.findChild<QComboBox*>("sourceComboBox");
        QCOMPARE(source->currentData().toString(), QString("zwo"));
        QVERIFY(window.findChild<CameraPanel*>()->hasCamera());
        QVERIFY(window.findChild<QPushButton*>("startButton")->isEnabled());
        auto* connect = window.findChild<QCheckBox*>("connectAtStartup");
        QVERIFY(connect->isChecked());
        connect->setChecked(false);
        QVERIFY(!QSettings().contains("startup/camera"));
        chooseSource(window, "recording");
        QVERIFY(!connect->isEnabled());
    }
    MainWindow window(nullptr, dir.path(), zwo);
    QVERIFY(window.findChild<QComboBox*>("sourceComboBox")->currentData().toString().isEmpty());
}

// Settings → Camera support: each family's state, SDK library, version and
// cameras, without opening a camera; a family missing from the build; the
// DLL choice; and nothing checked while a stream runs.
void UiTest::cameraSupportShowsEachFamily()
{
    auto zwo = std::make_shared<FakeZwoApi>();
    auto qhy = std::make_shared<FakeQhyApi>();
    qhy->failOperation = "devices";
    auto playerOne = std::make_shared<FakePlayerOneApi>();
    playerOne->connected = false;
    CameraPanel zwoPanel(zwo);
    QhyCameraPanel qhyPanel(qhy, nullptr);
    PlayerOneCameraPanel playerOnePanel(playerOne, nullptr);
    {
        CameraSupportDialog dialog({&zwoPanel, &qhyPanel, &playerOnePanel}, false);
        auto* table = dialog.findChild<QTableWidget*>("cameraSupportTable");
        auto* details = dialog.findChild<QLabel*>("cameraSupportDetails");
        QCOMPARE(table->rowCount(), 4);
        QCOMPARE(table->item(0, 1)->text(), QString("Not checked"));
        dialog.checkAll();
        // ZWO: ready, with its camera and SDK version; nothing opened.
        QCOMPARE(table->item(0, 1)->text(), QString("Ready"));
        QCOMPARE(table->item(0, 3)->text(), QString("TEST SDK 1"));
        QCOMPARE(table->item(0, 4)->text(), QString("TEST ASI120 Mono"));
        QCOMPARE(zwo->opened.load(), 0);
        // QHY: the SDK's failure, with what to install.
        QCOMPARE(table->item(1, 1)->text(), QString("SDK library not found"));
        table->selectRow(1);
        QVERIFY2(details->text().contains("TEST QHY devices failed"), qPrintable(details->text()));
        QVERIFY(details->text().contains("All-In-One"));
        // Player One: ready, no camera; a chosen DLL is used and shown at once, and can be forgotten.
        QCOMPARE(table->item(2, 1)->text(), QString("Ready; no camera connected"));
        QCOMPARE(table->item(2, 4)->text(), QString("none"));
        table->selectRow(2);
        auto* automatic = dialog.findChild<QPushButton*>("automaticCameraRuntime");
        QVERIFY(dialog.findChild<QPushButton*>("chooseCameraRuntime")->isEnabled());
        QVERIFY(!automatic->isEnabled());
        playerOnePanel.runtimeChooser()->setPath("C:/Vendor/PlayerOneCamera.dll");
        QCOMPARE(playerOne->runtimeOverride, QString("C:/Vendor/PlayerOneCamera.dll"));
        QCOMPARE(table->item(2, 2)->text(), QDir::toNativeSeparators("C:/Vendor/PlayerOneCamera.dll"));
        QVERIFY(details->text().contains("SDK library chosen"));
        QVERIFY(automatic->isEnabled());
        automatic->click();
        QVERIFY(playerOne->runtimeOverride.isEmpty());
        QVERIFY(!QSettings().contains("playerone/runtimePath"));
        QCOMPARE(playerOne->opened.load(), 0);
        // ToupTek: missing from this build, so listed but not offered.
        QCOMPARE(table->item(3, 1)->text(), QString("Not in this version"));
        table->selectRow(3);
        QVERIFY(details->text().contains("built without"));
        QVERIFY(!dialog.findChild<QPushButton*>("chooseCameraRuntime")->isEnabled());
    }
    // While a stream runs, nothing is checked or changed.
    const size_t calls = zwo->calls.size();
    CameraSupportDialog running({&zwoPanel}, true);
    running.checkAll();
    QCOMPARE(running.findChild<QTableWidget*>("cameraSupportTable")->item(0, 1)->text(), QString("Stop the stream to check"));
    QVERIFY(!running.findChild<QPushButton*>("checkCameraSupport")->isEnabled());
    QCOMPARE(zwo->calls.size(), calls);

    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path(), zwo);
    QVERIFY(window.findChild<QAction*>("cameraSupportAction"));
}

// Feature-16: both new camera families through the window, with test cameras.
void UiTest::playerOneAndToupTekInTheWindow()
{
    QTemporaryDir dir;
    const QString savedRuntime = dir.filePath("Player One/PlayerOneCamera.dll");
    QSettings().setValue("playerone/runtimePath", savedRuntime);
    auto playerOne = std::make_shared<FakePlayerOneApi>();
    auto toupTek = std::make_shared<FakeToupTekApi>();
    MainWindow window(nullptr, dir.path(), {}, {}, playerOne, toupTek);
    window.show();
    QCOMPARE(playerOne->opened.load(), 0); // nothing is opened before its source is chosen
    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    auto* start = window.findChild<QPushButton*>("startButton");
    auto* stop = window.findChild<QPushButton*>("stopButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    auto* frames = window.findChild<QLabel*>("framesReadout");
    QVERIFY(source->findData("playerone") >= 2 && source->findData("touptek") > source->findData("playerone"));

    // Player One: the saved DLL choice reaches the SDK boundary, discovery fills the panel.
    source->setCurrentIndex(source->findData("playerone"));
    auto* poa = window.findChild<PlayerOneCameraPanel*>();
    QCOMPARE(playerOne->runtimeOverride, savedRuntime);
    QVERIFY(poa->hasCamera());
    auto* camTool = window.findChild<QToolButton*>("toolCameraButton");
    QVERIFY(camTool && !camTool->isHidden());
    camTool->click();
    QVERIFY(window.findChild<QDockWidget*>("playerOneCameraDock")->isVisible());
    QVERIFY(window.findChild<QLabel*>("playerOneReadback")->text().contains("TEST-POA-0001"));
    QVERIFY(start->isEnabled());
    QVERIFY(!window.findChild<QSpinBox*>("targetFpsSpinBox")->isEnabled());
    // Fastest USB bandwidth default is selected on initial connect.
    QCOMPARE(poa->findChild<QDoubleSpinBox*>("cameraControl3")->value(), 100.0);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(playerOne->delivered >= 2, 3000);
    QCOMPARE(poa->profile().current.controls.at(PlayerOneControl::UsbBandwidth), int64_t{100});
    QTRY_VERIFY_WITH_TIMEOUT(frames->text().contains("SDK drops: 0"), 3000);
    // A control changed in Preview applies live on the same connection and reads back.
    poa->findChild<QDoubleSpinBox*>("cameraControl1")->setValue(250);
    QTRY_COMPARE_WITH_TIMEOUT(poa->profile().current.controls.at(PlayerOneControl::Gain), int64_t{250}, 3000);
    QCOMPARE(playerOne->starts.load(), 1);
    // Monitoring reopens the camera with the requested settings.
    monitoring->click();
    QTRY_COMPARE_WITH_TIMEOUT(playerOne->starts.load(), 2, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("captureModeLabel")->text().contains("MONITORING"), 3000);
    QVERIFY(!poa->findChild<QPushButton*>("applyPlayerOneCamera")->isEnabled());
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 3000);
    QCOMPARE(playerOne->opened.load(), playerOne->closed.load());
    // Back to automatic discovery once the previous watch has finished writing.
    QTRY_VERIFY_WITH_TIMEOUT(source->isEnabled(), 5000);
    window.findChild<QPushButton*>("automaticPlayerOneRuntime")->click();
    QVERIFY(playerOne->runtimeOverride.isEmpty());
    QVERIFY(!QSettings().contains("playerone/runtimePath"));

    // ToupTek: losses are counted from the camera's sequence numbers.
    toupTek->sequences = {7, 8, 10};
    source->setCurrentIndex(source->findData("touptek"));
    auto* toupTekPanel = window.findChild<ToupTekCameraPanel*>();
    QVERIFY(toupTekPanel->hasCamera());
    QVERIFY(window.findChild<QDockWidget*>("toupTekCameraDock")->isVisible());
    QVERIFY(window.findChild<QDockWidget*>("playerOneCameraDock")->isHidden());
    QVERIFY(window.findChild<QLabel*>("toupTekReadback")->text().contains("TEST-TT-0001"));
    // Fastest speed level and USB bandwidth defaults are selected on initial connect.
    QCOMPARE(toupTekPanel->findChild<QDoubleSpinBox*>("cameraControl3")->value(), 100.0);
    QCOMPARE(toupTekPanel->findChild<QDoubleSpinBox*>("cameraControl4")->value(), 2.0);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(toupTek->delivered >= 4, 3000);
    QCOMPARE(toupTekPanel->profile().current.controls.at(ToupTekControl::Speed), int64_t{2});
    QCOMPARE(toupTekPanel->profile().current.controls.at(ToupTekControl::UsbBandwidth), int64_t{100});
    QTRY_VERIFY_WITH_TIMEOUT(frames->text().contains("SDK drops: 1"), 3000);
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 3000);
    QCOMPARE(toupTek->opened.load(), toupTek->closed.load());
    source->setCurrentIndex(source->findData("synthetic"));
    QVERIFY(window.findChild<QDockWidget*>("toupTekCameraDock")->isHidden());
}

// A bright test flash on a dark pixel lifts that pixel above Ignore brighter
// than in the frames it is injected into. The detector judges the learned
// background, so it still tests the pixel and catches the flash; the readout
// must not say otherwise while the flash is shown.
void UiTest::aTestFlashDoesNotExcludeItsOwnPixel()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    useSynthetic(window);
    window.findChild<QPushButton*>("startButton")->click();
    auto* preview = window.findChild<PreviewWidget*>();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 3000);
    window.findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(30);
    // The synthetic frame's corner is dark sky, below the ceiling.
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().topLeft() + QPoint(6, 6));
    auto* blipStatus = window.findChild<QLabel*>("blipStatusLabel");
    auto* inject = window.findChild<QPushButton*>("injectBlipButton");
    auto* sigma = window.findChild<QLabel*>("sigmaReading");
    QTRY_VERIFY_WITH_TIMEOUT(inject->isEnabled() && !sigma->text().contains("Adapting") && !sigma->text().contains("Learning"), 8000);
    QTRY_VERIFY2_WITH_TIMEOUT(blipStatus->text().contains("sigma at centre"), qPrintable(blipStatus->text()), 3000);
    QVERIFY2(!blipStatus->text().contains("does not test it"), qPrintable(blipStatus->text()));
    window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(200);
    window.findChild<QSpinBox*>("blipFramesSpinBox")->setValue(15);
    inject->click();
    // While the flash is in the frames, and until it is caught, the readout
    // never claims its pixel is left out.
    bool warned = false;
    QString warning;
    QElapsedTimer timer;
    timer.start();
    auto* state = window.findChild<QLabel*>("detectionState");
    while (timer.elapsed() < 3000 && !state->text().contains("Would trigger"))
    {
        QTest::qWait(10);
        if (blipStatus->text().contains("does not test it")) { warned = true; warning = blipStatus->text(); }
    }
    QVERIFY2(state->text().contains("Would trigger"), qPrintable(state->text()));
    QVERIFY2(!warned, qPrintable(warning));
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
}

// Feature-27: the graph and the marks show the strongest pixel. One pixel beyond
// K fails the smallest patch, and the readout says so.
void UiTest::onePixelBeyondKIsShownButIsNoCandidate()
{
    DetectionSettings settings;
    settings.sigma = 6;
    settings.minPixels = 4;
    settings.oneFrame = true;
    FlashDetector detector(settings);
    detector.setWarmupEnabled(false);
    std::mt19937 random(27);
    std::normal_distribution<double> noise(60, 2);
    const auto show = [&](uint64_t index, bool bright) {
        Frame frame;
        frame.width = 64;
        frame.height = 48;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        frame.frameIndex = index;
        frame.timestamp = std::chrono::system_clock::time_point(std::chrono::milliseconds(1'790'000'000'000 + 33 * index));
        frame.data.resize(64 * 48);
        for (auto& value : frame.data) value = static_cast<uint8_t>(std::clamp(std::lround(noise(random)), 0L, 255L));
        if (bright) frame.data[20 * 64 + 30] = 200;
        detector.analyze(frame);
        const DetectionView view = detector.view();
        detector.updateReference(frame);
        return view;
    };
    for (uint64_t i = 0; i < 90; ++i) show(i, false);
    const DetectionView view = show(90, true);
    QVERIFY(view.summary.ready && !view.history.empty());
    QVERIFY2(view.history.back().peakSigma > 2 * settings.sigma, qPrintable(QString::number(view.history.back().peakSigma)));
    QVERIFY(!view.summary.passed && !view.summary.firing);

    DetectionPanel panel;
    panel.setSettings(settings);
    panel.setView(view);
    const QString state = panel.findChild<QLabel*>("detectionState")->text();
    QVERIFY2(state.contains("1 px, needs 4") && !state.contains("Would trigger"), qPrintable(state));
    for (const char* name : {"peakHistory", "sigmaSlider"})
    {
        const QString help = panel.findChild<QWidget*>(name)->toolTip();
        QVERIFY2(help.contains("One pixel beyond K is not an event yet") && help.contains("Would trigger"), qPrintable(help));
    }
}

// Feature-27: event clips and a continuous recording are independent, and the
// badge names both, also after a recording stopped or failed.
void UiTest::theBadgeNamesEventClipsAndTheRecording()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* badge = window.findChild<QLabel*>("captureModeLabel");
    auto* record = window.findChild<QPushButton*>("recordButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    auto* reserve = window.findChild<QDoubleSpinBox*>("diskReserveGiB");
    reserve->setValue(0);
    const auto shows = [&](const QString& mode, const QString& clips, const QString& recording) {
        return badge->text().startsWith(mode + " · Event clips " + clips)
            && badge->text().contains("RECORDING") == (recording == "on")
            && badge->toolTip().contains(QString("Automatic event clips %1 · Continuous recording %2.").arg(clips, recording));
    };
    const auto told = [&] { return badge->text() + "\n" + badge->toolTip(); };
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("PREVIEW", "off", "off"), qPrintable(told()), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 5000);
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("PREVIEW", "off", "on"), qPrintable(told()), 5000);
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("PREVIEW", "off", "off"), qPrintable(told()), 5000);
    QVERIFY(!badge->text().contains("failed"));

    monitoring->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("MONITORING", "on", "off"), qPrintable(told()), 5000);
    // Not before the first recording is completely on the disk.
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 10000);
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("MONITORING", "on", "on"), qPrintable(told()), 5000);
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("MONITORING", "on", "off"), qPrintable(told()), 5000);
    monitoring->click();
    QTRY_VERIFY2_WITH_TIMEOUT(shows("PREVIEW", "off", "off"), qPrintable(told()), 10000);

    // A reserve that no drive has ends the next recording within about a second.
    // The reserve is read when the stream starts.
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    reserve->setValue(100000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 5000);
    record->click();
    QTRY_VERIFY2_WITH_TIMEOUT(badge->text().contains("Recording failed"), qPrintable(told()), 10000);
    QVERIFY2(shows("PREVIEW", "off", "off") && badge->toolTip().contains("The continuous recording ended: disk reserve"), qPrintable(told()));
    reserve->setValue(0);
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    QVERIFY2(badge->text().startsWith("STOPPED"), qPrintable(badge->text()));
}

// After a group watch three reports can be offered while an agent is connected. Side by
// side with the readouts they made the window wider than the screen of a laptop.
void UiTest::reportOffersAndTheAgentLineDoNotWidenTheWindow()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    window.show();
    QTest::qWait(50);
    const int least = window.minimumSizeHint().width();
    auto* agent = window.findChild<QWidget*>("agentLine");
    QVERIFY(agent && !agent->isVisible());
    agent->show();
    for (const char* name : {"openNightlyReport", "openCollabReport", "openGroupReport"})
    {
        auto* button = window.findChild<QPushButton*>(name);
        QVERIFY(button);
        button->show();
        button->parentWidget()->show();
    }
    QTest::qWait(50);
    QVERIFY(window.findChild<QPushButton*>("openGroupReport")->isVisible());
    QCOMPARE(window.minimumSizeHint().width(), least);
    window.resize(least, window.height());
    QTest::qWait(50);
    QCOMPARE(window.width(), least);
    for (const char* name : {"openNightlyReport", "deferNightlyReport", "openCollabReport", "openGroupReport", "deferCollabReport", "agentLineStop"})
    {
        const auto* button = window.findChild<QPushButton*>(name);
        const QRect place(button->mapTo(&window, QPoint(0, 0)), button->size());
        QVERIFY2(window.rect().contains(place) && button->width() >= button->minimumSizeHint().width(), name);
    }
}

void UiTest::previewShowsWouldTriggerWithoutSaving()
{
    QTemporaryDir dir;
    {
        MainWindow window(nullptr,dir.path()); window.show(); useSynthetic(window);
        window.findChild<QDockWidget*>("detectionDock")->raise();
        auto* histogram = window.findChild<QDockWidget*>("histogramDock");
        auto* samples = histogram->findChild<QLabel*>("histogramSampleRange");
        QVERIFY(histogram->isHidden());
        window.findChild<QPushButton*>("startButton")->click();
        auto* preview=window.findChild<PreviewWidget*>();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(),3000);
        QCOMPARE(samples->text(), QString("Waiting for frames"));
        histogram->toggleViewAction()->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(samples->text().contains("At max code (255)"), 3000);
        histogram->findChild<QCheckBox*>("histogramFitRange")->setChecked(true);
        histogram->findChild<QCheckBox*>("histogramLogCounts")->setChecked(false);
        QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(),3000);
        QTest::mouseClick(preview,Qt::LeftButton,Qt::NoModifier,preview->imageRect().center());
        // Feature-31: the synthetic Moon is all sunlit, above the flashes' ceiling:
        // the readout says a flash there is not tested. With the ceiling off it is.
        auto* blipStatus = window.findChild<QLabel*>("blipStatusLabel");
        // The detector's own decision, once it has learned the background.
        QTRY_VERIFY2_WITH_TIMEOUT(blipStatus->text().contains("does not test it"), qPrintable(blipStatus->text()), 8000);
        window.findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(0);
        QTest::mouseClick(preview,Qt::LeftButton,Qt::NoModifier,preview->imageRect().center());
        QVERIFY(!blipStatus->text().contains("does not test it"));
        window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(100);
        window.findChild<QSpinBox*>("blipFramesSpinBox")->setValue(10);
        auto* inject=window.findChild<QPushButton*>("injectBlipButton");
        auto* sigmaLbl = window.findChild<QLabel*>("sigmaReading");
        QTRY_VERIFY_WITH_TIMEOUT(inject->isEnabled() && !sigmaLbl->text().contains("Adapting") && !sigmaLbl->text().contains("Learning"), 6000);
        inject->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("detectionState")->text().contains("Would trigger"),3000);
        QVERIFY(window.findChild<QLabel*>("sigmaReading")->text().contains("% of threshold"));
        QVERIFY(window.findChild<QLabel*>("patchReading")->text().contains("allowed"));
        QVERIFY(!window.findChild<QPushButton*>("saveNowButton")->isEnabled());
        QDir().mkpath(SELENEWATCH_CAMERA_QA_DIR);
        QVERIFY(window.grab().save(QString(SELENEWATCH_CAMERA_QA_DIR)+"/preview-would-trigger.png"));
        window.findChild<QPushButton*>("stopButton")->click();
    }
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot).size(),0);
    MainWindow restored(nullptr, dir.path());
    auto* histogram = restored.findChild<QDockWidget*>("histogramDock");
    QVERIFY(!histogram->isHidden());
    QVERIFY(histogram->findChild<QCheckBox*>("histogramFitRange")->isChecked());
    QVERIFY(!histogram->findChild<QCheckBox*>("histogramLogCounts")->isChecked());
}

// A message has the status bar's first line to itself, above the readouts,
// so the readouts cannot squeeze it. A text too long for its label is
// shortened on screen only; the whole text stays the label's text and is its
// tool tip.
void UiTest::statusMessagesHaveTheirOwnLine()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    source->setCurrentIndex(source->findData("recording"));
    window.findChild<QPushButton*>("startButton")->click();
    auto* message = window.findChild<QLabel*>("statusMessage");
    QVERIFY(message);
    QCOMPARE(message->text(), QString("Choose a recording file first"));
    const auto* frames = window.findChild<QLabel*>("framesReadout");
    QVERIFY(message->mapTo(&window, QPoint()).y() + message->height() <= frames->mapTo(&window, QPoint()).y());
    QVERIFY(message->width() > frames->mapTo(&window, QPoint()).x() + frames->width() - message->mapTo(&window, QPoint()).x());

    const QString longText = "Clip saved: " + QString(40, 'x') + "/2026-11-16T21-04-05Z-candidate";
    ElidedLabel label(longText, Qt::ElideMiddle);
    label.resize(label.minimumSizeHint().width() * 2, label.sizeHint().height());
    label.show();
    QVERIFY(label.minimumSizeHint().width() < label.fontMetrics().horizontalAdvance(longText));
    QCOMPARE(label.text(), longText);
    QHelpEvent help(QEvent::ToolTip, QPoint(5, 5), label.mapToGlobal(QPoint(5, 5)));
    QVERIFY(QApplication::sendEvent(&label, &help));
    QTRY_COMPARE(QToolTip::text(), longText);
    // A short form that fits is shown whole; none that fits leaves the cut text.
    label.setShortForms({longText.left(longText.size() - 1), "Saved"});
    QCOMPARE(label.shownText(), QString("Saved"));
    label.setShortForms({longText.left(longText.size() - 1)});
    QVERIFY(label.shownText().contains(QChar(0x2026)));
}

// Feature-8 Part A: a drag locks, the readout follows, a click still selects a
// pixel, and Preview writes no guiding record.
void UiTest::dragLocksOnAFeatureAndClickStillSelects()
{
    QTemporaryDir dir;
    {
        MainWindow window(nullptr, dir.path()); window.show(); useSynthetic(window);
        window.findChild<QDockWidget*>("guidingDock")->raise();
        window.findChild<QPushButton*>("startButton")->click();
        auto* preview = window.findChild<PreviewWidget*>();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 3000);
        auto* state = window.findChild<QLabel*>("lockStateLabel");
        auto* readout = window.findChild<QLabel*>("lockReadout");
        auto* message = window.findChild<QLabel*>("lockMessageLabel");
        QVERIFY(state->text().contains("Off"));

        const QPoint from = preview->imageRect().center() - QPoint(30, 25);
        const QPoint to = preview->imageRect().center() + QPoint(30, 25);
        QSignalSpy regions(preview, &PreviewWidget::regionSelected);
        QSignalSpy pixels(preview, &PreviewWidget::positionSelected);
        const auto drag = [&] {
            QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseMove(preview, from + QPoint(12, 9));
            QTest::mouseMove(preview, to);
            QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, to);
        };
        // Feature-28 + default pan: dragging without Draw lock box does not draw or lock;
        // Draw lock box enables one-shot region drawing, then returns left-drag to pan.
        QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
        drag();
        QCOMPARE(regions.size(), 0);
        QTest::qWait(300);
        QVERIFY(state->text().contains("Off"));
        auto* drawLock = window.findChild<QPushButton*>("drawLockBox");
        QVERIFY(drawLock->isEnabled());
        drawLock->click();
        QVERIFY(drawLock->isChecked());
        QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
        drag();
        QVERIFY(!drawLock->isChecked());
        QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
        QCOMPARE(regions.size(), 1);
        QCOMPARE(pixels.size(), 0);
        QVERIFY(!preview->selectedPosition());
        QTRY_VERIFY2_WITH_TIMEOUT(state->text().contains("Locked"), qPrintable(message->text()), 5000);
        QTRY_VERIFY2_WITH_TIMEOUT(readout->text().startsWith("Lock: ") && readout->text().contains(", dx "),
            qPrintable(readout->text()), 5000);
        QVERIFY(window.findChild<QLabel*>("lockDriftLabel")->text().contains("median of"));

        window.findChild<QPushButton*>("unlockButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(state->text().contains("Off"), 3000);
        QCOMPARE(readout->text(), QString("Lock: off"));

        // Feature-121: a lock without a box.
        window.findChild<QPushButton*>("autoSelectLockButton")->click();
        QTRY_VERIFY2_WITH_TIMEOUT(state->text().contains("Locked"), qPrintable(message->text()), 5000);
        QVERIFY(window.findChild<QLabel*>("lockRegionLabel")->text().startsWith("Auto: "));
        QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
        QCOMPARE(pixels.size(), 1);
        QVERIFY(preview->selectedPosition());
        QVERIFY(state->text().contains("Locked"));
        window.findChild<QPushButton*>("unlockButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(state->text().contains("Off"), 3000);

        // Part B controls: the simulated mount connects, calibration takes the automatic lock and starts, and a disconnect ends it.
        auto* mountState = window.findChild<QLabel*>("mountStateLabel");
        auto* calibrate = window.findChild<QPushButton*>("calibrateButton");
        auto* guide = window.findChild<QPushButton*>("guideButton");
        QVERIFY(!calibrate->isEnabled());
        QVERIFY(!guide->isEnabled());
        window.findChild<QPushButton*>("connectMountButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(mountState->text().contains("Simulated mount"), 3000);
        QVERIFY(mountState->text().contains("not slewing"));
        QTRY_VERIFY_WITH_TIMEOUT(calibrate->isEnabled(), 3000);
        QVERIFY(!guide->isEnabled()); // not calibrated yet
        calibrate->click();
        auto* calibration = window.findChild<QLabel*>("calibrationLabel");
        QTRY_VERIFY_WITH_TIMEOUT(calibration->text().contains("Calibrating"), 3000);
        QVERIFY(state->text().contains("Locked"));
        QVERIFY(window.findChild<QLabel*>("lockRegionLabel")->text().startsWith("Auto: "));
        QDir().mkpath(SELENEWATCH_CAMERA_QA_DIR);
        QVERIFY(window.grab().save(QString(SELENEWATCH_CAMERA_QA_DIR) + "/preview-feature-lock.png"));
        window.findChild<QPushButton*>("disconnectMountButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(mountState->text().contains("Not connected"), 3000);
        QVERIFY(calibration->text().contains("Not calibrated"));
        QVERIFY(window.findChild<QLabel*>("guideMessageLabel")->text().contains("disconnected"));
        window.findChild<QPushButton*>("stopButton")->click();
    }
    // Preview writes nothing, guiding included.
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).size(), 0);
}

void UiTest::qhyRuntimeOverridePersistsAndRecovers()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString savedPath=dir.filePath("QHY SDK/qhyccd.dll");
    QSettings().setValue("qhy/runtimePath",savedPath);
    auto api=std::make_shared<FakeQhyApi>();
    {
        MainWindow window(nullptr,dir.path(),{},api);
        QVERIFY(api->runtimeOverride.isEmpty()); // No runtime discovery during application startup.
        auto* source=window.findChild<QComboBox*>("sourceComboBox");
        api->failOperation="devices";
        source->setCurrentIndex(source->findData("qhy"));
        QCOMPARE(api->runtimeOverride,savedPath);
        QVERIFY(window.findChild<QLabel*>("qhyReadback")->text().contains("TEST QHY devices failed"));
        auto* start=window.findChild<QPushButton*>("startButton");
        QVERIFY(!start->isEnabled());
        api->failOperation.clear();
        api->connected=false;
        auto* automatic=window.findChild<QPushButton*>("automaticQhyRuntime");
        QVERIFY(automatic->isEnabled());
        automatic->click();
        QVERIFY(api->runtimeOverride.isEmpty());
        QVERIFY(!QSettings().contains("qhy/runtimePath"));
        QVERIFY(!start->isEnabled());
        QVERIFY(window.findChild<QLabel*>("qhyReadback")->text().contains("check the QHY driver installation"));
        api->connected=true;
        window.findChild<QPushButton*>("refreshQhyCameras")->click();
        QVERIFY(start->isEnabled());
    }
    MainWindow reopened(nullptr,dir.path(),{},api);
    auto* source=reopened.findChild<QComboBox*>("sourceComboBox");
    source->setCurrentIndex(source->findData("qhy"));
    QVERIFY(!reopened.findChild<QPushButton*>("automaticQhyRuntime")->isEnabled());
    QVERIFY(reopened.findChild<QPushButton*>("startButton")->isEnabled());
    source->setCurrentIndex(source->findData("recording"));
    QVERIFY(reopened.findChild<QDockWidget*>("qhyCameraDock")->isHidden());
    QCOMPARE(reopened.findChild<QLabel*>("fileLabel")->text(),QString("No recording chosen"));
    source->setCurrentIndex(source->findData("synthetic"));
    QVERIFY(reopened.findChild<QLabel*>("fileLabel")->text().isEmpty());
}

void UiTest::qhyReadbacksBayerEvidenceAndUnknownDrops()
{
    QTemporaryDir dir;
    auto api=std::make_shared<FakeQhyApi>();
    for (auto& c:api->state.controls)
        if (c.kind==QhyControl::Gain) { c.minimum=.25;c.step=.5;c.value=12.25; }
    MainWindow window(nullptr,dir.path(),{},api);
    window.show();
    QCOMPARE(api->opened.load(),0);
    auto* source=window.findChild<QComboBox*>("sourceComboBox");
    const int qhyIndex=source->findData("qhy");
    QVERIFY(qhyIndex>=2);
    source->setCurrentIndex(qhyIndex);
    auto* panel=window.findChild<QhyCameraPanel*>();
    QVERIFY(panel);
    QVERIFY(panel->hasCamera());
    QVERIFY(!window.findChild<QSpinBox*>("targetFpsSpinBox")->isEnabled());
    QCOMPARE(panel->findChild<QComboBox*>("cameraBin")->count(),1);
    QVERIFY(panel->findChild<QComboBox*>("cameraBin")->isHidden()); // Single bin option hidden; shown in Actual readout.
    auto* start=window.findChild<QPushButton*>("startButton");
    auto* stop=window.findChild<QPushButton*>("stopButton");
    auto* save=window.findChild<QPushButton*>("saveNowButton");
    auto* monitoring=window.findChild<QPushButton*>("monitoringButton");
    auto* apply=panel->findChild<QPushButton*>("applyQhyCamera");
    auto* preview=window.findChild<PreviewWidget*>();
    // Fastest QHY defaults (USB traffic min = 0, Transfer speed max = 2) are selected on connect.
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl3")->value(),0.0);
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl4")->value(),2.0);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(),3000);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::UsbTraffic),0.0);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::TransferSpeed),2.0);
    auto* gain=panel->findChild<QDoubleSpinBox*>("cameraControl1");
    QCOMPARE(gain->value(),12.25);
    QVERIFY(!save->isEnabled());
    const int previewOpens=api->opened.load();
    gain->setValue(13.37);
    panel->findChild<QDoubleSpinBox*>("cameraControl0")->setValue(2);
    panel->findChild<QDoubleSpinBox*>("cameraControl2")->setValue(17);
    panel->findChild<QDoubleSpinBox*>("cameraControl3")->setValue(20);
    panel->findChild<QDoubleSpinBox*>("cameraControl4")->setValue(1);
    QTRY_COMPARE_WITH_TIMEOUT(panel->profile().current.controls.at(QhyControl::Gain),13.25,3000);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::Exposure),2000.0);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::Offset),17.0);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::UsbTraffic),20.0);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::TransferSpeed),1.0);
    QCOMPARE(api->opened.load(),previewOpens);
    QCOMPARE(api->starts.load(),1);
    QCOMPARE(api->stops.load(),0);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("sigmaReading")->text().contains("Settling"),3000);
    QVERIFY(!QFile::exists(eventsFolder(dir.path(), Target::Moon)+"/candidates.txt"));

    monitoring->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),2,3000);
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(),3000);
    QVERIFY(!apply->isEnabled());
    QVERIFY(!panel->findChild<QDoubleSpinBox*>("cameraControl1")->isEnabled());
    QVERIFY(!panel->findChild<QPushButton*>("chooseQhyRuntime")->isEnabled());
    QVERIFY(save->isEnabled());
    save->click();
    QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    api->notReady=true;
    monitoring->click();
    QTRY_COMPARE_WITH_TIMEOUT(monitoring->text(),QString("Start monitoring"),3000);
    QVERIFY(!save->isEnabled());
    QCOMPARE(api->starts.load(),2);
    QCOMPARE(api->stops.load(),1);
    api->notReady=false;

    QTRY_VERIFY_WITH_TIMEOUT(panel->findChild<QDoubleSpinBox*>("cameraControl1")->isEnabled(),3000);
    gain=panel->findChild<QDoubleSpinBox*>("cameraControl1");
    gain->setValue(20.25);
    auto* format=panel->findChild<QComboBox*>("cameraFormat");
    format->setCurrentIndex(format->findData(static_cast<int>(PixelFormat::Mono16)));
    panel->findChild<QSpinBox*>("cameraWidth")->setValue(64);
    panel->findChild<QSpinBox*>("cameraHeight")->setValue(32);
    panel->findChild<QSpinBox*>("cameraX")->setValue(1);
    panel->findChild<QSpinBox*>("cameraY")->setValue(1);
    apply->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),3,3000);
    QCOMPARE(panel->profile().current.format,PixelFormat::Mono16);
    QCOMPARE(panel->profile().current.controls.at(QhyControl::Gain),20.25);
    QVERIFY(!save->isEnabled());
    monitoring->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),4,3000);
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(),3000);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("framesReadout")->text().contains("SDK drops: unknown"),3000);
    save->click();
    QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    QVERIFY(window.findChild<QDockWidget*>("detectionDock")->isVisible());
    window.findChild<QToolButton*>("toolCameraButton")->click();
    QVERIFY(window.findChild<QDockWidget*>("qhyCameraDock")->isVisible());
    window.findChild<DisplayPanel*>()->findChild<QComboBox*>("displayMode")->setCurrentIndex(2);
    QDir().mkpath(SELENEWATCH_CAMERA_QA_DIR);
    QVERIFY(window.grab().save(QString(SELENEWATCH_CAMERA_QA_DIR)+"/qhy-window.png"));
    api->connected=false;
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(),3000);
    const QString moonDir=eventsFolder(dir.path(),Target::Moon);
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        int complete=0;
        for (const auto& folder:watchClips(moonDir))
            complete+=text(moonDir+"/"+folder+"/event.txt").contains("complete: yes");
        return complete>=2;
    })(),5000);
    int before=0,after=0;
    for (const auto& folder:watchClips(moonDir))
    {
        const auto note=text(moonDir+"/"+folder+"/event.txt");
        if (note.contains("pixel_format: Mono8"))
        {
            QVERIFY(note.contains("gain: 13.25\n"));
            QVERIFY(note.contains("collection_end: monitoring stopped"));
            ++before;
        }
        if (note.contains("pixel_format: Mono16"))
        {
            QVERIFY(note.contains("gain: 20.25\n"));
            QVERIFY(note.contains("source failure: TEST QHY disconnected"));
            QVERIFY(note.contains("bayer_pattern: BGGR\n"));
            ++after;
        }
        QVERIFY(note.contains("sdk_dropped_frames=unknown"));
        QVERIFY(note.contains("kind=manual"));
        QVERIFY(note.contains("camera_serial: unknown"));
    }
    QCOMPARE(before,1);
    QCOMPARE(after,1);
    QCOMPARE(api->opened.load(),api->closed.load());
}

void UiTest::cameraReadbacksRestartAndDisconnectKeepSeparateEvidence()
{
    QTemporaryDir dir;
    auto api=std::make_shared<FakeZwoApi>(); api->dropCounts={0,0,3,3};
    MainWindow window(nullptr,dir.path(),api); window.show();
    auto* panel=window.findChild<CameraPanel*>(); QVERIFY(panel);
    QCOMPARE(api->opened.load(),0); // Other source types never inspect hardware.
    chooseSource(window,"zwo"); QVERIFY(panel->hasCamera());
    auto* fps=window.findChild<QSpinBox*>("targetFpsSpinBox"); QVERIFY(!fps->isEnabled());
    QVERIFY(panel->findChild<QDoubleSpinBox*>("cameraControl0"));
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl0")->decimals(),3);
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl0")->singleStep(),1.0);
    QVERIFY(!panel->findChild<QDoubleSpinBox*>("cameraControl4")); // Unsupported high-speed control is absent.
    // Fastest ZWO USB bandwidth default is selected on initial connect.
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl3")->value(),100.0);
    auto* start=window.findChild<QPushButton*>("startButton");
    auto* stop=window.findChild<QPushButton*>("stopButton");
    auto* save=window.findChild<QPushButton*>("saveNowButton");
    start->click(); QTRY_VERIFY_WITH_TIMEOUT(api->delivered>=2,3000);
    QCOMPARE(panel->profile().current.controls.at(ZwoControl::Bandwidth),int64_t{100});
    auto* monitoring=window.findChild<QPushButton*>("monitoringButton");
    QVERIFY(!save->isEnabled());
    QVERIFY(window.findChild<QLabel*>("captureModeLabel")->text().contains("PREVIEW"));
    const int previewOpens=api->opened.load();
    panel->findChild<QDoubleSpinBox*>("cameraControl1")->setValue(13);
    panel->findChild<QDoubleSpinBox*>("cameraControl0")->setValue(2);
    panel->findChild<QDoubleSpinBox*>("cameraControl2")->setValue(11);
    panel->findChild<QDoubleSpinBox*>("cameraControl3")->setValue(60);
    QTRY_COMPARE_WITH_TIMEOUT(panel->profile().current.controls.at(ZwoControl::Gain),int64_t{12},3000);
    QCOMPARE(panel->profile().current.controls.at(ZwoControl::Exposure),int64_t{2000});
    QCOMPARE(panel->profile().current.controls.at(ZwoControl::Offset),int64_t{11});
    QCOMPARE(panel->profile().current.controls.at(ZwoControl::Bandwidth),int64_t{60});
    QCOMPARE(api->opened.load(),previewOpens); QCOMPARE(api->starts.load(),1); QCOMPARE(api->stops.load(),0);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("sigmaReading")->text().contains("Settling"),3000);
    QVERIFY(!QFile::exists(eventsFolder(dir.path(), Target::Moon)+"/candidates.txt"));
    QVERIFY(window.findChild<QDockWidget*>("detectionDock")->isVisible());
    window.findChild<QToolButton*>("toolCameraButton")->click();
    QVERIFY(window.findChild<QDockWidget*>("cameraDock")->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("framesReadout")->text().contains("SDK drops: 3"),3000);
    // Unaligned ROI width auto-rounds to camera alignment rules (127 -> 128) on Apply.
    panel->findChild<QSpinBox*>("cameraWidth")->setValue(127);
    panel->findChild<QPushButton*>("applyCamera")->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),2,3000);
    QVERIFY(stop->isEnabled()); QCOMPARE(api->stops.load(),1);
    QCOMPARE(panel->profile().current.width,128);
    panel->findChild<QDoubleSpinBox*>("cameraControl1")->setValue(13);
    auto* format=panel->findChild<QComboBox*>("cameraFormat");
    format->setCurrentIndex(format->findData(static_cast<int>(PixelFormat::Mono16)));
    panel->findChild<QSpinBox*>("cameraWidth")->setValue(64);
    panel->findChild<QPushButton*>("applyCamera")->click();
    QTRY_VERIFY_WITH_TIMEOUT(api->starts>=3,3000);
    QCOMPARE(panel->profile().current.format,PixelFormat::Mono16);
    QCOMPARE(panel->profile().current.width,64);
    QCOMPARE(panel->findChild<QDoubleSpinBox*>("cameraControl1")->value(),12.0);
    auto* histogram = window.findChild<QDockWidget*>("histogramDock");
    histogram->toggleViewAction()->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(histogram->findChild<QLabel*>("histogramSampleRange")->text().contains("At max code (65535)"), 3000);
    QVERIFY(!save->isEnabled());
    monitoring->click(); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),4,3000);
    QVERIFY(!panel->findChild<QDoubleSpinBox*>("cameraControl1")->isEnabled());
    QVERIFY(window.findChild<QDoubleSpinBox*>("detectionSigma")->isEnabled());
    save->click(); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    monitoring->click(); QTRY_COMPARE_WITH_TIMEOUT(monitoring->text(),QString("Start monitoring"),3000);
    QVERIFY(!save->isEnabled()); QCOMPARE(api->starts.load(),4); QCOMPARE(api->stops.load(),3);
    QTRY_VERIFY_WITH_TIMEOUT(panel->findChild<QDoubleSpinBox*>("cameraControl1")->isEnabled(),3000);
    panel->findChild<QDoubleSpinBox*>("cameraControl1")->setValue(20);
    QTRY_COMPARE_WITH_TIMEOUT(panel->profile().current.controls.at(ZwoControl::Gain),int64_t{20},3000);
    format->setCurrentIndex(format->findData(static_cast<int>(PixelFormat::Mono8)));
    panel->findChild<QSpinBox*>("cameraWidth")->setValue(128);
    panel->findChild<QPushButton*>("applyCamera")->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),5,3000);
    monitoring->click(); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(),6,3000);
    save->click(); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    window.findChild<QDockWidget*>("cameraDock")->raise();
    window.findChild<DisplayPanel*>()->findChild<QComboBox*>("displayMode")->setCurrentIndex(2);
    QDir().mkpath(SELENEWATCH_CAMERA_QA_DIR);
    QVERIFY(window.grab().save(QString(SELENEWATCH_CAMERA_QA_DIR)+"/window-simulated.png"));
    api->connected=false;
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(),3000);
    const QString moonDir=eventsFolder(dir.path(),Target::Moon);
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        int complete=0;
        for (const auto& folder:watchClips(moonDir))
            complete+=text(moonDir+"/"+folder+"/event.txt").contains("complete: yes");
        return complete>=2;
    })(),5000);
    int old=0,changed=0;
    for (const auto& folder:watchClips(moonDir))
    {
        const auto note=text(moonDir+"/"+folder+"/event.txt");
        if (note.contains("pixel_format: Mono16")) { QVERIFY(note.contains("collection_end: monitoring stopped")); QVERIFY(note.contains("gain: 12\n")); ++old; }
        if (note.contains("pixel_format: Mono8")) { QVERIFY(note.contains("source failure: TEST camera disconnected")); QVERIFY(note.contains("gain: 20\n")); ++changed; }
        QVERIFY(note.contains("kind=manual")); QVERIFY(note.contains("contains_test_signal: yes"));
    }
    QCOMPARE(old,1); QCOMPARE(changed,1);
}

void UiTest::saveARecordingManuallyThroughTheWindow()
{
    QTemporaryDir directory;
    const QString input=directory.path()+"/native.ser";
    QFile file(input); QVERIFY(file.open(QIODevice::ReadWrite));
    Frame f; f.width=64; f.height=48; f.format=PixelFormat::Mono16;
    f.significantBits=12; f.alignment=BitAlignment::High; f.testSource=true;
    for (int i=0;i<64*48;++i)
    {
        const int word=(1000+i%8)<<4;
        f.data.push_back(static_cast<uint8_t>(word&255)); f.data.push_back(static_cast<uint8_t>(word>>8));
    }
    const auto native=f.data;
    f.timestamp=std::chrono::system_clock::time_point{}+std::chrono::seconds{1700000000};
    SerWriter writer(file); QString error;
    QVERIFY(writer.start(f,"TEST: manual window",error));
    for (int i=0;i<48;++i)
    {
        f.frameIndex=i;
        f.timestamp=std::chrono::system_clock::time_point{}+std::chrono::seconds{1700000000}+std::chrono::milliseconds{i*50};
        QVERIFY(writer.append(f,error));
    }
    QVERIFY(writer.finish(error)); file.seek(0); const auto inputBytes=file.readAll(); file.close();
    const QString output=directory.path()+"/events";
    MainWindow window(nullptr,output); window.selectRecording(input); window.show();
    // The file is read off the window's thread, and its length shown when read.
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("48 frames, "),3000);
    auto* save=window.findChild<QPushButton*>("saveNowButton");
    QVERIFY(save); QVERIFY(!save->isEnabled());
    window.findChild<CaptureStorageDialog*>()->findChild<QDoubleSpinBox*>("postSeconds")->setValue(.3);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!window.findChild<PreviewWidget*>()->imageRect().isEmpty(),3000);
    window.findChild<QPushButton*>("monitoringButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(),3000);
    QVERIFY(save->isEnabled()); save->click();
    const QString moonOutput=latestWatch(eventsFolder(output,Target::Moon))+"/clips";
    QString folder;
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        for (const auto& name:QDir(moonOutput).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const QString candidate=moonOutput+"/"+name;
            if (text(candidate+"/event.txt").contains("complete: yes")) { folder=candidate; return true; }
        }
        return false;
    })(),4000);
    const auto metadata=text(folder+"/event.txt");
    QVERIFY(metadata.contains("kind=manual")); QVERIFY(metadata.contains("collection_end: post-event interval complete"));
    QVERIFY(!metadata.contains("kind=automatic"));
    QDir().mkpath(SELENEWATCH_MANUAL_QA_DIR);
    QVERIFY(window.grab().save(QString(SELENEWATCH_MANUAL_QA_DIR)+"/window.png"));
    window.findChild<QPushButton*>("stopButton")->click(); QVERIFY(!save->isEnabled());
    SerReader reader; std::string reason;
    QVERIFY(reader.open(std::filesystem::path((folder+"/event.ser").toStdWString()),20,reason));
    QVERIFY(reader.frameCount()>5);
    for (int i=0;i<reader.frameCount();++i)
    {
        Frame actual; actual.data.resize(reader.frameBytes()); QVERIFY(reader.readFrame(i,actual,reason));
        QCOMPARE(actual.data,native);
    }
    QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),inputBytes);
}

void UiTest::controlsPreserveValidSizeLimits()
{
    DetectionPanel panel;
    QSignalSpy changed(&panel, &DetectionPanel::settingsChanged);
    panel.findChild<QSpinBox*>("detectionMinPixels")->setValue(500);
    QCOMPARE(panel.settings().minPixels, 500);
    QCOMPARE(panel.settings().maxPixels, 500);
    panel.findChild<QSpinBox*>("detectionMaxPixels")->setValue(9);
    QCOMPARE(panel.settings().minPixels, 9);
    QCOMPARE(panel.settings().maxPixels, 9);
    QVERIFY(changed.count() >= 2);
    panel.findChild<QSlider*>("sigmaSlider")->setValue(600);
    QVERIFY(panel.settings().sigma > 6);
    panel.findChild<QSlider*>("compactnessSlider")->setValue(600);
    QVERIFY(panel.settings().maxPatchBoxRatio > 4);
    panel.findChild<QToolButton*>("advancedDetectionToggle")->click();
    panel.findChild<QSlider*>("referenceTimeSlider")->setValue(600);
    panel.findChild<QSlider*>("minimumNoiseSlider")->setValue(600);
    QVERIFY(panel.settings().referenceTimeConstantSeconds > 2);
    QVERIFY(panel.settings().minNoiseAdu > 0.5);
    QVERIFY(panel.settings().valid());
}

void UiTest::detectionPanelExplainsPatchRejections()
{
    DetectionPanel panel;
    DetectionView view;
    view.summary.ready = true;
    view.summary.peakSigma = 5.0;
    const auto* label = panel.findChild<QLabel*>("detectionState");
    panel.setView(view);
    QVERIFY(label->text().contains("Below K"));
    view.summary.peakSigma = 10.0;
    view.summary.brightPixels = 5;
    view.summary.boxWidth = 3;
    view.summary.boxHeight = 2;
    panel.setView(view);
    QVERIFY(label->text().contains("5 px, needs 8"));
    view.summary.brightPixels = 9;
    view.summary.boxWidth = view.summary.boxHeight = 9;
    panel.setView(view);
    QVERIFY(label->text().contains("Box / patch 9.00 exceeds 4.00"));
    view.summary.brightPixels = 5000;
    view.summary.patchSearchLimited = true;
    panel.setView(view);
    QVERIFY(label->text().contains("Too many pixels at K"));
    QVERIFY(panel.findChild<QLabel*>("patchReading")->text().contains("across the frame"));
}

// The controls stand in numbered rows, and two of them could get the same number.
void UiTest::detectionControlsDoNotCoverEachOther()
{
    DetectionPanel panel;
    panel.resize(480, 1400);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));
    for (const Watch watch : {Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky, Watch::SkySlow})
    {
        panel.setWatch(watch);
        DetectionSettings settings = defaultDetectionSettings(watch);
        settings.enhancedFlashes = watch == Watch::MoonFlashes;
        settings.stabilizeDetection = settings.enhancedShadows = watch == Watch::MoonShadows;
        panel.setSettings(settings);
        TuneWatchStatus status;
        status.state = TuneWatchStatus::State::Finished;
        status.noiseLevels = {{4, 3.3}, {settings.minPixels, 2.5}};
        panel.setNoiseMeasurement(status);
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents();
        const auto* grid = panel.findChild<QDoubleSpinBox*>("detectionSigma")->parentWidget();
        QList<QWidget*> shown;
        for (auto* control : grid->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            if (control->isVisible()) shown.append(control);
        QVERIFY(shown.size() > 10);
        for (qsizetype i = 0; i < shown.size(); ++i)
            for (qsizetype j = i + 1; j < shown.size(); ++j)
                QVERIFY2(!shown[i]->geometry().intersects(shown[j]->geometry()),
                    qPrintable(QString("watch %1: %2 (%3) and %4 (%5)").arg(static_cast<int>(watch))
                        .arg(shown[i]->objectName(), shown[i]->accessibleName(), shown[j]->objectName(), shown[j]->accessibleName())));
    }
}

// Feature-109: a short, even range around K below the usual bar.
void UiTest::theFineBarMovesKInSmallSteps()
{
    DetectionPanel panel;
    auto* sigma = panel.findChild<QDoubleSpinBox*>("detectionSigma");
    auto* fine = panel.findChild<QSlider*>("sigmaFineSlider");
    sigma->setValue(6);
    QCOMPARE(fine->value(), 500);
    // One arrow key is 0.1, and K inside the range moves the bar and not the range.
    fine->triggerAction(QAbstractSlider::SliderSingleStepAdd);
    QCOMPARE(sigma->value(), 6.1);
    sigma->setValue(5);
    QCOMPARE(fine->value(), 250);
    fine->setValue(300);
    QCOMPARE(sigma->value(), 5.2);
    // Beyond the range it follows, also to the smallest K.
    sigma->setValue(12.9);
    QCOMPARE(fine->value(), 500);
    fine->triggerAction(QAbstractSlider::SliderSingleStepSub);
    QCOMPARE(sigma->value(), 12.8);
    sigma->setValue(sigma->minimum());
    QCOMPARE(fine->value(), 0);
    // Held at an end the range waits for the mouse button.
    sigma->setValue(6);
    fine->setSliderDown(true);
    fine->setValue(1000);
    QVERIFY(fine->value() == 1000 && sigma->value() > 7);
    const double k = sigma->value();
    fine->setSliderDown(false);
    QCOMPARE(sigma->value(), k);
    QCOMPARE(fine->value(), 500);
}

void UiTest::theMeasuredNoiseOffersKAndTheMinimumPatch()
{
    DetectionPanel panel;
    auto* measure = panel.findChild<QPushButton*>("measureNoise");
    auto* use = panel.findChild<QPushButton*>("useNoiseSettings");
    auto* reading = panel.findChild<QLabel*>("noiseReading");
    QVERIFY(!measure->isEnabled() && use->isHidden());
    panel.setNoiseMeasurable(true);
    QVERIFY(measure->isEnabled());

    QSignalSpy requested(&panel, &DetectionPanel::noiseMeasurementRequested);
    QSignalSpy cancelled(&panel, &DetectionPanel::noiseMeasurementCancelled);
    QSignalSpy used(&panel, &DetectionPanel::noiseSettingsUsed);
    measure->click();
    QCOMPARE(requested.count(), 1);
    TuneWatchStatus status;
    status.state = TuneWatchStatus::State::Measuring;
    status.progress = 0.4;
    panel.setNoiseMeasurement(status);
    QVERIFY2(measure->text().contains("40%"), qPrintable(measure->text()));
    measure->click();
    QCOMPARE(cancelled.count(), 1);
    QCOMPARE(requested.count(), 1);

    status.state = TuneWatchStatus::State::Finished;
    status.noiseLevels = {{4, 3.3}, {5, 2.9}, {6, 2.7}, {7, 2.3}, {8, 1.8}};
    panel.setNoiseMeasurement(status);
    QVERIFY(!use->isHidden() && use->isEnabled());
    QCOMPARE(use->text(), QString("Use K 3.5, 7 px"));
    QVERIFY2(reading->text().contains("reaches about K 2.3 with patches of 7 px"), qPrintable(reading->text()));
    // The offer stays while K and the patch change, and is done when they are the offered ones.
    panel.findChild<QDoubleSpinBox*>("detectionSigma")->setValue(9);
    QVERIFY(!use->isHidden());
    use->click();
    QCOMPARE(used.count(), 1);
    QCOMPARE(panel.settings().sigma, 3.5);
    QCOMPARE(panel.settings().minPixels, 7);
    QVERIFY(!use->isEnabled());
    // Any other setting makes it a measurement of something else.
    panel.findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(50);
    QVERIFY(use->isHidden());

    // A shadow keeps its minimum patch.
    panel.setWatch(Watch::MoonShadows);
    panel.setSettings(defaultDetectionSettings(Watch::MoonShadows));
    status.noiseLevels.push_back({20, 4.8});
    panel.setNoiseMeasurement(status);
    QCOMPARE(use->text(), QString("Use K 5.8"));
    use->click();
    QCOMPARE(panel.settings().minPixels, 20);
    QCOMPARE(panel.settings().sigma, 5.8);
}

// The whole way: a live picture, its noise, and K just above it.
void UiTest::theNoiseLevelIsMeasuredInPreview()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* measure = window.findChild<QPushButton*>("measureNoise");
    auto* use = window.findChild<QPushButton*>("useNoiseSettings");
    QVERIFY(!measure->isEnabled());
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(measure->isEnabled(), 5000);
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(measure->text().contains("Measuring"), qPrintable(measure->text()), 20000);
    // Stopped by hand, and measured again.
    measure->click();
    QTRY_COMPARE_WITH_TIMEOUT(measure->text(), QString("Measure noise level"), 5000);
    QVERIFY(use->isHidden());
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(!use->isHidden(), qPrintable(window.findChild<QLabel*>("noiseReading")->text()), 60000);
    use->click();
    const DetectionSettings chosen = window.findChild<DetectionPanel*>()->settings();
    QVERIFY2(chosen.sigma >= 3.5 && chosen.sigma < 12 && chosen.minPixels >= 4 && chosen.minPixels <= 8,
        qPrintable(QString("K %1, %2 px").arg(chosen.sigma).arg(chosen.minPixels)));
    // The next camera setting or stream has other noise.
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!measure->isEnabled(), 5000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(measure->isEnabled(), 5000);
    QVERIFY(use->isHidden());
}

// Feature-11: Moon and Sky keep their own detection and capture settings.
// The Moon's are saved under the keys used before Sky mode existed, and
// guiding is off while the sky is watched.
void UiTest::eachTargetKeepsItsOwnSettings()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    auto* panel = window.findChild<DetectionPanel*>();
    auto* capture = window.findChild<CaptureStorageDialog*>();
    auto* guiding = window.findChild<GuidingPanel*>();
    auto* choice = panel->findChild<QComboBox*>("targetChoice");
    auto* sigma = panel->findChild<QDoubleSpinBox*>("detectionSigma");
    QCOMPARE(panel->watch(), Watch::MoonFlashes);
    QCOMPARE(choice->count(), 4);
    QVERIFY(choice->isEnabled());
    QVERIFY(guiding->isEnabled());
    QCOMPARE(panel->settings().brighteningShare, 0.0);
    QCOMPARE(capture->captureSettings().diskReserveBytes, uint64_t{10} * 1024 * 1024 * 1024);
    // Feature-31: the flashes leave out the sunlit side and never watch for darkening.
    QVERIFY(!panel->settings().darkening);
    QCOMPARE(panel->settings().ignoreAboveShare, 0.3);
    sigma->setValue(7);
    capture->findChild<QDoubleSpinBox*>("postSeconds")->setValue(4);

    // The Moon's shadows: their own detection settings, the Moon's capture settings.
    chooseWatch(window, Watch::MoonShadows);
    QCOMPARE(panel->watch(), Watch::MoonShadows);
    QCOMPARE(panel->target(), Target::Moon);
    QVERIFY(panel->settings().darkening);
    QCOMPARE(panel->settings().sigma, 12.0);
    QCOMPARE(panel->settings().minPixels, 20);
    QVERIFY(panel->settings().oneFrame); // Feature-49: the ISS needs one frame.
    QCOMPARE(panel->settings().ignoreAboveShare, 0.0);
    QCOMPARE(capture->captureSettings().target, Target::Moon);
    QCOMPARE(capture->captureSettings().postSeconds, 4.0);
    QVERIFY(guiding->isEnabled());
    QCOMPARE(QSettings().value("detection/sigma").toDouble(), 7.0); // The flashes keep the Moon's keys.
    QCOMPARE(QSettings().value("moon/watch").toString(), QString("shadows"));
    sigma->setValue(14);

    chooseWatch(window, Watch::Sky);
    QVERIFY(!panel->settings().darkening);
    auto* meteor = panel->findChild<QCheckBox*>("onlyKeepMeteors");
    QVERIFY(meteor && meteor->isVisibleTo(panel) && !meteor->isChecked());
    QVERIFY(!meteor->icon().isNull() && meteor->toolTip().contains("Permanently remove"));
    meteor->click();
    QVERIFY(meteor->isChecked());
    QCOMPARE(panel->target(), Target::Sky);
    QVERIFY(panel->findChild<QWidget*>("skySettings")->isVisibleTo(panel));
    QCOMPARE(panel->settings().sigma, 6.0);
    QCOMPARE(panel->settings().maxPixels, 3000);
    QCOMPARE(panel->settings().maxPatchBoxRatio, 30.0);
    QCOMPARE(panel->settings().brighteningShare, 0.02);
    QCOMPARE(panel->settings().releaseSeconds, 20.0);
    QCOMPARE(capture->captureSettings().target, Target::Sky);
    QCOMPARE(capture->captureSettings().postSeconds, 5.0);
    QCOMPARE(capture->captureSettings().maxPostSeconds, 20.0);
    QVERIFY(!guiding->isEnabled());
    QCOMPARE(QSettings().value("moonShadows/detection/sigma").toDouble(), 14.0);
    QCOMPARE(QSettings().value("target").toInt(), 1);

    // A mask drawn on the sky, and a Sky K.
    panel->findChild<QToolButton*>("drawMask")->setChecked(true);
    QVERIFY(panel->addMaskRect(QRect(0, 400, 640, 80)));
    QCOMPARE(panel->settings().mask.count(), 1);
    sigma->setValue(9);

    chooseWatch(window, Watch::MoonFlashes);
    QCOMPARE(panel->settings().sigma, 7.0);
    QVERIFY(!panel->settings().darkening);
    QCOMPARE(panel->settings().maxPixels, 400);
    QCOMPARE(panel->settings().brighteningShare, 0.0);
    QVERIFY(panel->settings().mask.empty());
    QVERIFY(!panel->drawingMask());
    QCOMPARE(capture->captureSettings().target, Target::Moon);
    QCOMPARE(capture->captureSettings().maxPostSeconds, 10.0);
    QVERIFY(guiding->isEnabled());
    QCOMPARE(QSettings().value("sky/detection/sigma").toDouble(), 9.0);
    QCOMPARE(QSettings().value("sky/detection/mask").toString(), QString("0,400 640,400 640,480 0,480"));
    // Feature-72: the flashes keep a camera-fixed mask of their own (a sensor
    // defect here), and the shadows theirs.
    QVERIFY(panel->addMaskRect(QRect(100, 100, 4, 4)));
    QCOMPARE(panel->settings().mask.count(), 1);
    chooseWatch(window, Watch::MoonShadows);
    QCOMPARE(panel->settings().sigma, 14.0);
    QVERIFY(panel->settings().mask.empty());
    QCOMPARE(QSettings().value("detection/mask").toString(), QString("100,100 104,100 104,104 100,104"));

    chooseWatch(window, Watch::Sky);
    QCOMPARE(panel->settings().sigma, 9.0);
    QCOMPARE(panel->settings().mask.count(), 1);
    QVERIFY(panel->settings().mask.shapes()[0] == DetectionMask::rectangle(0, 400, 640, 80));
    QCOMPARE(QSettings().value("sky/watch").toString(), QString("fast"));
    auto* follower = panel->findChild<QDoubleSpinBox*>("followMaxExposure");
    QCOMPARE(follower->value(), 40.0); // Feature-35: the fast sky's follower stops at 40 ms.
    capture->findChild<QDoubleSpinBox*>("postSeconds")->setValue(6);

    // Feature-35: the slow sky keeps its own detection, capture and follower
    // settings, and the sky's mask is its own too.
    chooseWatch(window, Watch::SkySlow);
    QCOMPARE(panel->watch(), Watch::SkySlow);
    QVERIFY(!meteor->isVisibleTo(panel) && !meteor->isChecked());
    QCOMPARE(panel->target(), Target::Sky);
    QVERIFY(panel->findChild<QWidget*>("skySettings")->isVisibleTo(panel));
    QCOMPARE(panel->settings().sigma, 6.0);
    QCOMPARE(panel->settings().referenceTimeConstantSeconds, 10.0);
    QCOMPARE(panel->settings().releaseSeconds, 60.0);
    QVERIFY(panel->settings().mask.empty());
    QCOMPARE(capture->captureSettings().target, Target::Sky);
    QCOMPARE(capture->captureSettings().historySeconds, 20.0);
    QCOMPARE(capture->captureSettings().maxPostSeconds, 60.0);
    QCOMPARE(follower->value(), 2000.0);
    QVERIFY(!guiding->isEnabled());
    QCOMPARE(QSettings().value("sky/watch").toString(), QString("slow"));
    QCOMPARE(QSettings().value("sky/capture/post").toDouble(), 6.0);
    sigma->setValue(8);
    follower->setValue(1500);

    chooseWatch(window, Watch::Sky);
    QCOMPARE(panel->settings().sigma, 9.0);
    QCOMPARE(capture->captureSettings().postSeconds, 6.0);
    QCOMPARE(follower->value(), 40.0);
    chooseWatch(window, Watch::SkySlow);
    QCOMPARE(panel->settings().sigma, 8.0);
    QCOMPARE(follower->value(), 1500.0);
    QCOMPARE(QSettings().value("skySlow/detection/sigma").toDouble(), 8.0);
}
// Feature-36: with the slow sky watched and its time-lapse on, Monitoring
// keeps a frame every interval in the watch's timelapse folder and builds the
// video as it goes; stopping finishes it and records it in session.txt. The
// fast sky has no time-lapse.
void UiTest::theSlowSkyKeepsATimelapseWhileMonitoring()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* panel = window.findChild<DetectionPanel*>();
    auto* timelapse = panel->findChild<QCheckBox*>("watchTimelapse");
    auto* interval = panel->findChild<QSpinBox*>("watchTimelapseInterval");
    chooseWatch(window, Watch::Sky);
    QVERIFY(!timelapse->isVisibleTo(panel));
    chooseWatch(window, Watch::SkySlow);
    QVERIFY(timelapse->isVisibleTo(panel));
    QCOMPARE(interval->value(), 30);
    timelapse->setChecked(true);
    interval->setValue(1);
    QCOMPARE(QSettings().value("skySlow/timelapse/intervalSeconds").toInt(), 1);

    window.findChild<QPushButton*>("startButton")->click();
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    QTRY_VERIFY_WITH_TIMEOUT(monitoring->isEnabled(), 5000);
    monitoring->click();
    auto* mode = window.findChild<QLabel*>("captureModeLabel");
    // Set before Monitoring starts.
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING") && !timelapse->isEnabled(), 5000);
    QTRY_VERIFY2_WITH_TIMEOUT(mode->text().contains("Time-lapse: 3 frames kept, one every 1 s."), qPrintable(mode->text()), 10000);
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(!mode->text().contains("MONITORING") && timelapse->isEnabled(), 5000);

    const QString watch = latestWatch(eventsFolder(directory.path(), Target::Sky));
    const QDir folder(watch + "/timelapse");
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(folder.filePath("timelapse.txt")), 15000);
    QVERIFY(folder.entryList({"frame_*.png"}, QDir::Files).size() >= 3);
    QVERIFY(QFileInfo(folder.filePath("timelapse.mp4")).size() > 0);
    QVERIFY(text(folder.filePath("timelapse.txt")).contains("end_reason: monitoring stopped"));
    const QString session = watch + "/session.txt";
    QTRY_VERIFY_WITH_TIMEOUT(text(session).contains(" timelapse_stop frames="), 5000);
    QVERIFY(text(session).contains(" monitoring_start target=sky watch=sky_slow"));
    QVERIFY(text(session).contains(" timelapse_start interval_s=1 folder=timelapse"));
    QVERIFY(text(session).contains("video=timelapse/timelapse.mp4"));
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-148: the search for faint meteors belongs to the fast sky watch, starts off, and is
// set before Monitoring starts. Its line is there while it runs.
void UiTest::theSearchForFaintMeteorsIsABoxOfTheFastSkyWatch()
{
    QTemporaryDir directory;
    {
        MainWindow window(nullptr, directory.path());
        useSynthetic(window);
        auto* panel = window.findChild<DetectionPanel*>();
        auto* meteors = panel->findChild<QCheckBox*>("faintMeteors");
        auto* line = panel->findChild<QLabel*>("faintMeteorReading");
        QVERIFY(meteors && line);
        for (const Watch watch : {Watch::MoonFlashes, Watch::MoonShadows, Watch::SkySlow})
        {
            chooseWatch(window, watch);
            QVERIFY(!meteors->isVisibleTo(panel));
        }
        chooseWatch(window, Watch::Sky);
        QVERIFY(meteors->isVisibleTo(panel) && !meteors->isChecked() && meteors->isEnabled());
        QVERIFY(!line->isVisibleTo(panel));
        meteors->click();
        QVERIFY(QSettings().value("sky/faintMeteors").toBool());

        window.findChild<QPushButton*>("startButton")->click();
        auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
        QTRY_VERIFY_WITH_TIMEOUT(monitoring->isEnabled(), 5000);
        monitoring->click();
        QTRY_VERIFY_WITH_TIMEOUT(line->isVisibleTo(panel) && line->text().startsWith("Faint meteors: "), 8000);
        QVERIFY(!meteors->isEnabled());
        monitoring->click();
        QTRY_VERIFY_WITH_TIMEOUT(meteors->isEnabled() && !line->isVisibleTo(panel), 8000);
        QVERIFY(QFile::exists(latestWatch(eventsFolder(directory.path(), Target::Sky)) + "/faint_meteors.txt"));
        window.findChild<QPushButton*>("stopButton")->click();
    }
    // The choice stays.
    MainWindow again(nullptr, directory.path());
    QVERIFY(again.findChild<DetectionPanel*>()->findChild<QCheckBox*>("faintMeteors")->isChecked());
    QSettings().remove("sky/faintMeteors");
}

// Feature-100: with the faint search ticked, Monitoring the Moon's flashes
// writes the list beside the clips. It starts on, and only that watch has it.
void UiTest::theFaintSearchWritesItsListWhileMonitoring()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* panel = window.findChild<DetectionPanel*>();
    auto* faint = panel->findChild<QCheckBox*>("faintSearch");
    QVERIFY(faint);
    chooseWatch(window, Watch::Sky);
    QVERIFY(!faint->isVisibleTo(panel));
    chooseWatch(window, Watch::MoonFlashes);
    QVERIFY(faint->isVisibleTo(panel) && faint->isChecked());
    faint->setChecked(false);
    QVERIFY(!QSettings().value("moon/faintSearch", true).toBool());
    faint->setChecked(true);
    QVERIFY(QSettings().value("moon/faintSearch").toBool());

    window.findChild<QPushButton*>("startButton")->click();
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    QTRY_VERIFY_WITH_TIMEOUT(monitoring->isEnabled(), 5000);
    monitoring->click();
    auto* mode = window.findChild<QLabel*>("captureModeLabel");
    // Set before Monitoring starts.
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING") && !faint->isEnabled(), 5000);
    QTest::qWait(2500);
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(!mode->text().contains("MONITORING") && faint->isEnabled(), 5000);
    window.findChild<QPushButton*>("stopButton")->click();

    const QString watch = latestWatch(eventsFolder(directory.path(), Target::Moon));
    QVERIFY(text(watch + "/session.txt").contains(" faint_search_start"));
    const QString list = watch + "/faint/faint.txt";
    QTRY_VERIFY_WITH_TIMEOUT(text(list).contains(" end searched_frames="), 10000);
    QVERIFY(text(list).contains("Each find has a clip"));
}

// The disk reserve stops clips, recordings and time-lapses before the drive
// fills. It starts at 10 GiB for each target, and a changed value is kept for
// that target the next time the program opens.
void UiTest::diskReserveStartsAtTenGiBAndIsRemembered()
{
    QTemporaryDir directory;
    constexpr uint64_t kGiB = uint64_t{1024} * 1024 * 1024;
    {
        MainWindow window(nullptr, directory.path());
        auto* capture = window.findChild<CaptureStorageDialog*>();
        auto* reserve = capture->findChild<QDoubleSpinBox*>("diskReserveGiB");
        QCOMPARE(reserve->value(), 10.0);
        reserve->setValue(25);
        QCOMPARE(capture->captureSettings().diskReserveBytes, 25 * kGiB);
        // Feature-106: clips of a recording have their video unless it is turned off, for each watch apart.
        QVERIFY(capture->captureSettings().recordingClipVideo);
        capture->findChild<QCheckBox*>("recordingClipVideo")->setChecked(false);

        chooseWatch(window, Watch::Sky);
        QCOMPARE(reserve->value(), 10.0);
        QVERIFY(capture->captureSettings().recordingClipVideo);
        reserve->setValue(0);
        QCOMPARE(reserve->text(), QString("None"));
        QCOMPARE(capture->captureSettings().diskReserveBytes, uint64_t{0});
    }
    MainWindow window(nullptr, directory.path());
    auto* capture = window.findChild<CaptureStorageDialog*>();
    QCOMPARE(capture->captureSettings().target, Target::Sky);
    QCOMPARE(capture->captureSettings().diskReserveBytes, uint64_t{0});
    chooseWatch(window, Watch::MoonFlashes);
    QCOMPARE(capture->captureSettings().diskReserveBytes, 25 * kGiB);
    QVERIFY(!capture->captureSettings().recordingClipVideo);
}

// The controls whose text is cut off: drawn narrower or lower than their
// minimum size hint. Labels that shorten themselves with "…" and wrapping
// labels report a minimum that fits. A spin box's own text field is checked
// as part of the spin box.
static QStringList squeezedControls(QWidget& root)
{
    QStringList squeezed;
    for (QWidget* widget : root.findChildren<QWidget*>())
    {
        if (!widget->isVisible() || widget->window() != &root) continue;
        if (qobject_cast<QLineEdit*>(widget) && qobject_cast<QAbstractSpinBox*>(widget->parentWidget())) continue;
        const bool control = qobject_cast<QAbstractButton*>(widget) || qobject_cast<QLabel*>(widget)
            || qobject_cast<QComboBox*>(widget) || qobject_cast<QAbstractSpinBox*>(widget)
            || qobject_cast<QLineEdit*>(widget);
        if (!control) continue;
        const QSize need = widget->minimumSizeHint();
        if (widget->width() + 1 >= need.width() && widget->height() + 1 >= need.height()) continue;
        QString text;
        if (auto* button = qobject_cast<QAbstractButton*>(widget)) text = button->text();
        else if (auto* label = qobject_cast<QLabel*>(widget)) text = label->text();
        else if (auto* combo = qobject_cast<QComboBox*>(widget)) text = combo->currentText();
        else if (auto* spin = qobject_cast<QAbstractSpinBox*>(widget)) text = spin->text();
        squeezed << QString("%1 '%2' \"%3\" %4x%5, needs %6x%7")
            .arg(widget->metaObject()->className(), widget->objectName(), text.left(40))
            .arg(widget->width()).arg(widget->height()).arg(need.width()).arg(need.height());
    }
    return squeezed;
}

// Feature-23: a maximised window on a small laptop, 1366 x 768 at 100 %, and
// 1920 x 1200 at 125 % (1536 x 960 logical pixels), less the title bar and
// task bar. A camera is chosen, so its dock is open on the left, and the
// testing tools are on, which adds the most controls. Every dock tab is
// shown in turn.
void UiTest::everyControlFitsOnASmallLaptopScreen()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
    window.findChild<QAction*>("testingToolsAction")->setChecked(true);
    chooseSource(window, "zwo");
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.findChild<QToolButton*>("toolCameraButton")->click();
    QVERIFY(window.findChild<QDockWidget*>("cameraDock")->isVisible());
    // Feature-73. Both tabs fit without horizontal scrolling.
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* tool = window.findChild<QDialog*>("measureWindow");
    auto* scroll = tool->findChild<QScrollArea*>();
    tool->resize(480, 530);
    for (int tab : {1, 0})
    {
        tool->findChild<QTabWidget*>("measureTabs")->setCurrentIndex(tab);
        QApplication::processEvents();
        QVERIFY(!scroll->horizontalScrollBar()->isVisible());
    }
    QStringList problems;
    for (const QSize size : {QSize(1366, 700), QSize(1536, 880)})
    {
        window.resize(size);
        for (const char* modeBtn : {"workspaceFlashesButton", "workspaceTimelapseButton"})
        {
            window.findChild<QToolButton*>(modeBtn)->click();
            QApplication::processEvents();
            const QString where = QString("%1x%2, %3: ").arg(size.width()).arg(size.height()).arg(modeBtn);
            if (window.size() != size)
                problems << where + QString("the window cannot be smaller than %1x%2").arg(window.width()).arg(window.height());
            for (const QString& problem : squeezedControls(window))
                problems << where + problem;
            if (auto* badge = window.findChild<QLabel*>("captureModeLabel"))
                if (badge->width() < 112)
                    problems << where + QString("captureModeLabel too narrow for MONITORING (%1 px)").arg(badge->width());
        }
    }
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    // The window itself can be made well narrower than a laptop screen, for
    // every watch: it can be resized in width, not only in height.
    // Also verify no dock QScrollArea overflows horizontally (including Sky
    // with "Follow the sky's brightness" expanded and SkySlow).
    auto checkNoHorizontalOverflow = [&](const QString& tag) {
        for (QDockWidget* dock : window.findChildren<QDockWidget*>())
        {
            if (dock->isHidden()) continue;
            dock->raise();
            QApplication::processEvents();
            for (QScrollArea* scroll : dock->findChildren<QScrollArea*>())
            {
                if (!scroll->isVisible() || !scroll->widget()) continue;
                if (scroll->horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff)
                    problems << tag + QString(" %1 allows horizontal scrollbar").arg(dock->objectName());
                if (scroll->widget()->width() > scroll->viewport()->width() + 1)
                    problems << tag + QString(" %1 content overflows viewport (%2 > %3)")
                        .arg(dock->objectName()).arg(scroll->widget()->width()).arg(scroll->viewport()->width());
            }
        }
    };
    window.resize(1366, 700);
    for (const Watch watch : {Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky, Watch::SkySlow})
    {
        emit window.findChild<DetectionPanel*>()->watchRequested(watch);
        if (watch == Watch::Sky)
            window.findChild<QCheckBox*>("followSky")->setChecked(true);
        QApplication::processEvents();
        checkNoHorizontalOverflow(QString("1366x700 %1:").arg(watchName(watch)));
    }
    for (const Watch watch : {Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky})
    {
        emit window.findChild<DetectionPanel*>()->watchRequested(watch);
        window.resize(400, 300);
        QApplication::processEvents();
        if (window.width() > 1150)
            problems << QString("%1: the window cannot be narrower than %2 px").arg(watchName(watch)).arg(window.width());
    }
    problems.removeDuplicates();
    for (const QString& problem : problems) qWarning().noquote() << problem;
    QVERIFY2(problems.isEmpty(), qPrintable(QString("%1 problems").arg(problems.size())));
}

// Feature-31 (after Feature-22): darkening is the shadows' watch and only
// theirs, the brightness ceiling the flashes' only, whatever was saved.
void UiTest::batchScansOnlyTheSelectedRecordings()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath("first night"));
    QVERIFY(root.mkpath("second night"));
    const auto selected = root.filePath("first night/moon.ser");
    {
        QFile file(selected);
        QVERIFY(file.open(QIODevice::ReadWrite));
        Frame frame;
        frame.width = 64;
        frame.height = 48;
        frame.data.assign(64 * 48, 10);
        frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
        QString error;
        SerWriter writer(file);
        QVERIFY2(writer.start(frame, "TEST: batch recording", error), qPrintable(error));
        for (int i = 0; i < 10; ++i)
        {
            QVERIFY2(writer.append(frame, error), qPrintable(error));
            frame.timestamp += std::chrono::milliseconds{100};
            ++frame.frameIndex;
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    QVERIFY(QFile::copy(selected, root.filePath("second night/moon.ser")));
    const auto destination = root.filePath("batch output");
    MainWindow window(nullptr, destination);
    window.show();
    auto* entry = window.findChild<QAction*>("batchScanAction");
    QVERIFY(entry);
    entry->trigger();
    auto* dialog = window.findChild<BatchScanDialog*>("batchScanDialog");
    QVERIFY(dialog);
    dialog->findChild<QLineEdit*>("batchInputRoot")->setText(root.path());
    dialog->findChild<QLineEdit*>("batchOutputFolder")->setText(destination);
    dialog->findChild<QCheckBox*>("batchOpenWhenFinished")->setChecked(false);
    auto* tree = dialog->findChild<QTreeWidget*>("batchRecordingTree");
    dialog->findChild<QPushButton*>("batchListRecordings")->click();
    QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(), 2, 10000);
    QCOMPARE(tree->topLevelItem(0)->child(0)->text(0), QString("moon.ser"));
    QVERIFY(tree->topLevelItem(0)->child(0)->text(1).contains("Mono8"));
    QCOMPARE(tree->topLevelItem(1)->checkState(0), Qt::Checked);
    tree->topLevelItem(1)->setCheckState(0, Qt::Unchecked);
    auto* start = dialog->findChild<QPushButton*>("batchStartScan");
    QVERIFY(start->isEnabled());
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog->findChild<QPushButton*>("batchOpenReport")->isEnabled(), 10000);
    const auto report = QJsonDocument::fromJson(text(destination + "/batch_summary.json").toUtf8()).object();
    const auto rows = report.value("recordings").toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0).toObject().value("input_path").toString(), selected);
    QVERIFY(text(destination + "/batch_report.html").contains("recording-reports/"));
}

void UiTest::batchRerunsCandidatesWithReusedKAndFreshFolder()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath("recordings"));
    const auto writeClip = [&](const QString& filePath, bool withFlash) {
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::ReadWrite));
        Frame frame;
        frame.width = 64;
        frame.height = 48;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        frame.data.assign(64 * 48, 20);
        frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
        QString error;
        SerWriter writer(file);
        QVERIFY2(writer.start(frame, "TEST: batch rerun", error), qPrintable(error));
        for (int f = 0; f < 120; ++f)
        {
            frame.data.assign(64 * 48, 20);
            if (withFlash && (f == 90 || f == 91))
            {
                for (int y = 20; y < 25; ++y)
                    for (int x = 28; x < 33; ++x)
                        frame.data[static_cast<size_t>(y) * 64 + x] = 200;
            }
            QVERIFY2(writer.append(frame, error), qPrintable(error));
            frame.timestamp += std::chrono::milliseconds{33};
            ++frame.frameIndex;
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    };
    const QString flashFile = root.filePath("recordings/a_flash.ser");
    const QString quietFile = root.filePath("recordings/b_quiet.ser");
    writeClip(flashFile, true);
    writeClip(quietFile, false);

    const QString outputRoot = root.filePath("out");
    MainWindow window(nullptr, outputRoot);
    window.show();
    window.findChild<QAction*>("batchScanAction")->trigger();
    auto* dialog = window.findChild<BatchScanDialog*>("batchScanDialog");
    QVERIFY(dialog);
    dialog->findChild<QLineEdit*>("batchInputRoot")->setText(root.filePath("recordings"));
    dialog->findChild<QCheckBox*>("batchOpenWhenFinished")->setChecked(false);
    auto* tree = dialog->findChild<QTreeWidget*>("batchRecordingTree");
    dialog->findChild<QPushButton*>("batchListRecordings")->click();
    QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(), 1, 10000);
    QCOMPARE(tree->topLevelItem(0)->childCount(), 2);

    // Pass 1: scan-only using the default auto-generated output folder.
    auto* outputEdit = dialog->findChild<QLineEdit*>("batchOutputFolder");
    const QString pass1Dir = QDir::fromNativeSeparators(outputEdit->text());
    auto* start = dialog->findChild<QPushButton*>("batchStartScan");
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog->findChild<QPushButton*>("batchOpenReport")->isEnabled(), 15000);
    QVERIFY(QFileInfo::exists(pass1Dir + "/batch_summary.json"));
    QVERIFY(text(pass1Dir + "/batch_report.html").contains("Open SER"));

    // Tree status shows candidate results, and quick selection picks only the flash file.
    auto* selectCandidates = dialog->findChild<QPushButton*>("batchSelectCandidates");
    QVERIFY(selectCandidates->isEnabled());
    selectCandidates->click();
    QCOMPARE(tree->topLevelItem(0)->child(0)->checkState(0), Qt::Checked);
    QCOMPARE(tree->topLevelItem(0)->child(1)->checkState(0), Qt::Unchecked);
    QVERIFY(tree->topLevelItem(0)->child(0)->text(5).contains("1 candidate"));
    QVERIFY(tree->topLevelItem(0)->child(1)->text(5).contains("0 candidates"));

    // Pass 2: enable Reuse K and Save clips without manually changing Output folder.
    auto* reuseK = dialog->findChild<QCheckBox*>("batchReuseLastK");
    auto* saveClips = dialog->findChild<QCheckBox*>("batchSaveClips");
    QVERIFY(reuseK->isEnabled());
    reuseK->setChecked(true);
    // Features 105 and 106: both belong to the evidence, so they wait for it.
    auto* clipVideo = dialog->findChild<QCheckBox*>("batchClipVideo");
    auto* faintSearch = dialog->findChild<QCheckBox*>("batchFaintSearch");
    QVERIFY(clipVideo && clipVideo->isChecked() && !clipVideo->isEnabled());
    QVERIFY(faintSearch && faintSearch->isChecked() && !faintSearch->isEnabled());
    saveClips->setChecked(true);
    QVERIFY(clipVideo->isEnabled() && faintSearch->isEnabled());
    clipVideo->setChecked(false);
    dialog->findChild<QDoubleSpinBox*>("batchPointWidth")->setValue(3.3);
    // The mask that is drawn in the main window can be copied.
    DetectionSettings drawn = savedDetectionSettings(Watch::MoonFlashes);
    drawn.mask = DetectionMask({DetectionMask::rectangle(0, 0, 2, 2)});
    saveDetectionSettings(Watch::MoonFlashes, drawn);
    dialog->findChild<QPushButton*>("batchUseDrawnMask")->click();
    QCOMPARE(dialog->findChild<QLineEdit*>("batchMask")->text(), QString::fromStdString(drawn.mask.text()));
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog->findChild<QPushButton*>("batchOpenReport")->isEnabled(), 15000);

    const QString pass2Dir = QDir::fromNativeSeparators(outputEdit->text());
    QVERIFY(pass2Dir != pass1Dir);
    QVERIFY(QFileInfo::exists(pass1Dir + "/batch_summary.json"));
    const QJsonObject pass2 = QJsonDocument::fromJson(text(pass2Dir + "/batch_summary.json").toUtf8()).object();
    const QJsonArray rows = pass2.value("recordings").toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0).toObject().value("input_path").toString(), flashFile);
    QCOMPARE(rows.at(0).toObject().value("reused_k").toBool(), true);
    QCOMPARE(rows.at(0).toObject().value("clips_saved").toInt(), 1);
    QCOMPARE(pass2.value("detection").toObject().value("mask").toString(), QString::fromStdString(drawn.mask.text()));
    QCOMPARE(pass2.value("faint_search_enabled").toBool(), true);
    QCOMPARE(pass2.value("point_width_px").toDouble(), 3.3);
    QCOMPARE(pass2.value("capture").toObject().value("recordingClipVideo").toBool(true), false);
}

void UiTest::darkeningIsForTheMoonOnly()
{
    DetectionPanel panel;
    auto* advToggle = panel.findChild<QToolButton*>("advancedDetectionToggle");
    auto* share = panel.findChild<QDoubleSpinBox*>("darkeningShare");
    auto* ceiling = panel.findChild<QDoubleSpinBox*>("detectionIgnoreAbove");
    auto* lunarArtifacts = panel.findChild<QCheckBox*>("filterLunarArtifacts");
    auto* motion = panel.findChild<QCheckBox*>("enhancedShadows");
    auto* stabilize = panel.findChild<QCheckBox*>("stabilizeDetection");
    QVERIFY(motion && stabilize);
    auto* enhanced = panel.findChild<QCheckBox*>("enhancedFlashes");
    auto* score = panel.findChild<QDoubleSpinBox*>("minFlashScore");
    QVERIFY(advToggle && share && ceiling && lunarArtifacts && enhanced && score);
    QVERIFY(!panel.findChild<QCheckBox*>("darkeningTrigger")); // No longer a choice of its own.
    // Feature-112: the three checks and what they share are together, with the advanced section closed.
    if (advToggle->isChecked()) advToggle->click();
    panel.setWatch(Watch::MoonFlashes);
    panel.setSettings(defaultDetectionSettings(Watch::MoonFlashes));
    const auto top = [&](const char* name) {
        auto* widget = panel.findChild<QWidget*>(name);
        return widget && widget->isVisibleTo(&panel) ? widget->mapTo(&panel, QPoint()).y() : -1;
    };
    panel.resize(420, 1600);
    panel.show();
    const std::vector<int> order{top("standardCheckText"), top("detectionSigma"), top("detectionMinPixels"), top("stabilizeDetection"),
        top("enhancedFlashes"), top("faintSearch"), top("detectionIgnoreAbove"), top("detectionIgnoreMargin")};
    QVERIFY(order.front() >= 0 && std::is_sorted(order.begin(), order.end(), std::less_equal<>()));
    if (!advToggle->isChecked()) advToggle->click();

    // The window sends every change to the running camera. Switching must not send the settings of the watch that is left.
    {
        DetectionSettings mine = defaultDetectionSettings(Watch::MoonFlashes);
        mine.sigma = 7.5;
        mine.stabilizeDetection = true;
        const QSignalSpy changed(&panel, &DetectionPanel::settingsChanged);
        for (const Watch next : {Watch::Sky, Watch::MoonShadows, Watch::MoonFlashes, Watch::SkySlow, Watch::MoonFlashes})
        {
            panel.setSettings(mine);
            panel.setWatch(next);
            QCOMPARE(changed.count(), 0);
        }
    }

    panel.setWatch(Watch::MoonShadows);
    panel.setSettings(defaultDetectionSettings(Watch::MoonShadows));
    QVERIFY(share->isVisibleTo(&panel) && !ceiling->isVisibleTo(&panel));
    QVERIFY(panel.settings().darkening);
    QCOMPARE(panel.settings().sigma, 12.0);
    QCOMPARE(panel.settings().ignoreAboveShare, 0.0);
    QVERIFY(!enhanced->isVisibleTo(&panel) && !score->isVisibleTo(&panel));
    QVERIFY(!panel.findChild<QWidget*>("standardCheckText")->isVisibleTo(&panel) && !panel.findChild<QWidget*>("faintCheck")->isVisibleTo(&panel));
    QVERIFY(motion->isVisibleTo(&panel) && !motion->isChecked());
    motion->click();
    QVERIFY(stabilize->isChecked());
    QVERIFY(panel.settings().enhancedShadows && panel.settings().stabilizeDetection);
    stabilize->click();
    QVERIFY(!motion->isChecked() && !panel.settings().enhancedShadows);
    QVERIFY(lunarArtifacts->isVisibleTo(&panel));
    QVERIFY(lunarArtifacts->isChecked()); // Feature-85: on for a new setup.
    lunarArtifacts->click();
    QVERIFY(!panel.settings().filterLunarArtifacts);

    // Flashes: an older Moon setting with darkening on is the flashes' now, without it.
    panel.setWatch(Watch::MoonFlashes);
    DetectionSettings old = defaultDetectionSettings(Target::Moon);
    old.darkening = true;
    old.darkeningShare = 0.05;
    old.filterLunarArtifacts = true;
    old.enhancedShadows = true;
    panel.setSettings(old);
    QVERIFY(!share->isVisibleTo(&panel) && ceiling->isVisibleTo(&panel));
    QVERIFY(!panel.settings().darkening);
    QVERIFY(!motion->isVisibleTo(&panel) && !panel.settings().enhancedShadows);
    QVERIFY(!lunarArtifacts->isVisibleTo(&panel));
    QVERIFY(!panel.settings().filterLunarArtifacts);
    QVERIFY(enhanced->isVisibleTo(&panel) && !score->isVisibleTo(&panel));
    QCOMPARE(panel.settings().minFlashScore, 20.0);
    enhanced->click();
    QVERIFY(score->isVisibleTo(&panel));
    score->setValue(17.25);
    QVERIFY(panel.settings().enhancedFlashes);
    QCOMPARE(panel.settings().minFlashScore, 17.25);
    QCOMPARE(panel.settings().darkeningShare, 0.0);
    ceiling->setValue(40);
    QCOMPARE(panel.settings().ignoreAboveShare, 0.4);

    panel.setWatch(Watch::Sky);
    DetectionSettings saved = defaultDetectionSettings(Target::Sky);
    saved.darkening = true;
    saved.darkeningShare = 0.05;
    QVERIFY(!panel.settings().enhancedFlashes);
    QVERIFY(!enhanced->isVisibleTo(&panel) && !score->isVisibleTo(&panel));
    panel.setSettings(saved);
    QVERIFY(!share->isVisibleTo(&panel) && !ceiling->isVisibleTo(&panel));
    QVERIFY(!panel.settings().darkening);
    QCOMPARE(panel.settings().darkeningShare, 0.0);
    QCOMPARE(panel.settings().ignoreAboveShare, 0.0);
}

// Feature-45: in the shadows' watch the controls at the top are the dark
// patch limits and the readouts show falls. The bright limits, which have no
// control there, keep their values.
void UiTest::shadowsUseTheLimitsAtTheTop()
{
    DetectionPanel panel;
    auto* minimum = panel.findChild<QSpinBox*>("detectionMinPixels");
    auto* maximum = panel.findChild<QSpinBox*>("detectionMaxPixels");
    auto* box = panel.findChild<QDoubleSpinBox*>("detectionMaxBoxRatio");
    QVERIFY(minimum && maximum && box);
    QVERIFY(!panel.findChild<QSpinBox*>("detectionMaxDarkPixels"));
    QVERIFY(!panel.findChild<QDoubleSpinBox*>("detectionMaxDarkBoxRatio"));
    QVERIFY(!panel.findChild<QLabel*>("darkReading"));

    panel.setWatch(Watch::MoonShadows);
    panel.setSettings(defaultDetectionSettings(Watch::MoonShadows));
    QCOMPARE(maximum->value(), 20000);
    QCOMPARE(box->value(), 10.0);
    QVERIFY(maximum->toolTip().contains("shadow"));
    maximum->setValue(5000);
    box->setValue(8);
    QCOMPARE(panel.settings().maxDarkPixels, 5000);
    QCOMPARE(panel.settings().maxDarkBoxRatio, 8.0);
    QCOMPARE(panel.settings().maxPixels, 400);
    QCOMPARE(panel.settings().maxPatchBoxRatio, 4.0);
    // Only the dark maximum limits the minimum here, not the bright one.
    minimum->setValue(500);
    QCOMPARE(panel.settings().minPixels, 500);
    QVERIFY(panel.settings().valid());
    // A maximum set below the minimum takes the minimum with it.
    maximum->setValue(300);
    QCOMPARE(panel.settings().minPixels, 300);
    QCOMPARE(panel.settings().maxDarkPixels, 300);
    QCOMPARE(panel.settings().maxPixels, 400);

    DetectionView view;
    view.summary.ready = true;
    view.summary.settings = panel.settings();
    view.summary.peakSigma = 15;
    panel.setView(view);
    auto* reading = panel.findChild<QLabel*>("sigmaReading");
    QVERIFY2(reading->text().startsWith("Deepest fall 15.0 / K 12.0"), qPrintable(reading->text()));
    QVERIFY(panel.findChild<QLabel*>("detectionState")->text().contains("Deepest fall ("));

    // The flashes: the same controls are the bright limits again.
    panel.setWatch(Watch::MoonFlashes);
    panel.setSettings(defaultDetectionSettings(Watch::MoonFlashes));
    QCOMPARE(maximum->value(), 400);
    QCOMPARE(box->value(), 4.0);
    QVERIFY(!maximum->toolTip().contains("shadow"));
    view.summary.settings = panel.settings();
    panel.setView(view);
    QVERIFY2(reading->text().startsWith("Peak 15.0 / K 6.0"), qPrintable(reading->text()));
}

// Feature-24: every control in the window and its docks explains itself:
// a tool tip, the same text as What's This, and a ⓘ on the label naming it.
// Checked for both targets with a camera chosen and the testing tools on.
// Feature-47: Session → Status on your phone opens the dialog; the page is off
// until the observer turns it on, so no window ever listens unasked. (Turning
// it on is checked in the remote suite, on the loopback only.)
void UiTest::thePhoneStatusPageIsOffUntilAsked()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
    QAction* action = window.findChild<QAction*>("remoteStatusAction");
    QVERIFY(action && !action->toolTip().isEmpty());
    action->trigger();
    auto* dialog = window.findChild<QDialog*>("remoteStatusDialog");
    QVERIFY(dialog && dialog->isVisible());
    auto* toggle = dialog->findChild<QPushButton*>("remoteToggleButton");
    auto* autoStart = dialog->findChild<QCheckBox*>("remoteAutoStart");
    QVERIFY(toggle && autoStart);
    QCOMPARE(toggle->text(), QString("Start status page"));
    QVERIFY(!autoStart->isChecked());
    QCOMPARE(dialog->findChild<QSpinBox*>("remotePort")->value(), 8080);
    QVERIFY(dialog->findChild<QLabel*>("remoteState")->text().startsWith("Off"));
    QVERIFY(dialog->findChild<QLabel*>("remoteQrCode")->isHidden());
    // A key is made once and kept; legacy remote/enabled does not auto-start the server.
    const QString key = QSettings().value("remote/key").toString();
    QCOMPARE(key.size(), 12);
    QVERIFY(!QSettings().value("remote/autoStart", false).toBool());

    // Ticking auto-start persists the preference without starting the server right now.
    autoStart->setChecked(true);
    QVERIFY(QSettings().value("remote/autoStart", false).toBool());
    QCOMPARE(toggle->text(), QString("Start status page"));
    QVERIFY(dialog->findChild<QLabel*>("remoteState")->text().startsWith("Off"));
    QVERIFY(dialog->findChild<QLabel*>("remoteQrCode")->isHidden());
    autoStart->setChecked(false);
    QVERIFY(!QSettings().value("remote/autoStart", false).toBool());

    QSettings().setValue("remote/enabled", true);
    MainWindow again(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
    QCOMPARE(QSettings().value("remote/key").toString(), key);
    QVERIFY(!QSettings().value("remote/autoStart", false).toBool());
    dialog->close();

    // Verify Start/Stop button, auto-start independence, and bind-error recovery via a stub apply.
    RemoteStatusDialog::Settings lastApplied;
    QString nextError;
    RemoteStatusDialog stub({false, false, 8080, key}, [&](const RemoteStatusDialog::Settings& s) {
        lastApplied = s;
        return nextError;
    });
    auto* stubToggle = stub.findChild<QPushButton*>("remoteToggleButton");
    auto* stubAuto = stub.findChild<QCheckBox*>("remoteAutoStart");
    auto* stubState = stub.findChild<QLabel*>("remoteState");
    QVERIFY(stubToggle && stubAuto && stubState);
    QCOMPARE(stubToggle->text(), QString("Start status page"));

    stubToggle->click();
    QVERIFY(lastApplied.enabled && !lastApplied.autoStart);
    QCOMPARE(stubToggle->text(), QString("Stop status page"));

    stubAuto->setChecked(true);
    QVERIFY(lastApplied.enabled && lastApplied.autoStart);
    QCOMPARE(stubToggle->text(), QString("Stop status page"));

    stubToggle->click();
    QVERIFY(!lastApplied.enabled && lastApplied.autoStart);
    QCOMPARE(stubToggle->text(), QString("Start status page"));
    QVERIFY(stubState->text().contains("start automatically"));

    nextError = "port 8080: address in use";
    stubToggle->click();
    QCOMPARE(stubToggle->text(), QString("Start status page"));
    QVERIFY(stubState->text().contains("Not running:"));
    QVERIFY(stubState->text().contains("address in use"));
}

void UiTest::everyControlHasHelp()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
    window.findChild<QAction*>("testingToolsAction")->setChecked(true);
    chooseSource(window, "zwo");
    QVERIFY(window.findChild<QAction*>("whatsThisAction"));
    QAction* batchScan = window.findChild<QAction*>("batchScanAction");
    QVERIFY(batchScan && !batchScan->toolTip().isEmpty());
    batchScan->trigger();
    auto* batch = window.findChild<BatchScanDialog*>("batchScanDialog");
    QVERIFY(batch);
    QStringList missing;
    for (const Watch watch : {Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky})
    {
        chooseWatch(window, watch);
        for (QWidget* widget : window.findChildren<QWidget*>())
        {
            // Include the main window, Measure, Capture & storage, batch scan, and floating tool docks.
            const QString winName = widget->window() ? widget->window()->objectName() : QString();
            const bool ours = widget->window() == &window
                || winName == "measureWindow"
                || winName == "captureStorageDialog"
                || winName == "batchScanDialog"
                || winName == "displayDock"
                || winName == "guidingDock"
                || winName == "cameraDock";
            if (!ours || widget->objectName().startsWith("qt_")) continue;
            if (qobject_cast<QScrollBar*>(widget) || qobject_cast<QTabBar*>(widget->parentWidget())) continue;
            if (qobject_cast<QLineEdit*>(widget) && (qobject_cast<QAbstractSpinBox*>(widget->parentWidget())
                    || qobject_cast<QComboBox*>(widget->parentWidget()))) continue;
            const bool control = qobject_cast<QAbstractButton*>(widget) || qobject_cast<QComboBox*>(widget)
                || qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QAbstractSlider*>(widget)
                || qobject_cast<QLineEdit*>(widget);
            if (!control) continue;
            if (widget->toolTip().isEmpty() || widget->whatsThis().isEmpty())
            {
                QString text;
                if (auto* button = qobject_cast<QAbstractButton*>(widget)) text = button->text();
                missing << QString("%1 '%2' \"%3\" in %4").arg(widget->metaObject()->className(), widget->objectName(), text,
                    widget->parentWidget() ? widget->parentWidget()->objectName() : QString());
            }
        }
    }
    missing.removeDuplicates();
    for (const QString& line : missing) qWarning().noquote() << "no help:" << line;
    QVERIFY2(missing.isEmpty(), qPrintable(QString("%1 controls without help").arg(missing.size())));

    // The label naming a camera control and a top-row label carry the ⓘ.
    QLabel* gain = nullptr;
    for (QLabel* label : window.findChildren<QLabel*>())
        if (label->text().startsWith("Gain ")) gain = label;
    QVERIFY(gain && gain->text().contains("ⓘ"));
    auto* fps = window.findChild<QLabel*>("fpsLabel");
    QVERIFY(fps->text().contains("ⓘ"));
    QVERIFY(fps->text().startsWith("Target FPS:"));
    emit fps->linkActivated("help");
    QWhatsThis::hideText();

    // The batch dialog's form labels carry the ⓘ, and the patch controls'
    // help follows its own watch.
    QLabel* batchK = nullptr;
    for (QLabel* label : batch->findChildren<QLabel*>())
        if (label->text().startsWith("Sensitivity K ")) batchK = label;
    QVERIFY(batchK && batchK->text().contains("ⓘ"));
    auto* batchWatch = batch->findChild<QComboBox*>("batchWatch");
    auto* batchKBox = qobject_cast<QDoubleSpinBox*>(batchK->buddy());
    QVERIFY(batchKBox && batchKBox->whatsThis().contains("rises"));
    batchWatch->setCurrentIndex(1);
    QVERIFY(batchKBox->toolTip().contains("falls") && batchKBox->whatsThis() == batchKBox->toolTip());
    batch->close();

    auto* measureButton = window.findChild<QToolButton*>("previewMeasure");
    QVERIFY(measureButton && !measureButton->icon().isNull());

    auto* followCheck = window.findChild<QCheckBox*>("followSky");
    auto* followHelp = window.findChild<QLabel*>("followSkyHelp");
    auto* followControls = window.findChild<QWidget*>("followControls");
    QVERIFY(followCheck && followHelp && followControls);
    QVERIFY(followHelp->text().contains("ⓘ"));
    const QString followTip = followCheck->toolTip();
    for (const char* rule : {"between 8% and 30%", "for 60 s", "toward 15%", "up to 2×", "at least 120 s apart"})
        QVERIFY2(followTip.contains(rule), qPrintable(QString("followSky: %1").arg(rule)));
    QVERIFY(!followCheck->isChecked());
    QVERIFY(followControls->isHidden());
    followCheck->setChecked(true);
    QVERIFY(!followControls->isHidden());
    followCheck->setChecked(false);
    QVERIFY(followControls->isHidden());

    bool minExposureHasHelp = false;
    bool maxExposureHasHelp = false;
    for (QLabel* label : window.findChildren<QLabel*>())
    {
        minExposureHasHelp |= label->text().startsWith("Min exposure <a") && label->text().contains("ⓘ");
        maxExposureHasHelp |= label->text().startsWith("Max exposure <a") && label->text().contains("ⓘ");
    }
    QVERIFY(minExposureHasHelp && maxExposureHasHelp);
}

// A number box is never capped narrower than its widest value with its
// suffix ("40.00 ms" was cut to "40.00 r" in the sky's exposure follower).
void UiTest::numberBoxesFitTheirWidestValue()
{
    // Checked in the tests' Fusion style and in Windows 11's, whose boxes are
    // wider and which the observer sees.
    const QString testsStyle = QApplication::style()->name();
    QStringList clipped;
    for (const QString& style : {QString("fusion"), QString("windows11")})
    {
        if (!QStyleFactory::keys().contains(style, Qt::CaseInsensitive)) continue;
        QApplication::setStyle(style);
        QTemporaryDir directory;
        MainWindow window(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
        window.findChild<QAction*>("testingToolsAction")->setChecked(true);
        chooseSource(window, "zwo");
        for (QAbstractSpinBox* box : window.findChildren<QAbstractSpinBox*>())
            if (box->maximumWidth() < box->sizeHint().width())
                clipped << QString("%1, %2: at most %3 px, needs %4").arg(style, box->objectName())
                               .arg(box->maximumWidth()).arg(box->sizeHint().width());
    }
    QApplication::setStyle(testsStyle);
    for (const QString& line : clipped) qWarning().noquote() << "clipped:" << line;
    QVERIFY2(clipped.isEmpty(), qPrintable(QString("%1 number boxes narrower than their values").arg(clipped.size())));
}

// Feature-73. An L-shaped area excludes the missing corner. Its selection
// survives zoom and monitoring, and a late worker cannot undo Clear.
void UiTest::measureKeepsAnIndependentPolygon()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    useSynthetic(window);
    chooseWatch(window, Watch::MoonFlashes);
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* draw = window.findChild<QToolButton*>("measureDraw");
    auto* clear = window.findChild<QPushButton*>("measureClear");
    auto* stats = window.findChild<QLabel*>("measureStats");
    auto* plot = window.findChild<HistogramPlot*>("measureHistogram");
    auto* preview = window.findChild<PreviewWidget*>();
    auto* sigma = window.findChild<QDoubleSpinBox*>("detectionSigma");
    const double k = sigma->value();
    auto* detector = window.findChild<DetectionPanel*>();
    const auto mask = detector->settings().mask;
    QVERIFY(draw && clear && stats && plot && !draw->isEnabled());
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(draw->isEnabled(), 5000);
    draw->click();
    for (QPoint corner : QPolygon{{10, 10}, {50, 10}, {50, 20}, {20, 20}, {20, 40}, {10, 40}})
        emit preview->positionSelected(corner);
    emit preview->shapeClosed();
    QTRY_VERIFY2_WITH_TIMEOUT(stats->isVisible() && stats->text().contains("600 samples"), qPrintable(stats->text()), 3000);
    QVERIFY(plot->isVisible() && stats->text().contains("5–15%"));
    auto* wholeFrame = window.findChild<QDockWidget*>("histogramDock");
    wholeFrame->show();
    QTRY_VERIFY(window.findChild<HistogramPlot*>("histogramPlot")->isVisible());
    window.findChild<QToolButton*>("workspaceTimelapseButton")->click();
    QTRY_VERIFY(stats->isVisible() && !stats->text().contains("guide"));
    window.findChild<QToolButton*>("workspaceShadowsButton")->click();
    QTRY_VERIFY(stats->isVisible() && stats->text().contains("99.9th percentile") && stats->text().contains("60–80%"));
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    QTRY_VERIFY(stats->isVisible() && stats->text().contains("5–15%"));
    preview->setZoom(2.0);
    auto* monitor = window.findChild<QPushButton*>("monitoringButton");
    monitor->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitor->text().contains("Stop monitoring"), 3000);
    QVERIFY(clear->isEnabled());
    draw->click();
    emit preview->regionSelected(QRect(-10, -5, 40, 20));
    QTRY_VERIFY_WITH_TIMEOUT(stats->isVisible() && stats->text().contains("450 samples"), 3000);
    QCOMPARE(sigma->value(), k);
    QVERIFY(detector->settings().mask == mask);
    clear->click();
    QTest::qWait(350);
    QVERIFY(!stats->isVisible() && !plot->isVisible() && !clear->isEnabled());
    draw->click();
    emit preview->positionSelected({1, 1});
    window.findChild<QTabWidget*>("measureTabs")->setCurrentIndex(1);
    QVERIFY(!draw->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    monitor->click();
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-79: Measure on the limb reads live frames one at a time and says
// why it found no width; the fake camera's frames have no limb.
void UiTest::theLimbIsMeasuredOnLiveFrames()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    auto api = std::make_shared<FakeZwoApi>();
    MainWindow window(nullptr, dir.path(), api);
    window.show();
    chooseSource(window, "zwo");
    chooseWatch(window, Watch::MoonFlashes);
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    panel->findChild<QTabWidget*>("measureTabs")->setCurrentIndex(1);
    auto* measure = panel->findChild<QPushButton*>("measureLimb");
    auto* result = panel->findChild<QLabel*>("measureLimbResult");
    QVERIFY(measure && result);
    QVERIFY(!measure->isEnabled()); // No live image yet.
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(measure->isEnabled(), 5000);
    measure->click();
    QVERIFY(!measure->isEnabled());
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Not measured on the whole frame ("), qPrintable(result->text()), 40000);
    QVERIFY2(result->text().contains(" groups of frames gave a width; ") && result->text().contains("The bright edge: ")
        && result->text().contains("The earthlit edge: No edge of the Moon"),
        qPrintable(result->text()));
    QVERIFY(measure->isEnabled());
    // A failed measurement leaves the sharpness check Off.
    QVERIFY(panel->findChild<QRadioButton*>("measureModeOff")->isChecked());
    QVERIFY(panel->findChild<QLabel*>("measurePointWidthStatus")->text().contains("Off"));

    // A box over the limb: drawn on the preview, shown while Measure is
    // open, kept for the next run, and measured in; Clear limb box forgets it.
    auto* box = panel->findChild<QToolButton*>("measureLimbBox");
    auto* clearBox = panel->findChild<QToolButton*>("measureLimbClearBox");
    auto* limbArea = panel->findChild<QLabel*>("measureLimbArea");
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    QVERIFY(box && clearBox && limbArea && preview);
    QCOMPARE(box->text(), QString("Draw limb box"));
    QCOMPARE(clearBox->text(), QString("Clear limb box"));
    QVERIFY(!clearBox->isEnabled());
    QVERIFY(limbArea->text().contains("Whole frame"));
    box->click();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    emit preview->regionSelected(QRect(10, 20, 120, 80));
    QVERIFY(!box->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QVERIFY(clearBox->isEnabled());
    QVERIFY2(limbArea->text().contains("Limb box (120 × 80 px at 10, 20)"), qPrintable(limbArea->text()));
    QCOMPARE(preview->limbBox(), std::optional<QRect>(QRect(10, 20, 120, 80)));
    QCOMPARE(QSettings().value("autotune/limbBox").toRect(), QRect(10, 20, 120, 80));
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Not measured in the box 120 × 80 at (10, 20) ("),
        qPrintable(result->text()), 40000);
    clearBox->click();
    QVERIFY(!preview->limbBox());
    QVERIFY(!QSettings().contains("autotune/limbBox"));
    QVERIFY(!clearBox->isEnabled());
    QVERIFY(limbArea->text().contains("Whole frame"));
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-79: a recorded limb blurred to a known width (a disk at 150 ADU
// on sky at 10, its edge a Gaussian of 1.0 px sigma, 2.35 px FWHM) gives that
// width; with an image scale it is also shown in arcseconds, activates the
// limb mode and updates the instant Minimum patch advisory.
void UiTest::theLimbWidthIsAlsoShownInArcseconds()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    const QString recording = dir.filePath("limb.ser");
    {
        QFile file(recording);
        QVERIFY(file.open(QIODevice::ReadWrite));
        std::mt19937 random(79);
        std::normal_distribution<double> noise(0, 1);
        Frame frame;
        frame.width = 160;
        frame.height = 120;
        frame.data.resize(160 * 120);
        frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
        QString error;
        SerWriter writer(file);
        for (int i = 0; i < 200; ++i)
        {
            for (int y = 0; y < 120; ++y)
                for (int x = 0; x < 160; ++x)
                {
                    // Lit inside a radius of 45 px round (80, 60).
                    const double d = 45 - std::hypot(x - 80, y - 60);
                    const double lit = 0.5 * (1 + std::erf(d / std::sqrt(2.0)));
                    frame.data[static_cast<size_t>(y) * 160 + x] =
                        static_cast<uint8_t>(std::clamp(std::round(10 + 140 * lit + noise(random)), 0.0, 255.0));
                }
            if (i == 0) QVERIFY2(writer.start(frame, "TEST: drawn limb", error), qPrintable(error));
            QVERIFY2(writer.append(frame, error), qPrintable(error));
            frame.timestamp += std::chrono::milliseconds{33};
            ++frame.frameIndex;
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    MainWindow window(nullptr, dir.filePath("out"));
    window.selectRecording(recording);
    window.show();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("200 frames, "), 4000);
    chooseWatch(window, Watch::MoonFlashes);
    ObservingSite site;
    site.focalLengthMm = 1196;
    site.pixelSizeUm = 2.9; // 0.50″ per pixel
    window.applySite(site, false, "pool.ntp.org");
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    panel->findChild<QTabWidget*>("measureTabs")->setCurrentIndex(1);
    auto* modeLimb = panel->findChild<QRadioButton*>("measureModeLimb");
    auto* modeOff = panel->findChild<QRadioButton*>("measureModeOff");
    auto* measure = panel->findChild<QPushButton*>("measureLimb");
    auto* result = panel->findChild<QLabel*>("measureLimbResult");
    auto* status = panel->findChild<QLabel*>("measurePointWidthStatus");
    auto* advice = panel->findChild<QLabel*>("measureMinPatchAdvice");
    QVERIFY(modeLimb && modeOff && measure && result && status && advice);
    QVERIFY(modeOff->isChecked());
    QVERIFY(!window.currentPointWidth().known());
    QVERIFY(advice->isHidden());

    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(measure->isEnabled(), 5000);
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Measured on the limb at ") || result->text().startsWith("Not measured"),
        qPrintable(result->text()), 40000);
    QVERIFY2(result->text().startsWith("Measured on the limb at "), qPrintable(result->text()));
    const QRegularExpression pixels("a point of light is ([0-9.]+) px wide"), arcsec("That is about ([0-9.]+)″ of seeing "
        "\\(median [0-9.]+″\\) at 0\\.50″ per pixel\\.");
    const auto inPixels = pixels.match(result->text()), inArcsec = arcsec.match(result->text());
    QVERIFY2(inPixels.hasMatch() && inArcsec.hasMatch(), qPrintable(result->text()));
    // The width drawn, and the arcseconds are the pixels at the scale (both
    // rounded to 0.1).
    QVERIFY2(std::abs(inPixels.captured(1).toDouble() - 2.35) <= 0.2, qPrintable(result->text()));
    QVERIFY(std::abs(inArcsec.captured(1).toDouble() - 0.5 * inPixels.captured(1).toDouble()) <= 0.06);
    QVERIFY(modeLimb->isChecked());
    QVERIFY(window.currentPointWidth().known());
    QCOMPARE(QString::fromStdString(window.currentPointWidth().source), QString("limb"));
    QVERIFY2(status->text().contains("measured on limb") && status->text().contains("sharpness check ON"),
        qPrintable(status->text()));
    QVERIFY(!advice->isHidden());
    const int expectedFootprint = faintFlashFootprintPixels(window.currentPointWidth().fwhmPixels);
    QVERIFY2(advice->text().contains(QString("covers about %1 px").arg(expectedFootprint))
        && advice->text().contains("may miss faint flashes"), qPrintable(advice->text()));

    QDir().mkpath(SELENEWATCH_UI_QA_DIR);
    QVERIFY(panel->window()->grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/measure-seeing.png"));

    // Switching to Off clears the active sharpness width and hides the advice.
    modeOff->click();
    QVERIFY(!window.currentPointWidth().known());
    QVERIFY(advice->isHidden());
    modeLimb->click();
    QVERIFY(window.currentPointWidth().known());
    site.focalLengthMm *= 2;
    window.applySite(site, false, "pool.ntp.org");
    QVERIFY(!window.currentPointWidth().known() && modeOff->isChecked() && result->text().isEmpty());
    if (auto* stop = window.findChild<QPushButton*>("stopButton"); stop->isEnabled()) stop->click();
}

// Feature-110: when the bright edge gives no width, the dim earthlit edge is
// measured, and the result says that it is an upper limit.
void UiTest::theEarthlitLimbIsMeasuredWhenTheBrightOneFails()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    const QString recording = dir.filePath("earthlit.ser");
    {
        QFile file(recording);
        QVERIFY(file.open(QIODevice::ReadWrite));
        std::mt19937 random(110);
        std::normal_distribution<double> noise(0, 2.5);
        Frame frame;
        frame.width = 320;
        frame.height = 240;
        frame.data.resize(320 * 240);
        frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
        QString error;
        SerWriter writer(file);
        for (int i = 0; i < 450; ++i)
        {
            for (int y = 0; y < 240; ++y)
                for (int x = 0; x < 320; ++x)
                {
                    // Earthlit ground at 22 on a sky of 12, blurred by 2 px sigma, with an overexposed part.
                    const double d = 190 - std::hypot(x - 10, y - 120);
                    const double value = 12 + 10 * 0.5 * (1 + std::erf(d / (2 * std::sqrt(2.0)))) + (d > 0 && x < 50 ? 400 : 0);
                    frame.data[static_cast<size_t>(y) * 320 + x] = static_cast<uint8_t>(std::clamp(std::round(value + noise(random)), 0.0, 255.0));
                }
            if (i == 0) QVERIFY2(writer.start(frame, "TEST: drawn earthlit limb", error), qPrintable(error));
            QVERIFY2(writer.append(frame, error), qPrintable(error));
            frame.timestamp += std::chrono::milliseconds{33};
            ++frame.frameIndex;
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    MainWindow window(nullptr, dir.filePath("out"));
    window.selectRecording(recording);
    window.show();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("450 frames, "), 4000);
    chooseWatch(window, Watch::MoonFlashes);
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    panel->findChild<QTabWidget*>("measureTabs")->setCurrentIndex(1);
    auto* measure = panel->findChild<QPushButton*>("measureLimb");
    auto* result = panel->findChild<QLabel*>("measureLimbResult");
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(measure->isEnabled(), 5000);
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Measured on the ") || result->text().startsWith("Not measured"),
        qPrintable(result->text()), 40000);
    const auto pixels = QRegularExpression("^Measured on the earthlit limb at .* at most ([0-9.]+) px wide").match(result->text());
    QVERIFY2(pixels.hasMatch(), qPrintable(result->text()));
    QVERIFY2(std::abs(pixels.captured(1).toDouble() - 4.7) < 0.9, qPrintable(result->text()));
    QCOMPARE(QString::fromStdString(window.currentPointWidth().source), QString("earthlit limb"));
}

// Issues 2.1, 2.2 and 2.3: on a real live camera reopen, Preview limb width
// and Measure area survive starting Monitoring (and reach event.txt); a failed
// limb re-measure preserves the prior valid width; too-small drawn limb boxes
// are refused and an out-of-frame saved limb box warns without deleting itself.
void UiTest::liveCameraPreservesMeasureAndLimbBoxValidation()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    // Pre-save a limb box from a larger camera that lies outside a 160x128 frame.
    const QRect bigCameraBox(400, 300, 120, 80);
    QSettings().setValue("autotune/limbBox", bigCameraBox);

    auto api = std::make_shared<FakeZwoApi>();
    api->camera.width = 160;
    api->camera.height = 128;
    api->settings.width = 160;
    api->settings.height = 128;
    std::atomic<bool> showLimb{true};
    api->customFrame = [&showLimb](std::span<uint8_t> bytes, int w, int h, PixelFormat format) {
        if (format != PixelFormat::Mono8) return;
        if (!showLimb.load())
        {
            std::fill(bytes.begin(), bytes.end(), uint8_t{255}); // Saturated -> limb fails.
            return;
        }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const double d = 45.0 - std::hypot(x - 80.0, y - 64.0);
                const double lit = 0.5 * (1.0 + std::erf(d / std::sqrt(2.0)));
                bytes[static_cast<size_t>(y) * w + x] =
                    static_cast<uint8_t>(std::clamp(std::lround(10.0 + 140.0 * lit), 0L, 255L));
            }
    };

    MainWindow window(nullptr, dir.path(), api);
    window.show();
    chooseSource(window, "zwo");
    chooseWatch(window, Watch::MoonFlashes);
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    auto* tabs = panel->findChild<QTabWidget*>("measureTabs");
    auto* drawArea = panel->findChild<QToolButton*>("measureDraw");
    auto* clearArea = panel->findChild<QPushButton*>("measureClear");
    auto* areaStats = panel->findChild<QLabel*>("measureStats");
    auto* measure = panel->findChild<QPushButton*>("measureLimb");
    auto* limbBoxBtn = panel->findChild<QToolButton*>("measureLimbBox");
    auto* clearLimbBox = panel->findChild<QToolButton*>("measureLimbClearBox");
    auto* limbArea = panel->findChild<QLabel*>("measureLimbArea");
    auto* result = panel->findChild<QLabel*>("measureLimbResult");
    auto* modeLimb = panel->findChild<QRadioButton*>("measureModeLimb");
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    QVERIFY(tabs && drawArea && clearArea && areaStats && measure && limbBoxBtn && clearLimbBox && limbArea && result && modeLimb && preview);

    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(drawArea->isEnabled(), 5000);

    // Issue 2.3: out-of-frame saved limb box warns, disables Measure, keeps Clear enabled and keeps QSettings.
    tabs->setCurrentIndex(1);
    QVERIFY2(limbArea->text().contains("lies outside this 160 × 128 frame"), qPrintable(limbArea->text()));
    QVERIFY(!measure->isEnabled());
    QVERIFY(clearLimbBox->isEnabled());
    QCOMPARE(QSettings().value("autotune/limbBox").toRect(), bigCameraBox);

    // Issue 2.3: drawing a too-small box (50x50) is refused and does not overwrite the saved box.
    limbBoxBtn->click();
    emit preview->regionSelected(QRect(20, 20, 50, 50));
    QCOMPARE(QSettings().value("autotune/limbBox").toRect(), bigCameraBox);
    QVERIFY(!measure->isEnabled());

    // Clear the out-of-frame box -> Measure on the limb enables and succeeds.
    clearLimbBox->click();
    QVERIFY(measure->isEnabled());
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Measured on the limb at "),
        qPrintable(result->text()), 20000);
    QVERIFY(modeLimb->isChecked() && window.currentPointWidth().known());
    const double measuredFwhm = window.currentPointWidth().fwhmPixels;
    QVERIFY2(std::abs(measuredFwhm - 2.35) <= 0.25, qPrintable(QString::number(measuredFwhm)));

    // Issue 2.2: a failed re-measurement on saturated frames keeps the previous valid width.
    showLimb.store(false);
    measure->click();
    QTRY_VERIFY2_WITH_TIMEOUT(result->text().startsWith("Not measured on the whole frame"),
        qPrintable(result->text()), 20000);
    QVERIFY2(result->text().contains("Keeping the previous point width"), qPrintable(result->text()));
    QVERIFY(modeLimb->isChecked() && window.currentPointWidth().known());
    QCOMPARE(window.currentPointWidth().fwhmPixels, measuredFwhm);
    showLimb.store(true);

    // Draw a Measure Area polygon in Preview, then click Start monitoring (live camera reopen).
    tabs->setCurrentIndex(0);
    drawArea->click();
    emit preview->regionSelected(QRect(10, 10, 40, 30));
    QTRY_VERIFY_WITH_TIMEOUT(areaStats->isVisible() && areaStats->text().contains("1200 samples"), 5000);

    const int opensBefore = api->opened.load();
    auto* monitor = window.findChild<QPushButton*>("monitoringButton");
    QTRY_VERIFY_WITH_TIMEOUT(monitor->isEnabled(), 5000);
    measure->click();
    QVERIFY(result->text().startsWith("Measuring the limb"));
    monitor->click();
    QVERIFY2(!result->text().contains("Measuring"), qPrintable(result->text())); // Monitoring ended it.
    QTRY_VERIFY_WITH_TIMEOUT(monitor->text().contains("Stop monitoring") && api->opened.load() > opensBefore, 5000);

    // Issue 2.1: limb width and Measure area both survived the live camera Monitoring reopen.
    QVERIFY(window.currentPointWidth().known());
    QCOMPARE(QString::fromStdString(window.currentPointWidth().source), QString("limb"));
    QCOMPARE(window.currentPointWidth().fwhmPixels, measuredFwhm);
    QVERIFY(modeLimb->isChecked());
    QVERIFY(clearArea->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(areaStats->isVisible() && areaStats->text().contains("1200 samples"), 5000);

    // Trigger a manual clip in Monitoring and verify event.txt carries the preserved Preview limb width.
    auto* saveNow = window.findChild<QPushButton*>("saveNowButton");
    QTRY_VERIFY_WITH_TIMEOUT(saveNow->isEnabled(), 5000);
    saveNow->click();
    const QString moonDir = eventsFolder(dir.path(), Target::Moon);
    QString eventFile;
    QTRY_VERIFY_WITH_TIMEOUT([&] {
        const QString watch = latestWatch(moonDir);
        if (watch.isEmpty()) return false;
        const QDir clips(watch + "/clips");
        for (const QString& entry : clips.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            const QString candidate = clips.filePath(entry + "/event.txt");
            if (QFileInfo::exists(candidate) && text(candidate).contains("complete: yes"))
            {
                eventFile = candidate;
                return true;
            }
        }
        return false;
    }(), 10000);
    const QString eventMeta = text(eventFile);
    QVERIFY2(eventMeta.contains("source=limb"), qPrintable(eventMeta));

    monitor->click();
    window.findChild<QPushButton*>("stopButton")->click();
}

// Seeing starts Off, shows the configured optics, disables
// typical seeing without an image scale, activates seeing cleanly when chosen,
// and shows live advisory Minimum patch guidance without a 70 s watch.
void UiTest::measureSharpnessStartsOffAndChecksOptics()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    auto api = std::make_shared<FakeZwoApi>();
    api->camera.bayer = BayerPattern::None;
    api->camera.bins = {1, 2};
    auto touptekNoPixel = std::make_shared<FakeToupTekApi>();
    touptekNoPixel->state.camera.pixelSizeUm = 0.0;
    MainWindow window(nullptr, dir.path(), api, {}, {}, touptekNoPixel);
    window.show();
    chooseSource(window, "zwo");
    chooseWatch(window, Watch::MoonFlashes);
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    panel->findChild<QTabWidget*>("measureTabs")->setCurrentIndex(1);
    auto* sharpnessBox = panel->findChild<QGroupBox*>("measureSharpnessBox");
    auto* modeSeeing = panel->findChild<QRadioButton*>("measureModeSeeing");
    auto* modeOff = panel->findChild<QRadioButton*>("measureModeOff");
    auto* optics = panel->findChild<QLabel*>("measureOptics");
    auto* configBtn = panel->findChild<QPushButton*>("measureConfigureOptics");
    auto* seeingSpin = panel->findChild<QDoubleSpinBox*>("measureSeeing");
    auto* seeingPx = panel->findChild<QLabel*>("measureSeeingPixels");
    auto* status = panel->findChild<QLabel*>("measurePointWidthStatus");
    auto* advice = panel->findChild<QLabel*>("measureMinPatchAdvice");
    QVERIFY(sharpnessBox && modeSeeing && modeOff && optics && configBtn && seeingSpin && seeingPx && status && advice);
    // Starts Off, and without focal length, typical seeing is disabled.
    QVERIFY(modeOff->isChecked());
    QVERIFY(!modeSeeing->isEnabled());
    QVERIFY(!seeingSpin->isEnabled());
    QCOMPARE(configBtn->text(), QString("Set up optics…"));
    QVERIFY2(optics->text().contains("Focal length not set") && optics->text().contains("3.75 µm (from camera)"),
        qPrintable(optics->text()));
    QVERIFY(seeingPx->text().contains("needs focal length and pixel size"));
    QVERIFY(!window.currentPointWidth().known());
    QVERIFY(advice->isHidden());

    // With only the focal length, the camera's pixel size gives the scale:
    // 3.75 µm at 1000 mm is 0.77″ per pixel, so 2.5″ seeing is 3.2 px.
    ObservingSite focalOnly;
    focalOnly.focalLengthMm = 1000;
    window.applySite(focalOnly, false, "pool.ntp.org");
    QVERIFY(modeSeeing->isEnabled());
    QVERIFY(seeingSpin->isEnabled());
    QCOMPARE(configBtn->text(), QString("Edit…"));
    QVERIFY2(optics->text().contains("1000 mm · 3.75 µm (from camera) → 0.77″/px"), qPrintable(optics->text()));
    QVERIFY2(seeingPx->text().contains("→ 3.2 px FWHM"), qPrintable(seeingPx->text()));
    // Still Off until explicitly selected by the observer.
    QVERIFY(modeOff->isChecked());
    QVERIFY(!window.currentPointWidth().known());

    // Selecting Estimate from typical seeing immediately activates the width
    // (including at the 2.5″ default) and shows the Minimum patch warning.
    modeSeeing->click();
    QVERIFY(window.currentPointWidth().known());
    QCOMPARE(QString::fromStdString(window.currentPointWidth().source), QString("typed"));
    QVERIFY(std::abs(window.currentPointWidth().fwhmPixels - 3.23) < 0.05);
    QVERIFY2(status->text().contains("3.2 px FWHM") && status->text().contains("sharpness check ON"),
        qPrintable(status->text()));
    QVERIFY(!advice->isHidden());
    QVERIFY2(advice->text().contains("covers about 5 px") && advice->text().contains("may miss faint flashes"),
        qPrintable(advice->text()));

    // Lowering Minimum patch in Detection updates the advisory live to "fits."
    auto* minSpin = window.findChild<QSpinBox*>("detectionMinPixels");
    auto* enhancedBox = window.findChild<QCheckBox*>("enhancedFlashes");
    QVERIFY(minSpin && enhancedBox);
    minSpin->setValue(4);
    QVERIFY2(advice->text().contains("Minimum patch (4 px) fits."), qPrintable(advice->text()));
    // With Minimum patch above footprint but Enhanced flashes on, no warning.
    minSpin->setValue(8);
    enhancedBox->setChecked(true);
    QVERIFY2(advice->text().contains("Enhanced flash detection on"), qPrintable(advice->text()));

    // Design-7 Option B: trust the camera SDK when it reports a positive pixel size,
    // even when Site also stores a fallback pixel size (the fallback stays untouched).
    ObservingSite site;
    site.focalLengthMm = 1196;
    site.pixelSizeUm = 2.9; // 0.50″/px fallback when camera SDK pixel size is unavailable
    window.applySite(site, false, "pool.ntp.org");
    QCOMPARE(savedObservingSite().pixelSizeUm, 2.9);
    QVERIFY2(optics->text() == "Optics: 1196 mm · 3.75 µm (from camera) → 0.65″/px", qPrintable(optics->text()));
    QCOMPARE(window.effectiveObservingSite().pixelSizeUm, 3.75);
    // Still images never borrow the selected camera's pixel size.
    QCOMPARE(window.effectiveObservingSite(/*forStillImage=*/true).pixelSizeUm, 2.9);

    // Changing binning from 1 to 2 updates effective pixel size (3.75 * 2 = 7.50 µm)
    // without editing Site.
    auto* zwoPanel = window.findChild<CameraPanel*>();
    QVERIFY(zwoPanel && zwoPanel->controls());
    auto* binCombo = zwoPanel->controls()->findChild<QComboBox*>("cameraBin");
    QVERIFY(binCombo);
    const int bin2Idx = binCombo->findData(2);
    QVERIFY(bin2Idx >= 0);
    binCombo->setCurrentIndex(bin2Idx);
    auto* applyCam = zwoPanel->findChild<QPushButton*>("applyCamera");
    QVERIFY(applyCam);
    applyCam->click();
    QCOMPARE(window.effectiveObservingSite().pixelSizeUm, 7.5);
    QCOMPARE(savedObservingSite().pixelSizeUm, 2.9);
    QVERIFY2(optics->text() == "Optics: 1196 mm · 7.50 µm (from camera) → 1.29″/px", qPrintable(optics->text()));

    // Switching to a camera whose SDK reports no pixel size falls back to Site (2.90 µm).
    chooseSource(window, "touptek");
    QCOMPARE(window.effectiveObservingSite().pixelSizeUm, 2.9);
    QVERIFY2(optics->text() == "Optics: 1196 mm · 2.90 µm → 0.50″/px", qPrintable(optics->text()));
    seeingSpin->setValue(3.0);
    QVERIFY2(seeingPx->text().contains("→ 6.0 px FWHM"), qPrintable(seeingPx->text()));
    QVERIFY(std::abs(window.currentPointWidth().fwhmPixels - 6.0) < 0.05);

    // Starting a non-camera source (synthetic/recording) never borrows a camera's pixel size.
    useSynthetic(window);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("stopButton")->isVisible(), 3000);
    QCOMPARE(window.effectiveObservingSite().pixelSizeUm, 2.9);
    QVERIFY2(optics->text() == "Optics: 1196 mm · 2.90 µm → 0.50″/px", qPrintable(optics->text()));
    window.findChild<QPushButton*>("stopButton")->click();

    // Clearing optics drops Estimate from typical seeing cleanly back to Off.
    window.applySite(ObservingSite{}, false, "pool.ntp.org");
    QVERIFY(modeOff->isChecked());
    QVERIFY(!modeSeeing->isEnabled());
    QVERIFY(!window.currentPointWidth().known());
    QVERIFY(advice->isHidden());
}
// Feature-28: Measure opens in its own window, leaving the Detection dock as
// it is. A drag on the preview draws only what the observer chose: a guiding
// lock box (Guiding) or an area (Measure), one at a time, each in
// its own colour; with nothing chosen it draws nothing and says how to.
void UiTest::aDragDrawsOnlyWhatWasChosen()
{
    QTemporaryDir dir;
    QSettings().remove("autotune");
    MainWindow window(nullptr, dir.path());
    window.show();
    useSynthetic(window);
    window.findChild<QPushButton*>("startButton")->click();
    auto* preview = window.findChild<PreviewWidget*>();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 3000);

    auto* measureWindow = window.findChild<QDialog*>("measureWindow");
    QVERIFY(measureWindow && !measureWindow->isVisible());
    auto* dock = window.findChild<QDockWidget*>("detectionDock");
    const QSize dockBefore = dock->size();
    window.findChild<QToolButton*>("previewMeasure")->click();
    QVERIFY(measureWindow->isVisible());
    QCOMPARE(window.findChild<MeasurePanel*>()->window(), static_cast<QWidget*>(measureWindow));
    QCOMPARE(dock->size(), dockBefore);

    const QPoint from = preview->imageRect().center() - QPoint(20, 15);
    const QPoint to = preview->imageRect().center() + QPoint(20, 15);
    const auto drag = [&] {
        QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(preview, from + QPoint(10, 8));
        QTest::mouseMove(preview, to);
        QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, to);
    };
    auto* lockState = window.findChild<QLabel*>("lockStateLabel");
    // With nothing chosen, dragging while zoomed pans instead of drawing a box.
    preview->setZoom(2.0);
    drag();
    QVERIFY(preview->panOffset() != QPointF(0.0, 0.0));
    QVERIFY(!window.findChild<QPushButton*>("measureClear")->isEnabled());
    QVERIFY(lockState->text().contains("Off"));
    preview->setFitToWindow();

    // Choosing one drawing turns the other off and switches left-drag to Region mode.
    auto* drawLock = window.findChild<QPushButton*>("drawLockBox");
    auto* drawArea = window.findChild<QToolButton*>("measureDraw");
    drawLock->click();
    QVERIFY(drawLock->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    drawArea->click();
    QVERIFY(drawArea->isChecked());
    QVERIFY(!drawLock->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    drag();
    QVERIFY(!drawArea->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QVERIFY(window.findChild<QPushButton*>("measureClear")->isEnabled());
    QTest::qWait(300);
    QVERIFY(lockState->text().contains("Off")); // The earthshine box is not a lock.
    drawArea->click();
    drawLock->click();
    QVERIFY(!drawArea->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    drag();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QTRY_VERIFY_WITH_TIMEOUT(lockState->text().contains("Locked"), 5000);

    // Closing the window ends a box being drawn and returns left-drag to Pan mode.
    drawArea->click();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    measureWindow->close();
    QVERIFY(!drawArea->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-29: the site and instrument can be saved under a name and loaded back.
void UiTest::sitePresetsSaveLoadAndDelete()
{
    QSettings().remove("site/presets");
    SiteDialog dialog;
    auto* combo = dialog.findChild<QComboBox*>("sitePresetCombo");
    auto* name = dialog.findChild<QLineEdit*>("sitePresetName");
    auto* save = dialog.findChild<QPushButton*>("sitePresetSave");
    auto* remove = dialog.findChild<QPushButton*>("sitePresetDelete");
    QCOMPARE(combo->count(), 1);
    QVERIFY(!save->isEnabled() && !remove->isEnabled());

    ObservingSite home;
    home.observer = "Observer A";
    home.site = "Home";
    home.latitudeDeg = 37.98; home.longitudeDeg = 23.72; home.heightM = 120;
    home.telescope = "8-inch SCT";
    home.apertureMm = 203; home.focalLengthMm = 2032; home.pixelSizeUm = 2.9;
    ObservingSite club = home;
    club.site = "Club field";
    club.latitudeDeg.reset(); club.longitudeDeg.reset(); club.heightM.reset();
    club.telescope = "80 mm refractor";
    club.apertureMm = 80; club.focalLengthMm = 480;

    dialog.setSite(home);
    name->setText("Home, 8-inch");
    QVERIFY(save->isEnabled());
    save->click();
    dialog.setSite(club);
    name->setText("Club");
    save->click();
    QCOMPARE(combo->count(), 3);
    QCOMPARE(loadSitePresets().size(), size_t{2});

    // Choosing a preset fills the form.
    const int homeIndex = combo->findData("Home, 8-inch");
    QVERIFY(homeIndex > 0);
    combo->setCurrentIndex(homeIndex);
    emit combo->activated(homeIndex);
    QCOMPARE(dialog.site(), home);
    QVERIFY(remove->isEnabled());
    const int clubIndex = combo->findData("Club");
    combo->setCurrentIndex(clubIndex);
    emit combo->activated(clubIndex);
    QCOMPARE(dialog.site(), club);
    QVERIFY(!dialog.site().hasPosition());

    // Saving under the same name replaces; deleting removes.
    club.telescope = "80 mm refractor, reducer";
    dialog.setSite(club);
    save->click();
    QCOMPARE(loadSitePresets().size(), size_t{2});
    remove->click();
    QCOMPARE(loadSitePresets().size(), size_t{1});
    QCOMPARE(loadSitePresets().front().name, QString("Home, 8-inch"));
    QCOMPARE(combo->count(), 2);
    QSettings().remove("site/presets");
}
// Feature-25/39: a ranged camera control has a slider beside its box; Exposure
// steps through fixed presets in three ranges (Planetary, Fast, Sky) while the
// box keeps the camera's full range and fine-tuning arrows. In Preview a drag
// reaches the camera once, after the pause, and Watching selects the range.
void UiTest::cameraSlidersSetTheBoxAndReachTheCameraOnce()
{
    CameraSettingsEditor editor(2, 2, nullptr);
    editor.addControl(1, "Gain", 0, 600, 1, 100, 1, "");
    editor.addControl(2, "Exposure", 32, 2'000'000'000, 100, 10'000, 1000, " ms");
    editor.addControl(3, "High speed mode", 0, 1, 1, 0, 1, "");
    editor.addControl(4, "Temperature", -500, 500, 1, 200, 1, "", false);
    auto* gain = editor.findChild<QSlider*>("cameraControlSlider1");
    auto* exposure = editor.findChild<QSlider*>("cameraControlSlider2");
    auto* exposureBox = editor.findChild<QDoubleSpinBox*>("cameraControl2");
    auto* rangeBox = editor.findChild<QComboBox*>("cameraExposureRange");
    QVERIFY(gain && exposure && exposureBox && rangeBox);
    QVERIFY(!editor.findChild<QSlider*>("cameraControlSlider3"));
    QVERIFY(!editor.findChild<QSlider*>("cameraControlSlider4"));
    QVERIFY(!gain->toolTip().isEmpty());
    QVERIFY(!rangeBox->toolTip().isEmpty());

    // Gain: one slider position per step.
    QCOMPARE(gain->maximum(), 600);
    QCOMPARE(gain->value(), 100);
    gain->setValue(250);
    QCOMPARE(*editor.controlValue(1), 250.0);
    QVERIFY(editor.setControlValue(1, 400));
    QCOMPARE(gain->value(), 400);

    // Exposure defaults to Fast (5-100 ms) with 1 ms arrow step, while the box
    // keeps the full hardware range for the follower, and typed values.
    QCOMPARE(editor.exposureRange(), ExposureRange::Fast);
    QCOMPARE(exposureBox->singleStep(), 1.0);
    const auto fullRange = editor.controlRange(2);
    QVERIFY(fullRange.has_value());
    QCOMPARE(fullRange->first, 32.0);
    QCOMPARE(fullRange->second, 2e9);
    exposure->setValue(0);
    QCOMPARE(*editor.controlValue(2), 5'000.0);
    exposure->setValue(exposure->maximum());
    QCOMPARE(*editor.controlValue(2), 100'000.0);
    // Fine-tuning via spin-box arrows keeps the exact value without snapping back.
    exposureBox->setValue(16.0);
    exposureBox->stepUp();
    QCOMPARE(*editor.controlValue(2), 17'000.0);

    // Switching range updates preset stops and arrow step without changing the
    // live exposure value or firing a live camera request.
    editor.setLiveEditing(true);
    QSignalSpy requested(&editor, &CameraSettingsEditor::liveControlsRequested);
    rangeBox->setCurrentIndex(rangeBox->findData(static_cast<int>(ExposureRange::Planetary)));
    QCOMPARE(editor.exposureRange(), ExposureRange::Planetary);
    QCOMPARE(exposureBox->singleStep(), 0.1);
    QCOMPARE(*editor.controlValue(2), 17'000.0);
    QTest::qWait(250);
    QCOMPARE(requested.count(), 0);
    exposure->setValue(0);
    QCOMPARE(*editor.controlValue(2), 50.0);
    exposure->setValue(exposure->maximum());
    QCOMPARE(*editor.controlValue(2), 20'000.0);

    rangeBox->setCurrentIndex(rangeBox->findData(static_cast<int>(ExposureRange::Sky)));
    QCOMPARE(editor.exposureRange(), ExposureRange::Sky);
    QCOMPARE(exposureBox->singleStep(), 50.0);
    // Current value (20 ms) stays untouched until the slider moves.
    QCOMPARE(*editor.controlValue(2), 20'000.0);
    exposure->setValue(exposure->maximum());
    QCOMPARE(*editor.controlValue(2), 5'000'000.0);
    exposure->setValue(0);
    QCOMPARE(*editor.controlValue(2), 50'000.0);
    // Typed values above 5 s still work in the box.
    exposureBox->setValue(10'000.0);
    QCOMPARE(*editor.controlValue(2), 10'000'000.0);

    // Coalescing: a slider drag reaches the camera once, after the pause.
    requested.clear();
    QTest::qWait(250);
    requested.clear();
    for (int value = 300; value <= 340; value += 4) gain->setValue(value);
    QTRY_COMPARE(requested.count(), 1);
    QTest::qWait(400);
    QCOMPARE(requested.count(), 1);
    QCOMPARE(*editor.controlValue(1), 340.0);

    // Narrow hardware exposure limits filter the preset tables cleanly.
    editor.clearControls();
    editor.setExposureRange(ExposureRange::Planetary);
    editor.addControl(2, "Exposure", 1'000, 2'000'000, 100, 5'000, 1000, " ms");
    exposure = editor.findChild<QSlider*>("cameraControlSlider2");
    QVERIFY(exposure);
    exposure->setValue(0);
    QCOMPARE(*editor.controlValue(2), 1'000.0);
    editor.setExposureRange(ExposureRange::Sky);
    exposure->setValue(exposure->maximum());
    QCOMPARE(*editor.controlValue(2), 2'000'000.0);

    // MainWindow automatically matches the camera Exposure range to Watching,
    // both while stopped and during live Preview, without altering exposure.
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    MainWindow window(nullptr, dir.path(), api);
    chooseSource(window, "zwo");
    auto* camPanel = window.findChild<CameraPanel*>();
    QVERIFY(camPanel && camPanel->controls());
    QCOMPARE(camPanel->controls()->exposureRange(), ExposureRange::Fast);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 2, 3000);
    const double initialExposure = *camPanel->controls()->controlValue(0);
    chooseWatch(window, Watch::MoonShadows);
    QTRY_VERIFY(window.findChild<QComboBox*>("targetChoice")->isEnabled());
    QCOMPARE(camPanel->controls()->exposureRange(), ExposureRange::Planetary);
    QCOMPARE(*camPanel->controls()->controlValue(0), initialExposure);
    chooseWatch(window, Watch::SkySlow);
    QTRY_VERIFY(window.findChild<QComboBox*>("targetChoice")->isEnabled());
    QCOMPARE(camPanel->controls()->exposureRange(), ExposureRange::Sky);
    QCOMPARE(*camPanel->controls()->controlValue(0), initialExposure);
    chooseWatch(window, Watch::Sky);
    QTRY_VERIFY(window.findChild<QComboBox*>("targetChoice")->isEnabled());
    QCOMPARE(camPanel->controls()->exposureRange(), ExposureRange::Fast);
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-14: the site dialog keeps what is entered, the window saves it,
// and Record is offered only while Monitoring.
void UiTest::siteAndRecordingControls()
{
    SiteDialog dialog;
    ObservingSite site;
    site.observer = "A. Observer";
    site.latitudeDeg = 37.98; site.longitudeDeg = 23.73; site.heightM = 100;
    site.telescope = "C9.25"; site.focalLengthMm = 2350; site.pixelSizeUm = 3.75;
    dialog.setSite(site);
    dialog.setClockCheck(true, "time.example.org");
    QCOMPARE(dialog.site(), site);
    QVERIFY(dialog.ntpCheck());
    QCOMPARE(dialog.ntpServer(), QString("time.example.org"));
    QVERIFY(dialog.findChild<QLabel*>("siteScale")->text().startsWith("0.329"));
    dialog.findChild<QCheckBox*>("sitePositionKnown")->setChecked(false);
    QVERIFY(!dialog.site().hasPosition());

    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    window.applySite(site, false, "pool.ntp.org");
    QCOMPARE(QSettings().value("site/telescope").toString(), QString("C9.25"));
    QCOMPARE(QSettings().value("site/latitude").toDouble(), 37.98);
    QCOMPARE(QSettings().value("time/ntp").toBool(), false);
    auto* record = window.findChild<QPushButton*>("recordButton");
    auto* recordFrames = window.findChild<QSpinBox*>("recordFramesSpinBox");
    QVERIFY(record && recordFrames);
    QVERIFY(!record->isEnabled());
    // An unwritable output folder is refused; the existing root stays.
    QFile blocker(QDir(directory.path()).filePath("blocker"));
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.close();
    QString error;
    QVERIFY(!window.applyOutputFolder(QDir(directory.path()).filePath("blocker/out"), error));
    QVERIFY(error.contains("could not create") || error.contains("cannot write") || error.contains("not a folder"));

    // Preview manual recording works with an optional frame limit and leaves no candidates.txt.
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(record->isEnabled(), 3000);
    recordFrames->setValue(5);
    record->click();
    QTRY_VERIFY_WITH_TIMEOUT(record->text() == QString("Record") &&
        QDir(recordingsFolder(directory.path())).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1, 5000);
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!record->isEnabled(), 3000);
    QVERIFY(!QFile::exists(QDir(eventsFolder(directory.path(), Target::Moon)).filePath("candidates.txt")));

    recordFrames->setValue(0);
    const auto recordInMonitoring = [&] {
        auto* start = window.findChild<QPushButton*>("startButton");
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 5000);
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("monitoringButton")->isEnabled(), 3000);
        window.findChild<QPushButton*>("monitoringButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("captureModeLabel")->text().contains("MONITORING") && record->isEnabled(), 3000);
        record->click();
        // Feature-33: while recording, the button is Stop with the recording's length.
        QTRY_VERIFY_WITH_TIMEOUT(record->text().startsWith("Stop ") && record->text().contains(':'), 3000);
        QVERIFY(!record->styleSheet().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("captureModeLabel")->text().contains("RECORDING"), 3000);
        record->click();
        QTRY_COMPARE_WITH_TIMEOUT(record->text(), QString("Record"), 3000);
        QVERIFY(record->styleSheet().isEmpty());
        window.findChild<QPushButton*>("stopButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!record->isEnabled(), 3000);
    };
    recordInMonitoring();
    QCOMPARE(QDir(recordingsFolder(directory.path())).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), qsizetype{1});
    QCOMPARE(QDir(latestWatch(eventsFolder(directory.path(), Target::Moon)) + "/recordings").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), qsizetype{1});

    // A chosen output folder routes recordings, events/moon, and events/sky underneath it.
    QTemporaryDir elsewhere;
    const QString chosen = QDir(elsewhere.path()).filePath("long nights");
    QVERIFY(window.applyOutputFolder(chosen, error));
    recordInMonitoring();
    const QStringList made = QDir((latestWatch(eventsFolder(chosen, Target::Moon)) + "/recordings")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(made.size(), qsizetype{1});
    QVERIFY(QFile::exists(QDir(QDir((latestWatch(eventsFolder(chosen, Target::Moon)) + "/recordings")).filePath(made.front())).filePath("recording.ser")));
    const QString moonLog = latestWatch(eventsFolder(chosen, Target::Moon)) + "/candidates.txt";
    QTRY_VERIFY_WITH_TIMEOUT(text(moonLog).contains(" recording_start name=" + made.front() + " "), 3000);
    QVERIFY(text(moonLog).contains("folder=\"" + QDir::toNativeSeparators(QDir::cleanPath((latestWatch(eventsFolder(chosen, Target::Moon)) + "/recordings"))) + "\""));
}

// Feature-117: the button warns before the window opens, each time it is opened anew.
void UiTest::watchTogetherWarnsThatItIsExperimental()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    window.show();
    auto* button = window.findChild<QPushButton*>("watchTogetherButton");
    const auto warning = [&] { return window.findChild<QMessageBox*>("watchTogetherExperimental"); };
    const auto dialog = [&] { return window.findChild<CollabDialog*>(); };

    button->click();
    QVERIFY(warning() && warning()->isVisible() && !dialog());
    QVERIFY(warning()->text().contains("experimental"));
    QVERIFY(warning()->informativeText().contains("simulations")
        && warning()->informativeText().contains("not in a real field test with many observers"));
    warning()->button(QMessageBox::Cancel)->click();
    QTRY_VERIFY(!warning());
    QVERIFY(!dialog());

    button->click();
    warning()->defaultButton()->click();
    QVERIFY(dialog() && dialog()->isVisible());
    QTRY_VERIFY(!warning());
    button->click(); // Already open: it only comes to the front.
    QVERIFY(!warning() && dialog()->isVisible());

    dialog()->close();
    button->click();
    QVERIFY(warning() && !dialog()->isVisible());
}

// The release (year.month-number) is in the title and the About text, with
// the source revision and the licenses.
// Feature-144: the account is saved with Save only, the password is not shown, and an empty name forgets it.
void UiTest::theGaiaAccountIsKept()
{
    const auto cleanup = qScopeGuard([] { saveGaiaAccount({}); });
    QVERIFY(saveGaiaAccount({}));
    {
        GaiaAccountDialog dialog;
        auto* user = dialog.findChild<QLineEdit*>("gaiaUser");
        auto* password = dialog.findChild<QLineEdit*>("gaiaPassword");
        QVERIFY(user && password && password->echoMode() == QLineEdit::Password);
        user->setText("observer");
        dialog.findChild<QPushButton*>("gaiaTest")->click(); // Without a password nothing is sent.
        QVERIFY(dialog.findChild<QLabel*>("gaiaStatus")->text().contains("Enter the name and the password"));
        password->setText("secret");
        dialog.reject();
        QCOMPARE(savedGaiaAccount(), GaiaAccount{});
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        QCOMPARE(savedGaiaAccount(), (GaiaAccount{"observer", "secret"}));
    }
    GaiaAccountDialog dialog;
    QCOMPARE(dialog.findChild<QLineEdit*>("gaiaUser")->text(), QString("observer"));
    dialog.findChild<QLineEdit*>("gaiaUser")->clear();
    dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
    QCOMPARE(savedGaiaAccount(), GaiaAccount{});
}

void UiTest::theReleaseIsShown()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    const QRegularExpression release(R"(SeleneWatch \d{4}\.\d{2}-\d{2} — Sky, Moon & Planetary Monitor)");
    QVERIFY2(release.match(window.windowTitle()).hasMatch(), qPrintable(window.windowTitle()));
    const QString about = MainWindow::aboutText();
    QVERIFY2(about.contains(QRegularExpression(R"(<b>SeleneWatch \d{4}\.\d{2}-\d{2}</b>)")), qPrintable(about));
    QVERIFY(about.contains("Source revision "));
    QVERIFY(about.contains("BSD 2-Clause") && about.contains("LGPL"));
    QVERIFY(window.findChild<QAction*>("userManualAction"));
    QVERIFY(window.findChild<QAction*>("tipsAction"));
    QVERIFY(window.findChild<QAction*>("aboutAction"));
    QVERIFY(window.findChild<QAction*>("openEventsAction"));
    QVERIFY(window.findChild<QAction*>("exitAction"));
    // Top-level menu order: session actions, results, view, persistent settings and help.
    QStringList topMenus;
    for (QAction* a : window.menuBar()->actions())
        if (a->menu()) topMenus << a->text();
    QCOMPARE(topMenus, QStringList({"Session", "Results", "View", "Settings", "Help"}));
    auto actionTexts = [](QMenu* menu) {
        QStringList texts;
        for (QAction* action : menu->actions())
            if (!action->isSeparator()) texts << action->text();
        return texts;
    };
    auto* sessionMenu = window.findChild<QMenu*>("sessionMenu");
    auto* resultsMenu = window.findChild<QMenu*>("resultsMenu");
    auto* settingsMenu = window.findChild<QMenu*>("settingsMenu");
    QVERIFY(sessionMenu && resultsMenu && settingsMenu);
    QCOMPARE(actionTexts(sessionMenu),
        QStringList({"Schedule a recording…", "Status on your phone…", "Watch lunar flashes together (experimental)…", "Exit"}));
    // What moves the telescope, and the occultation, stand side by side in the Tools bar.
    for (const char* name : {"toolPolarButton", "toolGoToButton", "toolOccultationButton"})
    {
        const auto* tool = window.findChild<QToolButton*>(name);
        QVERIFY2(tool && !tool->icon().isNull() && !tool->toolTip().isEmpty() && !tool->isCheckable(), name);
    }
    QCOMPARE(actionTexts(resultsMenu),
        QStringList({"Open last nightly report", "Open output folder",
            "Process time-lapse…", "Batch scan recordings…"}));
    QCOMPARE(actionTexts(settingsMenu),
        QStringList({"Site and instrument…", "Configure plate solving…", "Gaia account…", "Output folder…",
            "Capture && storage…", "Camera support…"}));
    // Help → Acknowledgements opens the tabbed Credits & Acknowledgements dialog,
    // and Help → About embeds the BSD 2-Clause LICENSE text.
    QVERIFY(window.findChild<QAction*>("acknowledgementsAction"));
    QVERIFY(about.contains("Acknowledgements"));
    AcknowledgementsDialog ackDialog;
    auto* software = ackDialog.findChild<QTextBrowser*>("acknowledgementsSoftwareBrowser");
    auto* refs = ackDialog.findChild<QTextBrowser*>("acknowledgementsReferencesBrowser");
    auto* formats = ackDialog.findChild<QTextBrowser*>("acknowledgementsFormatsBrowser");
    QVERIFY(software && refs && formats);
    const QString softwareText = software->toPlainText();
    const QString refsText = refs->toPlainText();
    const QString formatsText = formats->toPlainText();
    QVERIFY(softwareText.contains("OpenCV") && softwareText.contains("CFITSIO") && softwareText.contains("FFmpeg")
        && softwareText.contains("SkySolver"));
    QVERIFY(softwareText.contains("Claude by Anthropic") && softwareText.contains("Codex by OpenAI")
        && softwareText.contains("Gemini by Google") && softwareText.contains("DeepSeek by DeepSeek"));
    QVERIFY(QFile::exists(":/docs/images/logos/claude.png") && QFile::exists(":/docs/images/logos/openai.png")
        && QFile::exists(":/docs/images/logos/gemini.png"));
    // Feature-144: who gives the places of the stars, in the words that ESA asks for.
    QVERIFY(QFile::exists(":/docs/images/logos/esa.png") && QFile::exists(":/docs/images/logos/cds.png"));
    QVERIFY(softwareText.contains("ESA/Gaia/DPAC") && softwareText.contains("SIMBAD") && softwareText.contains("VizieR"));
    QVERIFY(refsText.contains("Welford (1962)") && refsText.contains("Immerkær (1996)")
        && refsText.contains("Huber (1964)") && refsText.contains("Starck, Fadili & Murtagh (2007)")
        && refsText.contains("Donoho (1995)") && refsText.contains("Lupton, Blanton")
        && refsText.contains("Van Flandern & Pulkkinen (1979)")
        && refsText.contains("Snyder (1987)") && refsText.contains("flash_photometry")
        && refsText.contains("integral images") && refsText.contains("lunar_limb"));
    // Feature-84: deconvolution, the wavelet noise floor and the limb blur fit.
    QVERIFY(refsText.contains("Richardson (1972)") && refsText.contains("Lucy (1974)")
        && refsText.contains("Dey, Blanc-Féraud") && refsText.contains("Starck & Murtagh (1998)")
        && refsText.contains("Levenberg (1944)") && refsText.contains("Marquardt (1963)")
        && refsText.contains("measureLimbPsf"));
    // Feature-116: the methods of the newer flash checks, the stabilization and the tile alignment.
    for (const char* name : {"Turin (1960)", "Stetson (1987)", "Gumbel (1958)", "Reichenbach, Park & Narayanswamy (1991)",
             "Harris & Stephens (1988)", "Keys (1981)", "Kabsch (1976)", "Kalal, Mikolajczyk & Matas (2010)",
             "Westerweel & Scarano (2005)", "Kåsa (1976)", "Lieske, Lederle, Fricke & Morando (1977)", "Sæmundsson (1986)"})
        QVERIFY2(refsText.contains(QString::fromUtf8(name)), name);
    QVERIFY(softwareText.contains("ASTAP") && softwareText.contains("Watney Astrometry"));
    QVERIFY(!refsText.contains("Evangelidis") && !refsText.contains("Kuglin")
        && !refsText.contains("without the paper's integral-image"));
    QVERIFY(softwareText.contains("libjpeg-turbo") && softwareText.contains("FITS stills in Lunar Atlas"));
    // Ubiquitous protocols (NTP, HTTP) are not credited as references.
    QVERIFY(formatsText.contains("SER Format (v3)") && formatsText.contains("OpenDML AVI 2.0")
        && formatsText.contains("ASCOM") && !formatsText.contains("Pence")
        && !formatsText.contains("RFC 5905") && !formatsText.contains("RFC 9112")
        && formatsText.contains("ITU-R BT.709-6") && formatsText.contains("0.2126"));
    QVERIFY(formatsText.contains("Joel Kowsky") && formatsText.contains("NHQ201903160004")
        && formatsText.contains("Marshall Space Flight Center") && formatsText.contains("SVS 11806")
        && formatsText.contains("Robinson et al. (2010)") && formatsText.contains("Smith et al. (2010)")
        && formatsText.contains("USGS Gazetteer of Planetary Nomenclature")
        && formatsText.contains("Yanagisawa & Kakinuma (2022)")
        && formatsText.contains("NELIOTA") && formatsText.contains("neliota.astro.noa.gr")
        && formatsText.contains("The Lunar Impact Flashes Database was developed by the NELIOTA project")
        && formatsText.contains("Horizon Europe") && !formatsText.contains("Liakos")
        && formatsText.contains("Thejll, Gleisner & Flynn (2016)"));
    QVERIFY(AboutDialog::licenseText().contains("BSD 2-Clause"));
}

void UiTest::aNewReleaseAppearsAtTheTopRight()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    window.resize(1280, 900);
    window.show();
    auto* notice = window.findChild<QToolButton*>("updateNoticeButton");
    auto* checker = window.findChild<ReleaseChecker*>();
    QVERIFY(notice && checker);
    QVERIFY(notice->isHidden());
    QCOMPARE(window.menuBar()->cornerWidget(Qt::TopRightCorner), notice);

    window.findChild<QPushButton*>("startButton")->click();
    auto* frames = window.findChild<QLabel*>("framesReadout");
    QTRY_VERIFY(frames->text() != "Frames: 0");
    const QString beforeNotice = frames->text();

    checker->newerReleaseAvailable("v2026.11-02");
    QTRY_VERIFY(notice->isVisible());
    QCOMPARE(notice->text(), QString("New version v2026.11-02 available"));
    QVERIFY(notice->isEnabled());
    QVERIFY(!QApplication::activeModalWidget());
    QTRY_VERIFY(frames->text() != beforeNotice);
    QVERIFY(window.findChild<QPushButton*>("stopButton")->isEnabled());

    ReleaseUrlReceiver receiver;
    struct ResetUrlHandler { ~ResetUrlHandler() { QDesktopServices::unsetUrlHandler("https"); } } reset;
    QDesktopServices::setUrlHandler("https", &receiver, "open");
    notice->click();
    QCOMPARE(receiver.opened, ReleaseChecker::releasesUrl());

    const QString screenshots = QString(SELENEWATCH_SOURCE_DIR) + "/out/qa-update";
    QVERIFY(QDir().mkpath(screenshots));
    QVERIFY(window.grab().save(screenshots + "/new-release.png"));
    window.resize(800, 600);
    QTest::qWait(10);
    QVERIFY(window.menuBar()->rect().contains(notice->geometry()));
    QVERIFY(window.grab().save(screenshots + "/new-release-narrow.png"));
    window.findChild<QPushButton*>("stopButton")->click();
}

// Feature-15, Done-when 2 in the window: the exposure follower.
void UiTest::exposureFollower()
{
    {
        // The fake camera's sky is 42% of full scale: too bright.
        QTemporaryDir directory;
        auto api = std::make_shared<FakeZwoApi>();
        MainWindow window(nullptr, directory.path(), api);
        window.show();
        auto* panel = window.findChild<DetectionPanel*>();
        auto* camera = window.findChild<CameraPanel*>();
        auto* mode = window.findChild<QLabel*>("captureModeLabel");
        chooseWatch(*panel, Watch::Sky);
        chooseSource(window, "zwo");
        SkyExtras extras;
        extras.follow = true;
        extras.minExposureMs = 0.1;
        extras.maxExposureMs = 100;
        panel->setSkyExtras(extras);
        window.findChild<QPushButton*>("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 2, 3000);
        window.findChild<QPushButton*>("monitoringButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);
        QTest::qWait(300);
        const auto t0 = std::chrono::steady_clock::now();
        window.checkSkyExposure(t0);
        QVERIFY2(panel->findChild<QLabel*>("followReading")->text().startsWith("Sky at 4"),
            qPrintable(panel->findChild<QLabel*>("followReading")->text()));
        QCOMPARE(camera->profile().current.controls.at(ZwoControl::Exposure), int64_t{1000});
        window.checkSkyExposure(t0 + std::chrono::seconds{61});
        // Half the exposure, applied by starting Monitoring again.
        QTRY_COMPARE_WITH_TIMEOUT(camera->profile().current.controls.at(ZwoControl::Exposure), int64_t{500}, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);
        window.findChild<QPushButton*>("stopButton")->click();
        const QDir targetDir(eventsFolder(directory.path(), Target::Sky));
        QCOMPARE(targetDir.entryList({"session-*"}, QDir::Dirs).size(), qsizetype{1});
        const QString watch = latestWatch(targetDir.path());
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(watch + "/report.html"), 5000);
        QVERIFY(text(watch + "/candidates.txt").contains(" exposure_change exposure_ms=1 to 0.5 "));
        QCOMPARE(text(watch + "/session.txt").count(" monitoring_start "), 2);
        QCOMPARE(text(watch + "/session.txt").count(" monitoring_stop "), 2);
    }
}

// Feature-15, Done-when 4 in the window: clicked corners, closed by a
// double-click, make a mask shape that is saved.
void UiTest::aMaskShapeIsDrawnOnThePreview()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    auto* panel = window.findChild<DetectionPanel*>();
    auto* preview = window.findChild<PreviewWidget*>();
    chooseWatch(*panel, Watch::Sky);
    panel->findChild<QToolButton*>("drawMask")->setChecked(true);
    emit preview->positionSelected(QPoint(0, 479));
    emit preview->positionSelected(QPoint(639, 479));
    emit preview->positionSelected(QPoint(320, 300));
    emit preview->positionSelected(QPoint(320, 300)); // The release after a double-click.
    emit preview->shapeClosed();
    QCOMPARE(panel->settings().mask.count(), 1);
    QVERIFY(panel->settings().mask.shapes()[0] == (MaskShape{{0, 479}, {639, 479}, {320, 300}}));
    // Two corners are not a shape.
    emit preview->positionSelected(QPoint(10, 10));
    emit preview->positionSelected(QPoint(20, 10));
    emit preview->shapeClosed();
    QCOMPARE(panel->settings().mask.count(), 1);
    // Switching away saves the sky's mask.
    chooseWatch(*panel, Watch::MoonFlashes);
    QCOMPARE(QSettings().value("sky/detection/mask").toString(), QString("0,479 639,479 320,300"));
}

// The readouts keep room for their longest texts, so the controls below them
// stay where they are while the texts change, at the narrowest panel and a
// wide one.
void UiTest::readoutsKeepTheControlsBelowInPlace()
{
    const auto positions = [](QWidget* panel, const QList<QWidget*>& widgets) {
        for (int i = 0; i < 3; ++i) QCoreApplication::processEvents();
        QList<int> y;
        for (const QWidget* widget : widgets) y << widget->mapTo(panel, QPoint()).y();
        return y;
    };
    for (const int width : {350, 700})
    {
        DetectionPanel detection;
        detection.findChild<QToolButton*>("advancedDetectionToggle")->setChecked(true);
        detection.findChild<QToolButton*>("diagnosticsDetectionToggle")->setChecked(true);
        detection.resize(width, 1600);
        detection.show();
        const QList<QWidget*> belowReadouts{detection.findChild<QSpinBox*>("detectionMinPixels"),
            detection.findChild<QCheckBox*>("oneFrameTrigger"), detection.findChild<QComboBox*>("detectionOverlay"),
            detection.findChild<QToolButton*>("advancedDetectionToggle")};
        const QList<int> start = positions(&detection, belowReadouts);
        DetectionView view;
        view.settling = true;
        detection.setView(view);
        QCOMPARE(positions(&detection, belowReadouts), start);
        view.settling = false;
        view.summary.learningFrames = 12;
        detection.setView(view);
        QCOMPARE(positions(&detection, belowReadouts), start);
        view.summary.ready = true;
        view.summary.peakSigma = 5.2;
        detection.setView(view);
        QCOMPARE(positions(&detection, belowReadouts), start);
        view.summary.peakSigma = 41.7;
        view.summary.brightPixels = 9;
        view.summary.boxWidth = view.summary.boxHeight = 9;
        view.summary.overlaySkipped = true;
        detection.setView(view);
        QVERIFY(detection.findChild<QLabel*>("patchReading")->text().contains("Box / patch"));
        QCOMPARE(positions(&detection, belowReadouts), start);
        view.summary.brightPixels = 5000;
        view.summary.patchSearchLimited = true;
        detection.setView(view);
        QCOMPARE(positions(&detection, belowReadouts), start);

        GuidingPanel guiding;
        guiding.resize(width, 1600);
        guiding.show();
        const QList<QWidget*> belowLock{guiding.findChild<QPushButton*>("autoSelectLockButton"),
            guiding.findChild<QPushButton*>("connectMountButton"), guiding.findChild<QPushButton*>("calibrateButton"),
            guiding.findChild<QDoubleSpinBox*>("toleranceSpinBox"), guiding.findChild<QPushButton*>("guideButton")};
        const QList<int> idle = positions(&guiding, belowLock);
        GuiderStatus status;
        status.lock.state = LockState::Locked;
        status.lock.region = {600, 420, 64, 64};
        status.lock.quality.contrast = 48;
        status.lock.quality.structureRatio = 0.62;
        status.lock.lastMatch = LockMatch{1.25, -0.5, 0.973, true, {}};
        status.lock.estimateValid = true;
        status.lock.estimateDx = 1.2;
        status.lock.estimateDy = -0.4;
        status.lock.estimateSamples = 6;
        guiding.setStatus(status);
        QCOMPARE(positions(&guiding, belowLock), idle);
        status.lock.state = LockState::Searching;
        status.lock.lastMatch = LockMatch{14.5, -22.0, 0.31, false, "match score 0.31 below 0.50"};
        status.lock.message = "No valid match for 3 s (match score 0.31 below 0.50). Searching within 60 pixels.";
        guiding.setStatus(status);
        QCOMPARE(positions(&guiding, belowLock), idle);
        status.lock.state = LockState::Locked;
        status.lock.message.clear();
        status.guide.mountConnected = true;
        status.guide.mountName = "Simulated mount";
        status.guide.mount.connected = status.guide.mount.tracking = status.guide.mount.canPulseGuide = true;
        status.guide.mount.guideRateRa = status.guide.mount.guideRateDec = 0.0021;
        status.guide.mode = GuideMode::Calibrating;
        status.guide.calibrationProgress = "taking up declination backlash (2.5 s)";
        guiding.setStatus(status);
        QCOMPARE(positions(&guiding, belowLock), idle);
        GuideCalibration calibration;
        calibration.west = {0.004, 0.001};
        calibration.north = {-0.001, 0.004};
        calibration.arcsecPerPixel = 1.85;
        status.guide.calibration = calibration;
        status.guide.guideSpeedPixelsPerFrame = 0.12;
        status.guide.mode = GuideMode::Guiding;
        status.guide.pulses = 12;
        status.guide.lastPulse = GuidePulse{GuideDirection::West, 340};
        guiding.setStatus(status);
        QVERIFY(guiding.findChild<QLabel*>("guidingLabel")->text().contains("12 pulses"));
        QCOMPARE(positions(&guiding, belowLock), idle);
    }
}

void UiTest::livePanelInjectionEvidenceAndSavedSettings()
{
    QTemporaryDir output;
    QVERIFY(output.isValid());
    DetectionSettings chosen{7.5, 9, 500, true, 5.25, 3.5, 0.75};
    chosen.stabilizeDetection = true; // Feature-116: as the Flashes watch starts.
    {
        MainWindow window(nullptr, output.path());
        window.show();
        useSynthetic(window);
        auto* panel = window.findChild<DetectionPanel*>();
        auto* dock = window.findChild<QDockWidget*>("detectionDock");
        dock->raise();
        auto* preview = window.findChild<PreviewWidget*>("previewWidget");
        auto* start = window.findChild<QPushButton*>("startButton");
        auto* stop = window.findChild<QPushButton*>("stopButton");
        auto* inject = window.findChild<QPushButton*>("injectBlipButton");
        QVERIFY(panel && dock && preview && start && stop && inject);
        QCOMPARE(panel->settings().sigma, 6.0);
        panel->findChild<QDoubleSpinBox*>("detectionSigma")->setValue(chosen.sigma);
        panel->findChild<QSpinBox*>("detectionMinPixels")->setValue(chosen.minPixels);
        panel->findChild<QSpinBox*>("detectionMaxPixels")->setValue(chosen.maxPixels);
        panel->findChild<QDoubleSpinBox*>("detectionMaxBoxRatio")->setValue(chosen.maxPatchBoxRatio);
        panel->findChild<QDoubleSpinBox*>("detectionReferenceTime")->setValue(chosen.referenceTimeConstantSeconds);
        panel->findChild<QDoubleSpinBox*>("detectionMinNoise")->setValue(chosen.minNoiseAdu);
        // Feature-31: the flash goes on the all-sunlit synthetic Moon, so the
        // flashes' ceiling is off (chosen has it at 0).
        panel->findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(chosen.ignoreAboveShare);
        // Feature-79: the Flashes watch starts with an 8 px margin; chosen has none.
        QCOMPARE(panel->settings().ignoreMarginPixels, 8);
        panel->findChild<QSpinBox*>("detectionIgnoreMargin")->setValue(chosen.ignoreMarginPixels);
        start->click();
        window.findChild<QPushButton*>("monitoringButton")->click();
        QVERIFY(stop->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
        panel->findChild<QComboBox*>("detectionOverlay")->setCurrentIndex(1);
        QTRY_VERIFY_WITH_TIMEOUT(!panel->overlayImage().isNull(), 5000);
        QCOMPARE(panel->settings(), chosen);
        QDir().mkpath(SELENEWATCH_UI_QA_DIR);
        QVERIFY(window.grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/window-sigma.png"));
        panel->findChild<QComboBox*>("detectionOverlay")->setCurrentIndex(2);
        QTest::qWait(150);
        QVERIFY(window.grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/window-noise.png"));
        // Excluded mask overlay: toggle the Show mask checkbox right beside Ignore brighter than,
        // verify it syncs with Preview overlay and hatches the bright synthetic Moon while keeping sky clear.
        auto* advToggle = panel->findChild<QToolButton*>("advancedDetectionToggle");
        QVERIFY(advToggle);
        if (!advToggle->isChecked()) advToggle->click();
        auto* showMaskCheck = panel->findChild<QCheckBox*>("detectionShowExcludedMask");
        QVERIFY(showMaskCheck && !showMaskCheck->isChecked());
        if (auto* scroll = panel->findChild<QScrollArea*>()) scroll->ensureWidgetVisible(showMaskCheck);
        panel->findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(50);
        showMaskCheck->setChecked(true);
        QCOMPARE(panel->overlay(), DetectionOverlay::Mask);
        QCOMPARE(panel->findChild<QComboBox*>("detectionOverlay")->currentIndex(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            const QImage img = panel->overlayImage();
            if (img.isNull()) return false;
            bool sawClear = false;
            bool sawExcluded = false;
            for (int y = 0; y < img.height(); y += 4)
            {
                for (int x = 0; x < img.width(); x += 4)
                {
                    const int a = qAlpha(img.pixel(x, y));
                    if (a == 0) sawClear = true;
                    else if (a > 0) sawExcluded = true;
                }
            }
            return sawClear && sawExcluded;
        }()), 5000);
        QVERIFY(window.grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/window-mask.png"));
        showMaskCheck->setChecked(false);
        QCOMPARE(panel->overlay(), DetectionOverlay::None);
        panel->findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(chosen.ignoreAboveShare);
        panel->findChild<QComboBox*>("detectionOverlay")->setCurrentIndex(2);
        QVERIFY(!showMaskCheck->isChecked());
        QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
        QTRY_VERIFY_WITH_TIMEOUT(inject->isEnabled(), 3000);
        auto* readout = window.findChild<QLabel*>("blipStatusLabel");
        QTRY_VERIFY_WITH_TIMEOUT(readout->text().contains("sigma at centre"), 3000);
        // Closing the panel must leave the same trigger running.
        dock->hide();
        window.findChild<QDoubleSpinBox*>("blipFwhmSpinBox")->setValue(4);
        window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(80);
        window.findChild<QSpinBox*>("blipFramesSpinBox")->setValue(1);
        inject->click();
        QString clipFolder;
        const QString moonOut = latestWatch(eventsFolder(output.path(), Target::Moon))+"/clips";
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            const auto dirs = QDir(moonOut).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const auto& dir : dirs)
            {
                const QString path = QDir(moonOut).filePath(dir);
                if (text(QDir(path).filePath("event.txt")).contains("complete: yes")) { clipFolder = path; return true; }
            }
            return false;
        })(), 10000);
        const QString metadata = text(QDir(clipFolder).filePath("event.txt"));
        QVERIFY(metadata.contains("sigma=7.5 min_pixels=9 max_pixels=500 one_frame=yes"));
        QVERIFY(metadata.contains("max_patch_box_ratio=5.25 reference_time_constant_seconds=3.5 min_noise_adu=0.75"));
        QCOMPARE(metadata.count(" test_blip="), 1);
        SerReader reader;
        std::string error;
        QVERIFY2(reader.open(std::filesystem::path(QDir(clipFolder).filePath("event.ser").toStdWString()), 30, error), error.c_str());
        int checked = 0;
        for (const QString& line : metadata.split('\n'))
        {
            bool isFrame = false;
            const int position = line.section(' ', 0, 0).toInt(&isFrame);
            if (!isFrame || line.contains(" test_blip=")) continue;
            const uint64_t index = line.section(' ', 1, 1).toULongLong();
            Frame stored;
            stored.data.resize(reader.frameBytes());
            QVERIFY(reader.readFrame(position, stored, error));
            Frame expected;
            paintSyntheticFrame(expected, stored.width, stored.height, index, false);
            QCOMPARE(stored.data, expected.data);
            ++checked;
        }
        QVERIFY(checked > 1);
        dock->show();
        window.resize(1550, 900);
        QTest::qWait(100);
        QVERIFY(window.grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/window-resized.png"));
        stop->click();
        QVERIFY(!inject->isEnabled());
    }
    MainWindow restored(nullptr, output.path());
    QCOMPARE(restored.findChild<DetectionPanel*>()->settings(), chosen);
}

void UiTest::stretchARecordingWhileCapturingThenRestoreSettings()
{
    QTemporaryDir output;
    const QString input = QDir(output.path()).filePath("faint-test.ser");
    QFile file(input);
    QVERIFY(file.open(QIODevice::WriteOnly));
    SerWriter writer(file);
    QString reason;
    for (int i = 0; i < 100; ++i)
    {
        Frame frame; frame.width = 64; frame.height = 48; frame.format = PixelFormat::Mono16;
        frame.significantBits = 12; frame.alignment = BitAlignment::High; frame.testSource = true;
        frame.frameIndex = static_cast<uint64_t>(i);
        frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{i * 100};
        for (int y = 0; y < 48; ++y) for (int x = 0; x < 64; ++x)
        {
            const int value = (x == 0 && y == 0 ? 4000 : 8 + (x + y) % 48) << 4;
            frame.data.push_back(static_cast<uint8_t>(value & 255)); frame.data.push_back(static_cast<uint8_t>(value >> 8));
        }
        if (i == 0) QVERIFY(writer.start(frame, "TEST faint recording", reason));
        QVERIFY(writer.append(frame, reason));
    }
    QVERIFY(writer.finish(reason)); file.close();
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray inputBefore = file.readAll(); file.close();
    DisplaySettings savedDisplay;
    const CaptureSettings chosen{0.3, 0.25, 0.6, size_t{128} * 1024 * 1024};
    {
        MainWindow window(nullptr, QDir(output.path()).filePath("events"));
        window.selectRecording(input); window.show();
        window.setTestingTools(true); // the test flash on a recording
        ObservingSite site;
        site.focalLengthMm = 1196;
        site.pixelSizeUm = 2.9;
        window.applySite(site, false, "pool.ntp.org");
        auto* panel = window.findChild<DisplayPanel*>();
        auto* capture = window.findChild<CaptureStorageDialog*>();
        window.findChild<QToolButton*>("toolDisplayButton")->click();
        capture->setCaptureSettings(chosen);
        auto* start = window.findChild<QPushButton*>("startButton");
        auto* stop = window.findChild<QPushButton*>("stopButton");
        auto* preview = window.findChild<PreviewWidget*>();
        start->click();
        auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
        QTRY_VERIFY_WITH_TIMEOUT(monitoring->isEnabled(), 5000);
        monitoring->click();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(panel->findChild<QDoubleSpinBox*>("displayWhite")->maximum(), 4095.0, 3000);
        QVERIFY(!capture->findChild<QDoubleSpinBox*>("historySeconds")->isEnabled());
        const auto brightness = [&] {
            const QRect rect = preview->imageRect();
            const QPoint point(rect.x() + rect.width() * 47 / 64, rect.y() + rect.height() * 24 / 48);
            const QImage snapshot = preview->grab().toImage();
            return qGray(snapshot.pixel(point * snapshot.devicePixelRatio()));
        };
        // Measure the native 12-bit samples while monitoring. Use a typed
        // width for the marked flash and verify it reaches the clip below.
        window.findChild<QToolButton*>("previewMeasure")->click();
        auto* tabs = window.findChild<QTabWidget*>("measureTabs");
        tabs->setCurrentIndex(1);
        window.findChild<QDoubleSpinBox*>("measureSeeing")->setValue(2.5);
        window.findChild<QRadioButton*>("measureModeSeeing")->click();
        QVERIFY(window.currentPointWidth().known());
        tabs->setCurrentIndex(0);
        window.findChild<QToolButton*>("measureDraw")->click();
        emit preview->regionSelected(QRect(3, 5, 10, 10));
        auto* stats = window.findChild<QLabel*>("measureStats");
        QTRY_VERIFY_WITH_TIMEOUT(stats->text().contains("25.0 ADU"), 3000);
        const int linear = brightness();
        auto* mode = panel->findChild<QComboBox*>("displayMode");
        mode->setCurrentIndex(2);
        QTRY_VERIFY_WITH_TIMEOUT(brightness() > linear + 30, 3000);
        QDir().mkpath(SELENEWATCH_DISPLAY_QA_DIR);
        QVERIFY(window.grab().save(QString(SELENEWATCH_DISPLAY_QA_DIR) + "/window-auto.png"));
        mode->setCurrentIndex(1);
        panel->findChild<QDoubleSpinBox*>("displayBlack")->setValue(8);
        panel->findChild<QDoubleSpinBox*>("displayWhite")->setValue(64);
        const int normal = brightness();
        panel->findChild<QCheckBox*>("displayInvert")->setChecked(true);
        QCOMPARE(brightness() + normal, 255);
        panel->findChild<QCheckBox*>("displayInvert")->setChecked(false);
        QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
        window.findChild<QDoubleSpinBox*>("blipFwhmSpinBox")->setValue(4);
        window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(50);
        window.findChild<QSpinBox*>("blipFramesSpinBox")->setValue(1);
        auto* inject = window.findChild<QPushButton*>("injectBlipButton");
        auto* sigmaLbl = window.findChild<QLabel*>("sigmaReading");
        QTRY_VERIFY_WITH_TIMEOUT(inject->isEnabled() && !sigmaLbl->text().contains("Adapting") && !sigmaLbl->text().contains("Learning"), 6000);
        inject->click();
        QString folder;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            QDir events(latestWatch(eventsFolder(QDir(output.path()).filePath("events"), Target::Moon))+"/clips");
            for (const auto& entry : events.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (text(events.filePath(entry + "/event.txt")).contains("complete: yes")) { folder = events.filePath(entry); return true; }
            return false;
        })(), 5000);
        const QString metadata = text(QDir(folder).filePath("event.txt"));
        QVERIFY2(metadata.contains("point_width: fwhm_px=5.00 source=typed"), qPrintable(metadata.left(2000)));
        QVERIFY(stats->text().contains("25.0 ADU"));
        QVERIFY(metadata.contains("capture_history_seconds: 0.3"));
        QVERIFY(metadata.contains("capture_post_seconds: 0.25"));
        QCOMPARE(metadata.count(" test_blip="), 1);
        SerReader source, saved;
        std::string error;
        QVERIFY(source.open(std::filesystem::path(input.toStdWString()), 10, error));
        QVERIFY(saved.open(std::filesystem::path(QDir(folder).filePath("event.ser").toStdWString()), 10, error));
        int checked = 0;
        for (const auto& line : metadata.split('\n'))
        {
            bool isFrame = false;
            const int position = line.section(' ', 0, 0).toInt(&isFrame);
            if (!isFrame || line.contains(" test_blip=")) continue;
            Frame original, stored;
            original.data.resize(source.frameBytes()); stored.data.resize(saved.frameBytes());
            QVERIFY(source.readFrame(line.section(' ', 1, 1).toInt(), original, error));
            QVERIFY(saved.readFrame(position, stored, error));
            QCOMPARE(stored.data, original.data);
            QCOMPARE(stored.timestamp, original.timestamp);
            ++checked;
        }
        QVERIFY(checked > 1);
        stop->click();
        QVERIFY(capture->findChild<QDoubleSpinBox*>("historySeconds")->isEnabled());
        // A stopped recording can still be restretched from the retained raw frame.
        const int before = brightness();
        panel->findChild<QSlider*>("blackSlider")->setValue(12);
        QVERIFY(brightness() != before);
        savedDisplay = panel->displaySettings();
        QVERIFY(window.grab().save(QString(SELENEWATCH_DISPLAY_QA_DIR) + "/window-levels-stopped.png"));
    }
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), inputBefore);
    MainWindow restored(nullptr, QDir(output.path()).filePath("restored-events"));
    auto* panel = restored.findChild<DisplayPanel*>();
    auto* restoredCapture = restored.findChild<CaptureStorageDialog*>();
    QCOMPARE(panel->displaySettings().mode, savedDisplay.mode);
    QCOMPARE(panel->displaySettings().black, savedDisplay.black);
    QCOMPARE(restoredCapture->captureSettings().historySeconds, chosen.historySeconds);
    QCOMPARE(restoredCapture->captureSettings().memoryBytes, chosen.memoryBytes);
}

void UiTest::outputFolderSafetyAndMigration()
{
    // Non-cloud local default and cloud-sync heuristic.
    const QString defRoot = defaultOutputFolder();
    QVERIFY(!defRoot.isEmpty());
    QVERIFY(!isCloudSyncedPath(defRoot));
    QVERIFY(isCloudSyncedPath("C:/Users/Alice/OneDrive/SeleneWatch"));
    QVERIFY(isCloudSyncedPath("D:/Dropbox/Astro"));
    QVERIFY(!isCloudSyncedPath("D:/Astro/SeleneWatch"));

    // Unplugged / missing drive letter check never silently falls back.
    QString missingDrive;
    for (char letter = 'Z'; letter >= 'G'; --letter)
    {
        const QString cand = QString("%1:/").arg(letter);
        if (!QDir(cand).exists())
        {
            missingDrive = QString("%1:/MissingSeleneWatch").arg(letter);
            break;
        }
    }
    if (!missingDrive.isEmpty())
    {
        const OutputFolderCheck chk = checkOutputFolder(missingDrive, 1024ULL * 1024, false);
        QVERIFY(!chk.ok);
        QVERIFY(chk.mountMissing);
    }

    // Legacy events/ files are left untouched during migration.
    QTemporaryDir legacyTmp;
    QVERIFY(legacyTmp.isValid());
    const QString legacyClip = legacyTmp.filePath("events/20260101-000000-000/clip.txt");
    QDir().mkpath(QFileInfo(legacyClip).absolutePath());
    {
        QFile f(legacyClip);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("legacy evidence untouched");
    }
    QSettings().setValue("recording/folder", legacyTmp.filePath("old_rec"));
    migrateOutputSettings();
    QCOMPARE(QSettings().value("settingsVersion").toInt(), kCurrentSettingsVersion);
    QVERIFY(!QSettings().contains("recording/folder"));
    QVERIFY(QFileInfo::exists(legacyClip));

    // Persistence across MainWindow restart + refusal when custom folder vanishes.
    QTemporaryDir rootTmp;
    QVERIFY(rootTmp.isValid());
    const QString customRoot = rootTmp.filePath("AstroOut");
    QDir().mkpath(customRoot);

    QSettings().setValue("output/folder", customRoot);
    {
        MainWindow w1;
        QCOMPARE(QDir::cleanPath(QSettings().value("output/folder").toString()), QDir::cleanPath(customRoot));
    }
    QCOMPARE(QDir::cleanPath(QSettings().value("output/folder").toString()), QDir::cleanPath(customRoot));

    MainWindow window;
    useSynthetic(window);
    auto* startBtn = window.findChild<QPushButton*>("startButton");
    auto* stopBtn = window.findChild<QPushButton*>("stopButton");
    QPushButton* monitorBtn = nullptr;
    for (auto* b : window.findChildren<QPushButton*>())
    {
        if (b->objectName() == "monitorButton" || b->objectName() == "startMonitoringButton"
            || b->text().contains("Start monitoring", Qt::CaseInsensitive))
        {
            monitorBtn = b;
            break;
        }
    }
    auto* recordBtn = window.findChild<QPushButton*>("recordButton");
    auto* modeLabel = window.findChild<QLabel*>("captureModeLabel");
    auto* tlPanel = window.findChild<TimelapsePanel*>("timelapsePanel");
    QVERIFY(startBtn);
    QVERIFY(stopBtn);
    QVERIFY(monitorBtn);
    QVERIFY(recordBtn);
    QVERIFY(modeLabel);
    QVERIFY(tlPanel);
    auto* tlStartBtn = tlPanel->findChild<QPushButton*>("timelapseStartButton");
    QVERIFY(tlStartBtn);

    startBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(recordBtn->isEnabled(), 5000);

    // Delete the remembered custom output folder while Preview is active;
    // Monitoring, Manual Record, and Time-lapse must all refuse without fallback.
    QVERIFY(QDir(customRoot).removeRecursively());

    monitorBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!modeLabel->text().contains("MONITORING"));

    recordBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!recordBtn->text().contains("Stop"));

    tlStartBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!tlStartBtn->text().contains("Stop"));

    stopBtn->click();
    QVERIFY(!QDir(customRoot).exists());
}

void UiTest::watchesCanChangeInPreviewAndTransitControlsFollowTheMoon()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    useSynthetic(window);
    auto* panel = window.findChild<DetectionPanel*>();
    auto* watch = panel->findChild<QComboBox*>("targetChoice");
    auto* timeLapse = window.findChild<TimelapsePanel*>();
    auto* transits = timeLapse->findChild<QCheckBox*>("timelapseWatchTransits");
    auto* configure = timeLapse->findChild<QPushButton*>("timelapseConfigureTransits");
    auto* start = window.findChild<QPushButton*>("startButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    auto* record = window.findChild<QPushButton*>("recordButton");
    auto* startLapse = timeLapse->findChild<QPushButton*>("timelapseStartButton");
    QVERIFY(!transits->isChecked());
    start->click();
    QTRY_VERIFY(watch->isEnabled() && monitoring->isEnabled() && !start->isEnabled());

    chooseWatch(window, Watch::SkySlow);
    QTRY_VERIFY(watch->isEnabled());
    QCOMPARE(panel->watch(), Watch::SkySlow);
    QCOMPARE(panel->settings().referenceTimeConstantSeconds, 10.0);
    auto* drift = panel->findChild<QCheckBox*>("compensateStarDrift");
    QVERIFY(drift && !drift->isHidden() && !drift->isChecked());
    drift->setChecked(true);
    QVERIFY(panel->settings().compensateStarDrift);
    QTRY_VERIFY(!panel->findChild<QLabel*>("stabilizeStatus")->isHidden());
    QVERIFY(transits->isHidden());
    QVERIFY(!window.findChild<GuidingPanel*>()->isEnabled());
    chooseWatch(window, Watch::MoonFlashes);
    QTRY_VERIFY(watch->isEnabled());
    QVERIFY(drift->isHidden());
    QVERIFY(!panel->settings().compensateStarDrift);
    QVERIFY(!transits->isHidden());
    QVERIFY(window.findChild<GuidingPanel*>()->isEnabled());

    // The configure button opens the existing watch without stopping Preview.
    transits->setChecked(true);
    QVERIFY(configure->isEnabled());
    configure->click();
    QTRY_VERIFY(watch->isEnabled());
    QCOMPARE(panel->watch(), Watch::MoonShadows);
    QCOMPARE(panel->settings().sigma, 12.0);
    QVERIFY(!start->isEnabled());
    panel->findChild<QDoubleSpinBox*>("detectionSigma")->setValue(15.0);
    chooseWatch(window, Watch::Sky);
    QTRY_VERIFY(watch->isEnabled());
    QVERIFY(!drift->isChecked());
    chooseWatch(window, Watch::SkySlow);
    QTRY_VERIFY(watch->isEnabled());
    QVERIFY(drift->isChecked());
    chooseWatch(window, Watch::MoonShadows);
    QTRY_VERIFY(watch->isEnabled());
    QCOMPARE(panel->settings().sigma, 15.0);

    record->click();
    QTRY_VERIFY(!watch->isEnabled() && record->text().contains("Stop"));
    record->click();
    QTRY_VERIFY(watch->isEnabled());
    monitoring->click();
    QTRY_VERIFY(!watch->isEnabled() && monitoring->text().contains("Stop"));
    QVERIFY(!startLapse->isEnabled());
    monitoring->click();
    QTRY_VERIFY(watch->isEnabled());

    auto settings = timeLapse->settings();
    settings.intervalSeconds = 2;
    settings.captureWindowSeconds = 0.3;
    timeLapse->setSettings(settings);
    QTRY_VERIFY_WITH_TIMEOUT(startLapse->isEnabled(), 5000);
    startLapse->click();
    QTRY_VERIFY(!watch->isEnabled() && !transits->isEnabled() && startLapse->text().contains("Stop"));
    auto* transitStatus = timeLapse->findChild<QLabel*>("timelapseTransitStatus");
    QTRY_VERIFY(!transitStatus->text().isEmpty());
    // Feature-44: Detection controls lock during time-lapse, and
    // a banner states that active shadow/transit monitoring is taking place.
    auto* measureBtn = window.findChild<QToolButton*>("previewMeasure");
    auto* sigmaBox = panel->findChild<QDoubleSpinBox*>("detectionSigma");
    auto* tlBanner = panel->findChild<QLabel*>("detectionTimeLapseBanner");
    QVERIFY(measureBtn && measureBtn->isEnabled());
    QVERIFY(sigmaBox && !sigmaBox->isEnabled());
    QVERIFY(tlBanner && !tlBanner->isHidden() && tlBanner->text().contains("shadows / transits"));
    startLapse->click();
    QTRY_VERIFY(watch->isEnabled());
    QVERIFY(measureBtn->isEnabled() && sigmaBox->isEnabled() && tlBanner->isHidden());
    QVERIFY(!timeLapse->findChild<QPushButton*>("timelapseOpenTransits")->isHidden());

    // Planet preset keeps Also watch for transits available (Sky watches hide it).
    auto* preset = timeLapse->findChild<QComboBox*>("timelapsePreset");
    preset->setCurrentIndex(1);
    QVERIFY(!transits->isHidden());
    QVERIFY(timeLapse->settings().watchTransits);
}

void UiTest::timelapsePanelAndResharpenWorkflow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window(nullptr, dir.path());
    useSynthetic(window);

    auto* tl = window.findChild<TimelapsePanel*>("timelapsePanel");
    QVERIFY(tl);
    auto* preset = tl->findChild<QComboBox*>("timelapsePreset");
    auto* interval = tl->findChild<QDoubleSpinBox*>("timelapseInterval");
    auto* winSpin = tl->findChild<QDoubleSpinBox*>("timelapseWindow");
    auto* keepPct = tl->findChild<QDoubleSpinBox*>("timelapseKeepPercent");
    auto* maxFrames = tl->findChild<QSpinBox*>("timelapseMaxFrames");
    auto* selectAnchor = tl->findChild<QToolButton*>("timelapseSelectAnchor");
    auto* anchorLabel = tl->findChild<QLabel*>("timelapseAnchorLabel");
    auto* startTl = tl->findChild<QPushButton*>("timelapseStartButton");
    auto* statsLabel = tl->findChild<QLabel*>("timelapseStats");
    QVERIFY(preset && interval && winSpin && keepPct && maxFrames && selectAnchor && anchorLabel && startTl && statsLabel);

    // Preset switch: Moon <-> Planet. Without an anchor the Moon warns that a
    // passing cloud can rotate a stack; a planet does not use one.
    preset->setCurrentIndex(1); // Planet
    QCOMPARE(keepPct->value(), 15.0);
    QCOMPARE(maxFrames->value(), 200);
    QVERIFY(!selectAnchor->isEnabled());
    QVERIFY2(anchorLabel->text().startsWith("Not used"), qPrintable(anchorLabel->text()));
    preset->setCurrentIndex(0); // Moon
    QCOMPARE(keepPct->value(), 25.0);
    QCOMPARE(maxFrames->value(), 150);
    QVERIFY2(anchorLabel->text().startsWith("No anchor") && anchorLabel->text().contains("rotate a stack wrongly"),
        qPrintable(anchorLabel->text()));

    // window <= interval invariant in both directions.
    interval->setValue(1.0);
    winSpin->setValue(2.0);
    QCOMPARE(interval->value(), 2.0);
    interval->setValue(0.5);
    QCOMPARE(winSpin->value(), 0.5);

    // Start Preview so we can select a sunlit lunar anchor by dragging on PreviewWidget.
    window.findChild<QPushButton*>("startButton")->click();
    auto* preview = window.findChild<PreviewWidget*>();
    QVERIFY(preview);
    QTRY_VERIFY_WITH_TIMEOUT(preview->imageRect().width() > 40 && selectAnchor->isEnabled(), 5000);

    selectAnchor->setChecked(true);
    const QRect imgRect = preview->imageRect();
    const QPoint p0(imgRect.left() + imgRect.width() / 4, imgRect.top() + imgRect.height() / 4);
    const QPoint p1(imgRect.left() + (imgRect.width() * 3) / 4, imgRect.top() + (imgRect.height() * 3) / 4);
    QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, p0);
    QTest::mouseMove(preview, (p0 + p1) / 2);
    QTest::mouseMove(preview, p1);
    QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, p1);
    QTRY_VERIFY_WITH_TIMEOUT(tl->settings().lunarAnchor.has_value(), 2000);
    QVERIFY(anchorLabel->text().contains("Anchor ("));

    const auto lunarAnchor = tl->settings().lunarAnchor;
    const int fixedCameraIndex = preset->findText("Fixed camera");
    QVERIFY(fixedCameraIndex >= 0);
    preset->setCurrentIndex(fixedCameraIndex);
    QCOMPARE(interval->value(), 5.0);
    QCOMPARE(winSpin->value(), 1.0);
    QCOMPARE(maxFrames->value(), 1);
    QVERIFY(!tl->settings().lunarAnchor && !selectAnchor->isEnabled());
    QVERIFY(!tl->findChild<QCheckBox*>("timelapseCropLock")->isEnabled());
    QVERIFY(tl->findChild<QCheckBox*>("timelapseWatchTransits")->isHidden());
    interval->setValue(8.0);
    {
        TimelapsePanel reopened;
        QCOMPARE(reopened.settings().preset, TimelapsePreset::FixedCamera);
        QCOMPARE(reopened.settings().intervalSeconds, 8.0);
    }
    preset->setCurrentIndex(0);
    QCOMPARE(interval->value(), 0.5);
    QCOMPARE(tl->settings().lunarAnchor, lunarAnchor);
    preset->setCurrentIndex(fixedCameraIndex);
    QCOMPARE(interval->value(), 8.0);
    preset->setCurrentIndex(0);

    // Configure rapid synthetic session and start / run / stop Time-lapse.
    interval->setValue(0.45);
    winSpin->setValue(0.25);
    tl->findChild<QComboBox*>("timelapseStopKind")->setCurrentIndex(0); // Manual stop

    startTl->click();
    QTRY_VERIFY_WITH_TIMEOUT(startTl->text().contains("Stop"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(statsLabel->text().contains("Stacks: 2"), 15000);

    auto* timingLabel = tl->findChild<QLabel*>("timelapseTiming");
    QVERIFY(timingLabel);

    startTl->click(); // Stop time-lapse manually and save the capture.
    QTRY_VERIFY_WITH_TIMEOUT(timingLabel->text().startsWith("Finished ("), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(startTl->text().contains("Start"), 5000);

    const QString tlRoot = timelapsesFolder(dir.path());
    const QStringList sessions = QDir(tlRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QCOMPARE(sessions.size(), 1);
    const QString sessionDir = QDir(tlRoot).filePath(sessions.first());
    QVERIFY(QDir(QDir(sessionDir).filePath("stacks")).entryList({"*.fits"}, QDir::Files).size() >= 2);
    QVERIFY(!QDir(QDir(sessionDir).filePath("sharpened")).exists());
    QVERIFY(!QFileInfo::exists(QDir(sessionDir).filePath("timelapse.mp4")));
    QVERIFY(timingLabel->text().contains("Ready to process"));
    for (const char* captureControl : {"timelapseSharpening", "timelapseMp4", "timelapseGif", "timelapseSer", "timelapseVideoFps"})
        QVERIFY(!tl->findChild<QWidget*>(captureControl));
    // Flash detection stays OFF during Time-lapse: no candidates log created.
    QVERIFY(!QFileInfo::exists(QDir(eventsFolder(dir.path(), Target::Moon)).filePath("candidates.txt")));

    // Test ResharpenDialog: opens session, previews best stack, applies & saves profile.
    SavedSharpeningProfile customProf;
    customProf.name = "UI Crisp";
    customProf.sharpening = sharpeningForPreset(SharpeningPreset::Medium);
    customProf.sharpening.amount = 1.8;
    customProf.sharpening.profileName = "UI Crisp";
    customProf.video.gamma = 1.45;
    customProf.video.autoStretch = false;
    customProf.video.exportCrop = TimelapseExportCrop{QRect(0, 0, 16, 16), QSize(64, 64)};
    customProf.video.mp4Quality = Mp4Quality::VeryHigh;
    saveNamedSharpeningProfile(customProf);
    const QString profileKey = "timelapse/profiles/" + sanitizeProfileName(customProf.name) + "/json";
    auto legacyProfile = QJsonDocument::fromJson(QSettings().value(profileKey).toByteArray()).object();
    auto legacyVideo = legacyProfile["video"].toObject();
    QVERIFY(!legacyVideo.contains("exportCrop"));
    legacyVideo["exportCrop"] = QJsonObject{{"x", 0}, {"y", 0}, {"width", 16}, {"height", 16}};
    legacyVideo["exportWidth"] = 620;
    legacyProfile["video"] = legacyVideo;
    legacyProfile["name"] = "Legacy crop";
    QSettings().setValue("timelapse/profiles/Legacy_crop/json", QJsonDocument(legacyProfile).toJson());
    // Feature-32: a duration and an end time are the session's Ends setting;
    // the time-lapse's own choice is when the session ends, or a number of stacks.
    auto* stopKindCombo = tl->findChild<QComboBox*>("timelapseStopKind");
    QCOMPARE(stopKindCombo->count(), 2);
    QVERIFY(!tl->findChild<QWidget*>("timelapseUtcEnd") && !tl->findChild<QWidget*>("timelapseDurationMin"));
    stopKindCombo->setCurrentIndex(1);
    QCOMPARE(tl->settings().stopKind, StopConditionKind::StackCount);
    stopKindCombo->setCurrentIndex(0);

    ResharpenDialog dlg(tlRoot, sessionDir, &window);
    QCOMPARE(dlg.windowTitle(), QString("Process time-lapse"));
    QVERIFY(dlg.windowFlags().testFlag(Qt::WindowMaximizeButtonHint));
    QVERIFY(dlg.windowFlags().testFlag(Qt::WindowMinimizeButtonHint));
    dlg.show();
    QCoreApplication::processEvents();
    auto* stackCombo = dlg.findChild<QComboBox*>("resharpenStackCombo");
    auto* beforeView = dlg.findChild<PreviewWidget*>("resharpenBefore");
    auto* afterView = dlg.findChild<PreviewWidget*>("resharpenAfter");
    auto* zoomFit = dlg.findChild<QToolButton*>("resharpenZoomFit");
    auto* zoom100 = dlg.findChild<QToolButton*>("resharpenZoom100");
    auto* zoom200 = dlg.findChild<QToolButton*>("resharpenZoom200");
    auto* zoom400 = dlg.findChild<QToolButton*>("resharpenZoom400");
    auto* zoomLbl = dlg.findChild<QLabel*>("resharpenZoomLabel");
    auto* statusLbl = dlg.findChild<QLabel*>("resharpenStatus");
    auto* applyBtn = dlg.findChild<QPushButton*>("resharpenApply");
    QVERIFY(stackCombo && beforeView && afterView && zoomFit && zoom100 && zoom200 && zoom400 && zoomLbl && statusLbl && applyBtn);
    QVERIFY(stackCombo->count() >= 2);
    QVERIFY(!beforeView->image().isNull());
    QVERIFY(!afterView->image().isNull());
    QVERIFY(zoomFit->isChecked());

    // The search for the clearest stack runs in the background and may show another stack when it ends.
    QTRY_VERIFY_WITH_TIMEOUT(!statusLbl->text().contains("checking for clearest"), 10000);

    // Sharpening options carry clickable ⓘ help links.
    for (const char* labelPrefix : {"USM radius (px)", "USM amount", "Noise threshold", "Pre-denoise"})
    {
        bool found = false;
        for (QLabel* label : dlg.findChildren<QLabel*>())
            found |= label->text().startsWith(QString("%1 <a").arg(labelPrefix)) && label->text().contains("ⓘ");
        QVERIFY2(found, qPrintable(QString("Missing ⓘ help for %1").arg(labelPrefix)));
    }

    // Zoom controls and left-drag pan synchronize Before and After views cleanly.
    zoom200->click();
    QVERIFY(zoom200->isChecked());
    QCOMPARE(zoomLbl->text(), QString("200%"));
    QVERIFY(std::abs(beforeView->zoom() - 2.0) < 1e-6);
    QVERIFY(std::abs(afterView->zoom() - 2.0) < 1e-6);
    zoom400->click();
    QVERIFY(zoom400->isChecked());
    QCOMPARE(zoomLbl->text(), QString("400%"));
    QVERIFY(std::abs(afterView->zoom() - 4.0) < 1e-6);
    {
        const QPointF start(beforeView->width() * 0.5, beforeView->height() * 0.5);
        const QPointF end = start + QPointF(40, -25);
        QMouseEvent press(QEvent::MouseButtonPress, start, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, end, end, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, end, end, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(beforeView, &press);
        QApplication::sendEvent(beforeView, &move);
        QApplication::sendEvent(beforeView, &release);
    }
    QVERIFY(beforeView->panOffset() != QPointF(0.0, 0.0));
    QCOMPARE(afterView->panOffset(), beforeView->panOffset());
    const QPointF savedPan = afterView->panOffset();

    auto* radiusSlider = dlg.findChild<QSlider*>("resharpenRadiusSlider");
    auto* amountSlider = dlg.findChild<QSlider*>("resharpenAmountSlider");
    auto* thresholdSlider = dlg.findChild<QSlider*>("resharpenThresholdSlider");
    auto* denoiseSlider = dlg.findChild<QSlider*>("resharpenDenoiseSlider");
    auto* gammaSlider = dlg.findChild<QSlider*>("resharpenGammaSlider");
    auto* blackSlider = dlg.findChild<QSlider*>("resharpenBlackSlider");
    auto* whiteSlider = dlg.findChild<QSlider*>("resharpenWhiteSlider");
    auto* autoStretch = dlg.findChild<QCheckBox*>("resharpenAutoStretch");
    auto* rebuildOnly = dlg.findChild<QCheckBox*>("resharpenRebuildOnly");
    auto* amountSpin = dlg.findChild<QDoubleSpinBox*>("resharpenAmount");
    auto* gammaSpin = dlg.findChild<QDoubleSpinBox*>("resharpenGamma");
    QVERIFY(radiusSlider && amountSlider && thresholdSlider && denoiseSlider
        && gammaSlider && blackSlider && whiteSlider && autoStretch && rebuildOnly && amountSpin && gammaSpin);

    // Sync slider -> spin box and verify coalesced live after-preview refreshes while keeping zoom & pan.
    const QImage afterBefore = afterView->image();
    const QImage beforeImage = beforeView->image();
    amountSlider->setValue(260); // 2.60
    QVERIFY(std::abs(amountSpin->value() - 2.60) < 1e-4);
    QTRY_VERIFY_WITH_TIMEOUT(afterView->image() != afterBefore, 2000);
    QVERIFY(std::abs(afterView->zoom() - 4.0) < 1e-6);
    QCOMPARE(afterView->panOffset(), savedPan);
    // Feature-84: the stretch comes from the unsharpened stack, so Before does not change.
    QCOMPARE(beforeView->image(), beforeImage);

    // Feature-84: deconvolution controls, the limb measurement and Blink.
    auto* deconvMethod = dlg.findChild<QComboBox*>("resharpenDeconvMethod");
    auto* deconvBox = dlg.findChild<QWidget*>("resharpenDeconvBox");
    auto* psfShape = dlg.findChild<QComboBox*>("resharpenPsfShape");
    auto* moffatBeta = dlg.findChild<QDoubleSpinBox*>("resharpenMoffatBeta");
    auto* iterations = dlg.findChild<QSpinBox*>("resharpenDeconvIterations");
    auto* measureLimb = dlg.findChild<QToolButton*>("resharpenMeasureLimb");
    auto* psfStatus = dlg.findChild<QLabel*>("resharpenPsfStatus");
    auto* blink = dlg.findChild<QToolButton*>("resharpenBlink");
    auto* scales = dlg.findChild<QComboBox*>("resharpenWaveletScales");
    QVERIFY(deconvMethod && deconvBox && psfShape && moffatBeta && iterations && measureLimb && psfStatus && blink && scales);
    QVERIFY(dlg.findChild<QDoubleSpinBox*>("resharpenWaveletL6"));
    QVERIFY(!deconvBox->isVisibleTo(&dlg));
    const QImage beforeDeconv = afterView->image();
    deconvMethod->setCurrentIndex(deconvMethod->findData(static_cast<int>(DeconvolutionMethod::LucyRichardson)));
    QVERIFY(deconvBox->isVisibleTo(&dlg) && iterations->isVisibleTo(&dlg) && !moffatBeta->isVisibleTo(&dlg));
    QTRY_VERIFY_WITH_TIMEOUT(afterView->image() != beforeDeconv, 4000);
    QCOMPARE(beforeView->image(), beforeImage);
    psfShape->setCurrentIndex(psfShape->findData(static_cast<int>(PsfShape::Moffat)));
    QVERIFY(moffatBeta->isVisibleTo(&dlg));
    deconvMethod->setCurrentIndex(deconvMethod->findData(static_cast<int>(DeconvolutionMethod::Wiener)));
    QVERIFY(!iterations->isVisibleTo(&dlg));
    measureLimb->click();
    QVERIFY(psfStatus->isVisibleTo(&dlg));
    QVERIFY(psfStatus->text().startsWith("Measured on the limb") || psfStatus->text().startsWith("Not measured"));
    blink->click();
    QTRY_VERIFY_WITH_TIMEOUT(afterView->image() == beforeView->image(), 2000);
    blink->click();
    QVERIFY(afterView->image() != beforeView->image());
    deconvMethod->setCurrentIndex(deconvMethod->findData(static_cast<int>(DeconvolutionMethod::Off)));
    QVERIFY(!deconvBox->isVisibleTo(&dlg));
    zoomFit->click();
    QVERIFY(beforeView->isFitToWindow() && afterView->isFitToWindow());

    // Sync spin box -> slider and check enable/disable states.
    gammaSpin->setValue(1.25);
    QCOMPARE(gammaSlider->value(), 125);
    QVERIFY(!blackSlider->isEnabled() && !whiteSlider->isEnabled());
    autoStretch->setChecked(false);
    QVERIFY(blackSlider->isEnabled() && whiteSlider->isEnabled());
    autoStretch->setChecked(true);
    QVERIFY(!blackSlider->isEnabled() && !whiteSlider->isEnabled());

    QVERIFY(!rebuildOnly->isChecked() && !rebuildOnly->isEnabled());
    QVERIFY(amountSlider->isEnabled() && radiusSlider->isEnabled());

    amountSpin->setValue(2.1);
    QTRY_VERIFY_WITH_TIMEOUT(amountSlider->value() == 210, 1000);
    applyBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(statusLbl->text().startsWith("Done:"), 15000);

    const QStringList reDirs = QDir(sessionDir).entryList({"sharpened_*"}, QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(reDirs.size(), 1);
    const QString reOut = QDir(sessionDir).filePath(reDirs.first());
    QVERIFY(QFileInfo::exists(QDir(reOut).filePath("timelapse.mp4")));
    QVERIFY(QDir(QDir(reOut).filePath("sharpened")).entryList({"*.fits"}, QDir::Files).size() >= 2);

    // Exercise overlap, stack inspection, rebuild from a processing run, and re-alignment.
    {
        auto* cropCheck = dlg.findChild<QCheckBox*>("resharpenCropOverlap");
        auto* brightCombo = dlg.findChild<QComboBox*>("resharpenBrightnessLevel");
        QVERIFY(cropCheck && brightCombo);
        QCOMPARE(brightCombo->count(), 3);
        QCOMPARE(brightCombo->currentData().toInt(), static_cast<int>(BrightnessLevellingMode::Global));
        brightCombo->setCurrentIndex(2); // GlobalAndPatchy
        QCoreApplication::processEvents();
        brightCombo->setCurrentIndex(0); // Off
        QCoreApplication::processEvents();
        brightCombo->setCurrentIndex(1); // Global
        QCoreApplication::processEvents();

        // Save a distinct cropped overlap in session profile and reopen in dialog.
        SharpeningSettings ls;
        VideoToneSettings lv;
        QString perr;
        const QString profPath = QDir(sessionDir).filePath("sharpening_profile.json");
        QVERIFY(loadProfileJson(profPath, ls, lv, perr));
        QVERIFY(saveProfileJson(profPath, ls, lv, perr, QRect(40, 40, 200, 140)));
        dlg.openSession(sessionDir);
        QCoreApplication::processEvents();

        cropCheck->setChecked(true);
        QCoreApplication::processEvents();
        const QImage croppedImg = afterView->image();
        QCOMPARE(croppedImg.size(), QSize(200, 140));
        cropCheck->setChecked(false);

        // Verify live quality filter summary, Keep sharpest %, stack inspector table,
        // Dropped navigation buttons, and manual per-stack keep/drop override.
        auto* qMode = dlg.findChild<QComboBox*>("resharpenQualityMode");
        auto* qKeepBest = dlg.findChild<QDoubleSpinBox*>("resharpenKeepBestPct");
        auto* qSummary = dlg.findChild<QLabel*>("resharpenQualitySummary");
        auto* nextDrop = dlg.findChild<QToolButton*>("resharpenNextDropped");
        auto* inspectBtn = dlg.findChild<QToolButton*>("resharpenInspectStacks");
        auto* resetBtn = dlg.findChild<QToolButton*>("resharpenResetOverrides");
        auto* stackTable = dlg.findChild<QTableWidget*>("resharpenStackTable");
        QVERIFY(qMode && qKeepBest && qSummary && nextDrop && inspectBtn && resetBtn && stackTable);
        QCOMPARE(qMode->currentIndex(), 0); // Off
        QVERIFY(qSummary->text().contains("kept"));
        QVERIFY(!nextDrop->isEnabled());

        // Switch to Keep sharpest 50% (with >=2 stacks, at least 1 is dropped).
        const int keepBestIdx = qMode->findData(static_cast<int>(QualityFilterMode::KeepBestPct));
        QVERIFY(keepBestIdx >= 0);
        qMode->setCurrentIndex(keepBestIdx);
        qKeepBest->setValue(50.0);
        QCoreApplication::processEvents();
        QVERIFY(qSummary->text().contains("drops"));
        QVERIFY(nextDrop->isEnabled());
        nextDrop->click();
        QCoreApplication::processEvents();
        QVERIFY(stackCombo->currentText().startsWith("[DROP] "));

        // The full-height frames/stacks list on the left is visible by default,
        // can be toggled with Inspect stacks, and supports manual keep/drop overrides.
        QCOMPARE(applyBtn->text(), QString("Process time-lapse"));
        QVERIFY(!applyBtn->styleSheet().isEmpty());
        QVERIFY(inspectBtn->isChecked());
        QVERIFY(stackTable->isVisibleTo(&dlg));
        inspectBtn->click();
        QVERIFY(!stackTable->isVisibleTo(&dlg));
        inspectBtn->click();
        QVERIFY(stackTable->isVisibleTo(&dlg));
        QCOMPARE(stackTable->rowCount(), stackCombo->count());
        const int droppedRow = stackCombo->currentIndex();
        QCOMPARE(stackTable->item(droppedRow, 0)->checkState(), Qt::Unchecked);
        stackTable->item(droppedRow, 0)->setCheckState(Qt::Checked);
        QCoreApplication::processEvents();
        QVERIFY(resetBtn->isEnabled());
        QVERIFY(stackTable->item(droppedRow, 4)->text().contains("manual"));
        resetBtn->click();
        QCoreApplication::processEvents();
        QVERIFY(!resetBtn->isEnabled());
        qMode->setCurrentIndex(0);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        const QImage fullImg = afterView->image();
        QVERIFY(croppedImg != fullImg);
        QVERIFY(fullImg.width() > 200);
        cropCheck->setChecked(true);

        // A processing folder can be opened on its own for export without repeating sharpening.
        const QString origMp4 = QDir(reOut).filePath("timelapse.mp4");
        const QDateTime origMtime = QFileInfo(origMp4).lastModified();
        const QString runProfile = QDir(reOut).filePath("sharpening_profile.json");
        QVERIFY(loadProfileJson(runProfile, ls, lv, perr));
        QVERIFY(saveProfileJson(runProfile, ls, lv, perr, QRect(40, 40, 200, 140)));
        {
            ResharpenDialog rebuild(tlRoot, reOut, &window);
            rebuild.show();
            QCoreApplication::processEvents();
            auto* reuse = rebuild.findChild<QCheckBox*>("resharpenRebuildOnly");
            auto* renderBefore = rebuild.findChild<PreviewWidget*>("resharpenBefore");
            auto* renderAfter = rebuild.findChild<PreviewWidget*>("resharpenAfter");
            auto* renderAmount = rebuild.findChild<QDoubleSpinBox*>("resharpenAmount");
            QVERIFY(reuse && renderBefore && renderAfter && renderAmount);
            QVERIFY(reuse->isChecked() && !reuse->isEnabled());
            QVERIFY(!renderAmount->isEnabled());
            QCOMPARE(renderAfter->image().size(), QSize(200, 140));

            auto* drawCrop = rebuild.findChild<QToolButton*>("resharpenDrawExportCrop");
            auto* clearCrop = rebuild.findChild<QToolButton*>("resharpenClearExportCrop");
            auto* cropStatus = rebuild.findChild<QLabel*>("resharpenExportCropStatus");
            auto* scope = rebuild.findChild<QComboBox*>("resharpenExportCropScope");
            auto* profile = rebuild.findChild<QComboBox*>("resharpenProfileCombo");
            auto* quality = rebuild.findChild<QComboBox*>("resharpenMp4Quality");
            auto* writeMp4 = rebuild.findChild<QCheckBox*>("resharpenWriteMp4");
            auto* writeGif = rebuild.findChild<QCheckBox*>("resharpenWriteGif");
            auto* writeSer = rebuild.findChild<QCheckBox*>("resharpenWriteSer");
            auto* stretchSer = rebuild.findChild<QCheckBox*>("resharpenStretchSer");
            QVERIFY(drawCrop && clearCrop && cropStatus && scope && profile && quality
                && writeMp4 && writeGif && writeSer && stretchSer);
            QVERIFY(!rebuild.findChild<QWidget*>("resharpenUseCurrentView"));
            QVERIFY(!rebuild.findChild<QWidget*>("resharpenExportScale"));
            QVERIFY(!clearCrop->isEnabled());
            QCOMPARE(quality->count(), 3);
            QCOMPARE(quality->currentData().toInt(), static_cast<int>(Mp4Quality::Medium));
            renderAfter->setZoom(4.0);
            const QPointF from(90.5, 65.5);
            const QPointF to = from + QPointF(19, 15);
            const auto start = renderAfter->frameToWidget(from);
            const auto end = renderAfter->frameToWidget(to);
            QVERIFY(start && end && renderAfter->rect().contains(end->toPoint()));
            drawCrop->click();
            QCOMPARE(renderAfter->dragMode(), PreviewWidget::DragMode::Region);
            QCOMPARE(renderBefore->dragMode(), PreviewWidget::DragMode::Pan);
            QTest::mousePress(renderAfter, Qt::LeftButton, Qt::NoModifier, start->toPoint());
            QTest::mouseMove(renderAfter, end->toPoint());
            QTest::mouseRelease(renderAfter, Qt::LeftButton, Qt::NoModifier, end->toPoint());
            QVERIFY(!drawCrop->isChecked() && clearCrop->isEnabled());
            QVERIFY(cropStatus->text().startsWith("80 × 64 px crop"));
            QVERIFY(cropStatus->text().contains("Enable GIF"));
            QVERIFY(!cropStatus->text().contains("→"));

            scope->setCurrentIndex(scope->findData(false));
            QVERIFY(cropStatus->text().contains("→ MP4 80 × 64 px"));
            QVERIFY(cropStatus->text().contains("at 400% of the stack's pixels"));
            const QString capturedSize = cropStatus->text();
            renderAfter->setZoom(2.0);
            renderAfter->setZoomAndPan(2.0, QPointF(20, -10));
            // The crop keeps the magnification it was drawn at, and says the view has changed.
            QVERIFY(cropStatus->text().startsWith(capturedSize.left(capturedSize.indexOf(", at"))));
            QVERIFY(cropStatus->text().contains("The view is now at 200%"));
            writeMp4->setChecked(false);
            QVERIFY(!quality->isEnabled());
            writeMp4->setChecked(true);
            QVERIFY(quality->isEnabled());

            // Applying either a current or legacy named profile retains the drawn crop and zoom.
            for (const auto& name : {QString("Legacy crop"), customProf.name})
            {
                const int index = profile->findData(name);
                QVERIFY(index > 0);
                profile->setCurrentIndex(index);
                QVERIFY(cropStatus->text().startsWith("80 × 64 px crop"));
            }
            QCOMPARE(quality->currentData().toInt(), static_cast<int>(Mp4Quality::VeryHigh));
            QVERIFY(!stretchSer->isVisibleTo(&rebuild));
            writeSer->setChecked(true);
            QVERIFY(stretchSer->isVisibleTo(&rebuild));
            writeGif->setChecked(true);
            QVERIFY(cropStatus->text().contains("→ GIF 80 × 64 px"));
            QVERIFY(!cropStatus->text().contains("MP4"));

            rebuild.findChild<QPushButton*>("resharpenApply")->click();
            QTRY_VERIFY_WITH_TIMEOUT(rebuild.findChild<QLabel*>("resharpenStatus")->text().startsWith("Done:"), 15000);
            const QStringList vidDirs = QDir(reOut).entryList({"video_*"}, QDir::Dirs | QDir::NoDotAndDotDot);
            QCOMPARE(vidDirs.size(), 1);
            const QDir rebuiltDir(QDir(reOut).filePath(vidDirs.first()));
            QVERIFY(QFileInfo::exists(rebuiltDir.filePath("timelapse.mp4")));
            QVERIFY(QFileInfo::exists(rebuiltDir.filePath("timelapse.ser")));
            QCOMPARE(QImageReader(rebuiltDir.filePath("timelapse.gif")).size(), QSize(80, 64));
            QVERIFY(loadProfileJson(rebuiltDir.filePath("sharpening_profile.json"), ls, lv, perr));
            QCOMPARE(lv.exportCrop, std::optional<TimelapseExportCrop>(TimelapseExportCrop{QRect(130, 105, 20, 16), QSize(80, 64)}));
            QCOMPARE(lv.mp4Quality, Mp4Quality::VeryHigh);
            QCOMPARE(QFileInfo(origMp4).lastModified(), origMtime);
            clearCrop->click();
            QVERIFY(!clearCrop->isEnabled());
        }
        auto* dlgSer = dlg.findChild<QCheckBox*>("resharpenWriteSer");
        zoomFit->click();

        // Verify post-capture stack re-alignment controls: Feature box + multi-point
        // live After preview, rebuildVideoOnly auto-disable, and Save re-aligned FITS stacks.
        auto* realignMode = dlg.findChild<QComboBox*>("resharpenRealignMode");
        auto* drawBoxBtn = dlg.findChild<QToolButton*>("resharpenDrawFeatureBox");
        auto* clearBoxBtn = dlg.findChild<QToolButton*>("resharpenClearFeatureBox");
        auto* setRefBtn = dlg.findChild<QToolButton*>("resharpenSetRealignRef");
        auto* corrRot = dlg.findChild<QCheckBox*>("resharpenCorrectRotation");
        auto* saveAligned = dlg.findChild<QCheckBox*>("resharpenSaveAlignedStacks");
        auto* realignStat = dlg.findChild<QLabel*>("resharpenRealignStatus");
        QVERIFY(realignMode && drawBoxBtn && clearBoxBtn && setRefBtn && corrRot && saveAligned && realignStat);
        QCOMPARE(realignMode->currentData().toInt(), static_cast<int>(StackRealignMode::Off));
        QVERIFY(corrRot->isChecked());
        QVERIFY(!saveAligned->isChecked());

        // Switch to Feature box mode -> unchecks and disables Rebuild video only.
        realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::FeatureBox)));
        QCoreApplication::processEvents();
        QVERIFY(!rebuildOnly->isChecked() && !rebuildOnly->isEnabled());
        QVERIFY(drawBoxBtn->isVisibleTo(&dlg));
        QVERIFY(!clearBoxBtn->isEnabled());

        // Simulate drawing a feature box on Before preview.
        drawBoxBtn->setChecked(true);
        QCOMPARE(beforeView->dragMode(), PreviewWidget::DragMode::Region);
        emit beforeView->regionSelected(QRect(64, 48, 128, 128));
        QCoreApplication::processEvents();
        QVERIFY(!drawBoxBtn->isChecked());
        QCOMPARE(beforeView->dragMode(), PreviewWidget::DragMode::Pan);
        QVERIFY(clearBoxBtn->isEnabled());
        QVERIFY(realignStat->text().contains("Reference:"));

        // Switch Preview stack to a non-reference stack -> live alignment readout appears.
        const int otherIdx = (stackCombo->currentIndex() == 0) ? 1 : 0;
        stackCombo->setCurrentIndex(otherIdx);
        QCoreApplication::processEvents();
        QVERIFY2(realignStat->text().contains("Aligned to"), qPrintable(realignStat->text()));

        // Switch to multi-point, enable Save re-aligned FITS stacks, and run Apply to all.
        realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Tiles)));
        QCoreApplication::processEvents();
        QVERIFY(setRefBtn->isVisibleTo(&dlg));
        saveAligned->setChecked(true);
        dlgSer->setChecked(false);
        applyBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(statusLbl->text().startsWith("Done:"), 15000);
        const QStringList realignDirs = QDir(sessionDir).entryList({"realigned_*"}, QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(realignDirs.size(), 1);
        const QDir realignOut(QDir(sessionDir).filePath(realignDirs.first()));
        QVERIFY(QFileInfo::exists(realignOut.filePath("timelapse.mp4")));
        QVERIFY(QDir(realignOut.filePath("stacks")).entryList({"*.fits"}, QDir::Files).size() >= 2);
        QVERIFY(QDir(realignOut.filePath("sharpened")).entryList({"*.fits"}, QDir::Files).size() >= 2);

        // The original capture has no processed stacks to reuse.
        realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Off)));
        QCoreApplication::processEvents();
        QVERIFY(!rebuildOnly->isEnabled());
    }

    window.findChild<QPushButton*>("stopButton")->click();
}

void UiTest::userManualAndStartupTipsWorkflow()
{
    const auto& tips = allStartupTips();
    QVERIFY(tips.size() >= 20);
    QCOMPARE(wrapTipIndex(-1, static_cast<int>(tips.size())), static_cast<int>(tips.size()) - 1);
    QCOMPARE(wrapTipIndex(static_cast<int>(tips.size()), static_cast<int>(tips.size())), 0);

    // Every tip's manual link must resolve cleanly inside the packaged MANUAL.md.
    ManualDialog checkManual(nullptr, QString(SELENEWATCH_SOURCE_DIR) + "/MANUAL.md");
    QCOMPARE(checkManual.loadedManualPath(), QString(SELENEWATCH_SOURCE_DIR) + "/MANUAL.md");
    auto* checkBrowser = checkManual.findChild<QTextBrowser*>("manualTextBrowser");
    QVERIFY(checkBrowser && checkBrowser->document()->toPlainText().contains("SeleneWatch User Manual"));
    for (size_t i = 0; i < tips.size(); ++i)
    {
        QVERIFY2(!tips[i].title.trimmed().isEmpty(),
            qPrintable(QString("Tip %1 missing title").arg(i + 1)));
        QVERIFY2(!tips[i].html.trimmed().isEmpty(),
            qPrintable(QString("Tip %1 missing html").arg(i + 1)));
        QVERIFY2(checkManual.hasAnchor(tips[i].manualSection),
            qPrintable(QString("Tip %1 missing MANUAL.md anchor: %2").arg(i + 1).arg(tips[i].manualSection)));
        QVERIFY(checkManual.scrollToSection(tips[i].manualSection));
        QCOMPARE(checkManual.currentSection(), tips[i].manualSection);
    }

    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    QCoreApplication::processEvents();

    // Help menu places User Manual and Tips at the same top level before Acknowledgements.
    QAction* manualAction = window.findChild<QAction*>("userManualAction");
    QAction* tipsAction = window.findChild<QAction*>("tipsAction");
    QAction* ackAction = window.findChild<QAction*>("acknowledgementsAction");
    QAction* aboutAction = window.findChild<QAction*>("aboutAction");
    QVERIFY(manualAction && tipsAction && ackAction && aboutAction);
    QVERIFY(!manualAction->shortcut().isEmpty());

    // Startup tips appear automatically while wantedAtStartup() is true, and step cleanly.
    QVERIFY(TipsDialog::wantedAtStartup());
    window.maybeShowStartupTips();
    auto* tipsDlg = window.findChild<TipsDialog*>("tipsDialog");
    QVERIFY(tipsDlg && tipsDlg->isVisible());

    auto* headingLbl = tipsDlg->findChild<QLabel*>("tipsHeading");
    auto* posLbl = tipsDlg->findChild<QLabel*>("tipsPositionLabel");
    auto* bodyLbl = tipsDlg->findChild<QLabel*>("tipsBodyLabel");
    auto* prevBtn = tipsDlg->findChild<QPushButton*>("tipsPreviousButton");
    auto* nextBtn = tipsDlg->findChild<QPushButton*>("tipsNextButton");
    auto* linkBtn = tipsDlg->findChild<QPushButton*>("tipsManualLink");
    auto* startupChk = tipsDlg->findChild<QCheckBox*>("showTipsAtStartupCheckBox");
    auto* closeBtn = tipsDlg->findChild<QPushButton*>("tipsCloseButton");
    QVERIFY(headingLbl && posLbl && bodyLbl && prevBtn && nextBtn && linkBtn && startupChk && closeBtn);
    QCOMPARE(headingLbl->text(), tips[0].title);
    QCOMPARE(posLbl->text(), QString("1 of %1").arg(tips.size()));
    QCOMPARE(QSettings().value(TipsDialog::kNextTipKey).toInt(), 1);

    nextBtn->click();
    QCOMPARE(headingLbl->text(), tips[1].title);
    QCOMPARE(posLbl->text(), QString("2 of %1").arg(tips.size()));
    QCOMPARE(QSettings().value(TipsDialog::kNextTipKey).toInt(), 2);
    prevBtn->click();
    QCOMPARE(headingLbl->text(), tips[0].title);
    QCOMPARE(posLbl->text(), QString("1 of %1").arg(tips.size()));
    prevBtn->click();
    QCOMPARE(headingLbl->text(), tips.back().title);
    QCOMPARE(posLbl->text(), QString("%1 of %1").arg(tips.size()));

    // Clicking "Read more in the manual" opens the manual scrolled to that tip's section.
    linkBtn->click();
    QCoreApplication::processEvents();
    auto* manualDlg = window.findChild<ManualDialog*>("manualDialog");
    QVERIFY(manualDlg && manualDlg->isVisible());
    QCOMPARE(manualDlg->currentSection(), tips.back().manualSection);
    manualDlg->findChild<QPushButton*>("manualTopButton")->click();
    QVERIFY(manualDlg->currentSection().isEmpty());

    // Unchecking "Show tips at startup" suppresses startup display, while Help → Tips still opens it.
    startupChk->setChecked(false);
    QVERIFY(!TipsDialog::wantedAtStartup());
    closeBtn->click();
    QVERIFY(!tipsDlg->isVisible());
    window.maybeShowStartupTips();
    QVERIFY(!tipsDlg->isVisible());
    tipsAction->trigger();
    QVERIFY(tipsDlg->isVisible());
    tipsDlg->hide();
    manualDlg->hide();
}

void UiTest::recreateFolderWhilePreviewRunningAndWheelGuard()
{
    QTemporaryDir base;
    QVERIFY(base.isValid());
    const QString outDir = QDir(base.path()).filePath("session_output");
    QVERIFY(QDir().mkpath(outDir));

    MainWindow window(nullptr, outDir);
    window.show();
    useSynthetic(window);

    // WheelGuard: wheel events on focused spinbox, inner lineEdit, slider, and combobox must NOT mutate them.
    auto* sigmaSpin = window.findChild<QDoubleSpinBox*>("detectionSigma");
    auto* sigmaSlider = window.findChild<QSlider*>("sigmaSlider");
    auto* overlayCombo = window.findChild<QComboBox*>("detectionOverlay");
    QVERIFY(sigmaSpin && sigmaSlider && overlayCombo);

    sigmaSpin->setFocus();
    const double initialSigma = sigmaSpin->value();
    const int initialSlider = sigmaSlider->value();
    const int initialOverlay = overlayCombo->currentIndex();

    const auto sendWheel = [](QWidget* target) {
        const QPointF center(target->width() * 0.5, target->height() * 0.5);
        QWheelEvent ev(center, target->mapToGlobal(center), QPoint(), QPoint(0, 120),
            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(target, &ev);
    };

    sendWheel(sigmaSpin);
    if (auto* innerEdit = sigmaSpin->findChild<QLineEdit*>())
    {
        innerEdit->setFocus();
        sendWheel(innerEdit);
    }
    sigmaSlider->setFocus();
    sendWheel(sigmaSlider);
    overlayCombo->setFocus();
    sendWheel(overlayCombo);

    QCOMPARE(sigmaSpin->value(), initialSigma);
    QCOMPARE(sigmaSlider->value(), initialSlider);
    QCOMPARE(overlayCombo->currentIndex(), initialOverlay);

    // Finding 11: start Preview, delete output folder while running, verify recreateOutputFolder succeeds in place.
    window.findChild<QPushButton*>("startButton")->click();
    auto* stopBtn = window.findChild<QPushButton*>("stopButton");
    QTRY_VERIFY_WITH_TIMEOUT(stopBtn->isEnabled(), 5000);

    QVERIFY(QDir(outDir).removeRecursively());
    QVERIFY(!QDir(outDir).exists());

    // applyOutputFolder still refuses while running, whereas recreateOutputFolder succeeds in place.
    QString err;
    QVERIFY(!window.applyOutputFolder(outDir, err));
    QVERIFY(err.contains("Stop the stream"));

    err.clear();
    QVERIFY2(window.recreateOutputFolder(err), qPrintable(err));
    QVERIFY(QDir(outDir).exists());

    // Monitoring can now start cleanly without having stopped Preview.
    auto* monitorBtn = window.findChild<QPushButton*>("monitoringButton");
    monitorBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitorBtn->text().contains("Stop monitoring"), 5000);
    stopBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled(), 5000);
}

void UiTest::detectionProfilesSaveLoadAndOptionalMask()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    auto* panel = window.findChild<DetectionPanel*>("detectionPanel");
    auto* combo = window.findChild<QComboBox*>("detectionProfileCombo");
    auto* deleteBtn = window.findChild<QToolButton*>("detectionDeleteProfile");
    auto* targetCombo = window.findChild<QComboBox*>("targetChoice");
    QVERIFY(panel && combo && deleteBtn && targetCombo);

    // The Moon's shadows: save and reload a named profile (Feature-31: their
    // profiles are their own, and darkening is always on for them).
    chooseWatch(window, Watch::MoonShadows);
    DetectionSettings moonCustom = panel->settings();
    moonCustom.sigma = 9.5;
    moonCustom.minPixels = 12;
    panel->setSettings(moonCustom);
    QVERIFY(panel->saveCurrentProfile("Moon Transit", false));
    QCOMPARE(combo->currentData().toString(), QString("Moon Transit"));
    QVERIFY(deleteBtn->isEnabled());

    // Mutate settings -> combo resets to "Custom / current".
    auto* sigmaSpin = window.findChild<QDoubleSpinBox*>("detectionSigma");
    sigmaSpin->setValue(5.0);
    QCOMPARE(combo->currentIndex(), 0);
    QVERIFY(!deleteBtn->isEnabled());

    // Selecting saved profile restores exact values.
    const int moonIdx = combo->findData("Moon Transit");
    QVERIFY(moonIdx > 0);
    combo->setCurrentIndex(moonIdx);
    QCOMPARE(panel->settings().sigma, 9.5);
    QCOMPARE(panel->settings().minPixels, 12);
    QVERIFY(panel->settings().darkening);

    // The flashes do not list the shadows' profiles, nor the sky.
    chooseWatch(window, Watch::MoonFlashes);
    QCOMPARE(combo->findData("Moon Transit"), -1);
    QVERIFY(!panel->settings().darkening);
    chooseWatch(window, Watch::Sky);
    QCOMPARE(panel->target(), Target::Sky);
    QCOMPARE(combo->findData("Moon Transit"), -1);

    // Draw horizon mask A, save profile WITHOUT mask (default).
    QVERIFY(panel->addMaskRect(QRect(0, 400, 640, 80)));
    const DetectionMask maskA = panel->settings().mask;
    QCOMPARE(maskA.count(), 1);
    sigmaSpin->setValue(7.5);
    QVERIFY(panel->saveCurrentProfile("Backyard No Mask", false));
    QVERIFY(!combo->currentText().contains("+mask"));

    // Change mask to mask B and change sigma, then load "Backyard No Mask" -> mask B stays untouched!
    window.findChild<QToolButton*>("clearMask")->click();
    QVERIFY(panel->addMaskRect(QRect(0, 350, 640, 130)));
    const DetectionMask maskB = panel->settings().mask;
    QVERIFY(maskB != maskA);
    sigmaSpin->setValue(11.0);

    QVERIFY(panel->applyProfile("Backyard No Mask"));
    QCOMPARE(panel->settings().sigma, 7.5);
    QCOMPARE(panel->settings().mask, maskB);

    // Now save profile WITH mask B, clear mask, and reload -> mask B is restored!
    QVERIFY(panel->saveCurrentProfile("Backyard With Mask", true));
    QVERIFY(combo->currentText().contains("+mask"));
    window.findChild<QToolButton*>("clearMask")->click();
    QVERIFY(panel->settings().mask.empty());

    QVERIFY(panel->applyProfile("Backyard With Mask"));
    QCOMPARE(panel->settings().mask, maskB);

    // Delete profile removes it cleanly.
    deleteBtn->click();
    QCOMPARE(combo->findData("Backyard With Mask"), -1);
}

void UiTest::previewZoomControlsSyncWithWidget()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.resize(1200, 800);
    window.show();
    QCoreApplication::processEvents();

    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    auto* fitBtn = window.findChild<QToolButton*>("previewZoomFit");
    auto* btn100 = window.findChild<QToolButton*>("previewZoom100");
    auto* btn200 = window.findChild<QToolButton*>("previewZoom200");
    auto* label = window.findChild<QLabel*>("previewZoomLabel");
    QVERIFY(preview && fitBtn && btn100 && btn200 && label);

    preview->setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QVERIFY(fitBtn->isChecked());
    QVERIFY(!btn100->isChecked());
    QVERIFY(!btn200->isChecked());
    QVERIFY(label->text().startsWith("Fit"));

    btn100->click();
    QVERIFY(!fitBtn->isChecked());
    QVERIFY(btn100->isChecked());
    QVERIFY(!btn200->isChecked());
    QCOMPARE(label->text(), QString("100%"));
    QCOMPARE(preview->imageRect().size(), QSize(640, 480));

    btn200->click();
    QVERIFY(btn200->isChecked());
    QCOMPARE(label->text(), QString("200%"));
    QCOMPARE(preview->imageRect().size(), QSize(1280, 960));

    // Wheel zoom on preview still works (not blocked by WheelGuard) and updates the zoom label.
    const QPointF center(preview->width() * 0.5, preview->height() * 0.5);
    QWheelEvent wheel(center, preview->mapToGlobal(center), QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(preview, &wheel);
    QVERIFY(preview->zoom() > 2.2);
    QVERIFY(!btn200->isChecked());
    QVERIFY(!fitBtn->isChecked());

    fitBtn->click();
    QVERIFY(fitBtn->isChecked());
    QVERIFY(preview->isFitToWindow());
}

void UiTest::moonAndSkyEndToEndInjectionsRecordOnDisk()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window(nullptr, dir.path());
    window.resize(1280, 820);
    window.show();
    useSynthetic(window);

    // Keep clip history/post short so clips finalize promptly on disk.
    auto* historySpin = window.findChild<QDoubleSpinBox*>("historySeconds");
    auto* postSpin = window.findChild<QDoubleSpinBox*>("postSeconds");
    auto* fpsSpin = window.findChild<QSpinBox*>("targetFpsSpinBox");
    auto* startBtn = window.findChild<QPushButton*>("startButton");
    auto* monitorBtn = window.findChild<QPushButton*>("monitoringButton");
    auto* stopBtn = window.findChild<QPushButton*>("stopButton");
    auto* injectBtn = window.findChild<QPushButton*>("injectBlipButton");
    auto* kindCombo = window.findChild<QComboBox*>("blipKindComboBox");
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    auto* panel = window.findChild<DetectionPanel*>("detectionPanel");
    auto* stateLbl = window.findChild<QLabel*>("detectionState");
    QVERIFY(historySpin && postSpin && fpsSpin && startBtn && monitorBtn && stopBtn && injectBtn && kindCombo && preview && panel && stateLbl);

    fpsSpin->setValue(30);
    historySpin->setValue(0.5);
    postSpin->setValue(0.4);

    // Helper: click a frame pixel on the preview widget.
    auto clickFramePixel = [&](int fx, int fy) {
        const QRect r = preview->imageRect();
        QVERIFY(!r.isEmpty());
        const QPoint pt(r.x() + static_cast<int>((fx + 0.5) * r.width() / 640.0),
            r.y() + static_cast<int>((fy + 0.5) * r.height() / 480.0));
        QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, pt);
    };

    // --- 1. Moon: Preview (no clip written) -> Monitoring Bright flash, then Dark transit ---
    // Feature-31: the synthetic Moon is all sunlit; the flashes' ceiling is
    // turned off so the test flash on its disc is tested.
    window.findChild<QDoubleSpinBox*>("detectionIgnoreAbove")->setValue(0);
    startBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(stateLbl->text().contains("Noise floor"), 5000);

    // Click on lunar disk centre (320, 240) and inject a bright flash in Preview.
    clickFramePixel(320, 240);
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 2000);
    injectBtn->click();
    QTest::qWait(400);
    // Evidence rule: Preview MUST NOT write any event clip folders.
    const QDir moonEventsDir(QDir(dir.path()).filePath("events/moon"));
    QCOMPARE(moonEventsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 0);

    // Now start Monitoring and inject a bright flash -> clip written on disk.
    monitorBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitorBtn->text().contains("Stop monitoring"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(stateLbl->text().contains("Noise floor"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 3000);
    injectBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(
        QDir(latestWatch(QDir(dir.path()).filePath("events/moon")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() >= 1,
        12000);

    stopBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled(), 5000);
    const QString flashWatch = latestWatch(QDir(dir.path()).filePath("events/moon"));

    // Feature-31: shadows on the sunlit side are their own watch, monitored apart.
    QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 10000);
    chooseWatch(window, Watch::MoonShadows);
    QVERIFY(panel->settings().darkening);
    startBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
    monitorBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitorBtn->text().contains("Stop monitoring"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(stateLbl->text().contains("Noise floor"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(latestWatch(QDir(dir.path()).filePath("events/moon")) != flashWatch, 5000);
    const QString shadowWatch = latestWatch(QDir(dir.path()).filePath("events/moon"));
    clickFramePixel(260, 240);
    kindCombo->setCurrentIndex(kindCombo->findData(static_cast<int>(BlipKind::DarkTransit)));
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 3000);
    injectBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(
        QDir(shadowWatch + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() >= 1, 15000);
    stopBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled(), 5000);

    // Verify the Moon's bright and dark clips on disk with valid evidence & overview/GIF.
    bool sawMoonRise = false, sawMoonDark = false;
    for (const QString& watch : {flashWatch, shadowWatch})
        for (const QString& sub : QDir(watch + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            const QDir clipDir(QDir(watch + "/clips").filePath(sub));
            // EventWriter writes event.txt/ser/PNGs and finally 04_event_preview.gif asynchronously.
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(clipDir.filePath("04_event_preview.gif")), 10000);
            const QString ev = text(clipDir.filePath("event.txt"));
            QVERIFY(ev.contains("contains_test_signal: yes"));
            QVERIFY(QFileInfo::exists(clipDir.filePath("event.ser")));
            QVERIFY(QFileInfo::exists(clipDir.filePath("00_overview.png")));
            if (ev.contains("kind=automatic")) sawMoonRise = true;
            if (ev.contains("kind=darkening")) sawMoonDark = true;
        }
    QVERIFY2(sawMoonRise, "Expected Moon bright flash clip on disk");
    QVERIFY2(sawMoonDark, "Expected Moon dark transit clip on disk");
    // --- 2. Sky Watch: Synthetic Sky + Horizon mask + Meteor streak + Lightning ---
    QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 10000);
    chooseWatch(window, Watch::Sky);
    QCOMPARE(panel->target(), Target::Sky);
    historySpin->setValue(0.5);
    postSpin->setValue(0.4);
    QVERIFY(panel->addMaskRect(QRect(0, 360, 640, 120)));

    startBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(stateLbl->text().contains("Noise floor"), 5000);
    monitorBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitorBtn->text().contains("Stop monitoring"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(stateLbl->text().contains("Noise floor"), 5000);

    // Flash inside the masked horizon (y = 420) must be ignored.
    kindCombo->setCurrentIndex(kindCombo->findData(static_cast<int>(BlipKind::BrightFlash)));
    clickFramePixel(320, 420);
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 3000);
    injectBtn->click();
    QTest::qWait(500);
    QCOMPARE(QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 0);

    // Moving streak (meteor) in the upper sky -> recorded on disk.
    clickFramePixel(140, 120);
    kindCombo->setCurrentIndex(kindCombo->findData(static_cast<int>(BlipKind::MovingStreak)));
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 3000);
    injectBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(
        QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() >= 1,
        12000);

    // Lightning (no pixel selection needed) -> recorded on disk.
    kindCombo->setCurrentIndex(kindCombo->findData(static_cast<int>(BlipKind::Lightning)));
    QTRY_VERIFY_WITH_TIMEOUT(injectBtn->isEnabled(), 3000);
    const int skyDirsBeforeLightning = QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size();
    injectBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(
        QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() > skyDirsBeforeLightning,
        12000);

    stopBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled(), 5000);

    const QStringList skyClips = QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(skyClips.size() >= 2);
    bool sawMeteor = false, sawLightning = false;
    for (const QString& sub : skyClips)
    {
        const QDir clipDir(QDir(latestWatch(QDir(dir.path()).filePath("events/sky")) + "/clips").filePath(sub));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(clipDir.filePath("04_event_preview.gif")), 10000);
        const QString ev = text(clipDir.filePath("event.txt"));
        QVERIFY(ev.contains("mode: sky"));
        QVERIFY(ev.contains("contains_test_signal: yes"));
        QVERIFY(QFileInfo::exists(clipDir.filePath("00_overview.png")));
        if (ev.contains("kind=moving_streak") || ev.contains("group: moving")) sawMeteor = true;
        if (ev.contains("kind=brightening") || ev.contains("group: wide")) sawLightning = true;
    }
    QVERIFY2(sawMeteor, "Expected Sky meteor streak clip on disk");
    QVERIFY2(sawLightning, "Expected Sky lightning clip on disk");
    QVERIFY(text(latestWatch(eventsFolder(dir.path(), Target::Sky)) + "/candidates.txt").contains("mode=sky"));
}

void UiTest::rawSerNeedsConfirmationAndIsNotRemembered()
{
    {
        TimelapsePanel panel;
        auto* raw = panel.findChild<QCheckBox*>("timelapseSaveSer");
        QVERIFY(raw);
        QVERIFY(!raw->isChecked());

        auto* estimate = panel.findChild<QLabel*>("timelapseEstimate");
        QVERIFY(estimate);
        auto capture = panel.settings();
        capture.intervalSeconds = 4;
        capture.captureWindowSeconds = 1;
        panel.setSettings(capture);
        panel.setStreamInfo(false, false, false, false, 30, 512, 512, 1, 1, false);
        QVERIFY(estimate->text().contains("0.88 GiB/hr"));
        panel.setStreamInfo(false, false, false, false, 30, 512, 512, 1, 3, false);
        QVERIFY(estimate->text().contains("2.64 GiB/hr"));

        answerMessageBox("timelapseRawSerConfirm", false);
        raw->click();
        QVERIFY(!raw->isChecked());
        QVERIFY(!panel.settings().saveRawSer);

        answerMessageBox("timelapseRawSerConfirm", true);
        raw->click();
        QVERIFY(raw->isChecked());
        QVERIFY(panel.settings().saveRawSer);
        QVERIFY(panel.findChild<QLabel*>("timelapseEstimate")->text().contains("Raw SER bursts are ON"));

        // Turning it off needs no confirmation.
        raw->click();
        QVERIFY(!raw->isChecked());
        answerMessageBox("timelapseRawSerConfirm", true);
        raw->click();
        QVERIFY(raw->isChecked());
    }
    // A new run starts with it off again, even though it was left on.
    TimelapsePanel again;
    QVERIFY(!again.findChild<QCheckBox*>("timelapseSaveSer")->isChecked());
}

// Feature-96: off at first, remembered, only for the Moon, and never in the way
// of the transit watch, whose lost time is explained.
void UiTest::burstTilesAreForTheMoonAndCanRunWithTheTransitWatch()
{
    {
        TimelapsePanel panel;
        panel.setTransitOptions(true, true, true, true);
        auto* tiles = panel.findChild<QCheckBox*>("timelapseAlignTiles");
        auto* transits = panel.findChild<QCheckBox*>("timelapseWatchTransits");
        auto* preset = panel.findChild<QComboBox*>("timelapsePreset");
        QVERIFY(tiles && transits && preset);
        QVERIFY(!tiles->isChecked() && !panel.settings().alignTiles);
        tiles->click();
        transits->click();
        const TimelapseSettings both = panel.settings();
        QVERIFY(both.alignTiles && both.watchTransits && both.valid());
        const QString warning = "Transit watching pauses during burst capture and stacking. Multi-point alignment can take longer and "
            "leave less time to watch for transits.";
        const auto labels = panel.findChildren<QLabel*>();
        QVERIFY(std::any_of(labels.begin(), labels.end(), [&](const QLabel* label) { return !label->isHidden() && label->text().contains(warning); }));
        QVERIFY(tiles->toolTip().contains(warning));
        preset->setCurrentIndex(preset->findData(static_cast<int>(TimelapsePreset::Planet)));
        QVERIFY(tiles->isHidden() && !panel.settings().alignTiles && panel.settings().valid());
        preset->setCurrentIndex(preset->findData(static_cast<int>(TimelapsePreset::Moon)));
        QVERIFY(!tiles->isHidden() && panel.settings().alignTiles);
        TimelapseStatus status;
        status.active = true;
        status.stacksCompleted = 3;
        status.lastBurstAlignment = "one shift per frame (not enough time before the next burst)";
        panel.updateStatus(status);
        QVERIFY(std::any_of(labels.begin(), labels.end(), [&](const QLabel* label) { return label->text().contains(status.lastBurstAlignment); }));
    }
    TimelapsePanel again;
    QVERIFY(again.findChild<QCheckBox*>("timelapseAlignTiles")->isChecked());
}

// Feature-141: off at first, remembered, for a planet with a live camera only. The interval
// always has room for both bursts, and what is not possible with two exposures is not offered.
void UiTest::aSecondExposureIsForAPlanetAndALiveCamera()
{
    {
        TimelapsePanel panel;
        panel.setTransitOptions(true, true, true, true);
        auto* preset = panel.findChild<QComboBox*>("timelapsePreset");
        auto* interval = panel.findChild<QDoubleSpinBox*>("timelapseInterval");
        auto* window = panel.findChild<QDoubleSpinBox*>("timelapseWindow");
        auto* longExposure = panel.findChild<QDoubleSpinBox*>("timelapseLongExposure");
        auto* longWindow = panel.findChild<QDoubleSpinBox*>("timelapseLongWindow");
        auto* transits = panel.findChild<QCheckBox*>("timelapseWatchTransits");
        auto* rawSer = panel.findChild<QCheckBox*>("timelapseSaveSer");
        auto* estimate = panel.findChild<QLabel*>("timelapseEstimate");
        auto* help = panel.findChild<QLabel*>("timelapseLongHelp");
        QVERIFY(preset && interval && window && longExposure && longWindow && transits && rawSer && estimate && help);
        const auto choose = [&](TimelapsePreset wanted) { preset->setCurrentIndex(preset->findData(static_cast<int>(wanted))); };

        choose(TimelapsePreset::Moon);
        QVERIFY(longExposure->isHidden() && longWindow->isHidden());
        choose(TimelapsePreset::Planet);
        QVERIFY(!longExposure->isHidden() && longWindow->isHidden());
        QCOMPARE(longExposure->text(), QString("Off"));
        QVERIFY(!panel.settings().twoExposures());
        transits->setChecked(true);
        window->setValue(15);
        interval->setValue(30);

        // 15 + 20 s and two changes of 3 × 0.9 + 1 s.
        longExposure->setValue(900);
        QCOMPARE(interval->value(), 42.4);
        QVERIFY(!longWindow->isHidden() && !help->isHidden() && help->text().contains("at least 42.4 s"));
        QVERIFY(transits->isHidden() && rawSer->isHidden());
        QVERIFY2(estimate->text().contains("Long exposure: ~22 frames/window"), qPrintable(estimate->text()));
        TimelapseSettings now = panel.settings();
        QVERIFY(now.valid() && now.twoExposures() && !now.watchTransits && !now.saveRawSer);
        QCOMPARE(now.longExposureSeconds, 0.9);
        QCOMPARE(now.longWindowSeconds, 20.0);
        interval->setValue(10);
        QCOMPARE(interval->value(), 42.4);
        longWindow->setValue(40);
        QCOMPARE(interval->value(), 62.4);
        window->setValue(20);
        QCOMPARE(interval->value(), 67.4);
        QVERIFY(panel.settings().valid());

        // A recording cannot change its exposure; the observer's choice stays for the camera.
        panel.setLiveCamera(false);
        QVERIFY(!longExposure->isEnabled() && longExposure->toolTip().contains("only a live camera"));
        QVERIFY(!panel.settings().twoExposures() && !transits->isHidden() && transits->isChecked());
        panel.setLiveCamera(true);
        QCOMPARE(panel.settings().longExposureSeconds, 0.9);
        panel.setStreamInfo(true, false, false, true, 30, 640, 480, 1, 1, false);
        QVERIFY(!longExposure->isEnabled() && !longWindow->isEnabled());
        panel.setStreamInfo(true, false, false, false, 30, 640, 480, 1, 1, false);
        QVERIFY(longExposure->isEnabled() && longWindow->isEnabled());

        // The Moon has one exposure and its shortest interval back. The planet's choice is kept.
        choose(TimelapsePreset::Moon);
        QVERIFY(!panel.settings().twoExposures() && !transits->isHidden() && transits->isChecked());
        interval->setValue(20);
        QCOMPARE(interval->value(), 20.0);
        panel.applySettings(panel.settings());
        choose(TimelapsePreset::Planet);
        QCOMPARE(panel.settings().longExposureSeconds, 0.9);
        QCOMPARE(interval->value(), 67.4);

        TimelapseStatus status;
        status.active = true;
        status.stacksCompleted = 4;
        status.longStacksCompleted = 3;
        status.lastLongFrames = 22;
        panel.updateStatus(status);
        const QString stats = panel.findChild<QLabel*>("timelapseStats")->text();
        QVERIFY2(stats.contains("Stacks: 4") && stats.contains("Long exposure: 3 stacks, last with 22 frames"), qPrintable(stats));
    }
    TimelapsePanel again;
    QCOMPARE(again.settings().longExposureSeconds, 0.9);
    QCOMPARE(again.settings().longWindowSeconds, 40.0);
    QVERIFY(again.settings().valid());
}

// Feature-96: Rebuild stacks from raw SER opens the new stacks and leaves the old.
void UiTest::stacksAreRebuiltFromRawSerInTheWindow()
{
    QTemporaryDir tmp;
    QObject context;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = defaultTimelapseSettings(TimelapsePreset::Moon);
    cfg.settings.keepPercent = 100;
    cfg.settings.saveRawSer = true;
    cfg.stream.playback = "window.ser";
    TimelapseSession session(&context, cfg);
    for (int i = 0; i < 6; ++i)
    {
        auto frame = std::make_shared<Frame>();
        frame->width = 240;
        frame->height = 200;
        frame->frameIndex = static_cast<uint64_t>(i);
        frame->timestamp = std::chrono::sys_days{std::chrono::year{2026} / 12 / 16} + std::chrono::milliseconds(100 * i);
        frame->data.resize(240 * 200);
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 240; ++x)
                frame->data[static_cast<size_t>(y) * 240 + x] = static_cast<uint8_t>(120 + 40 * std::sin((x + i) / 6.0) + 40 * std::cos((y - x / 3.0) / 7.0));
        session.onFrame(frame);
    }
    session.stop("done");
    session.waitFinished();
    QCOMPARE(session.status().stacksCompleted, 1);

    ResharpenDialog dlg(tmp.path(), session.sessionDir());
    dlg.show();
    auto* rebuild = dlg.findChild<QPushButton*>("resharpenRebuildRaw");
    auto* folder = dlg.findChild<QLabel*>("resharpenSessionLabel");
    QVERIFY(rebuild && rebuild->isEnabled());
    const auto answer = [&](const QString& button) {
        QTimer::singleShot(200, &dlg, [button] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box && box->objectName() == "resharpenRebuildPrompt");
            for (QAbstractButton* b : box->buttons())
                if (b->text().remove('&') == button) { b->click(); return; }
            box->reject();
            QFAIL("no such button");
        });
        rebuild->click();
    };
    answer("Cancel");
    QCOMPARE(QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    answer("Multi-point alignment in each burst");
    const QString expected = QFileInfo(session.sessionDir()).fileName() + "_rebuilt_tiles";
    QTRY_VERIFY_WITH_TIMEOUT(folder->text().endsWith(expected), 20000);
    QCOMPARE(dlg.findChild<QComboBox*>("resharpenStackCombo")->count(), 1);
    QVERIFY(!rebuild->isEnabled() && rebuild->toolTip().contains("no raw recordings"));
    const QString status = dlg.findChild<QLabel*>("resharpenStatus")->text();
    QVERIFY2(status.contains("1 stack rebuilt, 1 of them with multi-point alignment"), qPrintable(status));
    QCOMPARE(QDir(session.sessionDir() + "/raw").entryList({"*.ser"}).size(), 1);
}

// Feature-141: the button is there for a session with two exposures only, and opens the joined one.
void UiTest::bothExposuresAreCombinedInTheWindow()
{
    QTemporaryDir tmp;
    const QString session = tmp.filePath("20261231-200000-000");
    QVERIFY(QDir().mkpath(session));
    QString log = "preset: Planet\n", error;
    for (int period = 0; period < 3; ++period)
        for (const bool isLong : {false, true})
        {
            if (period == 1 && isLong) continue;
            FitsImage stack = drawnPlanet(96, 48, 48, 7, 3, isLong ? 12 : 0.6, {{28, 8, isLong ? 0.4 : 0.02}}, isLong ? 0.05 : 0.02);
            stack.meta.exptimeSeconds = isLong ? 0.2 : 0.01;
            stack.meta.targetPreset = "Planet";
            stack.meta.qualityScore = 0.5;
            const QString file = (isLong ? "stacks_long/" : "") + QString("000%1_x.fits").arg(period + 1);
            QVERIFY2(writeFitsFloat(session + (isLong ? "/" : "/stacks/") + file, stack, error), qPrintable(error));
            log += QString("stack: index=1 file=%1 kept=9 quality=0.5 period=%2 exposure=%3 exptime_s=%4\n")
                .arg(file).arg(period).arg(isLong ? "long" : "short").arg(stack.meta.exptimeSeconds);
        }
    QFile record(session + "/timelapse.txt");
    QVERIFY(record.open(QIODevice::WriteOnly));
    record.write(log.toUtf8());
    record.close();

    ResharpenDialog dlg(tmp.path(), session);
    dlg.show();
    auto* combine = dlg.findChild<QPushButton*>("resharpenCombine");
    auto* folder = dlg.findChild<QLabel*>("resharpenSessionLabel");
    auto* stacks = dlg.findChild<QComboBox*>("resharpenStackCombo");
    QVERIFY(combine && folder && stacks);
    QVERIFY(combine->isVisible() && combine->isEnabled());
    QCOMPARE(stacks->count(), 3); // The long stacks are not mixed with the others.
    combine->click();
    QTRY_VERIFY_WITH_TIMEOUT(folder->text().endsWith("_combined"), 20000);
    QCOMPARE(stacks->count(), 2);
    QVERIFY(!combine->isVisible());
    const QString status = dlg.findChild<QLabel*>("resharpenStatus")->text();
    QVERIFY2(status.startsWith("2 pairs combined. Saved to ") && status.contains("1 left out") && status.contains("period 1: no long stack"), qPrintable(status));
}

// Feature-141: the whole way with a camera that shows a planet and a moon, 56 pixels apart.
void UiTest::theHelperFindsTheTwoExposures()
{
    QSettings().remove("timelapse");
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    const FitsImage light = drawnPlanet(128, 40, 64, 6, 3, 0.1, {{56, 0, 5}}, 0, 0); // at 1 ms, in shares of the range
    std::mt19937 random(3);
    std::normal_distribution<double> noise(0, 1.5);
    api->customFrame = [&](std::span<uint8_t> bytes, int width, int height, PixelFormat format) {
        const double ms = std::ranges::find(api->caps, ZwoControl::Exposure, &ZwoControlInfo::kind)->value / 1000.0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const double planet = light.pixels[static_cast<size_t>(y + 32) * 128 + x];
                // The moon is 100 times fainter than drawn.
                const double value = std::clamp(255 * (0.03 + ms * planet * (x > 70 ? 0.01 : 0.35)) + noise(random), 0.0, 255.0);
                const size_t i = static_cast<size_t>(y) * width + x;
                if (format == PixelFormat::Mono8) bytes[i] = static_cast<uint8_t>(std::lround(value));
                else reinterpret_cast<uint16_t*>(bytes.data())[i] = static_cast<uint16_t>(std::lround(value * 16) << 4);
            }
    };
    MainWindow window(nullptr, dir.path(), api);
    window.show();
    auto* camera = window.findChild<CameraPanel*>();
    chooseSource(window, "zwo");
    QVERIFY(camera && camera->hasCamera());
    camera->findChild<QDoubleSpinBox*>("cameraControl0")->setValue(10);
    auto* panel = window.findChild<TimelapsePanel*>("timelapsePanel");
    auto* open = window.findChild<QPushButton*>("timelapseFindExposures");
    QVERIFY(panel && open);
    TimelapseSettings settings = defaultTimelapseSettings(TimelapsePreset::Planet);
    settings.intervalSeconds = 120;
    panel->setSettings(settings);
    QVERIFY(!open->isEnabled()); // no Preview yet
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 5 && open->isEnabled(), 5000);
    const auto cameraMs = [&] { return camera->profile().current.controls.at(ZwoControl::Exposure) / 1000.0; };
    QCOMPARE(cameraMs(), 10.0);

    bool finished = false;
    const auto inside = [&](const std::function<void(QDialog&)>& steps) {
        QTimer::singleShot(0, &window, [&, steps] {
            auto* dialog = window.findChild<QDialog*>("planetExposureDialog");
            QVERIFY(dialog && dialog->isModal());
            steps(*dialog);
            if (dialog->isVisible()) dialog->reject();
        });
        open->click();
    };
    inside([&](QDialog& dialog) {
        const auto label = [&](const char* name) { return dialog.findChild<QLabel*>(name)->text(); };
        const auto press = [&](const char* name) { return dialog.findChild<QPushButton*>(name); };
        auto* use = press("planetExposureUse");
        // The planet has 35% + 3%, and 20 ms would give about 70%.
        QTRY_VERIFY2_WITH_TIMEOUT(use->isEnabled(), qPrintable(label("planetExposurePlanet")), 8000);
        QVERIFY2(label("planetExposurePlanet").contains("Aim: 50% to 75%"), qPrintable(label("planetExposurePlanet")));
        use->click();
        QTRY_VERIFY_WITH_TIMEOUT(label("planetExposurePlanet").endsWith("Good."), 8000);
        QVERIFY2(cameraMs() > 15 && cameraMs() < 25, qPrintable(QString::number(cameraMs())));
        const double own = cameraMs();

        auto* longMs = dialog.findChild<QDoubleSpinBox*>("planetExposureLongMs");
        QCOMPARE(longMs->value(), 100.0); // ten times the exposure at the start
        QVERIFY(longMs->minimum() >= 3 * own);
        auto* tryIt = press("planetExposureTry");
        QCOMPARE(tryIt->text(), QString("Try 100 ms"));
        tryIt->click();
        QTRY_COMPARE_WITH_TIMEOUT(tryIt->text(), QString("100 ms is on"), 8000);
        // A click two pixels beside the moon.
        auto* picture = dialog.findChild<PreviewWidget*>("planetExposurePicture");
        const double scale = std::min(picture->width() / 128.0, picture->height() / 64.0);
        const QPointF moon(picture->width() / 2.0 + (96.5 + 2 - 64) * scale, picture->height() / 2.0 + (32.5 - 32) * scale);
        QTest::mouseClick(picture, Qt::LeftButton, Qt::NoModifier, moon.toPoint());
        QTRY_VERIFY2_WITH_TIMEOUT(label("planetExposureSpot").startsWith("Clear at 100 ms: signal-to-noise"),
            qPrintable(label("planetExposureSpot")), 15000);
        press("planetExposureTake")->click();
        if (qEnvironmentVariableIsSet("SELENEWATCH_SAVE_UI")) dialog.grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/two-exposures.png");
        QCOMPARE(window.findChild<QDoubleSpinBox*>("timelapseLongExposure")->value(), 100.0);

        // The same moon again with a longer exposure, without a new click.
        longMs->setValue(900);
        tryIt->click();
        QTRY_VERIFY2_WITH_TIMEOUT(label("planetExposureSpot").startsWith("Burnt out at 900 ms"),
            qPrintable(label("planetExposureSpot")), 20000);
        QCOMPARE(longMs->value(), 450.0);
        QCOMPARE(cameraMs(), 900.0); // A suggestion changes nothing by itself.
        dialog.reject();
        QVERIFY(dialog.isVisible()); // It waits for the camera.
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isVisible(), 15000);
        QVERIFY(std::abs(cameraMs() - own) < 0.002);
        QCOMPARE(camera->findChild<QDoubleSpinBox*>("cameraControl0")->value(), cameraMs());
        finished = true;
    });
    QVERIFY(finished);
    QCOMPARE(panel->settings().longExposureSeconds, 0.1);

    // The camera goes away while the long exposure is on: the window closes and says why.
    finished = false;
    inside([&](QDialog& dialog) {
        auto* tryIt = dialog.findChild<QPushButton*>("planetExposureTry");
        QTRY_VERIFY_WITH_TIMEOUT(tryIt->isEnabled(), 3000);
        tryIt->click();
        QTRY_COMPARE_WITH_TIMEOUT(tryIt->text(), QString("100 ms is on"), 8000);
        api->connected = false;
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isVisible(), 5000);
        finished = true;
    });
    QVERIFY(finished);
    window.close();
}

void UiTest::theHelperGivesTheExposureBack()
{
    std::vector<double> asked;
    bool available = true;
    PlanetExposureDialog::Input input;
    input.ownSeconds = 0.01;
    input.shortest = 0.0001;
    input.longest = 10;
    input.answerMs = 200;
    input.available = [&] { return available; };
    input.tryExposure = input.setExposure = [&](double seconds) { asked.push_back(seconds); };
    input.setLongExposure = [](double) {};
    const auto press = [](QDialog& dialog, const char* name) { dialog.findChild<QPushButton*>(name)->click(); };

    // Closed while the change is still under way: first the change, then back, then it closes.
    PlanetExposureDialog dialog(input, nullptr);
    dialog.show();
    press(dialog, "planetExposureTry");
    QCOMPARE(asked, (std::vector<double>{0.1}));
    dialog.reject();
    QVERIFY(dialog.isVisible());
    dialog.readback(0.01); // a change from before
    QCOMPARE(asked.size(), size_t{1});
    dialog.readback(0.1);
    QCOMPARE(asked, (std::vector<double>{0.1, 0.01}));
    QVERIFY(dialog.isVisible());
    dialog.readback(0.01);
    QVERIFY(!dialog.isVisible() && !dialog.previewEnded());

    // A camera that does not answer: said once, and the window can be closed.
    asked.clear();
    PlanetExposureDialog silent(input, nullptr);
    silent.show();
    press(silent, "planetExposureTry");
    auto* state = silent.findChild<QLabel*>("planetExposureState");
    QTRY_VERIFY_WITH_TIMEOUT(state->text().startsWith("The camera did not confirm the exposure."), 5000);
    QVERIFY(!silent.findChild<QPushButton*>("planetExposureTry")->isEnabled());
    silent.reject();
    QVERIFY(!silent.isVisible());

    // Preview ends.
    PlanetExposureDialog ended(input, nullptr);
    ended.show();
    available = false;
    QTRY_VERIFY_WITH_TIMEOUT(!ended.isVisible(), 2000);
    QVERIFY(ended.previewEnded());
}

void UiTest::closingDuringTimelapseWaitsForTheCaptureLog()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window(nullptr, dir.path());
    useSynthetic(window);
    window.show();

    auto* tl = window.findChild<TimelapsePanel*>("timelapsePanel");
    QVERIFY(tl);
    tl->findChild<QDoubleSpinBox*>("timelapseInterval")->setValue(0.45);
    tl->findChild<QDoubleSpinBox*>("timelapseWindow")->setValue(0.25);
    tl->findChild<QComboBox*>("timelapseStopKind")->setCurrentIndex(0); // Manual stop
    auto* startTl = tl->findChild<QPushButton*>("timelapseStartButton");
    auto* statsLabel = tl->findChild<QLabel*>("timelapseStats");
    QVERIFY(!startTl->isEnabled()); // Feature-52: Preview always comes first.
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(startTl->isEnabled(), 5000);
    startTl->click();
    QTRY_VERIFY_WITH_TIMEOUT(statsLabel->text().contains("Stacks: 1"), 15000);

    // Closing waits for the capture to finish saving its stacks and log.
    window.close();
    QVERIFY(window.isVisible());
    auto* progress = window.findChild<QProgressDialog*>("closingTimelapseProgress");
    QVERIFY(progress);
    QVERIFY(progress->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 20000);

    const QString tlRoot = timelapsesFolder(dir.path());
    const QStringList sessions = QDir(tlRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QCOMPARE(sessions.size(), 1);
    const QString sessionDir = QDir(tlRoot).filePath(sessions.first());
    QVERIFY(!QFileInfo::exists(QDir(sessionDir).filePath("timelapse.mp4")));
    QVERIFY(!QDir(QDir(sessionDir).filePath("stacks")).entryList({"*.fits"}, QDir::Files).isEmpty());
    QVERIFY(text(QDir(sessionDir).filePath("timelapse.txt")).contains("stop_reason: the program closed"));
}

// Feature-141: the program is closed while the camera has the long exposure. The stacks and
// the log are kept, and the observer's exposure is neither lost in the camera nor in the panel.
void UiTest::closingDuringALongBurst()
{
    QSettings().remove("timelapse");
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    const auto cameraUs = [api] { return std::ranges::find(api->caps, ZwoControl::Exposure, &ZwoControlInfo::kind)->value; };
    api->light = [](double exposureUs, double) { return exposureUs < 30000 ? 40 : 200; };
    MainWindow window(nullptr, dir.path(), api);
    window.show();
    chooseSource(window, "zwo");
    // The panel makes its controls anew when the camera reports back.
    const auto exposure = [&] { return window.findChild<CameraPanel*>()->findChild<QDoubleSpinBox*>("cameraControl0"); };
    exposure()->setValue(10);
    TimelapseSettings settings = defaultTimelapseSettings(TimelapsePreset::Planet);
    settings.captureWindowSeconds = settings.longWindowSeconds = 0.4;
    settings.longExposureSeconds = 0.06;
    settings.intervalSeconds = 3.3;
    auto* panel = window.findChild<TimelapsePanel*>("timelapsePanel");
    panel->setSettings(settings);
    auto* start = panel->findChild<QPushButton*>("timelapseStartButton");
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 5000);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(cameraUs() == 60000, 8000);
    window.close();
    QVERIFY(window.isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 20000);
    QCOMPARE(cameraUs(), int64_t{10000});
    QCOMPARE(exposure()->value(), 10.0);

    const QDir root(timelapsesFolder(dir.path()));
    const QStringList sessions = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(sessions.size(), 1);
    const QString log = text(root.filePath(sessions.front() + "/timelapse.txt"));
    QVERIFY2(log.contains("stop_reason: the program closed") && log.contains("exposure=short"), qPrintable(log));
    QCOMPARE(QDir(root.filePath(sessions.front() + "/stacks")).entryList({"*.fits"}).size(), 1);
}

// Feature-32, Done-when 2, 5 and 6: with the simulated mount, a session
// ends an hour after its start, stops the mount's tracking and records it;
// the first start asks what the mount does; the observer's own Stop leaves
// it tracking; a time-lapse ends the same way; the sky shows no mount choice.
void UiTest::aSessionEndsByItselfAndStopsTheMountsTracking()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* stop = window.findChild<QPushButton*>("stopButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    auto* mode = window.findChild<QLabel*>("captureModeLabel");
    auto* summary = window.findChild<QLabel*>("sessionEndSummary");
    auto* warning = window.findChild<QLabel*>("sessionEndWarning");
    QCOMPARE(summary->text(), QString("Ends: when you stop it"));
    QVERIFY(!warning->isVisibleTo(&window));

    SessionEndSettings ends;
    ends.afterDuration = true;
    ends.durationMinutes = 60;
    window.applySessionEnd(ends, MountAtEnd::Unset);
    QVERIFY2(summary->text().startsWith("Ends: ") && summary->text().endsWith("1 h 00 min after the start"),
        qPrintable(summary->text()));

    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(stop->isEnabled() && mode->text().contains("PREVIEW"), 5000);
    window.findChild<QPushButton*>("connectMountButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(warning->isVisibleTo(&window) && warning->text().contains("choose"), 3000);
    const auto pointing = window.simulatedPointing();
    QVERIFY(pointing->tracking());

    // The first start with a mount asks. Cancel starts nothing; Stop tracking is remembered.
    answerMessageBox("mountAtEndQuestion", false);
    monitoring->click();
    QVERIFY(mode->text().contains("PREVIEW"));
    QCOMPARE(QSettings().value("sessionEnd/mount").toInt(), 0);
    answerMessageBox("mountAtEndQuestion", true);
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);
    QCOMPARE(QSettings().value("sessionEnd/mount").toInt(), 2);
    QVERIFY(!warning->isVisibleTo(&window));
    QVERIFY2(summary->text().startsWith("Ends in ") && summary->text().contains("then the mount stops tracking"),
        qPrintable(summary->text()));

    // An hour later: Monitoring and the stream end, then the mount's tracking.
    window.checkSessionEnd(std::chrono::system_clock::now() + std::chrono::minutes{61});
    QVERIFY(mode->text().contains("Waiting for mount to stop tracking"));
    QVERIFY(!monitoring->isEnabled());
    QVERIFY(!window.findChild<QPushButton*>("startButton")->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!pointing->tracking(), 5000);
    const QString watch = latestWatch(eventsFolder(directory.path(), Target::Moon));
    QTRY_VERIFY_WITH_TIMEOUT(text(watch + "/session.txt").contains(
        " mount_at_end action=stop_tracking result=\"tracking stopped\""), 5000);
    QVERIFY2(text(watch + "/session.txt").contains("reason=session end: 1 h 00 min after the start"),
        qPrintable(text(watch + "/session.txt")));
    QTRY_VERIFY2_WITH_TIMEOUT(text(watch + "/report.html").contains("At the end, the mount: tracking stopped"),
        qPrintable(text(watch + "/report.html").section("<summary>Monitoring and recording timeline", 1).left(800)), 15000);
    // The status line keeps why it ended and what the mount did, also once the report is ready.
    auto* message = window.findChild<QLabel*>("statusMessage");
    QTRY_VERIFY2_WITH_TIMEOUT(message->text().contains("the session ended (1 h 00 min after the start). The mount: tracking stopped."),
        qPrintable(message->text()), 5000);

    // The observer's own Stop leaves the mount tracking, and nothing is asked again.
    pointing->setTracking(true);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(stop->isEnabled() && mode->text().contains("PREVIEW"), 5000);
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);
    stop->click();
    QTest::qWait(300);
    QVERIFY(pointing->tracking());

    // A time-lapse ends the same way, its stacks saved and its record kept.
    auto* tl = window.findChild<TimelapsePanel*>();
    tl->findChild<QDoubleSpinBox*>("timelapseInterval")->setValue(0.45);
    tl->findChild<QDoubleSpinBox*>("timelapseWindow")->setValue(0.25);
    tl->findChild<QComboBox*>("timelapseStopKind")->setCurrentIndex(0);
    auto* startTl = tl->findChild<QPushButton*>("timelapseStartButton");
    QVERIFY(!startTl->isEnabled()); // Feature-52: Preview always comes first.
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(startTl->isEnabled(), 5000);
    startTl->click();
    QTRY_VERIFY_WITH_TIMEOUT(startTl->text().contains("Stop"), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(tl->findChild<QLabel*>("timelapseStats")->text().contains("Stacks: 1"), 15000);
    window.checkSessionEnd(std::chrono::system_clock::now() + std::chrono::minutes{61});
    QTRY_VERIFY_WITH_TIMEOUT(!pointing->tracking(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(startTl->text().contains("Start") && !stop->isEnabled(), 20000);
    const QString tlRoot = timelapsesFolder(directory.path());
    const QStringList runs = QDir(tlRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QCOMPARE(runs.size(), 1);
    const QString record = QDir(tlRoot).filePath(runs.first() + "/timelapse.txt");
    QTRY_VERIFY_WITH_TIMEOUT(text(record).contains("mount_at_end: stop_tracking, tracking stopped"), 20000);
    QVERIFY2(text(record).contains("stop_reason: session end: 1 h 00 min after the start"), qPrintable(text(record)));

    // The sky is watched with a fixed camera: no mount choice there.
    chooseWatch(*window.findChild<DetectionPanel*>(), Watch::Sky);
    window.checkSessionEnd(std::chrono::system_clock::now());
    QVERIFY(!summary->text().contains("mount"));
    QVERIFY(!warning->isVisibleTo(&window));
}

// Feature-32, Done-when 4: a clip refused for the disk reserve ends Monitoring.
void UiTest::theDiskReserveEndsMonitoring()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    auto* stop = window.findChild<QPushButton*>("stopButton");
    auto* mode = window.findChild<QLabel*>("captureModeLabel");
    // More than any drive has: Monitoring starts with a warning, and the first clip is refused.
    window.findChild<QDoubleSpinBox*>("diskReserveGiB")->setValue(100000);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(stop->isEnabled() && mode->text().contains("PREVIEW"), 5000);
    window.findChild<QPushButton*>("monitoringButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);
    auto* saveNow = window.findChild<QPushButton*>("saveNowButton");
    QTRY_VERIFY_WITH_TIMEOUT(saveNow->isEnabled(), 3000);
    saveNow->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 30000);
    const QString watch = latestWatch(eventsFolder(directory.path(), Target::Moon));
    QTRY_VERIFY_WITH_TIMEOUT(text(watch + "/session.txt").contains("reason=session end: the disk reserve"), 5000);
}

// Feature-32, Done-when 3: guiding that stops by itself ends a guided session
// at once; the observer's own stop of guiding does not. Calibrates the
// simulated mount, which takes most of a minute.
void UiTest::lostGuidingEndsTheSession()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    window.applySessionEnd({}, MountAtEnd::KeepTracking);
    auto* stop = window.findChild<QPushButton*>("stopButton");
    auto* mode = window.findChild<QLabel*>("captureModeLabel");
    auto* preview = window.findChild<PreviewWidget*>();
    auto* state = window.findChild<QLabel*>("lockStateLabel");
    auto* guide = window.findChild<QPushButton*>("guideButton");
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(stop->isEnabled() && !preview->imageRect().isEmpty(), 5000);
    window.findChild<QPushButton*>("connectMountButton")->click();
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
    window.findChild<QPushButton*>("autoSelectLockButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(state->text().contains("Locked"), 5000);
    auto* calibrate = window.findChild<QPushButton*>("calibrateButton");
    QTRY_VERIFY_WITH_TIMEOUT(calibrate->isEnabled(), 3000);
    calibrate->click();
    auto* calibration = window.findChild<QLabel*>("calibrationLabel");
    QTRY_VERIFY2_WITH_TIMEOUT(calibration->text().startsWith("West "), qPrintable(calibration->text()), 160000);
    QTRY_VERIFY_WITH_TIMEOUT(guide->isEnabled(), 3000);
    auto* atlas = window.findChild<QToolButton*>("workspaceAtlasButton");
    auto* flashes = window.findChild<QToolButton*>("workspaceFlashesButton");
    QVERIFY(atlas && flashes);
    atlas->click();
    QVERIFY(atlas->isChecked() && guide->isEnabled());
    guide->click();
    QTRY_VERIFY_WITH_TIMEOUT(guide->text() == "Stop guiding", 3000);
    flashes->click();
    QVERIFY(flashes->isChecked());
    QCOMPARE(guide->text(), QString("Stop guiding"));
    atlas->click();
    QVERIFY(atlas->isChecked());
    QCOMPARE(guide->text(), QString("Stop guiding"));
    flashes->click();
    window.findChild<QPushButton*>("monitoringButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(mode->text().contains("MONITORING"), 5000);

    // The observer stops guiding and starts it again: the session goes on.
    guide->click();
    QTRY_VERIFY_WITH_TIMEOUT(guide->text() == "Start guiding", 3000);
    QTest::qWait(1500);
    QVERIFY(mode->text().contains("MONITORING"));
    // Feature-66: a pulse sent just before the stop is followed to its end (up
    // to the 3 s maximum pulse); only then is Start guiding offered again. The
    // simulated mount is slow, so its corrections are often long.
    QTRY_VERIFY_WITH_TIMEOUT(guide->isEnabled(), 5000);
    guide->click();
    QTRY_VERIFY_WITH_TIMEOUT(guide->text() == "Stop guiding", 3000);

    // The mount stops tracking (a limit in its driver): guiding stops, and the session ends.
    window.simulatedPointing()->setTracking(false);
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 5000);
    const QString watch = latestWatch(eventsFolder(directory.path(), Target::Moon));
    // The line follows the clip of the test image's moving marker, which the writer finishes first.
    QTRY_VERIFY_WITH_TIMEOUT(text(watch + "/session.txt").contains(
        " mount_at_end action=keep_tracking result=\"kept tracking, as chosen\""), 20000);
    QVERIFY2(text(watch + "/session.txt").contains("reason=session end: guiding stopped:"), qPrintable(text(watch + "/session.txt")));
}

// Feature-32: the dialog shows each condition's time and the first one; the
// Moon's row only for the Moon, the mount's only with a mount; a mount that
// cannot stop its tracking cannot be told to. An old Watch from dusk to dawn
// becomes At dawn.
void UiTest::theEndsDialogShowsWhenEachConditionIsMet()
{
    SessionEndSettings settings;
    settings.atLocalTime = true;
    settings.localTime = QTime(4, 30);
    SessionEndDialog::Context context;
    context.zone = QTimeZone(2 * 3600);
    context.moon = false;
    {
        SessionEndDialog dialog(settings, MountAtEnd::Unset, context);
        QVERIFY(!dialog.findChild<QCheckBox*>("sessionEndMoonBelow")->isVisibleTo(&dialog));
        QVERIFY(!dialog.findChild<QGroupBox*>("sessionEndMount")->isVisibleTo(&dialog));
        QCOMPARE(dialog.findChild<QLabel*>("sessionEndTimeReading")->text(), QString("= 02:30 UTC"));
        QVERIFY(dialog.findChild<QLabel*>("sessionEndDawnReading")->text().contains("needs the site's position"));
        QVERIFY2(dialog.findChild<QLabel*>("sessionEndResult")->text().startsWith("→ Ends at 04:30 local (02:30 UTC): the local time"),
            qPrintable(dialog.findChild<QLabel*>("sessionEndResult")->text()));
        dialog.findChild<QCheckBox*>("sessionEndAtTime")->setChecked(false);
        QCOMPARE(dialog.findChild<QLabel*>("sessionEndResult")->text(), QString("→ Runs until you stop it."));
        dialog.findChild<QCheckBox*>("sessionEndAfter")->setChecked(true);
        dialog.findChild<QTimeEdit*>("sessionEndDuration")->setTime(QTime(2, 15));
        QCOMPARE(dialog.settings().durationMinutes, 135);
        QVERIFY(dialog.settings().afterDuration && !dialog.settings().atLocalTime);
        QCOMPARE(dialog.mountAtEnd(), MountAtEnd::Unset);
    }
    context.moon = true;
    context.mountConnected = true;
    context.canSetTracking = false;
    context.site.latitudeDeg = 37.98;
    context.site.longitudeDeg = 23.73;
    {
        SessionEndDialog dialog(settings, MountAtEnd::StopTracking, context);
        QVERIFY(dialog.findChild<QCheckBox*>("sessionEndMoonBelow")->isVisibleTo(&dialog));
        QVERIFY(dialog.findChild<QGroupBox*>("sessionEndMount")->isVisibleTo(&dialog));
        QVERIFY(dialog.findChild<QLabel*>("sessionEndDawnReading")->text().startsWith("dawn: "));
        QVERIFY(!dialog.findChild<QRadioButton*>("mountStopsTracking")->isEnabled());
        QVERIFY(dialog.findChild<QRadioButton*>("mountKeepsTracking")->isChecked());
        QVERIFY(dialog.findChild<QLabel*>("mountKeepWarning")->isVisibleTo(&dialog));
        QCOMPARE(dialog.mountAtEnd(), MountAtEnd::KeepTracking);
    }

    // Feature-15's Watch from dusk to dawn becomes At dawn, once.
    QSettings saved;
    saved.setValue("sky/night/enabled", true);
    saved.setValue("sky/night/sunLimit", -12.0);
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    QVERIFY(saved.value("sessionEnd/atDawn").toBool());
    QCOMPARE(saved.value("sessionEnd/sunLimit").toDouble(), -12.0);
    QVERIFY(!saved.contains("sky/night/enabled"));
    QVERIFY(!window.findChild<QCheckBox*>("nightSchedule"));
}

void UiTest::cameraRoiDrawingPresetsAndAutoRounding()
{
    // 1. Pure alignment rules across all four camera families.
    {
        // ZWO USB2 ASI120: width % 8 == 0, height % 2 == 0, (width * height) % 1024 == 0.
        const RoiConstraints asi120{8, 2, 1, 1, 8, 2, 1024};
        const AlignedRoi drawn = alignRoi(1280, 960, asi120, 340, 255, 600, 450, true);
        QVERIFY(drawn.adjusted);
        QCOMPARE(drawn.width % 8, 0);
        QCOMPARE(drawn.height % 2, 0);
        QCOMPARE((static_cast<int64_t>(drawn.width) * drawn.height) % 1024, int64_t{0});
        QCOMPARE(drawn.width, 608);
        QCOMPARE(drawn.height, 448);
        // Box center stays aligned (340 + 300 = 640 -> 336 + 304 = 640; 255 + 225 = 480 -> 256 + 224 = 480).
        QCOMPARE(drawn.x, 336);
        QCOMPARE(drawn.y, 256);

        const AlignedRoi nudged = alignRoi(1280, 960, asi120, 100, 80, 640, 482, false);
        QVERIFY(nudged.adjusted);
        QCOMPARE(nudged.width, 640);
        QCOMPARE(nudged.height, 480);
        QCOMPARE(nudged.x, 100);
        QCOMPARE(nudged.y, 80);

        // Player One: width % 4 == 0, height % 2 == 0.
        const RoiConstraints poa{4, 2, 1, 1, 4, 2, 1};
        const AlignedRoi p = alignRoi(1920, 1080, poa, 15, 21, 501, 301, false);
        QVERIFY(p.adjusted);
        QCOMPARE(p.width % 4, 0);
        QCOMPARE(p.height % 2, 0);
        QCOMPARE(p.x, 15);
        QCOMPARE(p.y, 21);

        // ToupTek: even origin and even size >= 8.
        const RoiConstraints tt{2, 2, 2, 2, 8, 8, 1};
        const AlignedRoi t = alignRoi(1600, 1200, tt, 11, 17, 5, 7, false);
        QVERIFY(t.adjusted);
        QCOMPARE(t.width, 8);
        QCOMPARE(t.height, 8);
        QCOMPARE(t.x % 2, 0);
        QCOMPARE(t.y % 2, 0);

        // QHY: 1x1 step, clamped inside sensor bounds.
        const RoiConstraints qhy{1, 1, 1, 1, 1, 1, 1};
        const AlignedRoi q = alignRoi(640, 480, qhy, 600, 450, 100, 100, false);
        QVERIFY(q.adjusted);
        QCOMPARE(q.width, 100);
        QCOMPARE(q.height, 100);
        QCOMPARE(q.x, 540);
        QCOMPARE(q.y, 380);
    }

    // 2. Shared editor interactive auto-rounding and ToupTek even origin steps.
    {
        CameraSettingsEditor editor(RoiConstraints{2, 2, 2, 2, 8, 8, 1}, nullptr);
        editor.showGeometry(640, 480, {PixelFormat::Mono8}, {1}, {640, 480, 0, 0, 1, PixelFormat::Mono8});
        auto* xBox = editor.findChild<QSpinBox*>("cameraX");
        auto* yBox = editor.findChild<QSpinBox*>("cameraY");
        auto* wBox = editor.findChild<QSpinBox*>("cameraWidth");
        auto* hBox = editor.findChild<QSpinBox*>("cameraHeight");
        QCOMPARE(xBox->singleStep(), 2);
        QCOMPARE(yBox->singleStep(), 2);
        QSignalSpy adjustedSpy(&editor, &CameraSettingsEditor::roiAdjusted);
        wBox->setValue(301);
        hBox->setValue(201);
        xBox->setValue(13);
        yBox->setValue(19);
        emit wBox->editingFinished();
        QCOMPARE(adjustedSpy.count(), 1);
        const CameraGeometry g = editor.requestedGeometry();
        QCOMPARE(g.width % 2, 0);
        QCOMPARE(g.height % 2, 0);
        QCOMPARE(g.x % 2, 0);
        QCOMPARE(g.y % 2, 0);
        QVERIFY(g.width >= 8 && g.height >= 8);
    }

    // 3. Full MainWindow workflow with USB2 ASI120 (1280x960):
    //    Draw ROI (including nested sub-ROI), centered presets, Center, Full, and mutual exclusion.
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    api->camera.width = 1280;
    api->camera.height = 960;
    api->camera.usb3 = false; // USB2 ASI120 -> 1024-pixel multiple rule active
    api->settings.width = 1280;
    api->settings.height = 960;
    MainWindow window(nullptr, dir.path(), api);
    window.resize(1120, 760);
    window.show();
    chooseSource(window, "zwo");

    auto* panel = window.findChild<CameraPanel*>();
    QVERIFY(panel && panel->hasCamera());
    auto* drawRoi = panel->findChild<QToolButton*>("cameraDrawRoi");
    auto* centerRoi = panel->findChild<QToolButton*>("cameraRoiCenter");
    auto* fullRoi = panel->findChild<QToolButton*>("cameraRoiFull");
    auto* presetBox = panel->findChild<QComboBox*>("cameraRoiPreset");
    auto* preview = window.findChild<PreviewWidget*>();
    auto* start = window.findChild<QPushButton*>("startButton");
    auto* stop = window.findChild<QPushButton*>("stopButton");
    QVERIFY(drawRoi && centerRoi && fullRoi && presetBox && preview && start && stop);

    // Draw ROI is disabled while stopped; presets fill spin boxes without opening the camera.
    QVERIFY(!drawRoi->isEnabled());
    QVERIFY(presetBox->count() > 3);
    const int opensBeforePreset = api->opened.load();
    // Pick "50% (640 × 480)" while stopped.
    int preset50 = -1;
    for (int i = 1; i < presetBox->count(); ++i)
        if (presetBox->itemText(i).contains("50% (")) { preset50 = i; break; }
    QVERIFY(preset50 > 0);
    emit presetBox->activated(preset50);
    QCOMPARE(presetBox->currentIndex(), 0);
    QCOMPARE(api->opened.load(), opensBeforePreset);
    QCOMPARE(panel->controls()->requestedGeometry().width, 640);
    QCOMPARE(panel->controls()->requestedGeometry().height, 480);
    QCOMPARE(panel->controls()->requestedGeometry().x, 320);
    QCOMPARE(panel->controls()->requestedGeometry().y, 240);

    // Reset to Full while stopped and start Preview.
    fullRoi->click();
    QCOMPARE(panel->controls()->requestedGeometry().width, 1280);
    QCOMPARE(panel->controls()->requestedGeometry().height, 960);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 2 && !preview->imageRect().isEmpty(), 3000);
    QVERIFY(drawRoi->isEnabled());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);

    // Draw ROI switches Preview to Region mode and turns off Draw lock box (mutual exclusion).
    auto* drawLock = window.findChild<QPushButton*>("drawLockBox");
    QVERIFY(drawLock);
    drawLock->click();
    QVERIFY(drawLock->isChecked());
    drawRoi->click();
    QVERIFY(drawRoi->isChecked());
    QVERIFY(!drawLock->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);

    // Drag an unaligned 600x450 box at (340, 255): auto-rounds to 608x448 at (336, 256)
    // and immediately restarts Preview with that ROI.
    const int startsBeforeDraw = api->starts.load();
    emit preview->regionSelected(QRect(340, 255, 600, 450));
    QVERIFY(!drawRoi->isChecked());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(), startsBeforeDraw + 1, 3000);
    QCOMPARE(panel->profile().current.width, 608);
    QCOMPARE(panel->profile().current.height, 448);
    QCOMPARE(panel->profile().current.x, 336);
    QCOMPARE(panel->profile().current.y, 256);
    QCOMPARE((static_cast<int64_t>(panel->profile().current.width) * panel->profile().current.height) % 1024, int64_t{0});

    // Nested sub-ROI drag inside the already-cropped 608x448 frame:
    // dragging (100, 50, 256, 256) in preview pixels must land at sensor origin (336+100, 256+50) = (436, 306).
    drawRoi->click();
    QVERIFY(drawRoi->isChecked());
    emit preview->regionSelected(QRect(100, 50, 256, 256));
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(), startsBeforeDraw + 2, 3000);
    QCOMPARE(panel->profile().current.width, 256);
    QCOMPARE(panel->profile().current.height, 256);
    QCOMPARE(panel->profile().current.x, 436);
    QCOMPARE(panel->profile().current.y, 306);

    // Center button centers the current 256x256 ROI on the 1280x960 sensor -> (512, 352) immediately.
    centerRoi->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(), startsBeforeDraw + 3, 3000);
    QCOMPARE(panel->profile().current.width, 256);
    QCOMPARE(panel->profile().current.height, 256);
    QCOMPARE(panel->profile().current.x, 512);
    QCOMPARE(panel->profile().current.y, 352);

    // Full button immediately returns to full sensor 1280x960 at (0, 0).
    fullRoi->click();
    QTRY_COMPARE_WITH_TIMEOUT(api->starts.load(), startsBeforeDraw + 4, 3000);
    QCOMPARE(panel->profile().current.width, 1280);
    QCOMPARE(panel->profile().current.height, 960);
    QCOMPARE(panel->profile().current.x, 0);
    QCOMPARE(panel->profile().current.y, 0);

    // Clicking Full again while already at full sensor does not needlessly restart Preview.
    fullRoi->click();
    QTest::qWait(100);
    QCOMPARE(api->starts.load(), startsBeforeDraw + 4);

    // Stopping Preview disables Draw ROI and returns preview to Pan mode.
    drawRoi->click();
    QVERIFY(drawRoi->isChecked());
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isEnabled(), 3000);
    QVERIFY(!drawRoi->isChecked());
    QVERIFY(!drawRoi->isEnabled());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
}

void UiTest::guiLayoutThemesFocusViewAndPersistence()
{
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    QPalette systemPalette;
    {
        MainWindow window(nullptr, dir.path(), api);
        window.resize(1280, 760);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // Right sidebar holds the active mode dock + optional Histogram; Camera/Guiding/Display are floating tools.
        auto* cameraDock = window.findChild<QDockWidget*>("cameraDock");
        auto* detectionDock = window.findChild<QDockWidget*>("detectionDock");
        auto* histogramDock = window.findChild<QDockWidget*>("histogramDock");
        auto* camToolBtn = window.findChild<QToolButton*>("toolCameraButton");
        QVERIFY(cameraDock && detectionDock && histogramDock && camToolBtn);
        QVERIFY(cameraDock->isFloating());
        QVERIFY(cameraDock->isHidden());
        QCOMPARE(window.dockWidgetArea(detectionDock), Qt::RightDockWidgetArea);
        QCOMPARE(window.dockWidgetArea(histogramDock), Qt::RightDockWidgetArea);

        // Item 2: source-irrelevant controls hide for a live camera, show for Recording.
        chooseSource(window, "zwo");
        auto* openFile = window.findChild<QPushButton*>("openFileButton");
        auto* connectStartup = window.findChild<QCheckBox*>("connectAtStartup");
        auto* playbackBar = window.findChild<QWidget*>("playbackControls");
        auto* startBtn = window.findChild<QPushButton*>("startButton");
        auto* stopBtn = window.findChild<QPushButton*>("stopButton");
        auto* monitorBtn = window.findChild<QPushButton*>("monitoringButton");
        auto* saveNowBtn = window.findChild<QPushButton*>("saveNowButton");
        QVERIFY(openFile && connectStartup && playbackBar && startBtn && stopBtn && monitorBtn && saveNowBtn);
        QVERIFY(!openFile->isVisibleTo(&window));
        QVERIFY(!playbackBar->isVisibleTo(&window));
        QVERIFY(connectStartup->isVisibleTo(&window));

        // Item 6: streamlined Start / Stop / Monitor / Save now visibility by state.
        QVERIFY(startBtn->isVisibleTo(&window));
        QVERIFY(!stopBtn->isVisibleTo(&window));
        QVERIFY(!monitorBtn->isVisibleTo(&window));
        QVERIFY(!saveNowBtn->isVisibleTo(&window));
        QCOMPARE(window.findChild<QLabel*>("captureModeLabel")->text(), QString("STOPPED"));

        // Item 2: smart Apply highlight when ROI/format has unapplied edits.
        auto* panel = window.findChild<CameraPanel*>();
        auto* applyBtn = panel->findChild<QPushButton*>("applyCamera");
        QVERIFY(!panel->controls()->geometryDirty());
        QVERIFY(applyBtn->styleSheet().isEmpty());
        panel->findChild<QSpinBox*>("cameraWidth")->setValue(64);
        QVERIFY(panel->controls()->geometryDirty());
        QVERIFY(!applyBtn->styleSheet().isEmpty());

        startBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 2, 3000);
        QVERIFY(!startBtn->isVisibleTo(&window));
        QVERIFY(stopBtn->isVisibleTo(&window));
        QVERIFY(monitorBtn->isVisibleTo(&window));
        QVERIFY(!saveNowBtn->isVisibleTo(&window));
        QVERIFY(window.findChild<QLabel*>("captureModeLabel")->text().contains("PREVIEW"));

        monitorBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(saveNowBtn->isEnabled(), 3000);
        QVERIFY(saveNowBtn->isVisibleTo(&window));
        QVERIFY(window.findChild<QLabel*>("captureModeLabel")->text().contains("MONITORING"));

        stopBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 3000);
        QVERIFY(startBtn->isVisibleTo(&window));
        QVERIFY(!stopBtn->isVisibleTo(&window));

        // Recording source reveals Open... and playback controls, hides Connect at startup.
        chooseSource(window, "recording");
        QVERIFY(openFile->isVisibleTo(&window));
        QVERIFY(playbackBar->isVisibleTo(&window));
        QVERIFY(!connectStartup->isVisibleTo(&window));
        chooseSource(window, "zwo");

        // Focus view hides all open docks (sidebar + floating tools) for maximum preview width, then restores them.
        auto* histToggle = window.findChild<QToolButton*>("previewHistogramToggle");
        auto* focusBtn = window.findChild<QToolButton*>("previewFocusView");
        QVERIFY(histToggle && focusBtn);
        camToolBtn->click();
        histToggle->click();
        QApplication::processEvents();
        QVERIFY(!cameraDock->isHidden());
        QVERIFY(!histogramDock->isHidden());
        QVERIFY(detectionDock->y() < histogramDock->y());
        QVERIFY(!window.tabifiedDockWidgets(detectionDock).contains(histogramDock));
        const int previewWidthWithPanels = window.findChild<PreviewWidget*>()->width();
        focusBtn->click();
        QApplication::processEvents();
        QVERIFY(cameraDock->isHidden());
        QVERIFY(detectionDock->isHidden());
        QVERIFY(histogramDock->isHidden());
        QVERIFY(window.findChild<PreviewWidget*>()->width() > previewWidthWithPanels + 150);
        focusBtn->click();
        QApplication::processEvents();
        QVERIFY(!cameraDock->isHidden());
        QVERIFY(!detectionDock->isHidden());
        QVERIFY(!histogramDock->isHidden());

        // Item 1: Theme switching (System -> Night Red -> reopen -> System)
        // persists via QSettings and restores the original captured QPalette.
        auto* nightRed = window.findChild<QAction*>("themeNightRedAction");
        auto* darkAct = window.findChild<QAction*>("themeDarkAction");
        auto* sysAct = window.findChild<QAction*>("themeSystemAction");
        QVERIFY(nightRed && darkAct && sysAct);
        sysAct->trigger();
        systemPalette = qApp->palette();
        nightRed->trigger();
        QCOMPARE(currentUiTheme(), UiTheme::NightRed);
        QCOMPARE(loadUiTheme(), UiTheme::NightRed);
        QVERIFY(qApp->palette().color(QPalette::Window) != systemPalette.color(QPalette::Window));

        // Item 4: closing saves geometry and dock state; Reset layout restores defaults.
        window.resize(1320, 780);
        window.close();
    }

    // Reopen: theme and window layout persist, Night Red -> System restores original palette.
    {
        MainWindow reopened(nullptr, dir.path(), api);
        reopened.show();
        QVERIFY(QTest::qWaitForWindowExposed(&reopened));
        QCOMPARE(currentUiTheme(), UiTheme::NightRed);
        QVERIFY(reopened.findChild<QAction*>("themeNightRedAction")->isChecked());
        QVERIFY(!QSettings().value("ui/windowState").toByteArray().isEmpty());

        reopened.findChild<QAction*>("themeSystemAction")->trigger();
        QCOMPARE(currentUiTheme(), UiTheme::System);
        QCOMPARE(qApp->palette().color(QPalette::Window), systemPalette.color(QPalette::Window));
        QCOMPARE(qApp->palette().color(QPalette::WindowText), systemPalette.color(QPalette::WindowText));

        reopened.findChild<QAction*>("resetLayoutAction")->trigger();
        QVERIFY(QSettings().value("ui/windowState").toByteArray().isEmpty());
        QCOMPARE(reopened.dockWidgetArea(reopened.findChild<QDockWidget*>("detectionDock")), Qt::RightDockWidgetArea);
        QCOMPARE(reopened.dockWidgetArea(reopened.findChild<QDockWidget*>("histogramDock")), Qt::RightDockWidgetArea);
        QVERIFY(reopened.findChild<QDockWidget*>("histogramDock")->isHidden());

        // Restore Dark theme for any subsequent tests.
        reopened.findChild<QAction*>("themeDarkAction")->trigger();
        QCOMPARE(currentUiTheme(), UiTheme::Dark);
    }
}

// Feature-50: stabilization checkbox is opt-in (off by default), visible on
// Moon/Sun watches, hidden & forced off on Sky watches, and shows live status.
void UiTest::menuSeparatorsRemainVisibleAcrossThemes()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path(), std::make_shared<FakeZwoApi>());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* sessionMenu = window.findChild<QMenu*>("sessionMenu");
    QVERIFY(sessionMenu);

    for (const char* theme : {"themeDarkAction", "themeNightRedAction", "themeSystemAction"})
    {
        auto* themeAction = window.findChild<QAction*>(theme);
        QVERIFY(themeAction);
        themeAction->trigger();
        sessionMenu->show();
        const QImage image = sessionMenu->grab().toImage();
        const double scale = image.devicePixelRatio();
        const auto grayAt = [&](int x, int y) { return qGray(image.pixel(qRound(x * scale), qRound(y * scale))); };

        int separators = 0;
        for (QAction* action : sessionMenu->actions())
        {
            if (!action->isSeparator()) continue;
            ++separators;
            const QRect row = sessionMenu->actionGeometry(action);
            QVERIFY(!row.isEmpty());
            const int y = row.center().y();
            // The rule is inset, so the same row contains its background at the edge.
            QVERIFY2(qAbs(grayAt(row.center().x(), y) - grayAt(row.left() + 3, y)) >= 60, theme);
        }
        QVERIFY(separators > 0);
        sessionMenu->hide();
    }
}

void UiTest::stabilizeDetectionCheckboxIsForMoonOnlyAndShowsStatus()
{
    DetectionPanel panel;
    auto* box = panel.findChild<QCheckBox*>("stabilizeDetection");
    auto* status = panel.findChild<QLabel*>("stabilizeStatus");
    QVERIFY(box && status);

    panel.setWatch(Watch::MoonFlashes);
    QVERIFY(!box->isHidden());
    QVERIFY(!box->isChecked());
    QVERIFY(status->isHidden());
    QVERIFY(!panel.settings().stabilizeDetection);

    box->setChecked(true);
    QVERIFY(panel.settings().stabilizeDetection);
    QVERIFY(!status->isHidden());

    DetectionView view;
    view.summary.ready = true;
    view.summary.settings = panel.settings();
    view.summary.stabilizationState = StabilizationState::Locked;
    view.summary.stabilizationMethod = StabilizationMethod::DiskCentroid;
    view.summary.stabilizationSource = StabilizationSource::IsolatedDisk;
    view.summary.stabilizationDx = 1.4;
    view.summary.stabilizationDy = -0.6;
    panel.setView(view);
    QVERIFY2(status->text().contains("Disk centroid (isolated disk)"), qPrintable(status->text()));

    view.summary.stabilizationMethod = StabilizationMethod::FeatureLock;
    view.summary.stabilizationSource = StabilizationSource::GuidingBox;
    panel.setView(view);
    QVERIFY2(status->text().contains("Feature Lock (using guiding box)"), qPrintable(status->text()));

    view.summary.stabilizationSource = StabilizationSource::AutoPatch;
    panel.setView(view);
    QVERIFY2(status->text().contains("Feature Lock (automatic box)"), qPrintable(status->text()));

    view.summary.stabilizationState = StabilizationState::LostFallback;
    panel.setView(view);
    QVERIFY2(status->text().contains("lost — running unstabilized"), qPrintable(status->text()));

    // Guiding panel shows "Locked (Disk centroid)" / "Locked (Feature Lock)".
    GuidingPanel guiding;
    GuiderStatus gs;
    gs.lock.state = LockState::Locked;
    gs.lock.method = LockMethod::DiskCentroid;
    guiding.setStatus(gs);
    QVERIFY2(guiding.findChild<QLabel*>("lockStateLabel")->text().contains("Disk centroid"),
        qPrintable(guiding.findChild<QLabel*>("lockStateLabel")->text()));
    gs.lock.method = LockMethod::FeatureLock;
    gs.lock.lastMatch = LockMatch{1.5, -0.8, 0.962, true, {}};
    gs.lock.estimateValid = true;
    gs.lock.estimateDx = 1.5;
    gs.lock.estimateDy = -0.8;
    gs.lock.driftRateValid = true;
    gs.lock.driftRateDx = 0.20;
    gs.lock.driftRateDy = 0.15;
    guiding.setStatus(gs);
    QVERIFY2(guiding.findChild<QLabel*>("lockStateLabel")->text().contains("Feature Lock"),
        qPrintable(guiding.findChild<QLabel*>("lockStateLabel")->text()));
    // Feature-51 Phase 3: live instrument header metrics, bullseye plot, and collapsible Advanced guiding.
    QCOMPARE(guiding.findChild<QLabel*>("guideMetricScore")->text(), QString("0.962"));
    QVERIFY(guiding.findChild<QLabel*>("guideMetricSpeed")->text().contains("0.25 px/s"));
    QCOMPARE(guiding.findChild<QLabel*>("guideMetricMount")->text(), QString("Off"));
    QVERIFY(guiding.findChild<QWidget*>("driftTargetPlot") != nullptr);
    auto* advGuide = guiding.findChild<QToolButton*>("advancedGuidingToggle");
    QVERIFY(advGuide && !advGuide->isChecked());
    advGuide->click();
    QVERIFY(advGuide->isChecked());
    advGuide->click();

    // Shadows watch keeps stabilization visible; Sky watches hide and force it off.
    panel.setWatch(Watch::MoonShadows);
    QVERIFY(!box->isHidden());
    panel.setWatch(Watch::Sky);
    QVERIFY(box->isHidden());
    QVERIFY(!box->isChecked());
    QVERIFY(!panel.settings().stabilizeDetection);
    panel.setWatch(Watch::SkySlow);
    QVERIFY(box->isHidden());
    QVERIFY(!panel.settings().stabilizeDetection);
    // Feature-54: star drift on a Sky watch does not show the Moon's last
    // stabilization text while it waits for a frame.
    QVERIFY(status->text().startsWith("Stabilization:"));
    DetectionSettings skySettings = panel.settings();
    skySettings.compensateStarDrift = true;
    panel.setSettings(skySettings);
    QVERIFY(!status->isHidden());
    QVERIFY2(status->text().startsWith("Star drift:"), qPrintable(status->text()));

    // MainWindow status bar shows stabilizeReadout only when stabilization is ticked,
    // and previewStabilizedView button enables/disables with stabilization and hides on Sky.
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    auto* stabBar = window.findChild<QLabel*>("stabilizeReadout");
    auto* stabViewBtn = window.findChild<QToolButton*>("previewStabilizedView");
    auto* winBox = window.findChild<QCheckBox*>("stabilizeDetection");
    QVERIFY(stabBar && stabViewBtn && winBox);
    QVERIFY(winBox->isChecked()); // Feature-116: a new Flashes watch starts with it.
    winBox->setChecked(false);
    QVERIFY(stabBar->isHidden());
    QVERIFY(!stabViewBtn->isHidden());
    QVERIFY(!stabViewBtn->isEnabled());
    QVERIFY(!stabViewBtn->isChecked());
    winBox->setChecked(true);
    QVERIFY(!stabBar->isHidden());
    QVERIFY(stabBar->text().startsWith("Stab:"));
    QVERIFY(stabViewBtn->isEnabled());
    stabViewBtn->setChecked(true);
    QVERIFY(stabViewBtn->isChecked());
    winBox->setChecked(false);
    QVERIFY(stabBar->isHidden());
    QVERIFY(!stabViewBtn->isEnabled());
    QVERIFY(!stabViewBtn->isChecked());
    chooseWatch(window, Watch::Sky);
    QVERIFY(stabViewBtn->isHidden());
    // Feature-54: the status bar shows star drift on a Sky watch; the
    // preview is not shifted for it.
    QVERIFY(stabBar->isHidden());
    auto* winDrift = window.findChild<QCheckBox*>("compensateStarDrift");
    QVERIFY(winDrift);
    winDrift->setChecked(true);
    QVERIFY(!stabBar->isHidden());
    QVERIFY2(stabBar->text().startsWith("Star drift:"), qPrintable(stabBar->text()));
    QVERIFY(stabViewBtn->isHidden());
    winDrift->setChecked(false);
    QVERIFY(stabBar->isHidden());

    // When Stabilize detection is active in Moon Preview without a manual
    // Guiding lock box, PreviewWidget shows the visual auto-stabilize box and
    // hides it again when stabilization is turned off.
    chooseWatch(window, Watch::MoonFlashes);
    useSynthetic(window);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* preview = window.findChild<PreviewWidget*>();
    QVERIFY(preview && !preview->autoStabilizeBox().has_value());
    winBox->setChecked(true);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(preview->autoStabilizeBox().has_value()
        && preview->autoStabilizeBox()->isValid(), 5000);
    QVERIFY(preview->stabilizationLegend());
    winBox->setChecked(false);
    QVERIFY(!preview->autoStabilizeBox().has_value() && !preview->stabilizationLegend());
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
}

void UiTest::lunarAtlasUsesCameraFramingAndGuidingDock()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    useSynthetic(window);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    auto* atlas = window.findChild<QToolButton*>("workspaceAtlasButton");
    auto* flashes = window.findChild<QToolButton*>("workspaceFlashesButton");
    auto* stabilize = window.findChild<QCheckBox*>("stabilizeDetection");
    auto* steadyView = window.findChild<QToolButton*>("previewStabilizedView");
    auto* quickLock = window.findChild<QToolButton*>("previewDrawLock");
    auto* guidingTool = window.findChild<QToolButton*>("toolGuidingButton");
    auto* guidingDock = window.findChild<QDockWidget*>("guidingDock");
    auto* drawLock = window.findChild<QPushButton*>("drawLockBox");
    auto* lockState = window.findChild<QLabel*>("lockStateLabel");
    auto* showLock = window.findChild<QCheckBox*>("atlasShowGuidingLockCheck");
    QVERIFY(preview && atlas && flashes && stabilize && steadyView && quickLock
        && guidingTool && guidingDock && drawLock && lockState && showLock);

    stabilize->setChecked(true);
    steadyView->click();
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(preview->autoStabilizeBox().has_value(), 5000);
    window.simulatedPointing()->setActive(true, SimulatedPointing::Clock::now());
    window.simulatedPointing()->pulse(GuideDirection::East, 700, SimulatedPointing::Clock::now());
    QTRY_VERIFY_WITH_TIMEOUT(preview->displayShift().manhattanLength() > 0.5, 5000);
    quickLock->click();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);

    atlas->click();
    QVERIFY(atlas->isChecked());
    QVERIFY(steadyView->isHidden() && quickLock->isHidden());
    QVERIFY(stabilize->isChecked() && steadyView->isChecked());
    QCOMPARE(preview->displayShift(), QPointF());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QVERIFY(!drawLock->isChecked());
    QVERIFY(!preview->autoStabilizeBox().has_value());
    QVERIFY(!preview->showGuidingLock());

    showLock->setChecked(true);
    const auto atlasFrame = preview->image().cacheKey();
    QTRY_VERIFY_WITH_TIMEOUT(preview->image().cacheKey() != atlasFrame, 3000);
    QVERIFY(preview->showGuidingLock());
    QVERIFY(!preview->autoStabilizeBox().has_value());
    QCOMPARE(preview->displayShift(), QPointF());
    showLock->setChecked(false);

    flashes->click();
    QVERIFY(!steadyView->isHidden() && steadyView->isEnabled() && steadyView->isChecked());
    QVERIFY(!quickLock->isHidden() && quickLock->isEnabled());
    QVERIFY(preview->showGuidingLock());
    QVERIFY(preview->autoStabilizeBox().has_value());
    QVERIFY(preview->displayShift().manhattanLength() > 0.5);

    atlas->click();
    QVERIFY(!guidingTool->isHidden() && guidingTool->isEnabled());
    guidingTool->click();
    QVERIFY(!guidingDock->isHidden() && drawLock->isEnabled());
    drawLock->click();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    const QPoint from = preview->imageRect().center() - QPoint(30, 25);
    const QPoint to = preview->imageRect().center() + QPoint(30, 25);
    QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(preview, to);
    QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QTRY_VERIFY_WITH_TIMEOUT(lockState->text().contains("Locked"), 5000);
    QVERIFY(!preview->showGuidingLock());
    showLock->setChecked(true);
    QVERIFY(preview->showGuidingLock());
    QVERIFY(lockState->text().contains("Locked"));
    window.findChild<QPushButton*>("stopButton")->click();
}

void UiTest::observationWorkspacesSyncWatchDocksAndPrimaryAction()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    useSynthetic(window);

    auto* wsFlashes = window.findChild<QToolButton*>("workspaceFlashesButton");
    auto* wsShadows = window.findChild<QToolButton*>("workspaceShadowsButton");
    auto* wsSky = window.findChild<QToolButton*>("workspaceSkyButton");
    auto* wsTimelapse = window.findChild<QToolButton*>("workspaceTimelapseButton");
    auto* toolGuiding = window.findChild<QToolButton*>("toolGuidingButton");
    auto* toolDisplay = window.findChild<QToolButton*>("toolDisplayButton");
    auto* tlPrimary = window.findChild<QPushButton*>("toolbarTimelapseButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    auto* detectionDock = window.findChild<QDockWidget*>("detectionDock");
    auto* displayDock = window.findChild<QDockWidget*>("displayDock");
    auto* guidingDock = window.findChild<QDockWidget*>("guidingDock");
    auto* timelapseDock = window.findChild<QDockWidget*>("timelapseDock");
    auto* watchCombo = window.findChild<QComboBox*>("targetChoice");
    auto* tlStrip = window.findChild<TimelapseStackStrip*>("timelapseStackStrip");
    auto* tlViewLive = window.findChild<QToolButton*>("tlViewLiveButton");
    auto* tlViewLatest = window.findChild<QToolButton*>("tlViewLatestButton");
    auto* tlViewLoop = window.findChild<QToolButton*>("tlViewLoopButton");
    auto* captureAction = window.findChild<QAction*>("captureStorageAction");
    QVERIFY(wsFlashes && wsShadows && wsSky && wsTimelapse && toolGuiding && toolDisplay
        && tlPrimary && monitoring && detectionDock && displayDock && guidingDock && timelapseDock
        && watchCombo && tlStrip && tlViewLive && tlViewLatest && tlViewLoop && captureAction);

    // Starts on Flashes: right sidebar shows Detection only; Guiding/Display are floating tools; Time-lapse strip hidden.
    QVERIFY(wsFlashes->isChecked());
    QCOMPARE(watchCombo->currentData().toInt(), static_cast<int>(Watch::MoonFlashes));
    QVERIFY(!detectionDock->isHidden());
    QVERIFY(timelapseDock->isHidden());
    QVERIFY(guidingDock->isFloating() && guidingDock->isHidden());
    QVERIFY(displayDock->isFloating() && displayDock->isHidden());
    QVERIFY(!toolGuiding->isHidden() && !toolGuiding->isChecked());
    QVERIFY(!toolDisplay->isHidden() && !toolDisplay->isChecked());
    QVERIFY(tlPrimary->isHidden());
    QVERIFY(tlStrip->isHidden());

    // Toggling floating Display & Guiding windows via top bar buttons opens/closes them in sync.
    toolDisplay->click();
    QVERIFY(!displayDock->isHidden() && displayDock->isFloating());
    displayDock->hide();
    QVERIFY(!toolDisplay->isChecked());
    toolGuiding->click();
    QVERIFY(!guidingDock->isHidden() && guidingDock->isFloating());

    // Session -> Capture & storage opens the dedicated dialog while Display remains screen-only.
    captureAction->trigger();
    auto* captureDlg = window.findChild<CaptureStorageDialog*>("captureStorageDialog");
    QVERIFY(captureDlg && captureDlg->isVisible());
    // A single & in a title underlines what follows it, here a space.
    for (const auto* box : window.findChildren<QGroupBox*>())
        QVERIFY2(!box->title().contains("& "), qPrintable(box->title()));
    captureDlg->close();

    // Shadows / crossings mode switches watch cleanly.
    wsShadows->click();
    QVERIFY(wsShadows->isChecked());
    QCOMPARE(watchCombo->currentData().toInt(), static_cast<int>(Watch::MoonShadows));
    QVERIFY(tlPrimary->isHidden());

    // Sky mode hides Moon-only Guiding tool window & button and Time-lapse dock.
    wsSky->click();
    QVERIFY(wsSky->isChecked());
    QCOMPARE(watchCombo->currentData().toInt(), static_cast<int>(Watch::Sky));
    QVERIFY(guidingDock->isHidden());
    QVERIFY(toolGuiding->isHidden());
    QVERIFY(timelapseDock->isHidden());

    // Time-lapse mode swaps the right sidebar to Time-lapse and shows the bottom stack strip
    // and viewport switcher. Feature-52: Start time-lapse requires Preview first everywhere.
    wsTimelapse->click();
    QVERIFY(wsTimelapse->isChecked());
    QCOMPARE(watchCombo->currentData().toInt(), static_cast<int>(Watch::MoonShadows));
    QVERIFY(detectionDock->isHidden());
    QVERIFY(!timelapseDock->isHidden());
    QVERIFY(!toolGuiding->isHidden());
    QVERIFY(!tlStrip->isHidden());
    QVERIFY(!tlViewLive->isHidden() && tlViewLive->isChecked());
    QVERIFY(tlPrimary->isHidden());
    QVERIFY(!window.findChild<QPushButton*>("timelapseStartButton")->isEnabled());
    QVERIFY(monitoring->isHidden());

    // Configure fast synthetic time-lapse bursts, start Preview first, then start Time-lapse from the toolbar.
    window.findChild<QDoubleSpinBox*>("timelapseInterval")->setValue(0.5);
    window.findChild<QDoubleSpinBox*>("timelapseWindow")->setValue(0.2);
    window.findChild<QDoubleSpinBox*>("timelapseKeepPercent")->setValue(100.0);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!tlPrimary->isHidden() && tlPrimary->isEnabled(), 5000);
    QCOMPARE(tlPrimary->text(), QString("Start time-lapse"));
    tlPrimary->click();
    QTRY_VERIFY_WITH_TIMEOUT(tlPrimary->text() == "Stop time-lapse", 5000);
    QVERIFY(!wsFlashes->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(tlStrip->stackCount() >= 2, 15000);

    // Switch viewport to Latest stack, Sequence loop, inspect stack #1, then return to Live camera.
    auto* hint = window.findChild<QLabel*>("previewHintLabel");
    tlViewLatest->click();
    QVERIFY(tlViewLatest->isChecked() && hint && hint->text().contains("Latest stack #"));
    tlViewLoop->click();
    QVERIFY(tlViewLoop->isChecked() && hint && hint->text().contains("Sequence loop:"));
    auto* firstCard = tlStrip->findChild<QToolButton*>("timelapseStackCard_1");
    QVERIFY(firstCard);
    firstCard->click();
    QVERIFY(hint && hint->text().contains("Inspecting stack #1"));
    tlViewLive->click();
    QVERIFY(tlViewLive->isChecked());

    // Collapsible Latest stacks strip persists open/closed state in QSettings.
    auto* stripToggle = tlStrip->toggleButton();
    QVERIFY(stripToggle && stripToggle->isChecked());
    stripToggle->click();
    QVERIFY(!tlStrip->isExpanded());
    QVERIFY(!QSettings().value("ui/sections/timelapseStrip").toBool());
    stripToggle->click();
    QVERIFY(tlStrip->isExpanded());

    tlPrimary->click();
    QTRY_VERIFY_WITH_TIMEOUT(tlPrimary->text() == "Start time-lapse" && tlPrimary->isEnabled(), 15000);
    QVERIFY(wsFlashes->isEnabled());
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);

    // Feature-51 Phase 2: collapsible Detection sections persist open/closed state,
    // and viewport quick-draw buttons follow the active workspace and drawing state.
    auto* advToggle = window.findChild<QToolButton*>("advancedDetectionToggle");
    auto* diagToggle = window.findChild<QToolButton*>("diagnosticsDetectionToggle");
    auto* vpLock = window.findChild<QToolButton*>("previewDrawLock");
    auto* vpAnchor = window.findChild<QToolButton*>("previewDrawAnchor");
    auto* vpMask = window.findChild<QToolButton*>("previewDrawMask");
    QVERIFY(advToggle && diagToggle && vpLock && vpAnchor && vpMask);
    QVERIFY(!advToggle->isChecked());
    QVERIFY(!diagToggle->isChecked());
    advToggle->click();
    QVERIFY(advToggle->isChecked());
    QVERIFY(QSettings().value("ui/sections/detectionAdvanced").toBool());
    advToggle->click();
    QVERIFY(!QSettings().value("ui/sections/detectionAdvanced").toBool());

    wsFlashes->click();
    QVERIFY(!vpLock->isHidden());
    QVERIFY(vpAnchor->isHidden());
    QVERIFY(!vpMask->isHidden()); // Feature-72: a camera-fixed mask for sensor defects.
    vpMask->click();
    QVERIFY(window.findChild<DetectionPanel*>()->drawingMask());
    wsTimelapse->click();
    QVERIFY(!vpLock->isHidden());
    QVERIFY(!vpAnchor->isHidden());
    QVERIFY(vpMask->isHidden());
    QVERIFY(!window.findChild<DetectionPanel*>()->drawingMask());
    wsSky->click();
    QVERIFY(vpLock->isHidden());
    QVERIFY(vpAnchor->isHidden());
    QVERIFY(!vpMask->isHidden());
    vpMask->click();
    QVERIFY(window.findChild<DetectionPanel*>()->drawingMask());
    vpMask->click();
    QVERIFY(!window.findChild<DetectionPanel*>()->drawingMask());
}

// Feature-52: Learning suppresses spikes while area measurement remains available.
void UiTest::detectorLearningPeriodSuppressesFeedbackAndKeepsControlsEditable()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    useSynthetic(window);

    // Use a brisk 0.8 s reference time so the test reliably observes both the
    // adapting phase and the post-warmup transition without slowing CI.
    auto* refSpin = window.findChild<QDoubleSpinBox*>("detectionReferenceTime");
    auto* sigLbl = window.findChild<QLabel*>("sigmaReading");
    auto* peakHist = window.findChild<QWidget*>("peakHistory");
    auto* sigmaSpin = window.findChild<QDoubleSpinBox*>("detectionSigma");
    auto* minSpin = window.findChild<QSpinBox*>("detectionMinPixels");
    auto* profCombo = window.findChild<QComboBox*>("detectionProfileCombo");
    auto* watchCombo = window.findChild<QComboBox*>("targetChoice");
    auto* measureBtn = window.findChild<QToolButton*>("previewMeasure");
    QVERIFY(refSpin && sigLbl && peakHist && sigmaSpin && minSpin && profCombo && watchCombo && measureBtn);
    refSpin->setValue(0.8);

    measureBtn->click();
    auto* areaStats = window.findChild<QLabel*>("measureStats");
    auto* atDrawBox = window.findChild<QToolButton*>("measureDraw");
    QVERIFY(areaStats && atDrawBox);

    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(sigLbl->text().contains("Adapting detector"), 3000);
    QVERIFY(peakHist->property("warmingUp").toBool());
    QCOMPARE(peakHist->property("pointCount").toInt(), 0);
    QTRY_VERIFY(atDrawBox->isEnabled());
    QVERIFY(sigmaSpin->isEnabled());
    QVERIFY(minSpin->isEnabled());
    QVERIFY(profCombo->isEnabled());
    QVERIFY(watchCombo->isEnabled());

    atDrawBox->click();
    auto* preview = window.findChild<PreviewWidget*>();
    QVERIFY(preview);
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 3000);
    emit preview->regionSelected(QRect(120, 120, 60, 60));
    QTRY_VERIFY_WITH_TIMEOUT(areaStats->isVisible(), 3000);
    QTRY_VERIFY_WITH_TIMEOUT(!peakHist->property("warmingUp").toBool()
        && peakHist->property("pointCount").toInt() > 0
        && sigLbl->text().contains("Peak "), 6000);

    // Entering Monitoring preserves the adapted detector (no second learning period).
    auto* monBtn = window.findChild<QPushButton*>("monitoringButton");
    monBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monBtn->text().contains("Stop monitoring"), 3000);
    QTest::qWait(120);
    QVERIFY(!peakHist->property("warmingUp").toBool());
    QVERIFY(!sigLbl->text().contains("Adapting detector"));

    // Return to Preview and switch Watching -> warmup restarts cleanly for the new watch.
    monBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(monBtn->text().contains("Start monitoring"), 3000);
    window.findChild<QToolButton*>("workspaceShadowsButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(sigLbl->text().contains("Adapting detector"), 4000);
    QTRY_VERIFY_WITH_TIMEOUT(!peakHist->property("warmingUp").toBool()
        && sigLbl->text().contains("Deepest fall"), 8000);

    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
}

// Feature-51 Phase 3: Guiding floating instrument header (Match score, Drift
// speed, Mount), 2D bullseye DriftTargetWidget trail/tolerance updates, and
// persistent collapsible Advanced guiding section.
void UiTest::guidingInstrumentHeaderBullseyePlotAndAdvancedSection()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    useSynthetic(window);

    auto* toolGuiding = window.findChild<QToolButton*>("toolGuidingButton");
    auto* guidingDock = window.findChild<QDockWidget*>("guidingDock");
    auto* advToggle = window.findChild<QToolButton*>("advancedGuidingToggle");
    auto* metricScore = window.findChild<QLabel*>("guideMetricScore");
    auto* metricSpeed = window.findChild<QLabel*>("guideMetricSpeed");
    auto* metricMount = window.findChild<QLabel*>("guideMetricMount");
    auto* driftPlot = window.findChild<QWidget*>("driftTargetPlot");
    auto* lockState = window.findChild<QLabel*>("lockStateLabel");
    auto* lockAtSel = window.findChild<QPushButton*>("autoSelectLockButton");
    auto* unlockBtn = window.findChild<QPushButton*>("unlockButton");
    auto* preview = window.findChild<PreviewWidget*>();
    QVERIFY(toolGuiding && guidingDock && advToggle && metricScore && metricSpeed
        && metricMount && driftPlot && lockState && lockAtSel && unlockBtn && preview);

    toolGuiding->click();
    QVERIFY(!guidingDock->isHidden() && guidingDock->isFloating());
    // Advanced guiding starts collapsed and persists toggle state in QSettings.
    QVERIFY(!advToggle->isChecked());
    advToggle->click();
    QVERIFY(advToggle->isChecked());
    QVERIFY(QSettings().value("ui/sections/guidingAdvanced").toBool());
    advToggle->click();
    QVERIFY(!advToggle->isChecked());
    QVERIFY(!QSettings().value("ui/sections/guidingAdvanced").toBool());
    QCOMPARE(metricScore->text(), QString("—"));
    QCOMPARE(driftPlot->property("trailCount").toInt(), 0);

    // Start Preview, select the synthetic Moon disk, lock on it, and verify
    // live telemetry header and 2D bullseye drift plot populate.
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 4000);
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
    QTRY_VERIFY_WITH_TIMEOUT(lockAtSel->isEnabled(), 2000);
    lockAtSel->click();

    QTRY_VERIFY_WITH_TIMEOUT(lockState->text().contains("Locked")
        && metricScore->text() != "—"
        && driftPlot->property("trailCount").toInt() > 0, 6000);
    QCOMPARE(metricMount->text(), QString("Off"));
    QVERIFY(driftPlot->property("tolerancePx").toDouble() > 0.0);

    // Unlocking clears the bullseye plot trail and resets the telemetry header.
    unlockBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(driftPlot->property("trailCount").toInt() == 0
        && metricScore->text() == "—", 3000);

    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
}

// Feature-51 Phase 4 + Feature-52: Tools -> Camera toggle syncs with the
// floating Camera dock only when a camera is selected, View -> Reset layout
// restores the clean default, and loaded Recording files still require Preview
// before Start time-lapse can run.
void UiTest::cameraToolToggleResetLayoutAndRecordingPreviewFirst()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path(), std::make_shared<FakeZwoApi>());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    useSynthetic(window);

    auto* toolCamera = window.findChild<QToolButton*>("toolCameraButton");
    auto* toolGuiding = window.findChild<QToolButton*>("toolGuidingButton");
    auto* toolDisplay = window.findChild<QToolButton*>("toolDisplayButton");
    auto* histToggle = window.findChild<QToolButton*>("previewHistogramToggle");
    auto* cameraDock = window.findChild<QDockWidget*>("cameraDock");
    auto* detectionDock = window.findChild<QDockWidget*>("detectionDock");
    auto* displayDock = window.findChild<QDockWidget*>("displayDock");
    auto* guidingDock = window.findChild<QDockWidget*>("guidingDock");
    auto* timelapseDock = window.findChild<QDockWidget*>("timelapseDock");
    auto* histogramDock = window.findChild<QDockWidget*>("histogramDock");
    auto* resetLayout = window.findChild<QAction*>("resetLayoutAction");
    QVERIFY(toolCamera && toolGuiding && toolDisplay && histToggle && cameraDock
        && detectionDock && displayDock && guidingDock && timelapseDock && histogramDock && resetLayout);

    // Non-camera source hides Tools -> Camera.
    QVERIFY(toolCamera->isHidden());

    // Selecting a camera reveals Tools -> Camera and syncs with the floating Camera dock.
    chooseSource(window, "zwo");
    QVERIFY(!toolCamera->isHidden() && toolCamera->isEnabled());
    QVERIFY(cameraDock->isFloating() && cameraDock->isHidden());
    toolCamera->click();
    QVERIFY(!cameraDock->isHidden() && cameraDock->isFloating() && toolCamera->isChecked());
    cameraDock->hide();
    QVERIFY(!toolCamera->isChecked());

    // Open all floating tools + Histogram, then trigger View -> Reset window layout.
    toolCamera->click();
    toolDisplay->click();
    toolGuiding->click();
    histToggle->click();
    QVERIFY(!cameraDock->isHidden() && !displayDock->isHidden() && !guidingDock->isHidden() && !histogramDock->isHidden());
    resetLayout->trigger();
    QApplication::processEvents();
    QVERIFY(!detectionDock->isHidden());
    QVERIFY(timelapseDock->isHidden());
    QVERIFY(cameraDock->isFloating() && cameraDock->isHidden());
    QVERIFY(displayDock->isFloating() && displayDock->isHidden());
    QVERIFY(guidingDock->isFloating() && guidingDock->isHidden());
    QVERIFY(histogramDock->isHidden());
    QVERIFY(!toolCamera->isChecked() && !toolDisplay->isChecked() && !toolGuiding->isChecked());

    // Feature-52: even with a loaded Recording file, Time-lapse requires Preview first.
    const QString serPath = dir.path() + "/preview_first.ser";
    QFile file(serPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    Frame f;
    f.width = 64; f.height = 64; f.format = PixelFormat::Mono8; f.data.assign(64 * 64, 90);
    f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
    SerWriter writer(file);
    QString err;
    QVERIFY(writer.start(f, "TEST: preview-first recording", err));
    for (int i = 0; i < 24; ++i)
    {
        f.frameIndex = i;
        f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000} + std::chrono::milliseconds{i * 50};
        QVERIFY(writer.append(f, err));
    }
    QVERIFY(writer.finish(err));
    file.close();

    window.selectRecording(serPath);
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("24 frames, "), 4000);
    window.findChild<QToolButton*>("workspaceTimelapseButton")->click();
    auto* tlPrimary = window.findChild<QPushButton*>("toolbarTimelapseButton");
    auto* tlSidebar = window.findChild<QPushButton*>("timelapseStartButton");
    QVERIFY(tlPrimary && tlSidebar);
    QVERIFY(tlPrimary->isHidden());
    QVERIFY(!tlSidebar->isEnabled());

    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!tlPrimary->isHidden() && tlPrimary->isEnabled() && tlSidebar->isEnabled(), 4000);
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 4000);
    QVERIFY(tlPrimary->isHidden());
    QVERIFY(!tlSidebar->isEnabled());
}

// Feature-73: measure exactly the chosen box on a real crescent, including glare.
void UiTest::measureOnARealCrescentShowsTheEarthshineHistogram()
{
    const QString serPath = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/earthshine_crescent_glare.ser");
    if (!QFileInfo::exists(serPath)) QSKIP("test_data/earthshine_crescent_glare.ser is not present.");
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path());
    window.selectRecording(serPath);
    window.show();
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* panel = window.findChild<MeasurePanel*>();
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("captureModeLabel")->text().contains("PREVIEW"), 5000);
    auto* draw = panel->findChild<QToolButton*>("measureDraw");
    QTRY_VERIFY(draw->isEnabled());
    draw->click();
    emit window.findChild<PreviewWidget*>()->regionSelected(QRect(150, 200, 70, 150));
    auto* stats = panel->findChild<QLabel*>("measureStats");
    QTRY_VERIFY2_WITH_TIMEOUT(stats->isVisible() && stats->text().contains("10500 samples")
        && stats->text().contains("Median") && stats->text().contains("ADU"), qPrintable(stats->text()), 5000);
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("startButton")->isEnabled(), 5000);
    // Compare the same frozen source frame across display changes.
    QTRY_VERIFY(stats->isVisible());
    QTest::qWait(550);
    const auto original = stats->text();
    auto* mode = window.findChild<QComboBox*>("displayMode");
    mode->setCurrentIndex(mode->currentIndex() == 2 ? 0 : 2);
    window.findChild<PreviewWidget*>()->setZoom(2);
    QTest::qWait(600);
    QCOMPARE(stats->text(), original);
    QVERIFY(window.findChild<HistogramPlot*>("histogramPlot"));
    QDir().mkpath(SELENEWATCH_UI_QA_DIR);
    QVERIFY(panel->window()->grab().save(QString(SELENEWATCH_UI_QA_DIR) + "/measure-crescent.png"));
    useSynthetic(window);
    QVERIFY(!stats->isVisible());
}

void UiTest::recordingLocksTheLiveCamera()
{
    QTemporaryDir directory;
    auto api = std::make_shared<FakeZwoApi>();
    MainWindow window(nullptr, directory.path(), api);
    window.show();
    chooseSource(window, "zwo");
    auto* panel = window.findChild<CameraPanel*>();
    auto* record = window.findChild<QPushButton*>("recordButton");
    QVERIFY(panel && record);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(api->delivered >= 2, 3000);
    const auto gain = [&] { return panel->findChild<QDoubleSpinBox*>("cameraControl1"); };
    QVERIFY(gain() && gain()->isEnabled());
    const auto oldGain = panel->profile().current.controls.at(ZwoControl::Gain);
    gain()->setValue(gain()->value() + 12); // Debounced edit queued just before Record.
    record->click();
    QVERIFY(gain() && !gain()->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(record->text().startsWith("Stop"), 5000);
    QTest::qWait(300);
    QCOMPARE(panel->profile().current.controls.at(ZwoControl::Gain), oldGain);
    record->click();
    QTRY_VERIFY_WITH_TIMEOUT(gain() && gain()->isEnabled() && record->text() == "Record", 5000);
    window.findChild<QPushButton*>("stopButton")->click();
}

void UiTest::pendingPlaybackStartIsCancelledBySourceSelection()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("archive.ser");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    Frame frame;
    frame.width = 64;
    frame.height = 64;
    frame.data.assign(64 * 64, 40);
    frame.timestamp = std::chrono::system_clock::now();
    SerWriter writer(file);
    QString error;
    QVERIFY(writer.start(frame, "Test archive", error));
    QVERIFY(writer.append(frame, error));
    QVERIFY(writer.finish(error));
    file.close();

    MainWindow window(nullptr, dir.filePath("output"));
    useSynthetic(window);
    window.show();
    auto* start = window.findChild<QPushButton*>("startButton");
    auto* stop = window.findChild<QPushButton*>("stopButton");
    window.selectRecording(path);
    start->click(); // No event loop turn has delivered the prepared file yet.
    QVERIFY(!start->isEnabled());
    QCOMPARE(stop->text(), QString("Cancel start"));
    chooseSource(window, "synthetic");
    QTest::qWait(250);
    QVERIFY(start->isEnabled());
    QVERIFY(stop->isHidden());
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(!stop->isHidden(), 3000);
    stop->click();
}

// Feature-53: recording loop mode selector (Reset each lap, Continuous ping-pong,
// Continuous wrap) has help, follows loopCheckBox/running state, fits cleanly on
// a laptop screen, and keeps the detector & history running across laps.
void UiTest::recordingContinuousLoopControlsAndPlayback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString serPath = dir.path() + "/short_loop.ser";
    {
        QFile file(serPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        Frame f;
        f.width = 64; f.height = 64; f.format = PixelFormat::Mono8;
        f.data.assign(64 * 64, 100);
        f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
        SerWriter writer(file);
        QString err;
        QVERIFY(writer.start(f, "TEST: continuous loop recording", err));
        for (int i = 0; i < 12; ++i)
        {
            f.frameIndex = i;
            f.data.assign(64 * 64, static_cast<uint8_t>(100 + i));
            f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000} + std::chrono::milliseconds{i * 100};
            QVERIFY(writer.append(f, err));
        }
        QVERIFY(writer.finish(err));
    }

    MainWindow window(nullptr, dir.path());
    window.resize(1366, 700);
    window.selectRecording(serPath);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QLabel*>("fileLabel")->text().contains("12 frames, "), 4000);

    auto* loopCheck = window.findChild<QCheckBox*>("loopCheckBox");
    auto* loopSec = window.findChild<QDoubleSpinBox*>("loopSecondsSpinBox");
    auto* loopMode = window.findChild<QComboBox*>("loopModeComboBox");
    auto* speed = window.findChild<QComboBox*>("speedComboBox");
    auto* start = window.findChild<QPushButton*>("startButton");
    auto* stop = window.findChild<QPushButton*>("stopButton");
    auto* buffer = window.findChild<QLabel*>("bufferReadout");
    QVERIFY(loopCheck && loopSec && loopMode && speed && start && stop && buffer);

    QCOMPARE(loopMode->count(), 3);
    QCOMPARE(loopMode->currentIndex(), 0);
    QCOMPARE(loopMode->itemText(0), QString("Reset each lap"));
    QCOMPARE(loopMode->itemText(1), QString("Continuous (ping-pong)"));
    QCOMPARE(loopMode->itemText(2), QString("Continuous (wrap)"));
    QVERIFY(!loopMode->toolTip().isEmpty() && !loopMode->whatsThis().isEmpty());
    QVERIFY(!loopCheck->isChecked());
    QVERIFY(!loopSec->isEnabled());
    QVERIFY(!loopMode->isEnabled());

    loopCheck->setChecked(true);
    QVERIFY(loopSec->isEnabled());
    QVERIFY(loopMode->isEnabled());
    loopSec->setValue(1.0);
    loopMode->setCurrentIndex(1); // Continuous (ping-pong)
    speed->setCurrentIndex(1);    // Fast
    QApplication::processEvents();
    QVERIFY2(squeezedControls(window).isEmpty(), qPrintable(squeezedControls(window).join('\n')));

    // Start Preview: controls lock while running, and history grows beyond the 10-frame lap.
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(stop->isEnabled(), 4000);
    QVERIFY(!loopCheck->isEnabled() && !loopSec->isEnabled() && !loopMode->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        const QString text = buffer->text();
        const QRegularExpression re(R"((\d+) frames)");
        const auto m = re.match(text);
        return m.hasMatch() && m.captured(1).toInt() > 15;
    })(), 8000);
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 4000);
    QVERIFY(loopCheck->isEnabled() && loopSec->isEnabled() && loopMode->isEnabled());

    // Continuous (wrap) also keeps history growing past one lap.
    loopMode->setCurrentIndex(2);
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        const QRegularExpression re(R"((\d+) frames)");
        const auto m = re.match(buffer->text());
        return m.hasMatch() && m.captured(1).toInt() > 15;
    })(), 8000);
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 4000);
}

void UiTest::closingMainWindowClosesModelessDialogsAndFloatingDocks()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    int closeSignals = 0;
    QObject::connect(&window, &MainWindow::windowClosing, [&] { ++closeSignals; });
    window.show();

    // Open several modeless dialogs and float a dock widget.
    window.findChild<QAction*>("aboutAction")->trigger();
    window.findChild<QAction*>("acknowledgementsAction")->trigger();
    window.findChild<QAction*>("userManualAction")->trigger();
    window.findChild<QToolButton*>("previewMeasure")->click();
    auto* detDock = window.findChild<QDockWidget*>("detectionDock");
    QVERIFY(detDock);
    detDock->setFloating(true);
    detDock->show();
    QApplication::processEvents();

    auto* about = window.findChild<QDialog*>("aboutDialog");
    auto* ack = window.findChild<QDialog*>("acknowledgementsDialog");
    auto* manual = window.findChild<QDialog*>("manualDialog");
    auto* measure = window.findChild<QDialog*>("measureWindow");
    QVERIFY(about && about->isVisible());
    QVERIFY(ack && ack->isVisible());
    QVERIFY(manual && manual->isVisible());
    QVERIFY(measure && measure->isVisible());
    QVERIFY(detDock->isFloating() && detDock->isVisible());

    // Closing MainWindow must close every owned secondary window and emit windowClosing()
    // so this instance exits cleanly even when modeless dialogs or floating docks were open.
    QVERIFY(window.close());
    QApplication::processEvents();
    QCOMPARE(closeSignals, 1);
    QVERIFY(!about->isVisible());
    QVERIFY(!ack->isVisible());
    QVERIFY(!manual->isVisible());
    QVERIFY(!measure->isVisible());
    QVERIFY(!detDock->isVisible());
}

void UiTest::toolTipsWrapMultiLineAcrossAppAndPreview()
{
    // Pure word-wrapping helper wraps long plain text while preserving paragraphs and rich text.
    const QString longTip =
        "This is a deliberately long plain-text tooltip explaining how a control behaves across several sentences "
        "without any explicit newlines in the source string.";
    const QString wrapped = wrapToolTipText(longTip, 50);
    QVERIFY(wrapped.contains('\n'));
    for (const QString& line : wrapped.split('\n'))
        QVERIFY2(line.size() <= 50, qPrintable(line));
    QCOMPARE(wrapToolTipText("Short tip", 50), QString("Short tip"));
    QCOMPARE(wrapToolTipText("<b>Rich text tooltip</b>", 10), QString("<b>Rich text tooltip</b>"));
    QCOMPARE(wrapToolTipText("Line one\nLine two", 50), QString("Line one\nLine two"));

    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // Preview tooltip is multi-line and adapts to Testing tools and Lunar Atlas mode.
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    QVERIFY(preview);
    QVERIFY(preview->toolTip().contains('\n'));
    QVERIFY(!preview->toolTip().contains("test flash", Qt::CaseInsensitive));
    for (const QString& line : preview->toolTip().split('\n'))
        QVERIFY2(line.size() <= 72, qPrintable(line));

    window.setTestingTools(true);
    QVERIFY(preview->toolTip().contains('\n'));
    QVERIFY(preview->toolTip().contains("test flash", Qt::CaseInsensitive));

    window.findChild<QToolButton*>("workspaceAtlasButton")->click();
    QApplication::processEvents();
    QVERIFY(preview->toolTip().contains('\n'));
    QVERIFY(preview->toolTip().contains("lunar feature", Qt::CaseInsensitive));

    // Global tooltip filter wraps any long single-line widget tooltip on display without altering toolTip()/whatsThis().
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    QApplication::processEvents();
    auto* targetChoice = window.findChild<QComboBox*>("targetChoice");
    QVERIFY(targetChoice && targetChoice->toolTip().size() > 100 && !targetChoice->toolTip().contains('\n'));
    const QString origTip = targetChoice->toolTip();
    const QString origWhatsThis = targetChoice->whatsThis();
    QHelpEvent tipEvent(QEvent::ToolTip, targetChoice->rect().center(),
        targetChoice->mapToGlobal(targetChoice->rect().center()));
    QApplication::sendEvent(targetChoice, &tipEvent);
    QVERIFY(QToolTip::text().contains('\n'));
    for (const QString& line : QToolTip::text().split('\n'))
        QVERIFY2(line.size() <= 60, qPrintable(line));
    QCOMPARE(targetChoice->toolTip(), origTip);
    QCOMPARE(targetChoice->whatsThis(), origWhatsThis);
    QToolTip::hideText();
}

void UiTest::workspaceModesHaveDistinctVisualsAndHeaders()
{
    // Verify distinct non-red accents in Dark/System and strict zero-green/zero-blue red in NightRed.
    QSet<QRgb> darkAccents;
    QSet<QRgb> lightAccents;
    for (int i = 0; i < kWorkspaceModeCount; ++i)
    {
        const auto mode = static_cast<WorkspaceMode>(i);
        darkAccents.insert(workspaceVisuals(mode, UiTheme::Dark).accent.rgb());
        lightAccents.insert(workspaceVisuals(mode, UiTheme::System).accent.rgb());
        const WorkspaceVisuals red = workspaceVisuals(mode, UiTheme::NightRed);
        for (const QColor& c : {red.accent, red.activeBg, red.activeBorder, red.idleBg, red.bannerBg, red.titleText})
        {
            QVERIFY2(c.red() >= c.green() && c.red() >= c.blue(), qPrintable(c.name()));
            QVERIFY2(c.green() <= 0xb2 && c.blue() <= 0xb2, qPrintable(c.name()));
        }
        // Pure night-red dark surfaces keep green & blue strictly low/zero.
        QVERIFY(red.bannerBg.green() <= 10 && red.bannerBg.blue() <= 10);
        QVERIFY(red.idleBg.green() <= 10 && red.idleBg.blue() <= 10);
        QVERIFY(!workspaceModeIcon(mode, 18, true, UiTheme::Dark).isNull());
        QVERIFY(!workspaceModeIcon(mode, 18, false, UiTheme::NightRed).isNull());
    }
    QCOMPARE(darkAccents.size(), kWorkspaceModeCount);
    QCOMPARE(lightAccents.size(), kWorkspaceModeCount);

    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.resize(1160, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // A narrow window shows the marks of these tools without their names, a wide one both.
    const auto toolStyles = [&](Qt::ToolButtonStyle style) {
        return std::ranges::all_of(std::array{"toolPolarButton", "toolGoToButton", "toolOccultationButton"},
            [&](const char* name) { return window.findChild<QToolButton*>(name)->toolButtonStyle() == style; });
    };
    QTRY_VERIFY(toolStyles(Qt::ToolButtonIconOnly));
    window.resize(1850, 760); // Narrower, the badge gives its place to the buttons.
    QTRY_VERIFY(toolStyles(Qt::ToolButtonTextBesideIcon));

    auto* topBadge = window.findChild<ModeHeaderBadge*>("workspaceActiveBadge");
    auto* detHeader = window.findChild<ModeHeaderBadge*>("detectionModeHeader");
    auto* tlHeader = window.findChild<ModeHeaderBadge*>("timelapseModeHeader");
    auto* atlasHeader = window.findChild<ModeHeaderBadge*>("lunarAtlasModeHeader");
    auto* detDock = window.findChild<QDockWidget*>("detectionDock");
    QVERIFY(topBadge && detHeader && tlHeader && atlasHeader && detDock);
    QVERIFY(topBadge->isVisible());

    const std::pair<const char*, WorkspaceMode> checks[] = {
        {"workspaceFlashesButton", WorkspaceMode::Flashes},
        {"workspaceShadowsButton", WorkspaceMode::Shadows},
        {"workspaceSkyButton", WorkspaceMode::Sky},
        {"workspaceTimelapseButton", WorkspaceMode::TimeLapse},
        {"workspaceAtlasButton", WorkspaceMode::LunarAtlas},
    };
    for (const auto& [btnName, mode] : checks)
    {
        auto* btn = window.findChild<QToolButton*>(btnName);
        QVERIFY(btn);
        QVERIFY(!btn->icon().isNull());
        btn->click();
        QApplication::processEvents();
        QCOMPARE(topBadge->mode(), mode);
        if (mode == WorkspaceMode::Flashes || mode == WorkspaceMode::Shadows || mode == WorkspaceMode::Sky)
        {
            QCOMPARE(detHeader->mode(), mode);
            QCOMPARE(detDock->windowTitle(), workspaceVisuals(mode).dockTitle);
        }
        else if (mode == WorkspaceMode::TimeLapse)
        {
            QCOMPARE(tlHeader->mode(), WorkspaceMode::TimeLapse);
        }
        else if (mode == WorkspaceMode::LunarAtlas)
        {
            QCOMPARE(atlasHeader->mode(), WorkspaceMode::LunarAtlas);
        }
    }
}

void UiTest::histogramKeepsCompactDefaultAndPerModeResizedHeight()
{
    QTemporaryDir dir;
    auto settle = [] {
        QApplication::processEvents();
        QTest::qWait(25);
        QApplication::processEvents();
    };

    {
        MainWindow window(nullptr, dir.path());
        window.resize(1280, 760);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        settle();

        auto* histBtn = window.findChild<QToolButton*>("previewHistogramToggle");
        auto* histDock = window.findChild<QDockWidget*>("histogramDock");
        auto* detDock = window.findChild<QDockWidget*>("detectionDock");
        auto* tlDock = window.findChild<QDockWidget*>("timelapseDock");
        auto* flashesBtn = window.findChild<QToolButton*>("workspaceFlashesButton");
        auto* shadowsBtn = window.findChild<QToolButton*>("workspaceShadowsButton");
        auto* skyBtn = window.findChild<QToolButton*>("workspaceSkyButton");
        auto* tlBtn = window.findChild<QToolButton*>("workspaceTimelapseButton");
        auto* atlasBtn = window.findChild<QToolButton*>("workspaceAtlasButton");
        QVERIFY(histBtn && histDock && detDock && tlDock && flashesBtn && shadowsBtn && skyBtn && tlBtn && atlasBtn);

        // Turn on Histogram: must open at compact default height (~140 px), never shooting up.
        histBtn->click();
        settle();
        QVERIFY(histDock->isVisible());
        QVERIFY2(histDock->height() >= 110 && histDock->height() <= 175,
            qPrintable(QString("Default Flashes histogram height=%1").arg(histDock->height())));

        // Cycle through every mode (especially Flashes -> Time-lapse -> Lunar Atlas -> Sky -> Shadows -> Flashes):
        // histogram must NEVER expand upward on any transition.
        for (QToolButton* btn : {tlBtn, atlasBtn, skyBtn, shadowsBtn, flashesBtn, tlBtn, atlasBtn, flashesBtn})
        {
            btn->click();
            settle();
            QVERIFY(histDock->isVisible());
            QVERIFY2(histDock->height() >= 110 && histDock->height() <= 175,
                qPrintable(QString("Histogram expanded after %1: height=%2").arg(btn->objectName()).arg(histDock->height())));
        }

        // User resizes Histogram to 230 px in Flashes: Time-lapse & Lunar Atlas stay at default (~140 px),
        // and returning to Flashes restores 230 px.
        window.resizeDocks({detDock, histDock}, {420, 230}, Qt::Vertical);
        settle();
        const int flashesCustom = histDock->height();
        QVERIFY2(std::abs(flashesCustom - 230) <= 20, qPrintable(QString("flashesCustom=%1").arg(flashesCustom)));

        tlBtn->click();
        settle();
        QVERIFY2(histDock->height() >= 110 && histDock->height() <= 175,
            qPrintable(QString("Time-lapse should keep default height, got %1").arg(histDock->height())));

        // User resizes Histogram to 195 px in Time-lapse.
        window.resizeDocks({tlDock, histDock}, {455, 195}, Qt::Vertical);
        settle();
        const int tlCustom = histDock->height();
        QVERIFY2(std::abs(tlCustom - 195) <= 20, qPrintable(QString("tlCustom=%1").arg(tlCustom)));

        // Lunar Atlas stays at compact default.
        atlasBtn->click();
        settle();
        QVERIFY2(histDock->height() >= 110 && histDock->height() <= 175,
            qPrintable(QString("Lunar Atlas should keep default height, got %1").arg(histDock->height())));

        // Returning to Flashes restores Flashes' resized height; returning to Time-lapse restores Time-lapse's.
        flashesBtn->click();
        settle();
        QVERIFY2(std::abs(histDock->height() - flashesCustom) <= 15,
            qPrintable(QString("Flashes restored=%1 expected=%2").arg(histDock->height()).arg(flashesCustom)));

        tlBtn->click();
        settle();
        QVERIFY2(std::abs(histDock->height() - tlCustom) <= 15,
            qPrintable(QString("Time-lapse restored=%1 expected=%2").arg(histDock->height()).arg(tlCustom)));

        // Return to Flashes and close cleanly so per-mode heights persist.
        flashesBtn->click();
        settle();
        QVERIFY(window.close());
        QApplication::processEvents();
    }

    // Reopen MainWindow: saved per-mode histogram heights must persist across restarts,
    // and Reset window layout must restore the compact default.
    {
        MainWindow reopened(nullptr, dir.path());
        reopened.show();
        QVERIFY(QTest::qWaitForWindowExposed(&reopened));
        settle();

        auto* histDock = reopened.findChild<QDockWidget*>("histogramDock");
        auto* histBtn = reopened.findChild<QToolButton*>("previewHistogramToggle");
        auto* tlBtn = reopened.findChild<QToolButton*>("workspaceTimelapseButton");
        auto* resetLayout = reopened.findChild<QAction*>("resetLayoutAction");
        QVERIFY(histDock && histBtn && tlBtn && resetLayout);
        QVERIFY(histDock->isVisible());
        QVERIFY2(histDock->height() >= 205 && histDock->height() <= 255,
            qPrintable(QString("Reopened Flashes height=%1").arg(histDock->height())));

        tlBtn->click();
        settle();
        QVERIFY2(histDock->height() >= 175 && histDock->height() <= 215,
            qPrintable(QString("Reopened Time-lapse height=%1").arg(histDock->height())));

        resetLayout->trigger();
        settle();
        histBtn->click();
        settle();
        QVERIFY(histDock->isVisible());
        QVERIFY2(histDock->height() >= 110 && histDock->height() <= 175,
            qPrintable(QString("Post-reset histogram height=%1").arg(histDock->height())));
    }
}

void UiTest::excludedMaskAvailabilityNoiseLegendAndLockControls()
{
    QTemporaryDir dir;
    MainWindow window(nullptr, dir.path());
    window.resize(1366, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* panel = window.findChild<DetectionPanel*>();
    auto* overlayCombo = panel->findChild<QComboBox*>("detectionOverlay");
    auto* legendBar = panel->findChild<QWidget*>("detectionOverlayLegend");
    auto* ignoreAbove = panel->findChild<QDoubleSpinBox*>("detectionIgnoreAbove");
    auto* showMaskCheck = panel->findChild<QCheckBox*>("detectionShowExcludedMask");
    auto* preview = window.findChild<PreviewWidget*>("previewWidget");
    auto* drawLock = window.findChild<QToolButton*>("previewDrawLock");
    auto* clearLock = window.findChild<QToolButton*>("previewClearLock");
    auto* showLock = window.findChild<QCheckBox*>("previewShowLock");
    auto* drawRoi = window.findChild<QToolButton*>("previewDrawRoi");
    QVERIFY(panel && overlayCombo && legendBar && ignoreAbove && showMaskCheck
        && preview && drawLock && clearLock && showLock && drawRoi);

    auto hasExcludedMaskOption = [&] {
        return overlayCombo->findData(static_cast<int>(DetectionOverlay::Mask)) >= 0;
    };

    // Flashes default (Ignore brighter than = 30%): Excluded mask is available.
    QVERIFY(hasExcludedMaskOption());
    QVERIFY(showMaskCheck->isEnabled());

    // Turning Ignore brighter than Off (0%) removes Excluded mask and disables Show mask.
    overlayCombo->setCurrentIndex(overlayCombo->findData(static_cast<int>(DetectionOverlay::Mask)));
    QCOMPARE(panel->overlay(), DetectionOverlay::Mask);
    ignoreAbove->setValue(0);
    QVERIFY(!hasExcludedMaskOption());
    QCOMPARE(panel->overlay(), DetectionOverlay::None);
    QVERIFY(!showMaskCheck->isEnabled() && !showMaskCheck->isChecked());

    // Restoring Ignore brighter than > 0 brings Excluded mask back in Flashes,
    // and switching to Shadows or Sky removes it.
    ignoreAbove->setValue(30);
    QVERIFY(hasExcludedMaskOption());
    window.findChild<QToolButton*>("workspaceShadowsButton")->click();
    QApplication::processEvents();
    QVERIFY(!hasExcludedMaskOption());
    window.findChild<QToolButton*>("workspaceSkyButton")->click();
    QApplication::processEvents();
    QVERIFY(!hasExcludedMaskOption());
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    QApplication::processEvents();
    QVERIFY(hasExcludedMaskOption());

    // Excluded mask only shades brightness-ceiling pixels (>= 0.75), NOT stabilized border 0.5 pixels.
    overlayCombo->setCurrentIndex(overlayCombo->findData(static_cast<int>(DetectionOverlay::Mask)));
    {
        DetectionView view;
        view.summary.ready = true;
        view.summary.settings = panel->settings();
        auto map = std::make_shared<DetectionMap>(MemoryBudget{});
        map->width = 4; map->height = 1; map->kind = DetectionOverlay::Mask;
        map->values = {0.5f, 0.0f, 1.0f, 0.5f};
        view.map = map;
        panel->setView(view);
        const QImage img = panel->overlayImage();
        QVERIFY(!img.isNull());
        QCOMPARE(qAlpha(img.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(img.pixel(1, 0)), 0);
        QVERIFY(qAlpha(img.pixel(2, 0)) > 0);
        QCOMPARE(qAlpha(img.pixel(3, 0)), 0);
        QVERIFY(!legendBar->isVisible());
    }

    // Noise map uses the distinct deep-blue -> teal -> amber -> bright-yellow ramp (no red)
    // and displays the inline color-bar legend.
    overlayCombo->setCurrentIndex(overlayCombo->findData(static_cast<int>(DetectionOverlay::Noise)));
    {
        DetectionView view;
        view.summary.ready = true;
        view.summary.settings = panel->settings();
        auto map = std::make_shared<DetectionMap>(MemoryBudget{});
        map->width = 20; map->height = 1; map->kind = DetectionOverlay::Noise;
        map->values.resize(20);
        for (int i = 0; i < 20; ++i) map->values[static_cast<size_t>(i)] = static_cast<float>(i);
        view.map = map;
        panel->setView(view);
        QVERIFY(legendBar->isVisible());
        const QImage img = panel->overlayImage();
        QVERIFY(!img.isNull());
        const QColor low = img.pixelColor(0, 0);
        const QColor high = img.pixelColor(19, 0);
        QVERIFY2(low.blue() > low.red(), qPrintable(low.name()));
        // High end is bright yellow (high R and high G), never alarm red.
        QVERIFY2(high.red() > 220 && high.green() > 200 && high.blue() < 120, qPrintable(high.name()));
    }

    // Sigma map shows the legend bar; None hides it.
    overlayCombo->setCurrentIndex(overlayCombo->findData(static_cast<int>(DetectionOverlay::Sigma)));
    {
        DetectionView view;
        view.summary.ready = true;
        view.summary.settings = panel->settings();
        auto map = std::make_shared<DetectionMap>(MemoryBudget{});
        map->width = 4; map->height = 1; map->kind = DetectionOverlay::Sigma;
        map->values = {0.0f, 3.0f, 6.0f, 9.0f};
        view.map = map;
        panel->setView(view);
        QVERIFY(legendBar->isVisible());
    }
    overlayCombo->setCurrentIndex(0);
    QVERIFY(!legendBar->isVisible());

    // Show guiding / stabilization lock sits between Lock box and ROI on the preview bar,
    // toggles preview lock display, and Clear lock appears and clears an active guiding lock.
    auto* zoomBar = drawLock->parentWidget();
    QVERIFY(zoomBar && zoomBar->layout());
    const int idxLock = zoomBar->layout()->indexOf(drawLock);
    const int idxClear = zoomBar->layout()->indexOf(clearLock);
    const int idxShow = zoomBar->layout()->indexOf(showLock);
    const int idxRoi = zoomBar->layout()->indexOf(drawRoi);
    QVERIFY(idxLock >= 0 && idxClear > idxLock && idxShow > idxClear && idxRoi > idxShow);
    QVERIFY(showLock->isChecked());
    QVERIFY(!clearLock->isVisible());

    showLock->setChecked(false);
    QVERIFY(!preview->showGuidingLock());
    QCOMPARE(preview->stabilizedBorderShift(), QPointF(0.0, 0.0));
    QVERIFY(!preview->stabilizationLegend());
    showLock->setChecked(true);
    QVERIFY(preview->showGuidingLock());

    // Start synthetic Moon preview, lock a feature, verify Clear lock appears and clears it,
    // and ensure the lock checkbox is never clipped even when Anchor or Clear lock are visible.
    useSynthetic(window);
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!preview->imageRect().isEmpty(), 5000);
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center());
    window.findChild<QPushButton*>("autoSelectLockButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(clearLock->isVisible() && clearLock->isEnabled(), 5000);

    // Check tight laptop/125%-DPI logical width (1280x760) with Clear lock + Anchor both visible.
    window.resize(1280, 760);
    auto* wsTimelapse = window.findChild<QToolButton*>("workspaceTimelapseButton");
    QVERIFY(wsTimelapse);
    wsTimelapse->click();
    QApplication::processEvents();
    QTest::qWait(50);
    auto* drawAnchor = window.findChild<QToolButton*>("previewDrawAnchor");
    QVERIFY(drawAnchor && drawAnchor->isVisible());
    QVERIFY2(showLock->width() >= showLock->sizeHint().width(),
        qPrintable(QString("showLock clipped in Time-lapse: width=%1 sizeHint=%2")
            .arg(showLock->width()).arg(showLock->sizeHint().width())));
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    QApplication::processEvents();
    QTest::qWait(50);
    QVERIFY2(showLock->width() >= showLock->sizeHint().width(),
        qPrintable(QString("showLock clipped in Flashes: width=%1 sizeHint=%2")
            .arg(showLock->width()).arg(showLock->sizeHint().width())));

    clearLock->click();
    QApplication::processEvents();
    QVERIFY(!clearLock->isVisible());
    window.findChild<QPushButton*>("stopButton")->click();
}

void UiTest::resharpenWaveletsAsinhAndDualRegionControls()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString sessionDir = tmp.filePath("saturn_session");
    const QString stacksDir = QDir(sessionDir).filePath("stacks");
    QVERIFY(QDir().mkpath(stacksDir));

    // Create 2 synthetic RGB Saturn + faint moon FITS stacks.
    const int w = 160, h = 120;
    const size_t n = static_cast<size_t>(w) * h;
    for (int k = 0; k < 2; ++k)
    {
        FitsImage img;
        img.width = w;
        img.height = h;
        img.channels = 3;
        img.meta.targetPreset = "planet";
        img.meta.qualityScore = 0.05 + 0.002 * k;
        img.pixels.assign(3 * n, 0.0005f);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const double dx = x - w * 0.5;
                const double dy = y - h * 0.5;
                const size_t idx = static_cast<size_t>(y) * w + x;
                const double r = std::hypot(dx / 16.0, dy / 14.0);
                if (r < 1.0)
                {
                    const float g = static_cast<float>(0.85 * std::sqrt(1.0 - r * r));
                    img.pixels[idx] = g * 0.95f;
                    img.pixels[n + idx] = g * 0.78f;
                    img.pixels[2 * n + idx] = g * 0.45f;
                }
                else // The light that a planet spreads around it.
                {
                    const float glow = static_cast<float>(0.02 / (r * r * r));
                    for (size_t c = 0; c < 3; ++c) img.pixels[c * n + idx] += glow;
                }
                const double dm = std::hypot(x - 24.0, y - 60.0);
                if (dm < 4.0)
                {
                    const float m = static_cast<float>(0.008 * std::exp(-0.5 * dm * dm / 1.5));
                    img.pixels[idx] += m; img.pixels[n + idx] += m; img.pixels[2 * n + idx] += m;
                }
            }
        }
        QString err;
        QVERIFY2(writeFitsFloat(QDir(stacksDir).filePath(QString("000%1_test.fits").arg(k + 1)), img, err), qPrintable(err));
    }

    ResharpenDialog dlg(tmp.path(), sessionDir);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));

    auto* wfMoon = dlg.findChild<QToolButton*>("resharpenWorkflowMoon");
    auto* wfPlanet = dlg.findChild<QToolButton*>("resharpenWorkflowPlanet");
    auto* wfFixed = dlg.findChild<QToolButton*>("resharpenWorkflowFixed");
    auto* wfHint = dlg.findChild<QLabel*>("resharpenWorkflowHint");
    auto* brightCombo = dlg.findChild<QComboBox*>("resharpenBrightnessLevel");
    auto* realignMode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* beforeView = dlg.findChild<PreviewWidget*>("resharpenBefore");
    auto* manualStatus = dlg.findChild<QLabel*>("resharpenManualMaskStatus");
    auto* methodCombo = dlg.findChild<QComboBox*>("resharpenSharpMethod");
    auto* wavBox = dlg.findChild<QWidget*>("resharpenWaveletsBox");
    auto* usmBox = dlg.findChild<QWidget*>("resharpenUsmBox");
    auto* wavPreset = dlg.findChild<QComboBox*>("resharpenWaveletPreset");
    auto* wavL2 = dlg.findChild<QDoubleSpinBox*>("resharpenWaveletL2");
    auto* sharpRegOnly = dlg.findChild<QCheckBox*>("resharpenSharpenRegionOnly");
    auto* stretchCurve = dlg.findChild<QComboBox*>("resharpenStretchCurve");
    auto* asinhSpin = dlg.findChild<QDoubleSpinBox*>("resharpenAsinh");
    auto* regionMode = dlg.findChild<QComboBox*>("resharpenRegionMaskMode");
    auto* regionBox = dlg.findChild<QWidget*>("resharpenRegionControlsBox");
    auto* drawRegion = dlg.findChild<QToolButton*>("resharpenDrawRegion");
    auto* outerAsinh = dlg.findChild<QDoubleSpinBox*>("resharpenOuterAsinh");
    auto* showMask = dlg.findChild<QCheckBox*>("resharpenShowMaskOverlay");
    auto* afterView = dlg.findChild<PreviewWidget*>("resharpenAfter");
    auto* applyBtn = dlg.findChild<QPushButton*>("resharpenApply");
    auto* statusLbl = dlg.findChild<QLabel*>("resharpenStatus");
    QVERIFY(wfMoon && wfPlanet && wfFixed && wfHint && brightCombo && realignMode && beforeView && manualStatus
        && methodCombo && wavBox && usmBox && wavPreset && wavL2 && sharpRegOnly
        && stretchCurve && asinhSpin && regionMode && regionBox && drawRegion
        && outerAsinh && showMask && afterView && applyBtn && statusLbl);

    // Auto-detected Planet workflow from FITS OBJECT="planet": Planet button checked,
    // PlanetTarget brightness levelling selected, dual-region section expanded, Moon-only
    // multi-point alignment hidden, USM visible, Wavelets/region controls hidden until enabled.
    QVERIFY(wfPlanet->isChecked() && !wfMoon->isChecked() && !wfFixed->isChecked());
    QVERIFY(wfHint->text().contains("Auto-detected: Planet"));
    QCOMPARE(brightCombo->currentData().toInt(), static_cast<int>(BrightnessLevellingMode::PlanetTarget));
    QCOMPARE(realignMode->findData(static_cast<int>(StackRealignMode::Tiles)), -1);
    QVERIFY(regionMode->isVisibleTo(&dlg));
    QVERIFY(usmBox->isVisible() && !wavBox->isVisible() && !regionBox->isVisible() && !sharpRegOnly->isVisible());

    // Switch to Wavelets and load "Saturn / planet smooth" starter preset.
    methodCombo->setCurrentIndex(methodCombo->findData(static_cast<int>(SharpeningMethod::Wavelets)));
    QApplication::processEvents();
    QVERIFY(wavBox->isVisible() && !usmBox->isVisible());
    wavPreset->setCurrentIndex(1); // Saturn / planet smooth
    QVERIFY(wavL2->value() > 1.0);

    // Switch to Wavelets + USM -> both visible.
    methodCombo->setCurrentIndex(methodCombo->findData(static_cast<int>(SharpeningMethod::WaveletsAndUsm)));
    QApplication::processEvents();
    QVERIFY(wavBox->isVisible() && usmBox->isVisible());

    // Switch stretch curve to Asinh and enable Auto bright target dual-region stretch.
    stretchCurve->setCurrentIndex(stretchCurve->findData(static_cast<int>(StretchCurve::Asinh)));
    asinhSpin->setValue(15.0);
    regionMode->setCurrentIndex(regionMode->findData(static_cast<int>(RegionMaskMode::AutoBrightTarget)));
    QApplication::processEvents();
    QVERIFY(regionBox->isVisible() && sharpRegOnly->isVisible());
    sharpRegOnly->setChecked(true);
    outerAsinh->setValue(200.0);
    showMask->setChecked(true);
    QApplication::processEvents();

    // Feature-141: the glow control belongs to planets, is on for them, and changes the picture.
    auto* removeGlow = dlg.findChild<QCheckBox*>("resharpenRemovePlanetGlow");
    QVERIFY(removeGlow && removeGlow->isVisible() && removeGlow->isChecked());
    const QImage withoutGlow = afterView->image();
    removeGlow->setChecked(false);
    QTRY_VERIFY(afterView->image() != withoutGlow);
    wfMoon->click();
    QApplication::processEvents();
    QVERIFY(!removeGlow->isVisible());
    wfPlanet->click();
    QApplication::processEvents();
    QVERIFY(removeGlow->isVisible() && removeGlow->isChecked());

    // Draw a Planet FeatureBox for Re-align: legend label must say "Planet feature box"
    // (not "Lunar anchor"), and manual region drag must lock to the re-aligned After pane.
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::FeatureBox)));
    QApplication::processEvents();
    auto* drawFeatBtn = dlg.findChild<QToolButton*>("resharpenDrawFeatureBox");
    QVERIFY(drawFeatBtn);
    drawFeatBtn->setChecked(true);
    emit beforeView->regionSelected(QRect(48, 36, 64, 48));
    QApplication::processEvents();
    QCOMPARE(beforeView->anchorBoxLabel(), QString("Planet feature box"));
    QCOMPARE(afterView->anchorBoxLabel(), QString("Planet feature box"));

    regionMode->setCurrentIndex(regionMode->findData(static_cast<int>(RegionMaskMode::ManualEllipse)));
    QApplication::processEvents();
    QVERIFY(drawRegion->isEnabled());
    QVERIFY(manualStatus->text().contains("After (re-aligned)"));
    drawRegion->setChecked(true);
    const QRect beforeRect = beforeView->imageRect();
    QVERIFY(!beforeRect.isEmpty());
    QTest::mousePress(beforeView, Qt::LeftButton, Qt::NoModifier, beforeRect.center() - QPoint(15, 15));
    QTest::mouseMove(beforeView, beforeRect.center() + QPoint(15, 15));
    QTest::mouseRelease(beforeView, Qt::LeftButton, Qt::NoModifier, beforeRect.center() + QPoint(15, 15));
    QApplication::processEvents();
    QVERIFY(drawRegion->isChecked()); // Before pane stayed in Pan mode while Re-align is active!

    // Dragging on the re-aligned After pane records the manual ellipse cleanly.
    const QRect imgRect = afterView->imageRect();
    QVERIFY(!imgRect.isEmpty());
    const QPoint p0(imgRect.center().x() - imgRect.width() / 5, imgRect.center().y() - imgRect.height() / 5);
    const QPoint p1(imgRect.center().x() + imgRect.width() / 5, imgRect.center().y() + imgRect.height() / 5);
    QTest::mousePress(afterView, Qt::LeftButton, Qt::NoModifier, p0);
    QTest::mouseMove(afterView, p1);
    QTest::mouseRelease(afterView, Qt::LeftButton, Qt::NoModifier, p1);
    QApplication::processEvents();
    QVERIFY(!drawRegion->isChecked());
    QVERIFY(manualStatus->text().startsWith("Ellipse:"));

    // Switching to Moon updates the feature-box legend to "Lunar feature box" and offers multi-point alignment.
    wfMoon->click();
    QApplication::processEvents();
    QCOMPARE(beforeView->anchorBoxLabel(), QString("Lunar feature box"));
    QVERIFY(realignMode->findData(static_cast<int>(StackRealignMode::Tiles)) >= 0);
    QCOMPARE(brightCombo->currentData().toInt(), static_cast<int>(BrightnessLevellingMode::Global));

    // Switch back to Planet, turn Re-align off, and re-generate end-to-end.
    wfPlanet->click();
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Off)));
    QApplication::processEvents();

    // Process time-lapse end-to-end with wavelets + asinh + dual-region manual ellipse.
    dlg.findChild<QCheckBox*>("resharpenWriteMp4")->setChecked(true);
    applyBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(statusLbl->text().startsWith("Done:"), 20000);
}

namespace {
constexpr int probeWidth = 128;
constexpr int probeHeight = 96;
constexpr int probeChannels = 3;

void writeProbeSessions(const QString& sessionA, const QString& sessionB = {})
{
    constexpr int w = probeWidth;
    constexpr int h = probeHeight;
    constexpr int ch = probeChannels;

    auto makeStack = [&](double quality, bool clearScene, int shiftX) {
        FitsImage img;
        img.width = w;
        img.height = h;
        img.channels = ch;
        img.meta.qualityScore = quality;
        img.meta.targetPreset = "moon";
        img.pixels.assign(static_cast<size_t>(w) * h * ch, clearScene ? 0.05f : 0.20f);
        const size_t plane = static_cast<size_t>(w) * h;
        if (clearScene)
        {
            for (int y = 20; y < 76; ++y)
            {
                for (int x = 24; x < 104; ++x)
                {
                    const int sx = std::clamp(x + shiftX, 0, w - 1);
                    // Shift the textured disc by writing the source pixel at sx.
                    const double r = std::hypot(x - 64.0, y - 48.0);
                    const float v = (r < 28.0) ? static_cast<float>(0.85 - 0.015 * r
                        + 0.06 * std::sin(x * 0.52 + y * 0.19) + 0.05 * std::cos(y * 0.53 - x * 0.37)) : 0.12f;
                    const size_t idx = static_cast<size_t>(y) * w + static_cast<size_t>(sx);
                    img.pixels[idx] = v;
                    img.pixels[plane + idx] = v * 0.95f;
                    img.pixels[2 * plane + idx] = v * 0.90f;
                }
            }
        }
        return img;
    };

    // Session A: 3 stacks + matching sharpened/ directory.
    //  - stack 0: cloudy (quality 9.0, flat contrast)
    //  - stack 1: clear (quality 5.0)
    //  - stack 2: clearest sharp reference (quality 8.0, high contrast)
    QVERIFY(QDir().mkpath(QDir(sessionA).filePath("stacks")));
    QVERIFY(QDir().mkpath(QDir(sessionA).filePath("sharpened")));
    const std::array<double, 3> qualsA{9.0, 5.0, 8.0};
    const std::array<bool, 3> clearA{false, true, true};
    const std::array<int, 3> shiftA{0, 4, 0};
    for (int i = 0; i < 3; ++i)
    {
        const FitsImage raw = makeStack(qualsA[static_cast<size_t>(i)], clearA[static_cast<size_t>(i)],
            shiftA[static_cast<size_t>(i)]);
        const QString name = QString("000%1_stack.fits").arg(i + 1);
        QString err;
        QVERIFY2(writeFitsFloat(QDir(sessionA).filePath("stacks/" + name), raw, err), qPrintable(err));
        QVERIFY2(writeFitsFloat(QDir(sessionA).filePath("sharpened/" + name), raw, err), qPrintable(err));
    }

    // Session B: 2 clear stacks, index 0 is highest quality.
    if (sessionB.isEmpty()) return;
    QVERIFY(QDir().mkpath(QDir(sessionB).filePath("stacks")));
    for (int i = 0; i < 2; ++i)
    {
        const FitsImage raw = makeStack(i == 0 ? 10.0 : 3.0, true, 0);
        const QString name = QString("000%1_b.fits").arg(i + 1);
        QString err;
        QVERIFY2(writeFitsFloat(QDir(sessionB).filePath("stacks/" + name), raw, err), qPrintable(err));
    }
}
} // namespace

void UiTest::resharpenAutoReferenceAtApply_data()
{
    QTest::addColumn<bool>("waitForProbe");
    QTest::addColumn<bool>("manual");
    QTest::newRow("immediate") << false << false;
    QTest::newRow("after scan") << true << false;
    QTest::newRow("manual reference") << false << true;
}

void UiTest::resharpenAutoReferenceAtApply()
{
    QFETCH(bool, waitForProbe);
    QFETCH(bool, manual);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir session(tmp.filePath("session"));
    writeProbeSessions(session.path());
    ResharpenDialog dlg(tmp.path(), session.path());
    auto* mode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* save = dlg.findChild<QCheckBox*>("resharpenSaveAlignedStacks");
    auto* apply = dlg.findChild<QPushButton*>("resharpenApply");
    auto* status = dlg.findChild<QLabel*>("resharpenStatus");
    QVERIFY(mode && save && apply && status);
    mode->setCurrentIndex(mode->findData(static_cast<int>(StackRealignMode::Tiles)));
    save->setChecked(true);
    if (manual)
    {
        auto* combo = dlg.findChild<QComboBox*>("resharpenStackCombo");
        auto* setRef = dlg.findChild<QToolButton*>("resharpenSetRealignRef");
        QVERIFY(combo && setRef);
        combo->setCurrentIndex(1);
        QVERIFY(setRef->isEnabled());
        setRef->click();
    }
    if (waitForProbe)
        QTRY_VERIFY_WITH_TIMEOUT(!dlg.isReferenceProbeRunning(), 5000);
    else
        QVERIFY(dlg.isReferenceProbeRunning()); // No events delivered since opening.
    auto* openReport = dlg.findChild<QPushButton*>("resharpenOpenReport");
    QVERIFY(openReport && !openReport->isEnabled()); // nothing processed yet
    apply->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Done:"), 15000);
    const auto runs = session.entryList({"realigned_*"}, QDir::Dirs);
    QCOMPARE(runs.size(), 1);
    // Feature-99: a Moon time-lapse gets a report, also without a date.
    QVERIFY(QFileInfo::exists(session.filePath(runs.first() + "/report.html")));
    QVERIFY(openReport->isEnabled());
    QVERIFY(!status->text().contains("report could not be written"));
    FitsImage aligned;
    QString error;
    // Stack 2 is four pixels to the right of stack 3. A cloudy reference gives no correction.
    const QString file = manual ? "0003_stack.fits" : "0002_stack.fits";
    QVERIFY2(readFitsFloat(session.filePath(runs.first() + "/stacks/" + file), aligned, error), qPrintable(error));
    const double expected = manual ? 4.0 : -4.0;
    QVERIFY2(std::abs(aligned.meta.shiftX - expected) < 0.2, qPrintable(QString::number(aligned.meta.shiftX)));
}

void UiTest::resharpenCancelWhileChoosingReference()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir session(tmp.filePath("session"));
    writeProbeSessions(session.path());
    ResharpenDialog dlg(tmp.path(), session.path());
    auto* mode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* apply = dlg.findChild<QPushButton*>("resharpenApply");
    auto* cancel = dlg.findChild<QPushButton*>("resharpenCancel");
    QVERIFY(mode && apply && cancel);
    mode->setCurrentIndex(mode->findData(static_cast<int>(StackRealignMode::Tiles)));
    apply->click();
    QVERIFY(dlg.isReferenceProbeRunning());
    QVERIFY(!apply->isEnabled() && cancel->isEnabled());
    cancel->click();
    QTRY_VERIFY_WITH_TIMEOUT(!dlg.isReferenceProbeRunning(), 5000);
    QVERIFY(apply->isEnabled() && !cancel->isEnabled());
    QVERIFY(session.entryList({"realigned_*"}, QDir::Dirs).isEmpty());
}

// Feature-96: points added and removed by clicking on the reference, several
// zones, undo, and the question before a new reference.
void UiTest::resharpenAlignmentPointsAndZones()
{
    QTemporaryDir tmp;
    const QString sessionDir = tmp.filePath("session");
    QVERIFY(QDir().mkpath(sessionDir + "/stacks"));
    constexpr int w = 320, h = 240;
    for (int i = 0; i < 3; ++i)
    {
        FitsImage img;
        img.width = w;
        img.height = h;
        img.channels = 1;
        img.meta.qualityScore = 9.0 - i;
        img.meta.targetPreset = "moon";
        img.pixels.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const double u = x + 1.3 * i, v = y - 0.8 * i;
                img.pixels[static_cast<size_t>(y) * w + x] = static_cast<float>(0.45 + 0.12 * std::sin(u * 0.41 + v * 0.13)
                    + 0.11 * std::sin(v * 0.37 - u * 0.09) + 0.1 * std::sin(u * 0.19 + v * 0.23));
            }
        QString error;
        QVERIFY2(writeFitsFloat(QString("%1/stacks/000%2_stack.fits").arg(sessionDir).arg(i + 1), img, error), qPrintable(error));
    }
    ResharpenDialog dlg(tmp.path(), sessionDir);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    auto* mode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* stackCombo = dlg.findChild<QComboBox*>("resharpenStackCombo");
    auto* before = dlg.findChild<PreviewWidget*>("resharpenBefore");
    auto* count = dlg.findChild<QSpinBox*>("resharpenAutoPointCount");
    const auto tool = [&](const char* name) { return dlg.findChild<QToolButton*>(name); };
    auto* edit = tool("resharpenEditPoints");
    auto* undo = tool("resharpenUndoPoints");
    auto* clear = tool("resharpenClearPoints");
    auto* automatic = tool("resharpenAutomaticPoints");
    auto* drawZone = tool("resharpenDrawExclusion");
    auto* clearZones = tool("resharpenClearExclusion");
    QVERIFY(mode && stackCombo && before && count && edit && undo && clear && automatic && drawZone && clearZones);
    mode->setCurrentIndex(mode->findData(static_cast<int>(StackRealignMode::Tiles)));
    QTRY_VERIFY(!before->controlPoints().empty());
    const size_t all = before->controlPoints().size();
    count->setValue(20);
    QVERIFY(before->controlPoints().size() <= 20 && before->controlPoints().size() >= 8);
    count->setValue(0);
    QCOMPARE(before->controlPoints().size(), all);
    QVERIFY(!undo->isEnabled() && !automatic->isEnabled());

    // Editing starts on the reference, whichever stack was shown.
    stackCombo->setCurrentIndex(2);
    QVERIFY(edit->isEnabled());
    edit->click();
    QVERIFY(edit->isChecked());
    QCOMPARE(stackCombo->currentIndex(), 0);
    const QPoint first = before->controlPoints().front().center();
    emit before->pointClicked(first, 5); // on a point: removes it
    QCOMPARE(before->controlPoints().size(), all - 1);
    QVERIFY(undo->isEnabled() && automatic->isEnabled() && !count->isEnabled());
    clear->click();
    QVERIFY(before->controlPoints().empty());
    for (const QPoint p : {QPoint(60, 60), QPoint(250, 70), QPoint(150, 180), QPoint(200, 120)}) emit before->pointClicked(p, 5);
    QCOMPARE(before->controlPoints().size(), size_t(4));
    undo->click();
    QCOMPARE(before->controlPoints().size(), size_t(3));

    // A zone over a placed point leaves it on the picture, marked with the reason.
    drawZone->click();
    QVERIFY(!edit->isChecked());
    emit before->regionSelected(QRect(230, 50, 40, 40));
    drawZone->click();
    emit before->regionSelected(QRect(10, 200, 30, 30));
    QCOMPARE(before->exclusionZones().size(), size_t(2));
    QVERIFY(!before->controlPointNotes().at(1).used && before->controlPointNotes().at(1).text.contains("zone"));
    QVERIFY(before->controlPointNotes().at(0).used);
    // With the mouse: a click on a zone removes it while the tool is on.
    const auto onWidget = [&](QPoint p) {
        const QRectF shown = before->imageRect();
        return QPoint(static_cast<int>(shown.x() + (p.x() + 0.5) * shown.width() / w), static_cast<int>(shown.y() + (p.y() + 0.5) * shown.height() / h));
    };
    drawZone->click();
    QTest::mouseClick(before, Qt::LeftButton, Qt::NoModifier, onWidget(QPoint(25, 215)));
    QCOMPARE(before->exclusionZones(), std::vector<QRect>{QRect(230, 50, 40, 40)});
    drawZone->click();
    edit->click();
    QTest::mouseClick(before, Qt::LeftButton, Qt::NoModifier, onWidget(QPoint(100, 120)));
    QCOMPARE(before->controlPoints().size(), size_t(4));
    QVERIFY((before->controlPoints().back().center() - QPoint(100, 120)).manhattanLength() <= 4);
    QTest::mouseClick(before, Qt::LeftButton, Qt::NoModifier, onWidget(QPoint(100, 120)));
    QCOMPARE(before->controlPoints().size(), size_t(3));

    // Feature-120: points and zones off the picture, and the picture itself stays as it is.
    auto* showPoints = dlg.findChild<QCheckBox*>("resharpenShowPoints");
    auto* after = dlg.findChild<PreviewWidget*>("resharpenAfter");
    QVERIFY(showPoints && after && showPoints->isVisible() && showPoints->isChecked() && edit->isChecked());
    QTest::qWait(600); // the preview of the last edit
    const QImage beforePicture = before->image(), afterPicture = after->image();
    showPoints->click();
    QVERIFY(before->controlPoints().empty() && after->controlPoints().empty());
    QVERIFY(before->exclusionZones().empty() && after->exclusionZones().empty());
    QVERIFY(!edit->isChecked()); // nobody edits what is not shown
    QCOMPARE(before->image(), beforePicture);
    QCOMPARE(after->image(), afterPicture);
    // They stay off on another stack, and the alignment uses them all the same.
    auto* realignStatus = dlg.findChild<QLabel*>("resharpenRealignStatus");
    QVERIFY(realignStatus);
    stackCombo->setCurrentIndex(1);
    QTRY_VERIFY2(realignStatus->text().contains("of 3 points"), qPrintable(realignStatus->text()));
    QVERIFY(before->controlPoints().empty() && after->controlPoints().empty() && after->exclusionZones().empty());
    // A tool that is used on the picture brings them back.
    edit->click();
    QVERIFY(showPoints->isChecked() && edit->isChecked());
    QCOMPARE(before->controlPoints().size(), size_t(3));
    QCOMPARE(before->exclusionZones().size(), size_t(1));
    showPoints->click();
    drawZone->click();
    QVERIFY(showPoints->isChecked() && drawZone->isChecked());
    drawZone->click();
    edit->click();
    clearZones->click();
    QVERIFY(before->exclusionZones().empty() && before->controlPointNotes().at(1).used);

    // Another stack shows where its points were found.
    stackCombo->setCurrentIndex(1);
    QTRY_COMPARE(before->controlPoints().size(), size_t(3));
    QVERIFY(!edit->isChecked());

    // A new reference would leave the points on other ground: asked first.
    auto* setReference = tool("resharpenSetRealignRef");
    QVERIFY(setReference);
    answerMessageBox("resharpenReferencePrompt", false);
    setReference->click();
    QVERIFY(automatic->isEnabled());
    answerMessageBox("resharpenReferencePrompt", true);
    setReference->click();
    QVERIFY(!automatic->isEnabled());

}

// Feature-87 quality graph and absolute threshold; Feature-91 alignment point
// spacing/size with their preview overlay, exclusion zone, and After histogram.
void UiTest::resharpenQualityGraphAlignmentPointsAndHistogram()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString sessionDir = tmp.filePath("session");
    QVERIFY(QDir().mkpath(QDir(sessionDir).filePath("stacks")));
    constexpr int w = 128, h = 96;
    auto detailStack = [&](double quality, double blurMix) {
        FitsImage img;
        img.width = w;
        img.height = h;
        img.channels = 1;
        img.meta.qualityScore = quality;
        img.meta.targetPreset = "moon";
        img.pixels.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const double r = std::hypot(x - w * 0.5, y - h * 0.5);
                double v = 0.03;
                if (r < 40.0)
                {
                    const double sharp = 0.48 + 0.16 * std::sin(x * 0.95 + y * 0.3) * std::sin(y * 0.85)
                        + 0.09 * std::sin((x - y) * 1.2);
                    const double smooth = 0.48 + 0.04 * std::sin(x * 0.2) * std::sin(y * 0.2);
                    v = blurMix * smooth + (1.0 - blurMix) * sharp;
                }
                img.pixels[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(v, 0.01, 0.95));
            }
        }
        return img;
    };
    const std::array<std::pair<double, double>, 3> stacks{{{9.0, 0.0}, {6.0, 0.5}, {4.0, 0.85}}};
    for (size_t i = 0; i < stacks.size(); ++i)
    {
        QString error;
        QVERIFY2(writeFitsFloat(QDir(sessionDir).filePath(QString("stacks/000%1_stack.fits").arg(i + 1)),
            detailStack(stacks[i].first, stacks[i].second), error), qPrintable(error));
    }

    ResharpenDialog dlg(tmp.path(), sessionDir);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    auto* qMode = dlg.findChild<QComboBox*>("resharpenQualityMode");
    auto* qAbs = dlg.findChild<QDoubleSpinBox*>("resharpenMinQualityAbsolute");
    auto* qPct = dlg.findChild<QDoubleSpinBox*>("resharpenMinQuality");
    auto* qKeep = dlg.findChild<QDoubleSpinBox*>("resharpenKeepBestPct");
    auto* qSummary = dlg.findChild<QLabel*>("resharpenQualitySummary");
    auto* plot = dlg.findChild<StackQualityPlot*>("resharpenQualityPlot");
    auto* stackCombo = dlg.findChild<QComboBox*>("resharpenStackCombo");
    QVERIFY(qMode && qAbs && qPct && qKeep && qSummary && plot && stackCombo);
    QCOMPARE(stackCombo->count(), 3);
    QVERIFY(!plot->thresholdVisible());

    // Absolute minimum filter: the threshold line appears and dragging it
    // changes the threshold and the excluded count.
    const int absoluteIdx = qMode->findData(static_cast<int>(QualityFilterMode::AbsoluteMinimum));
    QVERIFY(absoluteIdx >= 0);
    qMode->setCurrentIndex(absoluteIdx);
    QCoreApplication::processEvents();
    QVERIFY(plot->thresholdVisible());
    QVERIFY(qAbs->isVisible() && !qPct->isVisible() && !qKeep->isVisible());
    QCOMPARE(qAbs->value(), 0.0);
    const QRectF area = plot->plotArea();
    const QPoint dragFrom(int(area.center().x()), int(area.bottom()) - 2);
    const QPoint dragTo(int(area.center().x()), int(area.top()) + int(area.height() * 0.15));
    QTest::mousePress(plot, Qt::LeftButton, Qt::NoModifier, dragFrom);
    QTest::mouseMove(plot, dragTo);
    QTest::mouseRelease(plot, Qt::LeftButton, Qt::NoModifier, dragTo);
    QCoreApplication::processEvents();
    QVERIFY2(qAbs->value() > 8.0, qPrintable(QString::number(qAbs->value())));
    QVERIFY(std::abs(plot->threshold() - qAbs->value()) < 0.01);
    QVERIFY2(qSummary->text().contains("Keeps 1 of 3 stacks") && qSummary->text().contains("drops 2"),
        qPrintable(qSummary->text()));
    qAbs->setValue(5.5);
    QCoreApplication::processEvents();
    QVERIFY2(qSummary->text().contains("Keeps 2 of 3 stacks") && qSummary->text().contains("drops 1"),
        qPrintable(qSummary->text()));
    qAbs->setValue(10.0); // Drops every stack; the sharpest stays kept.
    QCoreApplication::processEvents();
    QVERIFY2(qSummary->text().contains("Keeps 1 of 3 stacks"), qPrintable(qSummary->text()));
    qMode->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QVERIFY(!plot->thresholdVisible());

    // Feature-91: the failed automatic blur-size matching was removed.
    QVERIFY(!dlg.findChild<QWidget*>("resharpenMatchBestBlur"));
    QVERIFY(!dlg.findChild<QWidget*>("resharpenAutoBlurStatus"));

    // Automatic alignment points: spacing and rectangle size, drawn on the previews.
    auto* realignMode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* autoSpacing = dlg.findChild<QSpinBox*>("resharpenAutoPointSpacing");
    auto* autoSize = dlg.findChild<QSpinBox*>("resharpenAutoPointSize");
    auto* drawExclusion = dlg.findChild<QToolButton*>("resharpenDrawExclusion");
    auto* clearExclusion = dlg.findChild<QToolButton*>("resharpenClearExclusion");
    auto* beforeView = dlg.findChild<PreviewWidget*>("resharpenBefore");
    auto* afterView = dlg.findChild<PreviewWidget*>("resharpenAfter");
    QVERIFY(realignMode && autoSpacing && autoSize && drawExclusion && clearExclusion && beforeView && afterView);
    QVERIFY(!autoSpacing->isVisibleTo(&dlg) && !autoSize->isVisibleTo(&dlg));
    QVERIFY(!dlg.findChild<QCheckBox*>("resharpenShowPoints")->isVisibleTo(&dlg));
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Tiles)));
    QCoreApplication::processEvents();
    QVERIFY(autoSpacing->isVisible() && autoSpacing->isEnabled());
    QVERIFY(autoSize->isVisible() && autoSize->isEnabled());
    QCOMPARE(autoSpacing->value(), 0);
    QCOMPARE(autoSpacing->text(), QString("Auto"));
    QCOMPARE(autoSize->value(), 0);
    QCOMPARE(autoSize->text(), QString("Auto"));
    QVERIFY(drawExclusion->isVisible() && drawExclusion->isEnabled());
    QVERIFY(!clearExclusion->isEnabled());
    // The reference stack (initially the highest-quality one) shows its control points.
    QVERIFY2(!beforeView->controlPoints().empty(), "No automatic alignment points drawn on Before");
    QVERIFY(!afterView->controlPoints().empty());
    QCOMPARE(beforeView->controlPoints().size(), afterView->controlPoints().size());
    const int automaticCount = static_cast<int>(beforeView->controlPoints().size());
    const int automaticSide = beforeView->controlPoints().front().width();
    for (const QRect& r : beforeView->controlPoints())
    {
        QCOMPARE(r.width(), automaticSide);
        QCOMPARE(r.height(), automaticSide);
    }
    // Rectangle size sets every square patch.
    autoSize->setValue(24);
    QCoreApplication::processEvents();
    QVERIFY(!beforeView->controlPoints().empty());
    for (const QRect& r : beforeView->controlPoints())
    {
        QCOMPARE(r.width(), 24);
        QCOMPARE(r.height(), 24);
        QCOMPARE(r.width(), r.height());
    }
    QCOMPARE(beforeView->controlPoints().size(), afterView->controlPoints().size());
    // A wider spacing uses fewer points.
    autoSpacing->setValue(40);
    QCoreApplication::processEvents();
    QVERIFY(!beforeView->controlPoints().empty());
    QVERIFY2(static_cast<int>(beforeView->controlPoints().size()) < automaticCount,
        qPrintable(QString("spaced=%1 automatic=%2").arg(beforeView->controlPoints().size()).arg(automaticCount)));
    QCOMPARE(beforeView->controlPoints().size(), afterView->controlPoints().size());
    // Back to Auto restores the automatic layout.
    autoSpacing->setValue(0);
    autoSize->setValue(0);
    QCoreApplication::processEvents();
    QCOMPARE(static_cast<int>(beforeView->controlPoints().size()), automaticCount);
    for (const QRect& r : beforeView->controlPoints())
    {
        QCOMPARE(r.width(), automaticSide);
        QCOMPARE(r.height(), automaticSide);
    }
    // A moving stack shows its own matched control points on Before and the
    // reference's on After.
    stackCombo->setCurrentIndex(2);
    QCoreApplication::processEvents();
    QVERIFY(!beforeView->controlPoints().empty());
    QVERIFY(beforeView->controlPoints().size() <= afterView->controlPoints().size());
    QCOMPARE(static_cast<int>(afterView->controlPoints().size()), automaticCount);
    stackCombo->setCurrentIndex(0);
    QCoreApplication::processEvents();
    // Exclusion zone removes overlapping points and stays labelled.
    drawExclusion->setChecked(true);
    QCoreApplication::processEvents();
    QCOMPARE(beforeView->dragMode(), PreviewWidget::DragMode::Region);
    const QRect zone(20, 16, 40, 32);
    emit beforeView->regionSelected(zone);
    QCoreApplication::processEvents();
    QVERIFY(!drawExclusion->isChecked());
    QVERIFY(clearExclusion->isEnabled());
    QCOMPARE(beforeView->exclusionZones(), std::vector<QRect>{zone});
    QCOMPARE(afterView->exclusionZones(), std::vector<QRect>{zone});
    QVERIFY(!beforeView->controlPoints().empty());
    for (const QRect& r : beforeView->controlPoints())
        QVERIFY2(!r.intersects(zone), qPrintable(QString("point %1,%2 intersects zone").arg(r.x()).arg(r.y())));
    // The feature box mode hides the auto rows and clears the point overlay.
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::FeatureBox)));
    QCoreApplication::processEvents();
    QVERIFY(!drawExclusion->isVisible() && !drawExclusion->isEnabled());
    QVERIFY(!autoSpacing->isVisible() && !autoSize->isVisible());
    QVERIFY(beforeView->controlPoints().empty() && afterView->controlPoints().empty());
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Tiles)));
    QCoreApplication::processEvents();
    clearExclusion->click();
    QCoreApplication::processEvents();
    QVERIFY(!clearExclusion->isEnabled());
    QVERIFY(!beforeView->controlPoints().empty());

    // Feature-91: the After histogram sits below the After image and follows
    // sharpening, stretching and brightness changes.
    auto* histBox = dlg.findChild<QGroupBox*>("resharpenAfterHistogramBox");
    auto* hist = dlg.findChild<HistogramPlot*>("resharpenAfterHistogram");
    auto* histStats = dlg.findChild<QLabel*>("resharpenAfterHistogramStats");
    auto* afterBox = dlg.findChild<QGroupBox*>("resharpenAfterBox");
    auto* gamma = dlg.findChild<QDoubleSpinBox*>("resharpenGamma");
    QVERIFY(histBox && hist && histStats && afterBox && gamma);
    QVERIFY(histBox->isVisibleTo(&dlg) && hist->isVisibleTo(&dlg));
    QVERIFY2(histBox->mapTo(&dlg, QPoint(0, 0)).y() > afterBox->mapTo(&dlg, QPoint(0, 0)).y(),
        "Histogram is not below the After image");
    QVERIFY(histStats->text().contains("median"));
    QVERIFY(histStats->text().contains("At 0:"));
    QVERIFY(histStats->text().contains("At 255:"));
    QVERIFY(hist->histogram().sampleCount > 0);
    const auto neutralBins = hist->histogram().bins;
    gamma->setValue(2.4);
    QTRY_VERIFY_WITH_TIMEOUT(hist->histogram().bins != neutralBins, 4000);
    const auto brightBins = hist->histogram().bins;
    gamma->setValue(0.35);
    QTRY_VERIFY_WITH_TIMEOUT(hist->histogram().bins != brightBins, 4000);
    gamma->setValue(1.0);
    QTRY_VERIFY_WITH_TIMEOUT(hist->histogram().bins == neutralBins, 4000);
}

// Feature-89: the report's Open in SeleneWatch viewer plays a SER recording,
// changes stretch (Gamma/Asinh), zooms, draws a GIF crop at the current zoom,
// selects start/end frames and exports a cropped animated GIF.
void UiTest::clipViewerPlaysStretchesCropsAndExportsGif()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString serPath = tmp.filePath("event.ser");
    {
        QFile file(serPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        Frame frame;
        frame.width = 96;
        frame.height = 64;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        frame.data.resize(static_cast<size_t>(frame.width) * frame.height);
        SerWriter writer(file);
        QString error;
        QVERIFY2(writer.start(frame, "TestCam", error, true), qPrintable(error));
        const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1796200000});
        for (int f = 0; f < 6; ++f)
        {
            frame.frameIndex = static_cast<uint64_t>(f);
            frame.timestamp = t0 + std::chrono::milliseconds{f * 100};
            for (int y = 0; y < frame.height; ++y)
                for (int x = 0; x < frame.width; ++x)
                    frame.data[static_cast<size_t>(y) * frame.width + x] =
                        static_cast<uint8_t>(std::clamp(25 + x * 2 + f * 8, 0, 255));
            QVERIFY2(writer.append(frame, error), qPrintable(error));
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }

    ClipViewerDialog dlg(serPath);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    QVERIFY2(dlg.isValid(), qPrintable(dlg.errorText()));
    auto* preview = dlg.findChild<PreviewWidget*>("clipViewerPreview");
    auto* timeline = dlg.findChild<ClipTimeline*>("clipViewerTimeline");
    auto* frameLabel = dlg.findChild<QLabel*>("clipViewerFrameLabel");
    auto* play = dlg.findChild<QPushButton*>("clipViewerPlay");
    auto* nextBtn = dlg.findChild<QToolButton*>("clipViewerNext");
    auto* startSpin = dlg.findChild<QSpinBox*>("clipViewerStartSpin");
    auto* endSpin = dlg.findChild<QSpinBox*>("clipViewerEndSpin");
    auto* setStart = dlg.findChild<QToolButton*>("clipViewerSetStart");
    auto* setEnd = dlg.findChild<QToolButton*>("clipViewerSetEnd");
    auto* autoStretch = dlg.findChild<QCheckBox*>("clipViewerAutoStretch");
    auto* black = dlg.findChild<QDoubleSpinBox*>("clipViewerBlack");
    auto* white = dlg.findChild<QDoubleSpinBox*>("clipViewerWhite");
    auto* curve = dlg.findChild<QComboBox*>("clipViewerCurve");
    auto* gamma = dlg.findChild<QDoubleSpinBox*>("clipViewerGamma");
    auto* asinh = dlg.findChild<QDoubleSpinBox*>("clipViewerAsinh");
    auto* zoom200 = dlg.findChild<QToolButton*>("clipViewerZoom200");
    auto* zoomLabel = dlg.findChild<QLabel*>("clipViewerZoomLabel");
    auto* drawCrop = dlg.findChild<QToolButton*>("clipViewerDrawCrop");
    auto* clearCrop = dlg.findChild<QToolButton*>("clipViewerClearCrop");
    auto* cropStatus = dlg.findChild<QLabel*>("clipViewerCropStatus");
    auto* fps = dlg.findChild<QSpinBox*>("clipViewerGifFps");
    QVERIFY(preview && timeline && frameLabel && play && nextBtn && startSpin && endSpin
        && setStart && setEnd && autoStretch && black && white && curve && gamma && asinh
        && zoom200 && zoomLabel && drawCrop && clearCrop && cropStatus && fps);
    QCOMPARE(timeline->frameCount(), 6);
    QCOMPARE(timeline->rangeStart(), 0);
    QCOMPARE(timeline->rangeEnd(), 5);
    QVERIFY(frameLabel->text().contains("Frame 1 of 6"));
    QCOMPARE(preview->image().size(), QSize(96, 64));
    QVERIFY(autoStretch->isChecked());
    QVERIFY(!black->isEnabled() && !white->isEnabled());
    QVERIFY(gamma->isVisible() && !asinh->isVisible());

    // Drag the end handle on the timeline from frame 5 to frame 4.
    const QRectF track = timeline->timelineRect();
    const auto timelineX = [&](int frame) { return track.left() + track.width() * frame / 5.0; };
    const QPoint endFrom(qRound(timelineX(5)), qRound(track.center().y()));
    const QPoint endTo(qRound(timelineX(4)), qRound(track.center().y()));
    QTest::mousePress(timeline, Qt::LeftButton, Qt::NoModifier, endFrom);
    QTest::mouseMove(timeline, endTo);
    QTest::mouseRelease(timeline, Qt::LeftButton, Qt::NoModifier, endTo);
    QCOMPARE(dlg.rangeEnd(), 4);
    QCOMPARE(endSpin->value(), 5);

    // Playback advances and pauses; stepping changes the current frame.
    play->click();
    QVERIFY(dlg.isPlaying());
    QTRY_VERIFY_WITH_TIMEOUT(dlg.currentFrame() >= 1, 2500);
    play->click();
    QVERIFY(!dlg.isPlaying());
    timeline->setCurrent(0);
    nextBtn->click();
    QCOMPARE(dlg.currentFrame(), 1);
    QVERIFY(frameLabel->text().contains("Frame 2 of 6"));

    // Stretch: manual levels and the colour-preserving Asinh curve.
    const QImage beforeStretch = preview->image();
    autoStretch->setChecked(false);
    QVERIFY(black->isEnabled() && white->isEnabled());
    black->setValue(0.08);
    white->setValue(0.75);
    const int asinhIndex = curve->findData(static_cast<int>(StretchCurve::Asinh));
    QVERIFY(asinhIndex >= 0);
    curve->setCurrentIndex(asinhIndex);
    QCoreApplication::processEvents();
    QVERIFY(!gamma->isVisible() && asinh->isVisible());
    asinh->setValue(20.0);
    QCoreApplication::processEvents();
    QVERIFY(preview->image() != beforeStretch);

    // Draw the GIF crop on the zoomed preview; the output keeps the screen size
    // of the rectangle at the zoom it was drawn.
    zoom200->click();
    QCoreApplication::processEvents();
    QVERIFY(std::abs(preview->zoom() - 2.0) < 0.01);
    QVERIFY(zoomLabel->text().contains("200%"));
    const QPointF from(8.5, 6.5);
    const QPointF to = from + QPointF(19.0, 11.0);
    const auto startPoint = preview->frameToWidget(from);
    const auto endPoint = preview->frameToWidget(to);
    QVERIFY(startPoint && endPoint && preview->rect().contains(endPoint->toPoint()));
    drawCrop->click();
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Region);
    QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, startPoint->toPoint());
    QTest::mouseMove(preview, endPoint->toPoint());
    QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, endPoint->toPoint());
    QVERIFY(!drawCrop->isChecked() && clearCrop->isEnabled());
    QCOMPARE(preview->dragMode(), PreviewWidget::DragMode::Pan);
    QVERIFY2(cropStatus->text().contains("20 × 12 px crop → GIF 40 × 24 px"), qPrintable(cropStatus->text()));
    QVERIFY2(cropStatus->text().contains("at 200%"), qPrintable(cropStatus->text()));

    // Choose frames 2 to 4 (1-based) for the export range.
    timeline->setCurrent(1);
    setStart->click();
    timeline->setCurrent(3);
    setEnd->click();
    QCOMPARE(dlg.rangeStart(), 1);
    QCOMPARE(dlg.rangeEnd(), 3);
    QCOMPARE(startSpin->value(), 2);
    QCOMPARE(endSpin->value(), 4);
    fps->setValue(5);
    const QString gifPath = tmp.filePath("event_clip.gif");
    QString exportError;
    QVERIFY2(dlg.exportGifToPath(gifPath, exportError), qPrintable(exportError));
    QVERIFY(QFileInfo::exists(gifPath));
    QImageReader gif(gifPath);
    QVERIFY(gif.canRead());
    QCOMPARE(gif.size(), QSize(40, 24));
    QVERIFY(dlg.findChild<QLabel*>("clipViewerStatus")->text().contains("GIF saved"));

    // Feature-94: the same frames as an AVI at full size, whatever the crop.
    auto* aviColour = dlg.findChild<QComboBox*>("clipViewerAviColour");
    auto* aviLevels = dlg.findChild<QCheckBox*>("clipViewerAviLevels");
    auto* aviSummary = dlg.findChild<QLabel*>("clipViewerAviSummary");
    QVERIFY(aviColour && aviLevels && aviSummary);
    QVERIFY(!aviColour->isVisibleTo(&dlg) && !aviLevels->isVisibleTo(&dlg));
    QVERIFY2(aviSummary->text().contains("identical") && aviSummary->text().contains("3 frames at 10.000 fps"),
        qPrintable(aviSummary->text()));
    const QString aviPath = tmp.filePath("event_export.avi");
    QVERIFY2(dlg.exportAviToPath(aviPath, exportError), qPrintable(exportError));
    QVERIFY(QFileInfo(aviPath).size() > 3 * 3 * 96 * 64);
    const auto wideBytes = QFileInfo(aviPath).size();
    auto* aviFormat = dlg.findChild<QComboBox*>("clipViewerAviFormat");
    QVERIFY(aviFormat && aviFormat->isEnabled());
    aviFormat->setCurrentIndex(1);
    QVERIFY2(dlg.exportAviToPath(aviPath, exportError), qPrintable(exportError));
    QVERIFY(QFileInfo(aviPath).size() < wideBytes);
    QVERIFY(QFileInfo::exists(tmp.filePath("event_export_times.csv")));
    QVERIFY(dlg.findChild<QLabel*>("clipViewerStatus")->text().contains("AVI saved"));

    // Feature-107: the crop as an unprocessed SER, at the recording's own size.
    auto* serSummary = dlg.findChild<QLabel*>("clipViewerSerSummary");
    QVERIFY(serSummary && dlg.findChild<QPushButton*>("clipViewerExportSer")->isEnabled());
    QVERIFY2(serSummary->text().startsWith("20 × 12 px from (8, 6), 3 frames"), qPrintable(serSummary->text()));
    const QString partPath = tmp.filePath("event_part.ser");
    QVERIFY2(dlg.exportSerToPath(partPath, exportError), qPrintable(exportError));
    QVERIFY(dlg.findChild<QLabel*>("clipViewerStatus")->text().contains("SER saved"));
    {
        ClipViewerDialog part(partPath);
        QVERIFY2(part.isValid(), qPrintable(part.errorText()));
        QCOMPARE(part.frameCount(), 3);
        QCOMPARE(part.findChild<PreviewWidget*>("clipViewerPreview")->image().size(), QSize(20, 12));
    }
    QVERIFY(!dlg.exportSerToPath(serPath, exportError));

    // Clear removes the crop and restores the whole-frame status.
    clearCrop->click();
    QVERIFY2(serSummary->text().startsWith("96 × 64 px, 3 frames"), qPrintable(serSummary->text()));
    QVERIFY(!clearCrop->isEnabled());
    QVERIFY(cropStatus->text().startsWith("No crop"));
}

void UiTest::resharpenDialogSharesFitsBoundsRamAndProbesOffGuiThread()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString sessionA = tmp.filePath("session_A");
    const QString sessionB = tmp.filePath("session_B");
    writeProbeSessions(sessionA, sessionB);
    constexpr size_t oneImageBytes = probeWidth * probeHeight * probeChannels * sizeof(float);
    ResharpenDialog dlg(tmp.path(), sessionA);
    auto* stackCombo = dlg.findChild<QComboBox*>("resharpenStackCombo");
    auto* rebuildOnly = dlg.findChild<QCheckBox*>("resharpenRebuildOnly");
    auto* realignMode = dlg.findChild<QComboBox*>("resharpenRealignMode");
    auto* beforeView = dlg.findChild<PreviewWidget*>("resharpenBefore");
    auto* afterView = dlg.findChild<PreviewWidget*>("resharpenAfter");
    auto* applyBtn = dlg.findChild<QPushButton*>("resharpenApply");
    auto* statusLbl = dlg.findChild<QLabel*>("resharpenStatus");
    QVERIFY(stackCombo && rebuildOnly && realignMode && beforeView && afterView && applyBtn && statusLbl);

    // 1. Immediate load: preview is ready synchronously with only 1 distinct FitsImage
    //    in memory (loadedRaw_ shares bestRaw_, and sharpened/ is not eagerly loaded).
    QVERIFY(!beforeView->image().isNull());
    QVERIFY(!afterView->image().isNull());
    QCOMPARE(dlg.retainedFitsImageCount(), 1);
    QCOMPARE(dlg.retainedFitsBytes(), oneImageBytes);

    // 2. Off-GUI-thread reference probe finishes and promotes clear stack 2 over cloudy stack 0,
    //    still sharing a single immutable FitsImage between bestRaw_ and loadedRaw_.
    QTRY_VERIFY_WITH_TIMEOUT(!dlg.isReferenceProbeRunning(), 5000);
    QCOMPARE(stackCombo->currentIndex(), 2);
    QCOMPARE(dlg.retainedFitsImageCount(), 1);
    QCOMPARE(dlg.retainedFitsBytes(), oneImageBytes);

    // 3. Sharpened FITS loads strictly on demand when Rebuild video only is checked,
    //    and releases immediately when unchecked.
    QVERIFY(rebuildOnly->isEnabled());
    rebuildOnly->setChecked(true);
    QCoreApplication::processEvents();
    QCOMPARE(dlg.retainedFitsImageCount(), 2);
    QCOMPARE(dlg.retainedFitsBytes(), 2 * oneImageBytes);
    rebuildOnly->setChecked(false);
    QCoreApplication::processEvents();
    QCOMPARE(dlg.retainedFitsImageCount(), 1);
    QCOMPARE(dlg.retainedFitsBytes(), oneImageBytes);

    // 4. Re-align caches aligned result when viewing another stack and releases it on invalidation/Off.
    stackCombo->setCurrentIndex(1);
    QCoreApplication::processEvents();
    const int beforeRealignCount = dlg.retainedFitsImageCount();
    QVERIFY(beforeRealignCount >= 2);
    const int autoRealignIdx = realignMode->findData(static_cast<int>(StackRealignMode::Tiles));
    QVERIFY(autoRealignIdx >= 0);
    realignMode->setCurrentIndex(autoRealignIdx);
    QCoreApplication::processEvents();
    const int withRealignCount = dlg.retainedFitsImageCount();
    QVERIFY2(withRealignCount > beforeRealignCount,
        qPrintable(QString("before=%1 withRealign=%2").arg(beforeRealignCount).arg(withRealignCount)));
    realignMode->setCurrentIndex(realignMode->findData(static_cast<int>(StackRealignMode::Off)));
    QCoreApplication::processEvents();
    QCOMPARE(dlg.retainedFitsImageCount(), beforeRealignCount);

    // 5. Apply All releases transient preview caches before launching the worker,
    //    keeping at most 1 retained FitsImage while exporting.
    applyBtn->click();
    QVERIFY2(dlg.retainedFitsImageCount() <= 1,
        qPrintable(QString("retained during Apply All: %1").arg(dlg.retainedFitsImageCount())));
    QVERIFY(dlg.retainedFitsBytes() <= oneImageBytes);
    QTRY_VERIFY_WITH_TIMEOUT(statusLbl->text().startsWith("Done:"), 15000);

    // 6. Rapid folder switch cancels/ignores stale probe results from session A.
    dlg.openSession(sessionA);
    dlg.openSession(sessionB);
    QTRY_VERIFY_WITH_TIMEOUT(!dlg.isReferenceProbeRunning(), 5000);
    QCoreApplication::processEvents();
    QCOMPARE(stackCombo->count(), 2);
    QCOMPARE(stackCombo->currentIndex(), 0);
    QCOMPARE(dlg.retainedFitsImageCount(), 1);
}

void UiTest::determineLunarCoordsButtonVisibilityAndInitialState()
{
    QTemporaryDir directory;
    MainWindow window(nullptr, directory.path(), std::make_shared<FakeZwoApi>());
    window.resize(1366, 768);
    window.show();
    QCoreApplication::processEvents();

    auto* btn = window.findChild<QPushButton*>("determineLunarCoordsButton");
    auto* overlay = window.findChild<QCheckBox*>("showLunarCoordsOverlayCheck");
    auto* solverCombo = window.findChild<QComboBox*>("flashesLunarSolverCombo");
    auto* status = window.findChild<QLabel*>("lunarCoordsStatusLabel");
    QVERIFY(btn && overlay && solverCombo && status);
    QVERIFY(!btn->toolTip().isEmpty());
    QVERIFY(!btn->whatsThis().isEmpty());
    QVERIFY(!overlay->toolTip().isEmpty());
    QVERIFY(!overlay->whatsThis().isEmpty());
    QVERIFY(overlay->isChecked());
    QCOMPARE(solverCombo->count(), 3);
    QCOMPARE(solverCombo->currentData().toInt(), static_cast<int>(LunarAtlasSolverMode::LocalOffline));
    QVERIFY(!solverCombo->toolTip().isEmpty());
    QVERIFY(!solverCombo->whatsThis().isEmpty());

    chooseWatch(window, Watch::MoonFlashes);
    QCoreApplication::processEvents();
    QVERIFY(btn->isVisible());
    QVERIFY(overlay->isVisible());
    QVERIFY(solverCombo->isVisible());
    QVERIFY(status->isVisible());
    QVERIFY(!btn->isEnabled());

    chooseWatch(window, Watch::MoonShadows);
    QCoreApplication::processEvents();
    QVERIFY(!btn->isVisible());
    QVERIFY(!overlay->isVisible());
    QVERIFY(!solverCombo->isVisible());
    QVERIFY(!status->isVisible());

    chooseWatch(window, Watch::Sky);
    QCoreApplication::processEvents();
    QVERIFY(!btn->isVisible());
    QVERIFY(!overlay->isVisible());
    QVERIFY(!solverCombo->isVisible());
    QVERIFY(!status->isVisible());

    chooseWatch(window, Watch::MoonFlashes);
    QCoreApplication::processEvents();
    QVERIFY(btn->isVisible());
    QVERIFY(overlay->isVisible());
    QVERIFY(solverCombo->isVisible());
    QVERIFY(status->isVisible());
    QVERIFY(!btn->isEnabled());

    solverCombo->setCurrentIndex(solverCombo->findData(static_cast<int>(LunarAtlasSolverMode::LocalWithSkySolverFallback)));
    QCOMPARE(QSettings().value("flashes/lunarSolverMode").toInt(),
        static_cast<int>(LunarAtlasSolverMode::LocalWithSkySolverFallback));
}

// The picture for the solver is prepared in the solver's thread, and closing
// SeleneWatch does not wait until a solve has finished.
void UiTest::aLunarSolveDoesNotStopTheWindow()
{
    QTemporaryDir dir;
    constexpr int w = 1280, h = 960;
    auto api = std::make_shared<FakeZwoApi>();
    api->camera.width = api->settings.width = w;
    api->camera.height = api->settings.height = h;
    // Spots at random places: enough to hold on to, but no Moon.
    QImage seeds(w / 10, h / 10, QImage::Format_Grayscale8);
    std::mt19937 random(3);
    for (int y = 0; y < seeds.height(); ++y)
        for (int x = 0; x < seeds.width(); ++x) seeds.scanLine(y)[x] = static_cast<uint8_t>(20 + random() % 200);
    const QImage spots = seeds.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    QCOMPARE(spots.sizeInBytes(), qsizetype(w) * h);
    api->customFrame = [spots](std::span<uint8_t> bytes, int, int, PixelFormat) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        if (std::ssize(bytes) == spots.sizeInBytes()) std::copy_n(spots.constBits(), bytes.size(), bytes.begin());
    };
    Frame frame;
    frame.width = w;
    frame.height = h;
    frame.format = PixelFormat::Mono8;
    frame.significantBits = 8;
    frame.data.assign(spots.constBits(), spots.constBits() + spots.sizeInBytes());
    LunarFloatStacker stacker(4);
    QVERIFY(stacker.addFrame(frame, 0, 0));
    QElapsedTimer timer;
    timer.start();
    QVERIFY(!stacker.finalize().naturalJpegB64.isEmpty());
    const qint64 preparation = timer.elapsed();

    auto detection = savedDetectionSettings(Watch::MoonFlashes);
    detection.stabilizeDetection = true;
    saveDetectionSettings(Watch::MoonFlashes, detection);
    auto window = std::make_unique<MainWindow>(nullptr, dir.path(), api);
    window->show();
    chooseSource(*window, "zwo");
    chooseWatch(*window, Watch::MoonFlashes);
    auto* determine = window->findChild<QPushButton*>("determineLunarCoordsButton");
    window->findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(determine->isEnabled(), 15000);

    qint64 longestPause = 0;
    QElapsedTimer sinceTick;
    QTimer tick;
    connect(&tick, &QTimer::timeout, this, [&] { longestPause = std::max(longestPause, sinceTick.restart()); });
    determine->click();
    sinceTick.start();
    tick.start(5);
    QTRY_COMPARE_WITH_TIMEOUT(determine->text(), QString("Solving…"), 60000);
    timer.restart();
    QTRY_VERIFY_WITH_TIMEOUT(determine->isEnabled(), 60000);
    const qint64 solve = timer.elapsed();
    tick.stop();
    QVERIFY2(longestPause < preparation * 2 / 3,
        qPrintable(QString("paused %1 ms, preparation takes %2 ms").arg(longestPause).arg(preparation)));

    determine->click();
    QTRY_COMPARE_WITH_TIMEOUT(determine->text(), QString("Solving…"), 60000);
    QTest::qWait(static_cast<int>(preparation * 3 / 2)); // Until it is being matched.
    timer.restart();
    window.reset();
    QVERIFY2(timer.elapsed() < solve / 2, qPrintable(QString("closing %1 ms, solve %2 ms").arg(timer.elapsed()).arg(solve)));
}

// Escape works from the first moment, not only when the export takes long.
void UiTest::escapeCancelsAnAviExport()
{
    QTemporaryDir tmp;
    const QString serPath = tmp.filePath("long.ser");
    {
        QFile file(serPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        SerWriter writer(file);
        QString error;
        Frame f;
        f.width = 640;
        f.height = 480;
        f.format = PixelFormat::Mono8;
        f.significantBits = 8;
        f.data.assign(640 * 480, 80);
        QVERIFY2(writer.start(f, "TestCam", error, true), qPrintable(error));
        for (int i = 0; i < 300; ++i) QVERIFY2(writer.append(f, error), qPrintable(error));
        QVERIFY2(writer.finish(error), qPrintable(error));
    }
    ClipViewerDialog viewer(serPath);
    viewer.show();
    QVERIFY(viewer.isValid());
    bool pressed = false;
    QTimer::singleShot(0, &viewer, [&] {
        auto* progress = viewer.findChild<QProgressDialog*>("clipViewerExportProgress");
        if (!progress || !progress->isVisible()) return;
        QTest::keyClick(progress, Qt::Key_Escape);
        QTest::keyClick(&viewer, Qt::Key_Escape); // The viewer waits until the export has ended.
        pressed = viewer.isVisible();
    });
    QString error;
    QVERIFY(!viewer.exportAviToPath(tmp.filePath("long.avi"), error));
    QVERIFY(pressed);
    QVERIFY2(error.contains("cancelled"), qPrintable(error));
    QVERIFY(viewer.isVisible());
}

// Start monitoring opens the camera again. When that fails, nothing of the
// lunar coordinates may stay on the screen.
void UiTest::aFailedStartClearsTheLunarCoordinates()
{
    QTemporaryDir dir;
    auto api = std::make_shared<FakeZwoApi>();
    constexpr int w = 320, h = 240;
    api->camera.width = api->settings.width = w;
    api->camera.height = api->settings.height = h;
    // Craters of different sizes, at places that do not repeat.
    std::vector<uint8_t> craters(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            double value = 60;
            for (int i = 0; i < 12; ++i)
            {
                const double r = std::hypot(x - (37 * i * i + 41) % w, y - (53 * i * i + 29 * i + 31) % h);
                value += 90 * std::exp(-r * r / (2.0 * (16 + 6 * i)));
            }
            craters[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(std::min(value, 250.0));
        }
    api->customFrame = [craters](std::span<uint8_t> bytes, int, int, PixelFormat) {
        std::this_thread::sleep_for(std::chrono::milliseconds{30});
        if (bytes.size() == craters.size()) std::copy(craters.begin(), craters.end(), bytes.begin());
    };
    auto detection = savedDetectionSettings(Watch::MoonFlashes);
    detection.stabilizeDetection = true;
    saveDetectionSettings(Watch::MoonFlashes, detection);
    MainWindow window(nullptr, dir.path(), api);
    window.show();
    chooseSource(window, "zwo");
    chooseWatch(window, Watch::MoonFlashes);
    auto* determine = window.findChild<QPushButton*>("determineLunarCoordsButton");
    window.findChild<QPushButton*>("startButton")->click();
    auto* status = window.findChild<QLabel*>("lunarCoordsStatusLabel");
    QVERIFY(status);
    QTRY_VERIFY2_WITH_TIMEOUT(determine->isEnabled(), qPrintable(status->text()), 8000);
    determine->click();
    QCOMPARE(determine->text(), QString("Stacking…"));

    api->failOperation = "open";
    window.findChild<QPushButton*>("monitoringButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!window.findChild<QPushButton*>("stopButton")->isEnabled(), 3000);
    QCOMPARE(determine->text(), QString("Determine Lunar Coordinates"));
    QVERIFY(!determine->isEnabled());
}

void UiTest::clipTimelineTrianglePrefersCurrentOverCoincidentHandles()
{
    ClipTimeline timeline;
    timeline.resize(420, 38);
    timeline.setFrameCount(100);
    timeline.show();
    QVERIFY(QTest::qWaitForWindowExposed(&timeline));

    const QRectF track = timeline.timelineRect();
    const auto frameX = [&](int frame) { return qRound(track.left() + track.width() * frame / 99.0); };
    const int triangleY = qRound(track.top() + 3.0);
    const int handleY = qRound(track.center().y());
    const auto drag = [&](int fromX, int fromY, int toX, int toY) {
        const QPoint from(fromX, fromY);
        const QPoint to(toX, toY);
        QTest::mousePress(&timeline, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(&timeline, to);
        QTest::mouseRelease(&timeline, Qt::LeftButton, Qt::NoModifier, to);
    };

    // 1. current == rangeStart == 0: dragging triangle moves current, not start.
    QCOMPARE(timeline.current(), 0);
    QCOMPARE(timeline.rangeStart(), 0);
    QCOMPARE(timeline.rangeEnd(), 99);
    drag(frameX(0), triangleY, frameX(40), triangleY);
    QCOMPARE(timeline.current(), 40);
    QCOMPARE(timeline.rangeStart(), 0);
    QCOMPARE(timeline.rangeEnd(), 99);

    // 2. current == rangeEnd == 99: dragging triangle moves current, not end.
    timeline.setCurrent(99);
    drag(frameX(99), triangleY, frameX(60), triangleY);
    QCOMPARE(timeline.current(), 60);
    QCOMPARE(timeline.rangeStart(), 0);
    QCOMPARE(timeline.rangeEnd(), 99);

    // 3. current == rangeStart == 0: dragging start circle moves start, not current.
    timeline.setCurrent(0);
    drag(frameX(0), handleY, frameX(25), handleY);
    QCOMPARE(timeline.rangeStart(), 25);
    QCOMPARE(timeline.current(), 0);

    // 4. current == rangeEnd == 99: dragging end circle moves end, not current.
    timeline.setRange(0, 99);
    timeline.setCurrent(99);
    drag(frameX(99), handleY, frameX(75), handleY);
    QCOMPARE(timeline.rangeEnd(), 75);
    QCOMPARE(timeline.current(), 99);

    // 5. All three coincident: dragging triangle moves current, not start or end.
    timeline.setRange(50, 50);
    timeline.setCurrent(50);
    drag(frameX(50), triangleY, frameX(20), triangleY);
    QCOMPARE(timeline.current(), 20);
    QCOMPARE(timeline.rangeStart(), 50);
    QCOMPARE(timeline.rangeEnd(), 50);
}

void UiTest::clipPlaybackPacerTracksRecordedRateAndWarnsWhenSlow()
{
    using Clock = std::chrono::steady_clock;
    using Ns = std::chrono::nanoseconds;
    const auto nsOf = [](double seconds) {
        return std::chrono::duration_cast<Ns>(std::chrono::duration<double>(seconds));
    };

    ClipPlaybackPacer pacer;
    const Clock::time_point t0 = Clock::now();

    // 1. 60 fps with small +/-2 ms wakeup jitter stays unwarned and compensates waits.
    constexpr double dt60 = 1.0 / 60.0;
    Clock::time_point wall = t0;
    Ns wait = pacer.startWait(wall, dt60);
    QCOMPARE(wait, nsOf(dt60));
    QVERIFY(!pacer.isSlow());
    double sumWaitMs = 0.0;
    for (int i = 1; i <= 40; ++i)
    {
        const double jitterMs = (i % 2 == 1) ? 2.0 : -2.0;
        wall = t0 + nsOf(i * dt60 + jitterMs / 1000.0);
        wait = pacer.recordStep(wall, dt60, dt60);
        sumWaitMs += std::chrono::duration<double, std::milli>(wait).count();
        QVERIFY(!pacer.isSlow());
    }
    const double meanWaitMs = sumWaitMs / 40.0;
    QVERIFY2(std::abs(meanWaitMs - dt60 * 1000.0) < 0.5,
        qPrintable(QString("meanWaitMs=%1 expected=%2").arg(meanWaitMs).arg(dt60 * 1000.0)));

    // 2. Minor slowdowns (1% and 15% slower than 30 fps) stay unwarned.
    constexpr double dt30 = 1.0 / 30.0;
    for (const double slowFactor : {1.01, 1.15})
    {
        wall = t0;
        (void)pacer.startWait(wall, dt30);
        for (int i = 1; i <= 40; ++i)
        {
            wall += nsOf(dt30 * slowFactor);
            (void)pacer.recordStep(wall, dt30, dt30);
            QVERIFY(!pacer.isSlow());
        }
    }

    // 3. Sustained slowdown >25% (18 fps vs 30 fps) warns and returns 0 ns wait.
    wall = t0;
    (void)pacer.startWait(wall, dt30);
    for (int i = 1; i <= 15; ++i)
    {
        wall += nsOf(1.0 / 18.0);
        wait = pacer.recordStep(wall, dt30, dt30);
    }
    QVERIFY(pacer.isSlow());
    QVERIFY2(std::abs(pacer.actualFps() - 18.0) < 0.5, qPrintable(QString::number(pacer.actualFps())));
    QVERIFY2(std::abs(pacer.recordedFps() - 30.0) < 0.5, qPrintable(QString::number(pacer.recordedFps())));
    QCOMPARE(wait, Ns::zero());

    // 4. Recovery above 85% (28 fps vs 30 fps over ~1.2 s) clears the warning.
    for (int i = 1; i <= 34; ++i)
    {
        wall += nsOf(1.0 / 28.0);
        (void)pacer.recordStep(wall, dt30, dt30);
    }
    QVERIFY(!pacer.isSlow());

    // 5. Low-FPS recording (1 fps running at 0.6 fps): pruning retains kMinSamples.
    wall = t0;
    (void)pacer.startWait(wall, 1.0);
    for (int i = 1; i <= 4; ++i)
    {
        wall += nsOf(1.0 / 0.6);
        (void)pacer.recordStep(wall, 1.0, 1.0);
    }
    QVERIFY(pacer.isSlow());
}

void UiTest::clipViewerPlaybackKeepsRecordedFpsAndShowsSlowWarning()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto writeSer = [&](const QString& name, int width, int height, int frames, int stepUs) {
        const QString path = tmp.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return QString();
        Frame frame;
        frame.width = width;
        frame.height = height;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        frame.data.resize(static_cast<size_t>(width) * height);
        SerWriter writer(file);
        QString error;
        if (!writer.start(frame, "TestCam", error, true)) return QString();
        const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1796200000});
        for (int f = 0; f < frames; ++f)
        {
            frame.frameIndex = static_cast<uint64_t>(f);
            frame.timestamp = t0 + std::chrono::microseconds{static_cast<int64_t>(f) * stepUs};
            std::fill(frame.data.begin(), frame.data.end(), static_cast<uint8_t>((f * 10) % 256));
            if (!writer.append(frame, error)) return QString();
        }
        if (!writer.finish(error)) return QString();
        return path;
    };

    // 80 fps recording: displayed and kept above the old 60 fps cap.
    const QString path80 = writeSer("clip_80fps.ser", 96, 64, 25, 12500);
    QVERIFY(!path80.isEmpty());
    {
        ClipViewerDialog dlg(path80);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QVERIFY2(dlg.isValid(), qPrintable(dlg.errorText()));
        QVERIFY2(std::abs(dlg.sourceFps() - 80.0) < 0.5, qPrintable(QString::number(dlg.sourceFps())));
        auto* info = dlg.findChild<QLabel*>("clipViewerInfo");
        auto* warning = dlg.findChild<QLabel*>("clipViewerPlaybackWarning");
        QVERIFY(info && warning);
        QVERIFY2(info->text().contains("80.0 fps"), qPrintable(info->text()));
        QVERIFY(!warning->isVisible());
    }

    // 1000 fps large recording: triggers sustained slow-playback warning, cleared on Pause.
    // The frames must be large enough for every PC to stay far below the limit of 750 fps:
    // with 640 x 480 a release build reached 720 to 800, with this size about 165.
    const QString path1000 = writeSer("clip_1000fps.ser", 1920, 1080, 25, 1000);
    QVERIFY(!path1000.isEmpty());
    {
        ClipViewerDialog dlg(path1000);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QVERIFY2(dlg.isValid(), qPrintable(dlg.errorText()));
        QVERIFY2(std::abs(dlg.sourceFps() - 1000.0) < 1.0, qPrintable(QString::number(dlg.sourceFps())));
        auto* play = dlg.findChild<QPushButton*>("clipViewerPlay");
        auto* warning = dlg.findChild<QLabel*>("clipViewerPlaybackWarning");
        auto* status = dlg.findChild<QLabel*>("clipViewerStatus");
        QVERIFY(play && warning && status);
        play->click();
        QVERIFY(dlg.isPlaying());
        QTRY_VERIFY_WITH_TIMEOUT(warning->isVisible(), 3000);
        QVERIFY2(warning->text().contains("Playing at"), qPrintable(warning->text()));
        QVERIFY2(warning->text().contains("recorded 1000.0 fps"), qPrintable(warning->text()));
        QVERIFY(!status->isVisible());
        play->click();
        QVERIFY(!dlg.isPlaying());
        QVERIFY(!warning->isVisible());
        QVERIFY(status->isVisible());
    }
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature9-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    UiTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved; saved.clear(); saved.sync();
    return result;
}
#include "ui_tests.moc"
