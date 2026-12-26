#include "ui/batch_scan_dialog.h"
#include "ui/shadow_option.h"

#include "detection/target_defaults.h"
#include "recording/metadata_text.h"
#include "settings/watch_settings.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSignalBlocker>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWhatsThis>

#include <limits>

namespace {

QDoubleSpinBox* number(QFormLayout* form, const QString& label, double lower, double upper, int decimals = 2)
{
    auto* box = new QDoubleSpinBox;
    box->setDecimals(decimals);
    box->setRange(lower, upper);
    form->addRow(label, box);
    return box;
}

QSpinBox* integer(QFormLayout* form, const QString& label, int lower, int upper)
{
    auto* box = new QSpinBox;
    box->setRange(lower, upper);
    form->addRow(label, box);
    return box;
}

QCheckBox* option(QFormLayout* form, const QString& label, bool checked = false)
{
    auto* box = new QCheckBox(label);
    box->setChecked(checked);
    form->addRow(box);
    return box;
}

constexpr int kPathRole = Qt::UserRole;
constexpr int kStatusRole = Qt::UserRole + 1;
constexpr int kCandidatesRole = Qt::UserRole + 2;

QString pathText(const QLineEdit* edit)
{
    return QDir::fromNativeSeparators(edit->text().trimmed());
}

QString mainReport(const QString& folder)
{
    return QDir(folder).filePath(QStringLiteral("batch_report.html"));
}

} // namespace

BatchScanDialog::BatchScanDialog(const QString& outputRoot, QWidget* parent)
    : QDialog(parent), outputRoot_(QDir::fromNativeSeparators(outputRoot))
{
    setObjectName("batchScanDialog");
    setWindowTitle("Batch scan recordings");
    resize(920, 660);
    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget;
    tabs_->addTab(recordingPage(), "Recordings");
    tabs_->addTab(detectionPage(), "Detection");
    tabs_->addTab(outputPage(outputRoot), "Output");
    const QStringList tabHelp{
        "Choose the folder to search, then the recordings to scan.",
        "What the detector looks for in every selected recording.",
        "Where the batch report goes, and whether clips and evidence are saved.",
    };
    for (int i = 0; i < tabHelp.size(); ++i)
    {
        tabs_->setTabToolTip(i, tabHelp[i]);
        tabs_->setTabWhatsThis(i, tabHelp[i]);
    }
    layout->addWidget(tabs_, 1);

    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(500);
    log_->setMaximumHeight(132);
    log_->setToolTip("The batch scanner's messages: one line for each finished recording, and any warnings or errors.");
    log_->hide();
    layout->addWidget(log_);
    progress_ = new QProgressBar;
    progress_->setToolTip("Recordings finished out of those selected.");
    progress_->hide();
    layout->addWidget(progress_);
    status_ = new QLabel;
    status_->setObjectName("batchStatus");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    auto* buttons = new QHBoxLayout;
    report_ = new QPushButton("Open batch report");
    report_->setObjectName("batchOpenReport");
    report_->setEnabled(false);
    report_->setToolTip("Open the report of the last batch in your browser: overall counts, settings, and a link to "
        "each recording's result.");
    start_ = new QPushButton("Start batch scan");
    start_->setObjectName("batchStartScan");
    start_->setToolTip("Scan the checked recordings with the Detection and Output settings. Available after List "
        "recordings, with at least one recording checked.");
    stop_ = new QPushButton("Stop after this recording");
    stop_->setObjectName("batchStopScan");
    stop_->setToolTip("Finish the recording being scanned, then stop and write the report so far. Resume continues "
        "the batch later.");
    auto* close = new QPushButton("Close");
    close->setToolTip("Close this window. During a scan it asks the scanner to stop after the current recording.");
    buttons->addWidget(report_);
    buttons->addStretch();
    buttons->addWidget(stop_);
    buttons->addWidget(start_);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    for (auto* button : {report_, start_, stop_, close}) button->setAutoDefault(false);
    connect(close, &QPushButton::clicked, this, &BatchScanDialog::reject);
    connect(start_, &QPushButton::clicked, this, &BatchScanDialog::startScan);
    connect(stop_, &QPushButton::clicked, this, &BatchScanDialog::requestStop);
    connect(report_, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(mainReport(runningOutput_))))
            status_->setText("Could not open the batch report.");
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this, &BatchScanDialog::readOutput);
    connect(&process_, &QProcess::readyReadStandardError, this, &BatchScanDialog::readOutput);
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        readOutput();
        finish(job_, code, exit == QProcess::CrashExit ? QStringLiteral("The batch scanner stopped unexpectedly.") : QString());
    });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(job_, -1, QString("Could not start SeleneWatchCli. %1").arg(process_.errorString()));
    });
    applyWatchDefaults();
    updateControls();
    // Feature-24: tool tips double as What's This text and ⓘ links. Shift+F1
    // works here as in the main window.
    addAction(QWhatsThis::createAction(this));
    installControlHelp(this);
}

BatchScanDialog::~BatchScanDialog()
{
    // QProcess may report completion while shutting down its child. A window
    // being destroyed has no UI left to update.
    QObject::disconnect(&process_, nullptr, this, nullptr);
}

QWidget* BatchScanDialog::recordingPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* directory = new QHBoxLayout;
    root_ = new QLineEdit;
    root_->setObjectName("batchInputRoot");
    root_->setPlaceholderText("Root directory containing recordings");
    root_->setAccessibleName("Recording root directory");
    root_->setToolTip("The folder to search for SER and uncompressed AVI recordings. Subfolders are searched too.");
    auto* browse = new QPushButton("Browse…");
    browse->setToolTip("Choose the folder to search, then list its recordings.");
    auto* list = new QPushButton("List recordings");
    list->setObjectName("batchListRecordings");
    list->setToolTip("Search the folder and its subfolders and list each recording's format, duration, size and "
        "frame count. Files that cannot be read show why.");
    browse->setAutoDefault(false);
    list->setAutoDefault(false);
    directory->addWidget(root_, 1);
    directory->addWidget(browse);
    directory->addWidget(list);
    layout->addLayout(directory);
    recordings_ = new QTreeWidget;
    recordings_->setObjectName("batchRecordingTree");
    recordings_->setHeaderLabels({"Folder / recording", "Format", "Duration", "Resolution", "Frames", "Status"});
    recordings_->setToolTip("The recordings found, grouped by folder. Checked recordings are scanned; clear a folder "
        "or file to skip it.");
    const QStringList columnHelp{
        "Check the recordings to scan. Hover over a file name for its full path.",
        "Container, pixel format and significant bits per pixel.",
        "Length from the file's timestamps or frame rate, or from the fallback frame rate on the Output tab.",
        "Frame width × height in pixels.",
        "Number of frames in the file.",
        "Why a file cannot be read, or its result from the last batch: candidates, clips and the K used.",
    };
    for (int col = 0; col < columnHelp.size(); ++col) recordings_->headerItem()->setToolTip(col, columnHelp[col]);
    recordings_->setAlternatingRowColors(true);
    recordings_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int col = 1; col <= 4; ++col) recordings_->header()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    layout->addWidget(recordings_, 1);
    auto* selectionRow = new QHBoxLayout;
    selectionRow->addWidget(new QLabel("Select:"));
    selectAll_ = new QPushButton("All");
    selectAll_->setObjectName("batchSelectAll");
    selectAll_->setToolTip("Check every readable recording.");
    selectNone_ = new QPushButton("None");
    selectNone_->setObjectName("batchSelectNone");
    selectNone_->setToolTip("Clear every recording.");
    selectCandidates_ = new QPushButton("With candidates");
    selectCandidates_->setObjectName("batchSelectCandidates");
    selectCandidates_->setToolTip("Select only recordings that had at least one candidate in the last scan.");
    selectErrors_ = new QPushButton("Errors");
    selectErrors_->setObjectName("batchSelectErrors");
    selectErrors_->setToolTip("Select only recordings that failed in the last scan.");
    for (auto* button : {selectAll_, selectNone_, selectCandidates_, selectErrors_})
    {
        button->setAutoDefault(false);
        selectionRow->addWidget(button);
    }
    selectionRow->addStretch();
    selection_ = new QLabel;
    selectionRow->addWidget(selection_);
    layout->addLayout(selectionRow);

    connect(selectAll_, &QPushButton::clicked, this, [this] { selectPreset(SelectionPreset::All); });
    connect(selectNone_, &QPushButton::clicked, this, [this] { selectPreset(SelectionPreset::None); });
    connect(selectCandidates_, &QPushButton::clicked, this, [this] { selectPreset(SelectionPreset::WithCandidates); });
    connect(selectErrors_, &QPushButton::clicked, this, [this] { selectPreset(SelectionPreset::Errors); });

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, "Choose recording root directory", pathText(root_));
        if (path.isEmpty()) return;
        root_->setText(QDir::toNativeSeparators(path));
        inspect();
    });
    connect(list, &QPushButton::clicked, this, &BatchScanDialog::inspect);
    connect(root_, &QLineEdit::returnPressed, this, &BatchScanDialog::inspect);
    connect(root_, &QLineEdit::textChanged, this, &BatchScanDialog::updateControls);
    selectionTimer_.setSingleShot(true);
    connect(&selectionTimer_, &QTimer::timeout, this, &BatchScanDialog::updateControls);
    connect(recordings_, &QTreeWidget::itemChanged, this, [this] { selectionTimer_.start(); });
    return page;
}

QWidget* BatchScanDialog::detectionPage()
{
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* page = new QWidget;
    scroll->setWidget(page);
    settingsForm_ = new QFormLayout(page);
    auto* form = settingsForm_;
    watch_ = new QComboBox;
    watch_->setObjectName("batchWatch");
    watch_->addItems({"Flashes", "Shadows / crossings"});
    watch_->setToolTip("Flashes looks for pixels brightening on the Moon's dark side. Shadows / crossings looks for "
        "pixels darkening as a plane, bird or the ISS crosses the sunlit Moon. Changing it restores that watch's default settings.");
    form->addRow("Watch", watch_);
    // Feature-112: the three checks for flashes, in the order and the words of the Detection panel.
    const auto explained = [this, form](const QString& text) {
        auto* label = new QLabel(text);
        label->setWordWrap(true);
        form->addRow(label);
        flashTexts_.push_back(label);
    };
    const auto check = [form](const QString& label, bool on) {
        QCheckBox* box = option(form, label, on);
        QFont bold = box->font();
        bold.setBold(true);
        box->setFont(bold);
        return box;
    };
    explained("<b>Standard detection</b><br>Always on. Finds flashes with several bright pixels, also bright and long ones.");
    k_ = number(form, "Sensitivity K", 0.01, 1000000);
    tune_ = option(form, "Auto-tune K for each recording");
    tune_->setObjectName("batchAutoTuneK");
    tune_->setToolTip("Measure how high the noise of each recording reaches, and scan it with a K just above that. Flashes, "
        "satellites and planes in the recording do not raise it. The sensitivity above is used only when the noise cannot be "
        "measured, for example in a very short recording.");
    tunePatch_ = option(form, "Also choose the minimum patch", true);
    tunePatch_->setObjectName("batchAutoTunePatch");
    tunePatch_->setToolTip("Choose the minimum patch (4 to 8 px) with which the faintest flash can trigger, for the noise measured "
        "and the width of a point of light set below. Off keeps the minimum patch you set.");
    tuneSeconds_ = number(form, "Tuning window (s)", 0.1, 3600, 1);
    tuneSeconds_->setValue(20);
    tuneSeconds_->setToolTip("How long the noise is measured after background learning. A shorter recording is measured to its "
        "end; 100 frames are needed.");
    reuseK_ = option(form, "Reuse each recording's K from the last scan");
    reuseK_->setObjectName("batchReuseLastK");
    reuseK_->setToolTip("Scan recordings with the K, and the measured minimum patch, of an earlier scan of this watch, without measuring them again. Other selected recordings still use the settings above.");
    minPixels_ = integer(form, "Minimum patch pixels", 1, std::numeric_limits<int>::max());
    maxPixels_ = integer(form, "Maximum patch pixels", 1, std::numeric_limits<int>::max());
    box_ = number(form, "Maximum box / patch ratio", 1, 1000000);
    oneFrame_ = option(form, "Trigger on one frame");
    enhancedShadows_ = option(form, "Enhanced shadow detection (experimental)");
    stabilize_ = option(form, "Stabilize detection");
    linkShadowOption(enhancedShadows_, stabilize_);
    stabilize_->setToolTip("Aligns each frame to sub-pixel precision inside the detector before looking for events, "
        "following the Moon in nearly the whole picture. The recordings are not changed. Falls back to unstabilized "
        "detection if the lock is lost.");
    warmup_ = option(form, "Learn the initial background", true);
    warmup_->setToolTip("Nothing triggers while the detector learns the background at the start of each recording "
        "(the reference time, at most 15 s). Turn off only for very short test clips.");
    reference_ = number(form, "Background reference time (s)", 0.001, 3600, 3);
    reference_->setToolTip("Time constant for background learning. Lower values follow brightness changes faster.");
    minNoise_ = number(form, "Minimum noise (ADU)", 0.001, 65535, 3);
    minNoise_->setToolTip("Safety floor for each pixel's estimated noise, in the camera's native ADU. Keep it below the "
        "camera's real noise. Raising it above that lowers sensitivity across the whole frame.");
    enhanced_ = check("Enhanced flash detection (experimental)", false);
    explained("For small, sharp flashes: fewer bright pixels than the minimum patch, but the shape of a point of light. "
        "Uses K and the stabilization too.");
    enhanced_->setToolTip("Also check small patches with a pixel above K for a round flash. "
        "May add false triggers and processing time. Raw Bayer frames use standard detection only.");
    flashScore_ = number(form, "Minimum flash score", 0.01, 1000000);
    flashScore_->setToolTip("Lower scores admit more small spots and may add false triggers. K still applies.");
    connect(enhanced_, &QCheckBox::toggled, flashScore_, &QWidget::setEnabled);
    faintSearch_ = check("Faint search (experimental)", true);
    explained("Finds the faintest flashes: it adds up the light of a whole spot and does not use K. It saves a clip "
        "of each and lists its finds in the evidence report.");
    faintSearch_->setObjectName("batchFaintSearch");
    faintSearch_->setToolTip("Also search the whole picture for spots too faint for the detection above, and list them in the "
        "evidence report with small pictures. A find at a new place gets a clip, as on the Output tab. Most are noise until a second telescope confirms one. Needs a mono "
        "recording and Save clips and evidence on the Output tab.");
    pointWidth_ = number(form, "Width of a point of light", 0, 50);
    pointWidth_->setObjectName("batchPointWidth");
    pointWidth_->setDecimals(1);
    pointWidth_->setSingleStep(0.1);
    pointWidth_->setSuffix(" px");
    pointWidth_->setSpecialValueText("Not known");
    pointWidth_->setToolTip("How wide a flash or a star is in these recordings, at half its height. The search for faint flashes "
        "leaves out spots that are much sharper, as sensor hits. Without a width it assumes 5.5 px, "
        "and can leave out real flashes of a sharper picture. The choice of the minimum patch and the evidence report use it too.");
    explained("<b>For all three</b><br>A flash that several checks find is one event. None of them looks at the masked part of the picture, "
        "or at ground that is too bright:");
    brightnessCeiling_ = number(form, "Ignore background brighter than (%)", 0, 100);
    brightnessCeiling_->setToolTip("Pixels whose learned brightness is above this percentage of full scale are not "
        "tested: the sunlit side and the glare by the terminator, where no flash can be seen. Set to 0 to watch at "
        "every brightness.");
    ceilingMargin_ = number(form, "Margin around it (px)", 0, DetectionSettings::kMaxIgnoreMarginPixels, 0);
    ceilingMargin_->setToolTip("Also leave out this many pixels around that area: the glare edge along the sunlit "
        "limb and the horns. Drawn mask shapes are not grown.");
    auto* maskRow = new QHBoxLayout;
    mask_ = new QLineEdit;
    mask_->setObjectName("batchMask");
    mask_->setPlaceholderText("None");
    mask_->setToolTip("Camera pixels left out, such as a clock written into the picture: shapes of x,y corners separated by "
        "spaces, shapes separated by ; (for example 8,8 222,8 222,38 8,38). A text file with the shapes works too. "
        "The mask is the same for every selected recording.");
    auto* drawnMask = new QPushButton("Use drawn mask");
    drawnMask->setObjectName("batchUseDrawnMask");
    drawnMask->setAutoDefault(false);
    drawnMask->setToolTip("Copy the mask that is set for this watch in the main window (Draw mask in the Detection panel). "
        "Play the recording there first, so that the mask fits its picture.");
    maskRow->addWidget(mask_, 1);
    maskRow->addWidget(drawnMask);
    form->addRow("Mask", maskRow);
    connect(drawnMask, &QPushButton::clicked, this, [this] {
        const DetectionMask drawn = savedDetectionSettings(watch_->currentIndex() == 0 ? Watch::MoonFlashes : Watch::MoonShadows).mask;
        mask_->setText(QString::fromStdString(drawn.text()));
        if (drawn.empty()) status_->setText("No mask is set for this watch in the main window.");
    });
    darkening_ = number(form, "Large-darkening frame share (%)", 0, 100);
    darkening_->setToolTip("A frame fires when this share of the pixels falls by K at once: a plane or bird filling "
        "the field. A cloud edge does the same. Set to 0 to use compact shadow patches only.");
    filter_ = option(form, "Filter out lunar edge artifacts");
    filter_->setToolTip("Drop dark patches at the edge of the stabilized view, or that the moving lunar limb or ground "
        "moved by the seeing explains, before they are counted or saved. Turn this off to save and label them for review.");
    connect(watch_, &QComboBox::currentIndexChanged, this, &BatchScanDialog::applyWatchDefaults);
    connect(tune_, &QCheckBox::toggled, this, &BatchScanDialog::updateControls);
    connect(tunePatch_, &QCheckBox::toggled, this, &BatchScanDialog::updateControls);
    connect(reuseK_, &QCheckBox::toggled, this, &BatchScanDialog::updateControls);
    return scroll;
}

QString BatchScanDialog::makeFreshOutputFolder() const
{
    const QDir base(outputRoot_);
    const QString stem = "batches/batch-" + utcStamp(std::chrono::system_clock::now());
    QString candidate = QDir::cleanPath(base.filePath(stem));
    for (int suffix = 2; QFileInfo::exists(candidate); ++suffix)
        candidate = QDir::cleanPath(base.filePath(QString("%1-%2").arg(stem).arg(suffix)));
    return candidate;
}

QWidget* BatchScanDialog::outputPage(const QString& outputRoot)
{
    Q_UNUSED(outputRoot);
    auto* page = new QWidget;
    auto* form = new QFormLayout(page);
    auto* directory = new QHBoxLayout;
    autoOutputPath_ = makeFreshOutputFolder();
    output_ = new QLineEdit(QDir::toNativeSeparators(autoOutputPath_));
    output_->setObjectName("batchOutputFolder");
    output_->setToolTip("Where the batch report, summary files and any clips are written. The default is a new "
        "timestamped folder under your SeleneWatch output folder.");
    auto* browse = new QPushButton("Browse…");
    browse->setToolTip("Choose another output folder.");
    auto* fresh = new QPushButton("New folder");
    fresh->setObjectName("batchNewOutputFolder");
    fresh->setToolTip("Set a fresh timestamped output folder for a new batch run.");
    browse->setAutoDefault(false);
    fresh->setAutoDefault(false);
    directory->addWidget(output_, 1);
    directory->addWidget(browse);
    directory->addWidget(fresh);
    form->addRow("Output folder", directory);
    resume_ = option(form, "Resume an interrupted batch in this folder");
    resume_->setObjectName("batchResume");
    resume_->setToolTip("Use the original recording selection and detection settings.");
    saveClips_ = option(form, "Save clips and evidence");
    saveClips_->setObjectName("batchSaveClips");
    saveClips_->setToolTip("Also write a lossless clip and an evidence report for each candidate. Leave off for a "
        "scan-only batch with reports and candidate counts.");
    clipVideo_ = option(form, "Save the video of each clip (SER)", true);
    clipVideo_->setObjectName("batchClipVideo");
    clipVideo_->setToolTip("Off: each clip keeps its report, pictures and measurements but no SER video, and names the frames of "
        "the recording instead. Saves most of the disk space when a recording has many events. Keep the recording.");
    openReport_ = option(form, "Open report when finished", true);
    openReport_->setObjectName("batchOpenWhenFinished");
    openReport_->setToolTip("Open the batch report in your browser when the batch finishes.");
    const auto capture = defaultCaptureSettings(Watch::MoonFlashes);
    history_ = number(form, "Clip history (s)", 0, 600);
    history_->setValue(capture.historySeconds);
    history_->setToolTip("Seconds of recording kept before each trigger in a saved clip. Capped by the RAM ceiling.");
    post_ = number(form, "Quiet time after trigger (s)", 0.01, 3600);
    post_->setValue(capture.postSeconds);
    post_->setToolTip("A clip continues until the event has been quiet this long.");
    maxPost_ = number(form, "Maximum time after trigger (s)", 0.01, 3600);
    maxPost_->setValue(capture.maxPostSeconds);
    maxPost_->setToolTip("A clip stops this long after the trigger even if the event is still active.");
    lunarSolve_ = option(form, "Try offline lunar plate solving on flash worksheets", true);
    lunarSolve_->setToolTip("Match each flash worksheet's stacked image against the bundled NASA lunar maps to show "
        "the limb, named craters and the flash's selenographic coordinates. Offline. Flashes only, with clips saved.");
    memory_ = integer(form, "RAM ceiling (MiB)", 16, 65536);
    memory_->setValue(static_cast<int>(capture.memoryBytes / (1024 * 1024)));
    memory_->setToolTip("Most RAM the scanner uses for frames: the pre-event history and clips being collected. "
        "History is shortened to fit.");
    reserve_ = integer(form, "Disk reserve for clips (GiB)", 0, 100000);
    reserve_->setValue(static_cast<int>(capture.diskReserveBytes / (uint64_t{1024} * 1024 * 1024)));
    reserve_->setToolTip("A clip is not written when it would leave less than this free on the output drive. Its "
        "candidates are still logged.");
    fps_ = number(form, "Fallback frame rate (fps)", 0.001, 1000000, 3);
    fps_->setValue(30);
    fps_->setToolTip("If a file has no timing information, use this rate for its duration and scan. List the "
        "recordings again after changing it.");
    connect(fps_, &QDoubleSpinBox::valueChanged, this, [this] {
        inspectedRoot_.clear();
        if (job_ == Job::Idle && recordings_->topLevelItemCount())
            status_->setText("List recordings again to apply the new fallback frame rate.");
        updateControls();
    });
    connect(saveClips_, &QCheckBox::toggled, this, &BatchScanDialog::updateControls);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, "Choose batch output folder", pathText(output_));
        if (!path.isEmpty()) output_->setText(QDir::toNativeSeparators(path));
    });
    connect(fresh, &QPushButton::clicked, this, [this] {
        autoOutputPath_ = makeFreshOutputFolder();
        output_->setText(QDir::toNativeSeparators(autoOutputPath_));
        resume_->setChecked(false);
        updateControls();
    });
    return page;
}

void BatchScanDialog::applyWatchDefaults()
{
    const bool flashes = watch_->currentIndex() == 0;
    const auto settings = defaultDetectionSettings(flashes ? Watch::MoonFlashes : Watch::MoonShadows);
    k_->setValue(settings.sigma);
    minPixels_->setValue(settings.minPixels);
    maxPixels_->setValue(settings.patchMaxPixels());
    box_->setValue(settings.patchMaxBoxRatio());
    oneFrame_->setChecked(settings.oneFrame);
    enhanced_->setChecked(settings.enhancedFlashes);
    flashScore_->setEnabled(settings.enhancedFlashes);
    flashScore_->setValue(settings.minFlashScore);
    stabilize_->setChecked(settings.stabilizeDetection);
    enhancedShadows_->setChecked(settings.enhancedShadows);
    warmup_->setChecked(true);
    reference_->setValue(settings.referenceTimeConstantSeconds);
    minNoise_->setValue(settings.minNoiseAdu);
    brightnessCeiling_->setValue(100 * settings.ignoreAboveShare);
    ceilingMargin_->setValue(settings.ignoreMarginPixels);
    darkening_->setValue(100 * settings.darkeningShare);
    filter_->setChecked(settings.filterLunarArtifacts);
    // Feature-45: the patch controls' help names the change the watch looks for.
    const auto explain = [](QWidget* control, const QString& text) {
        control->setToolTip(text);
        control->setWhatsThis(text);
    };
    explain(k_, flashes
        ? "Sensitivity K: a pixel fires when it rises K times its own noise above the learned background. Lower is more "
          "sensitive and gives more false triggers. Auto-tune replaces it with a K measured on each recording."
        : "Sensitivity K: a pixel fires when it falls K times its own noise below the learned background. On sunlit "
          "terrain K 12 or more keeps seeing from triggering. Lower is more sensitive and gives more false triggers. "
          "Auto-tune replaces it with a K measured on each recording.");
    explain(minPixels_, flashes
        ? "The fewest connected firing pixels that count as an event. Raise it to ignore single hot pixels and noise."
        : "The fewest connected darkened pixels that count as a shadow. Raise it to ignore noise and small seeing ripples.");
    explain(maxPixels_, flashes
        ? "The most connected firing pixels an event may have. Larger patches (a seeing ripple across a crater rim, a "
          "cloud) are ignored."
        : "The most connected darkened pixels a shadow may have: a plane or the ISS covers many. Larger patches (a "
          "cloud edge) are ignored.");
    explain(box_, flashes
        ? "Largest allowed bounding-box area divided by the number of pixels in the patch. A compact flash is near 1-2; "
          "a long thin edge is much higher."
        : "Largest allowed bounding-box area divided by the number of pixels in the shadow. A plane's or the ISS's "
          "silhouette is near 1-2; a seeing ripple along a crater rim is much higher.");
    explain(oneFrame_, flashes
        ? "Trigger on a single passing frame. Off requires two consecutive passing frames; a single-frame flash can "
          "then be missed."
        : "Trigger on a single passing frame. Off requires two consecutive passing frames; a shadow seen on one frame "
          "only can then be missed.");
    for (QLabel* text : flashTexts_) settingsForm_->setRowVisible(text, flashes);
    settingsForm_->setRowVisible(tunePatch_, flashes);
    settingsForm_->setRowVisible(enhanced_, flashes);
    settingsForm_->setRowVisible(enhancedShadows_, !flashes);
    settingsForm_->setRowVisible(flashScore_, flashes);
    settingsForm_->setRowVisible(faintSearch_, flashes);
    settingsForm_->setRowVisible(pointWidth_, flashes);
    settingsForm_->setRowVisible(brightnessCeiling_, flashes);
    settingsForm_->setRowVisible(ceilingMargin_, flashes);
    settingsForm_->setRowVisible(darkening_, !flashes);
    settingsForm_->setRowVisible(filter_, !flashes);
    updateControls();
}

void BatchScanDialog::updateControls()
{
    const bool idle = job_ == Job::Idle;
    int readableCount = 0;
    int candidateCount = 0;
    int errorCount = 0;
    for (int i = 0; i < recordings_->topLevelItemCount(); ++i)
    {
        const auto* folder = recordings_->topLevelItem(i);
        for (int j = 0; j < folder->childCount(); ++j)
        {
            const auto* item = folder->child(j);
            if (!item->data(0, kPathRole).isValid()) continue;
            ++readableCount;
            if (item->data(0, kCandidatesRole).toInt() > 0) ++candidateCount;
            const QString lastStatus = item->data(0, kStatusRole).toString();
            if (lastStatus == QStringLiteral("error")) ++errorCount;
        }
    }
    const auto count = selectedRecordings().size();
    selection_->setText(QString("%1 recording(s) selected").arg(count));
    tabs_->setEnabled(idle);
    selectAll_->setEnabled(idle && readableCount > 0);
    selectNone_->setEnabled(idle && readableCount > 0);
    selectCandidates_->setEnabled(idle && candidateCount > 0);
    selectErrors_->setEnabled(idle && errorCount > 0);
    start_->setEnabled(idle && !inspectedRoot_.isEmpty() && pathText(root_) == inspectedRoot_ && count > 0);
    stop_->setEnabled(job_ == Job::Scan && !stopRequested_);
    tuneSeconds_->setEnabled(tune_->isChecked());
    tunePatch_->setEnabled(tune_->isChecked());
    const bool canReuseK = !measuredKs_.isEmpty() && measuredKWatch_ == watch_->currentIndex();
    if (!canReuseK && reuseK_->isChecked())
    {
        const QSignalBlocker blocker(reuseK_);
        reuseK_->setChecked(false);
    }
    reuseK_->setEnabled(canReuseK);
    for (auto* field : {history_, post_, maxPost_}) field->setEnabled(saveClips_->isChecked());
    reserve_->setEnabled(saveClips_->isChecked());
    clipVideo_->setEnabled(saveClips_->isChecked());
    faintSearch_->setEnabled(saveClips_->isChecked());
    pointWidth_->setEnabled(saveClips_->isChecked() || (tune_->isChecked() && tunePatch_->isChecked()));
    lunarSolve_->setEnabled(saveClips_->isChecked() && watch_->currentIndex() == 0);
}

void BatchScanDialog::inspect()
{
    if (job_ != Job::Idle) return;
    const auto root = pathText(root_);
    if (!QFileInfo(root).isDir())
    {
        status_->setText("Choose an existing recording root directory.");
        return;
    }
    inspectedRoot_ = root;
    recordings_->clear();
    measuredKs_.clear();
    measuredKWatch_ = -1;
    {
        const QSignalBlocker blocker(reuseK_);
        reuseK_->setChecked(false);
    }
    status_->setText("Reading recording formats and durations…");
    progress_->setRange(0, 0);
    progress_->show();
    QStringList args{"inspect", QDir(root).absolutePath(), "--recursive", "--fallback-fps", QString::number(fps_->value())};
    if (pathText(output_) != root && !pathText(output_).isEmpty()) args << "--output" << pathText(output_);
    launch(Job::Inspect, args);
}

void BatchScanDialog::showRecordings()
{
    const auto doc = QJsonDocument::fromJson(inspection_);
    if (!doc.object().value("recordings").isArray())
    {
        status_->setText("SeleneWatchCli did not return a recording list.");
        return;
    }
    const QSignalBlocker blocker(recordings_);
    QHash<QString, QTreeWidgetItem*> folders;
    int readableCount = 0;
    for (const auto& entry : doc.object().value("recordings").toArray())
    {
        const auto row = entry.toObject();
        const auto path = row.value("path").toString();
        const auto folder = QFileInfo(row.value("relative_path").toString()).path();
        auto*& group = folders[folder];
        if (!group)
        {
            group = new QTreeWidgetItem(recordings_, {folder == "." ? QStringLiteral("Root folder") : QDir::toNativeSeparators(folder)});
            group->setFlags(group->flags() | Qt::ItemIsAutoTristate | Qt::ItemIsUserCheckable);
            group->setCheckState(0, Qt::Unchecked);
            group->setExpanded(true);
        }
        const bool readable = row.value("readable").toBool();
        QString format = row.value("container").toString();
        if (readable) format += QString(" · %1 · %2-bit").arg(row.value("pixel_format").toString()).arg(row.value("significant_bits").toInt());
        const auto why = row.value("error").toString();
        auto* item = new QTreeWidgetItem(group, {QFileInfo(path).fileName(), format,
            readable ? QString::number(row.value("duration_seconds").toDouble(), 'f', 1) + " s" : QString(),
            readable ? QString("%1 × %2").arg(row.value("width").toInt()).arg(row.value("height").toInt()) : QString(),
            readable ? QString::number(row.value("frames").toInt()) : QString(), why});
        item->setToolTip(0, QDir::toNativeSeparators(path));
        item->setToolTip(5, why);
        if (readable)
        {
            item->setData(0, kPathRole, path);
            item->setCheckState(0, Qt::Checked);
            ++readableCount;
        }
        else item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
    }
    for (auto* group : folders)
    {
        if (group->checkState(0) == Qt::Unchecked)
            group->setFlags(group->flags() & ~Qt::ItemIsUserCheckable);
    }
    status_->setText(readableCount ? "Select the recordings to scan, then check Detection and Output."
                                   : "No readable SER or uncompressed AVI recordings were found.");
}

void BatchScanDialog::selectPreset(SelectionPreset preset)
{
    const QSignalBlocker blocker(recordings_);
    for (int i = 0; i < recordings_->topLevelItemCount(); ++i)
    {
        auto* folder = recordings_->topLevelItem(i);
        for (int j = 0; j < folder->childCount(); ++j)
        {
            auto* item = folder->child(j);
            if (!item->data(0, kPathRole).isValid()) continue;
            bool check = false;
            switch (preset)
            {
            case SelectionPreset::All:
                check = true;
                break;
            case SelectionPreset::None:
                check = false;
                break;
            case SelectionPreset::WithCandidates:
                check = item->data(0, kCandidatesRole).toInt() > 0;
                break;
            case SelectionPreset::Errors:
                check = item->data(0, kStatusRole).toString() == QStringLiteral("error");
                break;
            }
            item->setCheckState(0, check ? Qt::Checked : Qt::Unchecked);
        }
    }
    updateControls();
}

void BatchScanDialog::applyBatchSummary(const QString& summaryPath)
{
    std::map<QString, BatchSummaryRow> byKey;
    QString readError;
    if (!readBatchSummaryRows(summaryPath, byKey, readError)) return;

    if (measuredKWatch_ != runningWatch_)
    {
        measuredKs_.clear();
        measuredKWatch_ = runningWatch_;
    }

    const QSignalBlocker blocker(recordings_);
    for (int i = 0; i < recordings_->topLevelItemCount(); ++i)
    {
        auto* folder = recordings_->topLevelItem(i);
        for (int j = 0; j < folder->childCount(); ++j)
        {
            auto* item = folder->child(j);
            const QString path = item->data(0, kPathRole).toString();
            if (path.isEmpty()) continue;
            const QString key = normalizePathKey(path);
            const auto found = byKey.find(key);
            if (found == byKey.end()) continue;

            const BatchSummaryRow& row = found->second;
            item->setData(0, kStatusRole, row.status);
            item->setData(0, kCandidatesRole, row.candidateCount);

            QString statusText;
            QString tip;
            if (row.status == QStringLiteral("ok"))
            {
                QStringList parts;
                parts << QString("%1 %2").arg(row.candidateCount)
                    .arg(row.candidateCount == 1 ? QStringLiteral("candidate") : QStringLiteral("candidates"));
                if (row.clipsSaved > 0)
                    parts << QString("%1 %2").arg(row.clipsSaved)
                        .arg(row.clipsSaved == 1 ? QStringLiteral("clip") : QStringLiteral("clips"));
                if (row.faintCount > 0) parts << QString("%1 possible faint").arg(row.faintCount);
                if (row.usedK > 0.0)
                    parts << QString("K=%1%2").arg(QString::number(row.usedK, 'g', 6),
                        row.reusedK ? QStringLiteral(" (reused)") : QString());
                if (row.tunedMinPixels > 0) parts << QString("patch %1 px").arg(row.tunedMinPixels);
                statusText = parts.join(QStringLiteral(" · "));
                tip = row.autoTuneNote.isEmpty() ? statusText : row.autoTuneNote;
                if (row.usedK > 0.0)
                {
                    measuredKs_.insert(key, BatchKRow{
                        row.inputPath.isEmpty() ? path : row.inputPath,
                        row.identity,
                        row.usedK,
                        row.tunedMinPixels,
                    });
                }
            }
            else
            {
                statusText = row.error.isEmpty() ? QStringLiteral("Error") : QString("Error: %1").arg(row.error);
                tip = row.error;
            }
            item->setText(5, statusText);
            item->setToolTip(5, tip);
        }
    }
}

QStringList BatchScanDialog::selectedRecordings() const
{
    QStringList paths;
    for (int i = 0; i < recordings_->topLevelItemCount(); ++i)
    {
        const auto* folder = recordings_->topLevelItem(i);
        for (int j = 0; j < folder->childCount(); ++j)
        {
            const auto* item = folder->child(j);
            if (item->checkState(0) == Qt::Checked && item->data(0, Qt::UserRole).isValid())
                paths << item->data(0, Qt::UserRole).toString();
        }
    }
    paths.sort(Qt::CaseSensitive);
    return paths;
}

QStringList BatchScanDialog::detectionArguments() const
{
    const bool flashes = watch_->currentIndex() == 0;
    QStringList args{"--watch", flashes ? "flashes" : "crossings",
        "--k", QString::number(k_->value()), "--min-pixels", QString::number(minPixels_->value()),
        "--max-pixels", QString::number(maxPixels_->value()), "--max-box-ratio", QString::number(box_->value()),
        "--ref-time", QString::number(reference_->value()), "--min-noise-adu", QString::number(minNoise_->value()),
        "--fallback-fps", QString::number(fps_->value()), "--memory-mib", QString::number(memory_->value()),
        oneFrame_->isChecked() ? "--one-frame" : "--two-frame", stabilize_->isChecked() ? "--stabilize" : "--no-stabilize"};
    if (!warmup_->isChecked()) args << "--no-warmup";
    if (const QString mask = mask_->text().trimmed(); !mask.isEmpty()) args << "--mask" << mask;
    if (flashes && enhanced_->isChecked())
        args << "--enhanced-flashes" << "--min-flash-score" << QString::number(flashScore_->value(), 'f', 2);
    if (flashes)
        args << "--ignore-above" << QString::number(brightnessCeiling_->value() / 100)
             << "--ignore-margin" << QString::number(static_cast<int>(ceilingMargin_->value()));
    else
    {
        args << "--darkening-share" << QString::number(darkening_->value() / 100);
        if (enhancedShadows_->isChecked()) args << "--enhanced-shadows";
        if (filter_->isChecked()) args << "--filter-lunar-artifacts";
    }
    if (tune_->isChecked())
    {
        args << "--auto-tune-k" << "--auto-tune-seconds" << QString::number(tuneSeconds_->value());
        if (flashes && tunePatch_->isChecked()) args << "--auto-tune-patch";
    }
    if (saveClips_->isChecked())
    {
        args << "--history-seconds" << QString::number(history_->value()) << "--post-seconds" << QString::number(post_->value())
             << "--max-post-seconds" << QString::number(maxPost_->value()) << "--disk-reserve-gib" << QString::number(reserve_->value());
        if (!flashes || !lunarSolve_->isChecked()) args << "--no-lunar-solve";
        if (!clipVideo_->isChecked()) args << "--no-clip-video";
        if (flashes && faintSearch_->isChecked()) args << "--faint-search";
    }
    else args << "--scan-only";
    if (flashes && pointWidth_->value() > 0 && pointWidth_->isEnabled())
        args << "--point-width" << QString::number(std::max(1.0, pointWidth_->value()));
    return args;
}

void BatchScanDialog::startScan()
{
    if (job_ != Job::Idle || inspectedRoot_ != pathText(root_)) return;
    const auto paths = selectedRecordings();
    if (paths.isEmpty()) return;
    if (minPixels_->value() > maxPixels_->value() || (saveClips_->isChecked() && post_->value() > maxPost_->value()))
    {
        status_->setText("Check that the maximum patch size and maximum clip tail are at least their corresponding minimums.");
        return;
    }
    QString destination = pathText(output_);
    if (destination.isEmpty() || !scratch_.isValid())
    {
        status_->setText("Choose a writable output folder.");
        return;
    }
    const auto selection = QJsonArray::fromStringList(paths);
    const auto inspectDestination = [&](const QString& dirPath, QDir& dirOut, QString& manifestOut,
                                        QString& checkpointOut, bool& hasManifestOut, bool& sameSelectionOut) {
        dirOut = QDir(dirPath);
        manifestOut = dirOut.filePath("batch-inputs.json");
        checkpointOut = dirOut.filePath("batch_summary.json");
        hasManifestOut = QFileInfo::exists(manifestOut);
        sameSelectionOut = false;
        if (hasManifestOut)
        {
            QFile saved(manifestOut);
            sameSelectionOut = saved.open(QIODevice::ReadOnly)
                && QJsonDocument::fromJson(saved.readAll()).array() == selection;
        }
    };
    QDir output;
    QString manifest, checkpoint;
    bool hasManifest = false, sameSelection = false;
    inspectDestination(destination, output, manifest, checkpoint, hasManifest, sameSelection);
    if (!resume_->isChecked())
    {
        const bool alreadyHasBatch = QFileInfo::exists(checkpoint) || QFileInfo::exists(mainReport(destination))
            || (hasManifest && !sameSelection);
        if (alreadyHasBatch && QDir::cleanPath(destination) == QDir::cleanPath(autoOutputPath_))
        {
            // Automatically roll to a fresh timestamped folder when re-running
            // from the default output path so earlier batch results stay intact.
            autoOutputPath_ = makeFreshOutputFolder();
            destination = autoOutputPath_;
            output_->setText(QDir::toNativeSeparators(destination));
            inspectDestination(destination, output, manifest, checkpoint, hasManifest, sameSelection);
        }
        else if (alreadyHasBatch)
        {
            status_->setText("This folder already contains a batch. Click New folder on the Output tab, choose another folder, or select Resume.");
            return;
        }
    }
    if (!QDir().mkpath(destination))
    {
        status_->setText("Choose a writable output folder.");
        return;
    }
    if (resume_->isChecked())
    {
        if (!QFileInfo::exists(checkpoint) || !sameSelection)
        {
            status_->setText("Resume requires the original batch output folder and recording selection.");
            return;
        }
    }
    else if (!hasManifest)
    {
        QSaveFile file(manifest);
        const auto bytes = QJsonDocument(selection).toJson(QJsonDocument::Indented);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        {
            status_->setText("Could not save the selected recording list in the output folder.");
            return;
        }
    }
    QString kFromPath;
    if (reuseK_->isChecked() && !measuredKs_.isEmpty() && measuredKWatch_ == watch_->currentIndex())
    {
        kFromPath = output.filePath("batch-k-from.json");
        if (resume_->isChecked())
        {
            if (!QFileInfo::exists(kFromPath))
            {
                status_->setText("Resume with reused K requires the batch-k-from.json saved in that batch folder.");
                return;
            }
        }
        else
        {
            std::vector<BatchKRow> rows;
            rows.reserve(static_cast<size_t>(measuredKs_.size()));
            for (const BatchKRow& entry : std::as_const(measuredKs_)) rows.push_back(entry);
            QString saveError;
            if (!writeBatchKRows(kFromPath, rows, saveError))
            {
                status_->setText("Could not save the reused K list in the output folder.");
                return;
            }
        }
    }
    runningWatch_ = watch_->currentIndex();
    runningOutput_ = output.absolutePath();
    stopPath_ = scratch_.filePath("stop");
    if (QFileInfo::exists(stopPath_) && !QFile::remove(stopPath_))
    {
        status_->setText("Could not clear the previous stop request.");
        return;
    }
    stopRequested_ = false;
    report_->setEnabled(false);
    log_->clear();
    log_->show();
    progress_->setRange(0, static_cast<int>(paths.size()));
    progress_->setValue(0);
    progress_->show();
    status_->setText("Scanning selected recordings…");
    QStringList args{"scan", "--input-list", manifest, "--output", runningOutput_, "--stop-file", stopPath_};
    args << detectionArguments();
    if (!kFromPath.isEmpty()) args << "--k-from" << kFromPath;
    if (resume_->isChecked()) args << "--resume";
    launch(Job::Scan, args);
}

void BatchScanDialog::requestStop()
{
    if (job_ != Job::Scan || stopRequested_) return;
    QFile marker(stopPath_);
    if (!marker.open(QIODevice::WriteOnly))
    {
        status_->setText("Could not request a stop. The batch is still running.");
        return;
    }
    marker.close();
    stopRequested_ = true;
    status_->setText("Stopping after the current recording finishes.");
    updateControls();
}

void BatchScanDialog::launch(Job job, const QStringList& arguments)
{
    job_ = job;
    inspection_.clear();
    diagnostics_.clear();
    pendingLine_.clear();
    updateControls();
    const auto directory = QDir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_WIN
    const auto executable = directory.filePath("SeleneWatchCli.exe");
#else
    const auto executable = directory.filePath("SeleneWatchCli");
#endif
    process_.start(executable, arguments);
}

void BatchScanDialog::readOutput()
{
    const auto output = process_.readAllStandardOutput();
    const auto errors = process_.readAllStandardError();
    if (job_ == Job::Inspect)
    {
        inspection_ += output;
        diagnostics_ += errors;
        return;
    }
    if (job_ != Job::Scan) return;
    if (!errors.isEmpty()) log_->appendPlainText(QString::fromUtf8(errors).trimmed());
    pendingLine_ += output;
    static const QRegularExpression completed(R"(^\[(\d+)/(\d+)\] )");
    for (auto newline = pendingLine_.indexOf('\n'); newline >= 0; newline = pendingLine_.indexOf('\n'))
    {
        const auto line = QString::fromUtf8(pendingLine_.left(newline)).trimmed();
        pendingLine_.remove(0, newline + 1);
        const auto match = completed.match(line);
        if (match.hasMatch()) progress_->setValue(match.captured(1).toInt());
        log_->appendPlainText(line);
    }
}

void BatchScanDialog::finish(Job job, int code, const QString& error)
{
    job_ = Job::Idle;
    progress_->hide();
    if (job == Job::Inspect)
    {
        if (code == 0 && error.isEmpty()) showRecordings();
        else status_->setText(error.isEmpty() ? QString::fromUtf8(diagnostics_).trimmed() : error);
    }
    else if (job == Job::Scan)
    {
        if (!pendingLine_.isEmpty()) log_->appendPlainText(QString::fromUtf8(pendingLine_));
        applyBatchSummary(QDir(runningOutput_).filePath(QStringLiteral("batch_summary.json")));
        const bool hasReport = QFileInfo::exists(mainReport(runningOutput_));
        report_->setEnabled(hasReport);
        if (!error.isEmpty()) status_->setText(error);
        else if (code == 4) status_->setText("Batch stopped. Completed recordings are available in the report.");
        else if (code == 3) status_->setText("Batch finished. Some recordings need a manual K.");
        else if (code == 0) status_->setText("Batch finished.");
        else status_->setText("Batch finished with errors. See the scanner log for details.");
        if (hasReport && error.isEmpty() && (code == 0 || code == 3) && openReport_->isChecked()) report_->click();
    }
    updateControls();
}

void BatchScanDialog::reject()
{
    if (job_ == Job::Scan)
    {
        requestStop();
        return;
    }
    if (job_ == Job::Inspect)
    {
        process_.kill();
        return;
    }
    QDialog::reject();
}
