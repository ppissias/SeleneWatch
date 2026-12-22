#include "ui/collab_dialog.h"
#include "ui/collab_moon_map.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QBuffer>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QRandomGenerator>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QClipboard>
#include <QtGui/QCloseEvent>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QString sanitizeSiteTag(const ObservingSite& site)
{
    QString raw = QString::fromStdString(site.site).trimmed().toLower();
    if (raw.isEmpty()) return QStringLiteral("my-site");
    QString out;
    for (QChar ch : raw)
    {
        if (ch.isLetterOrNumber()) out.append(ch);
        else if ((ch == QLatin1Char(' ') || ch == QLatin1Char('-') || ch == QLatin1Char('_'))
            && !out.isEmpty() && !out.endsWith(QLatin1Char('-')))
            out.append(QLatin1Char('-'));
    }
    while (out.endsWith(QLatin1Char('-'))) out.chop(1);
    return out.isEmpty() ? QStringLiteral("my-site") : out.left(24);
}

QString formatShortUtcTime(const QString& iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (dt.isValid()) return dt.toUTC().toString(QStringLiteral("HH:mm:ss.zzz"));
    const QDateTime dt2 = QDateTime::fromString(iso, Qt::ISODate);
    if (dt2.isValid()) return dt2.toUTC().toString(QStringLiteral("HH:mm:ss"));
    return iso.right(12);
}

QString formatCoordPair(double latDeg, double lonDeg)
{
    const QChar ns = latDeg >= 0.0 ? QLatin1Char('N') : QLatin1Char('S');
    const QChar ew = lonDeg >= 0.0 ? QLatin1Char('E') : QLatin1Char('W');
    return QStringLiteral("%1°%2, %3°%4")
        .arg(std::abs(latDeg), 0, 'f', 2).arg(ns)
        .arg(std::abs(lonDeg), 0, 'f', 2).arg(ew);
}

QColor tierForeground(CollabEventTier tier, UiTheme theme)
{
    if (theme == UiTheme::NightRed)
    {
        switch (tier)
        {
        case CollabEventTier::ConfirmedMultiSite: return QColor(255, 125, 90);
        case CollabEventTier::RecoveredSupport:   return QColor(235, 130, 85);
        case CollabEventTier::CoLocatedOnly:      return QColor(210, 100, 65);
        case CollabEventTier::SingleSite:         return QColor(180, 75, 75);
        }
    }
    if (theme == UiTheme::System)
    {
        switch (tier)
        {
        case CollabEventTier::ConfirmedMultiSite: return QColor(10, 128, 72);
        case CollabEventTier::RecoveredSupport:   return QColor(3, 105, 161);
        case CollabEventTier::CoLocatedOnly:      return QColor(180, 83, 9);
        case CollabEventTier::SingleSite:         return QColor(37, 99, 235);
        }
    }
    switch (tier)
    {
    case CollabEventTier::ConfirmedMultiSite: return QColor(52, 211, 153);
    case CollabEventTier::RecoveredSupport:   return QColor(56, 189, 248);
    case CollabEventTier::CoLocatedOnly:      return QColor(251, 191, 36);
    case CollabEventTier::SingleSite:         return QColor(147, 197, 253);
    }
    return QColor(147, 197, 253);
}

QString pillCss(const QColor& bg, const QColor& border, const QColor& fg)
{
    return QStringLiteral(
        "QLabel { background:%1; border:1px solid %2; color:%3; border-radius:10px; "
        "padding:3px 10px; font-weight:600; font-size:11px; }")
        .arg(bg.name(QColor::HexArgb), border.name(QColor::HexArgb), fg.name());
}

void styleCompactTable(QTableWidget* tbl)
{
    tbl->setSelectionBehavior(QAbstractItemView::SelectRows);
    tbl->setSelectionMode(QAbstractItemView::SingleSelection);
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tbl->setAlternatingRowColors(true);
    tbl->verticalHeader()->setVisible(false);
    tbl->verticalHeader()->setDefaultSectionSize(25);
    tbl->horizontalHeader()->setStretchLastSection(true);
    tbl->setShowGrid(false);
}

} // namespace

CollabDialog::CollabDialog(std::shared_ptr<LocalLunarSolver> sharedSolver,
    const ObservingSite& site, QWidget* parent, const QString& outputRoot)
    : QDialog(parent, Qt::Window)
    , solver_(std::move(sharedSolver))
    , theme_(currentUiTheme())
    , outputRoot_(outputRoot.trimmed())
    , serverProc_(new CollabServerProcess(this))
    , testFleet_(new CollabTestFleet(this))
    , hostClient_(new CollabClient(this))
    , observerClient_(new CollabClient(this))
{
    setObjectName(QStringLiteral("collabDialog"));
    setWindowTitle(QStringLiteral("Watch Lunar Flashes Together (Experimental) — SeleneWatch"));
    resize(1280, 800);
    setMinimumSize(980, 640);

    buildUi();
    syncObservingSite(site);
    wireSignals();
    installControlHelp(this);
    refreshTheme(theme_);
    refreshAllViews();
}

CollabDialog::~CollabDialog()
{
    if (serverProc_) serverProc_->disconnect(this);
    if (testFleet_) testFleet_->disconnect(this);
    if (hostClient_) hostClient_->disconnect(this);
    if (observerClient_) observerClient_->disconnect(this);
    shutdownAll();
}

void CollabDialog::setOutputRoot(const QString& root)
{
    outputRoot_ = root.trimmed();
}

void CollabDialog::setLocalContextProvider(std::function<CollabLocalContext()> provider)
{
    localContextProvider_ = std::move(provider);
    refreshClientLocalContext();
}

void CollabDialog::setFovProjector(
    std::function<std::optional<QPointF>(double lonDeg, double latDeg, int& frameW, int& frameH)> projector)
{
    fovProjector_ = std::move(projector);
}

void CollabDialog::setRecoveryBridge(CollabRecoveryBridge bridge)
{
    recoveryBridge_ = std::move(bridge);
    syncRecoveryReadiness();
}

void CollabDialog::setRecoveryReadiness(bool monitoringFlashes, bool lunarCoordsLocked)
{
    const bool changed = (monitoringFlashes_ != monitoringFlashes || lunarCoordsLocked_ != lunarCoordsLocked);
    monitoringFlashes_ = monitoringFlashes;
    lunarCoordsLocked_ = lunarCoordsLocked;
    if (changed) syncRecoveryReadiness();
    else refreshClientControls();
}

bool CollabDialog::isRecoveryReady() const
{
    return observerClient_ && observerClient_->isLive()
        && observerClient_->role() == CollabRole::Recover
        && monitoringFlashes_ && lunarCoordsLocked_;
}

uint64_t CollabDialog::recoveryCacheBudgetBytes() const
{
    const double gib = clientCacheLimitSpin_ ? clientCacheLimitSpin_->value() : 5.0;
    return static_cast<uint64_t>(std::llround(std::clamp(gib, 0.5, 50.0) * 1024.0 * 1024.0 * 1024.0));
}

double CollabDialog::recoveryHalfWinSec() const
{
    return clientRecoveryHalfWinSpin_ ? std::clamp(clientRecoveryHalfWinSpin_->value(), 0.5, 2.0) : 1.0;
}

void CollabDialog::syncRecoveryReadiness()
{
    const bool ready = isRecoveryReady();
    if (observerClient_) observerClient_->setAcceptsNotices(ready);
    if (recoveryBridge_.configure) recoveryBridge_.configure(ready, recoveryCacheBudgetBytes());
    refreshClientControls();
}

void CollabDialog::onRecoveryCheckFinished(const CollabRecoveryOutcome& outcome)
{
    if (outcome.result == QStringLiteral("supporting_signal") && outcome.promotedClip && recoveryBridge_.promoteClip)
        recoveryBridge_.promoteClip(*outcome.promotedClip, outcome.promotedLockedSolve);

    if (observerClient_ && observerClient_->isLive() && observerClient_->role() == CollabRole::Recover)
    {
        CollabCheck chk;
        chk.eventId = outcome.eventId;
        chk.result = outcome.result;
        chk.peakSigma = outcome.peakSigma;
        chk.limitSigma = outcome.limitSigma;
        chk.controlMaxSigma = outcome.controlMaxSigma;
        chk.captureUtc = outcome.peakUtc;
        chk.measuredUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
        chk.positionErrorKm = outcome.positionErrorKm;
        chk.reason = outcome.reason;
        observerClient_->postCheck(chk);
    }
    appendBannerNote(QStringLiteral("Recovery check EV-%1: %2 (%3σ, ctrl %4σ%5)")
        .arg(outcome.eventId, outcome.result)
        .arg(outcome.peakSigma, 0, 'f', 1)
        .arg(outcome.controlMaxSigma, 0, 'f', 1)
        .arg(outcome.reason.isEmpty() ? QString() : QStringLiteral(", ") + outcome.reason));
    refreshClientControls();
}

void CollabDialog::syncObservingSite(const ObservingSite& site)
{
    if (clientNicknameEdit_ && clientNicknameEdit_->text().trimmed().isEmpty())
    {
        const QString obs = QString::fromStdString(site.observer).trimmed();
        clientNicknameEdit_->setText(obs.isEmpty() ? QStringLiteral("SeleneWatch-1") : obs);
    }
    if (clientSiteEdit_ && clientSiteEdit_->text().trimmed().isEmpty())
    {
        clientSiteEdit_->setText(sanitizeSiteTag(site));
    }
    if (clientApertureSpin_ && site.apertureMm > 0.0)
    {
        clientApertureSpin_->setValue(std::clamp(static_cast<int>(std::lround(site.apertureMm)), 40, 2000));
    }
}

void CollabDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    root->addWidget(buildHeaderBanner());

    auto* mainSplit = new QSplitter(Qt::Horizontal, this);
    mainSplit->setObjectName(QStringLiteral("collabMainSplitter"));
    mainSplit->setChildrenCollapsible(false);

    // -----------------------------------------------------------------------
    // Left pane: Live Lunar Map + Live Protocol Timeline
    // -----------------------------------------------------------------------
    auto* leftPane = new QWidget(mainSplit);
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    auto* leftSplit = new QSplitter(Qt::Vertical, leftPane);
    leftSplit->setChildrenCollapsible(false);

    // Map card container.
    auto* mapHost = new QWidget(leftSplit);
    auto* mapLayout = new QVBoxLayout(mapHost);
    mapLayout->setContentsMargins(0, 0, 0, 0);
    mapLayout->setSpacing(4);

    auto* mapBar = new QHBoxLayout;
    mapBar->setContentsMargins(0, 0, 0, 0);
    mapBar->setSpacing(8);

    mapPhaseBtn_ = new QToolButton(mapHost);
    mapPhaseBtn_->setObjectName(QStringLiteral("collabMapPhaseBtn"));
    mapPhaseBtn_->setCheckable(true);
    mapPhaseBtn_->setChecked(true);
    mapPhaseBtn_->setText(QStringLiteral("Phase + Earthshine"));
    mapPhaseBtn_->setToolTip(QStringLiteral(
        "Toggle between the real current lunar phase (with subtle earthshine visibility on the dark side) "
        "and the full unshaded NASA LROC albedo map."));
    mapBar->addWidget(mapPhaseBtn_);
    mapBar->addWidget(makeHelpIcon(mapPhaseBtn_, mapHost));

    mapGridCheck_ = new QCheckBox(QStringLiteral("Grid"), mapHost);
    mapGridCheck_->setChecked(true);
    mapGridCheck_->setToolTip(QStringLiteral("Show 30° selenographic latitude and longitude grid lines."));
    mapBar->addWidget(mapGridCheck_);

    mapLandmarksCheck_ = new QCheckBox(QStringLiteral("Landmarks"), mapHost);
    mapLandmarksCheck_->setChecked(true);
    mapLandmarksCheck_->setToolTip(QStringLiteral("Show major IAU/USGS lunar maria and prominent craters."));
    mapBar->addWidget(mapLandmarksCheck_);

    mapErrorCheck_ = new QCheckBox(QStringLiteral("Error circles"), mapHost);
    mapErrorCheck_->setChecked(true);
    mapErrorCheck_->setToolTip(QStringLiteral("Draw each flash report's 95% lunar position uncertainty circle (km)."));
    mapBar->addWidget(mapErrorCheck_);
    mapBar->addStretch();
    mapLayout->addLayout(mapBar);

    moonMap_ = new CollabMoonMapWidget(solver_, mapHost);
    mapLayout->addWidget(moonMap_, 1);

    mapLegendLabel_ = new QLabel(mapHost);
    mapLegendLabel_->setObjectName(QStringLiteral("collabMapLegend"));
    mapLegendLabel_->setTextFormat(Qt::RichText);
    mapLegendLabel_->setAlignment(Qt::AlignCenter);
    mapLayout->addWidget(mapLegendLabel_);

    // Live activity log container.
    auto* feedGroup = new QGroupBox(QStringLiteral("Live Protocol Timeline"), leftSplit);
    auto* feedLayout = new QVBoxLayout(feedGroup);
    feedLayout->setContentsMargins(6, 6, 6, 6);
    activityTable_ = new QTableWidget(0, 3, feedGroup);
    activityTable_->setObjectName(QStringLiteral("collabActivityTable"));
    activityTable_->setHorizontalHeaderLabels({QStringLiteral("UTC"), QStringLiteral("Station"), QStringLiteral("Event / Status")});
    styleCompactTable(activityTable_);
    activityTable_->setColumnWidth(0, 82);
    activityTable_->setColumnWidth(1, 108);
    feedLayout->addWidget(activityTable_);

    leftSplit->addWidget(mapHost);
    leftSplit->addWidget(feedGroup);
    leftSplit->setStretchFactor(0, 68);
    leftSplit->setStretchFactor(1, 32);
    leftLayout->addWidget(leftSplit, 1);

    // -----------------------------------------------------------------------
    // Right pane: Tabbed Live Events / Server / Client / Test Lab
    // -----------------------------------------------------------------------
    tabs_ = new QTabWidget(mainSplit);
    tabs_->setObjectName(QStringLiteral("collabTabs"));
    tabs_->addTab(buildEventsTab(), QStringLiteral("Live Events"));
    tabs_->addTab(buildServerTab(), QStringLiteral("Server (Host)"));
    tabs_->addTab(buildClientTab(), QStringLiteral("Client"));
    tabs_->addTab(buildTestLabTab(), QStringLiteral("Test Lab"));

    mainSplit->addWidget(leftPane);
    mainSplit->addWidget(tabs_);
    mainSplit->setStretchFactor(0, 44);
    mainSplit->setStretchFactor(1, 56);
    mainSplit->setSizes({520, 720});
    root->addWidget(mainSplit, 1);

    // Subtle bottom feedback bar.
    feedbackLabel_ = new QLabel(QStringLiteral("Ready — start hosting a local watch group, join an existing host, or launch the 6-node Test Nodes Lab."), this);
    feedbackLabel_->setObjectName(QStringLiteral("collabFeedbackLabel"));
    feedbackLabel_->setWordWrap(true);
    root->addWidget(feedbackLabel_);
}

QWidget* CollabDialog::buildHeaderBanner()
{
    headerBanner_ = new QWidget(this);
    headerBanner_->setObjectName(QStringLiteral("collabHeaderBanner"));
    auto* lay = new QHBoxLayout(headerBanner_);
    lay->setContentsMargins(12, 8, 12, 8);
    lay->setSpacing(10);

    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(1);
    bannerTitle_ = new QLabel(QStringLiteral("Watch Lunar Flashes Together (Experimental)"), headerBanner_);
    bannerTitle_->setObjectName(QStringLiteral("collabBannerTitle"));
    QFont tf = bannerTitle_->font();
    tf.setPointSizeF(tf.pointSizeF() + 2.5);
    tf.setBold(true);
    bannerTitle_->setFont(tf);

    bannerSubtitle_ = new QLabel(QStringLiteral("Multi-site lunar impact flash coordination · /v1 protocol"), headerBanner_);
    bannerSubtitle_->setObjectName(QStringLiteral("collabBannerSubtitle"));
    titleCol->addWidget(bannerTitle_);
    titleCol->addWidget(bannerSubtitle_);
    lay->addLayout(titleCol);

    lay->addStretch();

    statePill_ = new QLabel(QStringLiteral("● Standby"), headerBanner_);
    statePill_->setObjectName(QStringLiteral("collabStatePill"));
    pillStations_ = new QLabel(QStringLiteral("Stations: 0"), headerBanner_);
    pillConfirmed_ = new QLabel(QStringLiteral("Confirmed: 0"), headerBanner_);
    pillPending_ = new QLabel(QStringLiteral("Single: 0"), headerBanner_);
    pillNotices_ = new QLabel(QStringLiteral("Notices: 0"), headerBanner_);

    lay->addWidget(statePill_);
    lay->addWidget(pillStations_);
    lay->addWidget(pillConfirmed_);
    lay->addWidget(pillPending_);
    lay->addWidget(pillNotices_);

    viewSourceCombo_ = new QComboBox(headerBanner_);
    viewSourceCombo_->setObjectName(QStringLiteral("collabViewSourceCombo"));
    viewSourceCombo_->addItem(QStringLiteral("Map: Auto"), QStringLiteral("auto"));
    viewSourceCombo_->addItem(QStringLiteral("Map: Server view"), QStringLiteral("host"));
    viewSourceCombo_->addItem(QStringLiteral("Map: Client view"), QStringLiteral("client"));
    viewSourceCombo_->setToolTip(QStringLiteral(
        "Choose whether the live lunar map and events view follow the local Host server, "
        "your Client observer connection, or automatically pick whichever is active."));
    lay->addWidget(viewSourceCombo_);
    lay->addWidget(makeHelpIcon(viewSourceCombo_, headerBanner_));
    return headerBanner_;
}

QWidget* CollabDialog::buildEventsTab()
{
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    auto* split = new QSplitter(Qt::Vertical, page);
    split->setChildrenCollapsible(false);

    eventsTable_ = new QTableWidget(0, 8, split);
    eventsTable_->setObjectName(QStringLiteral("collabEventsTable"));
    eventsTable_->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("Status"), QStringLiteral("UTC"),
        QStringLiteral("Coordinates"), QStringLiteral("Sites"), QStringLiteral("Reports"),
        QStringLiteral("Checks"), QStringLiteral("Max σ")
    });
    styleCompactTable(eventsTable_);
    eventsTable_->setColumnWidth(0, 48);
    eventsTable_->setColumnWidth(1, 132);
    eventsTable_->setColumnWidth(2, 78);
    eventsTable_->setColumnWidth(3, 112);
    eventsTable_->setColumnWidth(4, 42);
    eventsTable_->setColumnWidth(5, 52);
    eventsTable_->setColumnWidth(6, 68);

    eventDetail_ = new QTextBrowser(split);
    eventDetail_->setObjectName(QStringLiteral("collabEventDetail"));
    eventDetail_->setOpenExternalLinks(false);
    eventDetail_->setHtml(QStringLiteral(
        "<p style='color:#8899aa;'>Select any flash event above or click a marker on the live lunar map "
        "to inspect individual station reports, timing basis, recovery checks, and any proximity ambiguity links.</p>"));

    split->addWidget(eventsTable_);
    split->addWidget(eventDetail_);
    split->setStretchFactor(0, 56);
    split->setStretchFactor(1, 44);
    lay->addWidget(split, 1);
    return page;
}

QWidget* CollabDialog::buildServerTab()
{
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(8);

    // 1. Server launch & configuration.
    auto* cfgGroup = new QGroupBox(QStringLiteral("Host Watch Server"), page);
    auto* cfgLayout = new QVBoxLayout(cfgGroup);
    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);

    hostGroupNameEdit_ = new QLineEdit(QStringLiteral("Lunar Flash Watch"), cfgGroup);
    hostGroupNameEdit_->setObjectName(QStringLiteral("collabHostGroupName"));
    hostGroupNameEdit_->setToolTip(QStringLiteral("Display name of tonight's collaborative lunar flash watch group."));
    form->addRow(QStringLiteral("Group name"), hostGroupNameEdit_);

    auto* listenRow = new QHBoxLayout;
    hostListenEdit_ = new QLineEdit(QStringLiteral("127.0.0.1:8787"), cfgGroup);
    hostListenEdit_->setObjectName(QStringLiteral("collabHostListen"));
    hostListenEdit_->setToolTip(QStringLiteral(
        "Bind address for the local Go collaboration server. Use 127.0.0.1:8787 for local testing or a tunnel, "
        "127.0.0.1:0 for an automatic free port, or 0.0.0.0:8787 for LAN observers."));
    hostDurationSpin_ = new QSpinBox(cfgGroup);
    hostDurationSpin_->setRange(1, 24);
    hostDurationSpin_->setValue(6);
    hostDurationSpin_->setSuffix(QStringLiteral(" h"));
    hostDurationSpin_->setToolTip(QStringLiteral("How long the watch group stays open before automatic close."));
    hostDbCombo_ = new QComboBox(cfgGroup);
    hostDbCombo_->setObjectName(QStringLiteral("collabHostDbCombo"));
    hostDbCombo_->addItem(QStringLiteral("SQLite file (persistent)"), QStringLiteral("file"));
    hostDbCombo_->addItem(QStringLiteral("In-memory (fast)"), QStringLiteral(":memory:"));
    hostDbCombo_->setToolTip(QStringLiteral(
        "Store group state in a persistent server.sqlite file inside this session's collab/host folder "
        "(default), or in memory for fast temporary runs. No raw video is ever copied into the folder."));
    listenRow->addWidget(hostListenEdit_, 2);
    listenRow->addWidget(new QLabel(QStringLiteral("Duration"), cfgGroup));
    listenRow->addWidget(hostDurationSpin_);
    listenRow->addWidget(hostDbCombo_, 1);
    form->addRow(QStringLiteral("Listen / DB"), listenRow);
    cfgLayout->addLayout(form);

    auto* btnRow = new QHBoxLayout;
    hostStartBtn_ = new QPushButton(QStringLiteral("Start Hosting"), cfgGroup);
    hostStartBtn_->setObjectName(QStringLiteral("collabHostStartBtn"));
    hostStartBtn_->setToolTip(QStringLiteral(
        "Launch SeleneWatchServer.exe and create a new collaborative watch group on the configured address."));
    hostStopBtn_ = new QPushButton(QStringLiteral("Stop Server"), cfgGroup);
    hostStopBtn_->setObjectName(QStringLiteral("collabHostStopBtn"));
    hostStopBtn_->setToolTip(QStringLiteral("Stop the local collaboration server process started by this window."));
    hostCloseGroupBtn_ = new QPushButton(QStringLiteral("Close Group"), cfgGroup);
    hostCloseGroupBtn_->setToolTip(QStringLiteral("Close the active watch group cleanly so no new joins or reports are accepted."));
    hostReportBtn_ = new QPushButton(QStringLiteral("Generate / Open Report"), cfgGroup);
    hostReportBtn_->setObjectName(QStringLiteral("collabHostReportBtn"));
    hostReportBtn_->setToolTip(QStringLiteral(
        "Write offline group_report.html, events.csv, observations.csv, and group_summary.json "
        "inside the host session folder (zero videos copied) and open the report in your browser."));
    hostFolderBtn_ = new QPushButton(QStringLiteral("Open Log Folder"), cfgGroup);
    hostFolderBtn_->setObjectName(QStringLiteral("collabHostFolderBtn"));
    hostFolderBtn_->setToolTip(QStringLiteral("Open this host session's collab log and report folder."));
    btnRow->addWidget(hostStartBtn_);
    btnRow->addWidget(makeHelpIcon(hostStartBtn_, cfgGroup));
    btnRow->addWidget(hostStopBtn_);
    btnRow->addWidget(hostCloseGroupBtn_);
    btnRow->addWidget(hostReportBtn_);
    btnRow->addWidget(hostFolderBtn_);
    btnRow->addStretch();
    cfgLayout->addLayout(btnRow);

    auto* urlRow = new QHBoxLayout;
    hostUrlEdit_ = new QLineEdit(cfgGroup);
    hostUrlEdit_->setReadOnly(true);
    hostUrlEdit_->setPlaceholderText(QStringLiteral("Server URL will appear here once running"));
    hostUrlEdit_->setToolTip(QStringLiteral("Address to share with observers joining this watch group."));
    hostCopyUrlBtn_ = new QPushButton(QStringLiteral("Copy URL"), cfgGroup);
    urlRow->addWidget(new QLabel(QStringLiteral("Server URL"), cfgGroup));
    urlRow->addWidget(hostUrlEdit_, 1);
    urlRow->addWidget(hostCopyUrlBtn_);
    cfgLayout->addLayout(urlRow);

    auto* tunnelRow = new QHBoxLayout;
    const QString cf = CollabServerProcess::findCloudflaredExecutable();
    tunnelStatusLabel_ = new QLabel(cf.isEmpty()
        ? QStringLiteral("Public HTTPS tunnel: cloudflared not found on PATH (LAN / VPN / reverse proxy still work).")
        : QStringLiteral("Public HTTPS tunnel ready (external cloudflared detected)."), cfgGroup);
    tunnelStatusLabel_->setWordWrap(true);
    tunnelToggleBtn_ = new QPushButton(QStringLiteral("Start Quick Tunnel"), cfgGroup);
    tunnelToggleBtn_->setEnabled(false);
    tunnelToggleBtn_->setToolTip(QStringLiteral(
        "Uses your externally installed cloudflared binary to publish an ephemeral trycloudflare.com HTTPS address "
        "pointing at the local collaboration server. SeleneWatch never bundles cloudflared."));
    tunnelRow->addWidget(tunnelStatusLabel_, 1);
    tunnelRow->addWidget(tunnelToggleBtn_);
    tunnelRow->addWidget(makeHelpIcon(tunnelToggleBtn_, cfgGroup));
    cfgLayout->addLayout(tunnelRow);
    lay->addWidget(cfgGroup);

    // 2. Invites & Pending Join Approvals.
    auto* invGroup = new QGroupBox(QStringLiteral("Single-Use Invites && Pending Approvals"), page);
    auto* invLayout = new QVBoxLayout(invGroup);
    auto* invBar = new QHBoxLayout;
    inviteLabelEdit_ = new QLineEdit(invGroup);
    inviteLabelEdit_->setPlaceholderText(QStringLiteral("Optional label (e.g. Observer name)"));
    inviteLabelEdit_->setToolTip(QStringLiteral("Private note attached to this single-use invite code."));
    inviteTtlSpin_ = new QSpinBox(invGroup);
    inviteTtlSpin_->setRange(5, 240);
    inviteTtlSpin_->setValue(60);
    inviteTtlSpin_->setSuffix(QStringLiteral(" min"));
    inviteTtlSpin_->setToolTip(QStringLiteral("Minutes until the unused single-use invite expires."));
    generateInviteBtn_ = new QPushButton(QStringLiteral("Generate Invite"), invGroup);
    generateInviteBtn_->setObjectName(QStringLiteral("collabGenerateInviteBtn"));
    generateInviteBtn_->setToolTip(QStringLiteral(
        "Create a single-use invite code. Each observer redeems one invite and receives a short verification code "
        "that you approve below."));
    invBar->addWidget(inviteLabelEdit_, 1);
    invBar->addWidget(inviteTtlSpin_);
    invBar->addWidget(generateInviteBtn_);
    invBar->addWidget(makeHelpIcon(generateInviteBtn_, invGroup));
    invLayout->addLayout(invBar);

    auto* codeBar = new QHBoxLayout;
    inviteCodeEdit_ = new QLineEdit(invGroup);
    inviteCodeEdit_->setObjectName(QStringLiteral("collabInviteCodeOut"));
    inviteCodeEdit_->setReadOnly(true);
    inviteCodeEdit_->setPlaceholderText(QStringLiteral("Generated single-use invite code"));
    copyInviteBtn_ = new QPushButton(QStringLiteral("Copy Code"), invGroup);
    useInviteInClientBtn_ = new QPushButton(QStringLiteral("Fill Client Tab"), invGroup);
    useInviteInClientBtn_->setToolTip(QStringLiteral("Copy the server URL and this invite code into the Client (Observer) tab for quick local connection."));
    codeBar->addWidget(inviteCodeEdit_, 1);
    codeBar->addWidget(copyInviteBtn_);
    codeBar->addWidget(useInviteInClientBtn_);
    invLayout->addLayout(codeBar);

    pendingJoinsTable_ = new QTableWidget(0, 6, invGroup);
    pendingJoinsTable_->setObjectName(QStringLiteral("collabPendingJoinsTable"));
    pendingJoinsTable_->setHorizontalHeaderLabels({
        QStringLiteral("Nickname"), QStringLiteral("Site"), QStringLiteral("Mode"),
        QStringLiteral("Aperture"), QStringLiteral("Verify Code"), QStringLiteral("Action")
    });
    styleCompactTable(pendingJoinsTable_);
    pendingJoinsTable_->setMaximumHeight(130);
    pendingJoinsTable_->setColumnWidth(4, 92);
    invLayout->addWidget(pendingJoinsTable_);
    lay->addWidget(invGroup);

    // 3. Live Roster.
    auto* rosterGroup = new QGroupBox(QStringLiteral("Approved Group Roster"), page);
    auto* rosterLayout = new QVBoxLayout(rosterGroup);
    hostRosterTable_ = new QTableWidget(0, 7, rosterGroup);
    hostRosterTable_->setObjectName(QStringLiteral("collabHostRosterTable"));
    hostRosterTable_->setHorizontalHeaderLabels({
        QStringLiteral("Station"), QStringLiteral("Site"), QStringLiteral("Mode"),
        QStringLiteral("Aperture"), QStringLiteral("Online"), QStringLiteral("Rep / Chk"), QStringLiteral("Control")
    });
    styleCompactTable(hostRosterTable_);
    rosterLayout->addWidget(hostRosterTable_);
    lay->addWidget(rosterGroup, 1);
    return page;
}

QWidget* CollabDialog::buildClientTab()
{
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(8);

    auto* joinGroup = new QGroupBox(QStringLiteral("Join a Watch Group (Observer)"), page);
    auto* joinLayout = new QVBoxLayout(joinGroup);
    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);

    clientUrlEdit_ = new QLineEdit(QStringLiteral("http://127.0.0.1:8787"), joinGroup);
    clientUrlEdit_->setObjectName(QStringLiteral("collabClientUrl"));
    clientUrlEdit_->setToolTip(QStringLiteral("HTTPS or local HTTP base URL of the host's SeleneWatch collaboration server."));
    form->addRow(QStringLiteral("Server URL"), clientUrlEdit_);

    clientInviteEdit_ = new QLineEdit(joinGroup);
    clientInviteEdit_->setObjectName(QStringLiteral("collabClientInvite"));
    clientInviteEdit_->setPlaceholderText(QStringLiteral("Paste single-use invite code from host"));
    clientInviteEdit_->setToolTip(QStringLiteral("Single-use invite code issued by the watch host."));
    form->addRow(QStringLiteral("Invite code"), clientInviteEdit_);

    auto* idRow = new QHBoxLayout;
    clientNicknameEdit_ = new QLineEdit(joinGroup);
    clientNicknameEdit_->setObjectName(QStringLiteral("collabClientNickname"));
    clientNicknameEdit_->setToolTip(QStringLiteral("Your observer callsign shown to other participants in this watch group."));
    clientSiteEdit_ = new QLineEdit(joinGroup);
    clientSiteEdit_->setObjectName(QStringLiteral("collabClientSite"));
    clientSiteEdit_->setToolTip(QStringLiteral(
        "Coarse site tag (e.g. city or observatory name) used to distinguish independent observing locations without sharing exact GPS coordinates."));
    idRow->addWidget(clientNicknameEdit_, 1);
    idRow->addWidget(new QLabel(QStringLiteral("Site tag"), joinGroup));
    idRow->addWidget(clientSiteEdit_, 1);
    form->addRow(QStringLiteral("Nickname / Site"), idRow);

    auto* roleRow = new QHBoxLayout;
    clientRoleCombo_ = new QComboBox(joinGroup);
    clientRoleCombo_->setObjectName(QStringLiteral("collabClientRole"));
    clientRoleCombo_->addItem(QStringLiteral("Recover — share detections & check alerts"), static_cast<int>(CollabRole::Recover));
    clientRoleCombo_->addItem(QStringLiteral("Compare — share solved detections"), static_cast<int>(CollabRole::Compare));
    clientRoleCombo_->addItem(QStringLiteral("Follow — read-only live map & feed"), static_cast<int>(CollabRole::Follow));
    clientRoleCombo_->setToolTip(QStringLiteral(
        "Follow: view live lunar map and events without sending reports. "
        "Compare: send solved lunar flash reports when Moon Flashes monitoring detects a flash. "
        "Recover: also receive early notices and check nearby frames for faint recoveries."));
    clientApertureSpin_ = new QSpinBox(joinGroup);
    clientApertureSpin_->setRange(40, 2000);
    clientApertureSpin_->setValue(200);
    clientApertureSpin_->setSuffix(QStringLiteral(" mm"));
    clientApertureSpin_->setToolTip(QStringLiteral("Approximate telescope aperture in millimetres (shared to help interpret faint negative checks)."));
    roleRow->addWidget(clientRoleCombo_, 1);
    roleRow->addWidget(new QLabel(QStringLiteral("Aperture"), joinGroup));
    roleRow->addWidget(clientApertureSpin_);
    form->addRow(QStringLiteral("Mode / Optics"), roleRow);

    QSettings settings;
    auto* recRow = new QHBoxLayout;
    clientRecoveryHalfWinSpin_ = new QDoubleSpinBox(joinGroup);
    clientRecoveryHalfWinSpin_->setObjectName(QStringLiteral("collabClientHalfWinSpin"));
    clientRecoveryHalfWinSpin_->setRange(0.5, 2.0);
    clientRecoveryHalfWinSpin_->setSingleStep(0.25);
    clientRecoveryHalfWinSpin_->setDecimals(2);
    clientRecoveryHalfWinSpin_->setValue(std::clamp(settings.value(QStringLiteral("collab/recoveryHalfWinSec"), 1.0).toDouble(), 0.5, 2.0));
    clientRecoveryHalfWinSpin_->setSuffix(QStringLiteral(" s"));
    clientRecoveryHalfWinSpin_->setToolTip(QStringLiteral(
        "Search half-window (+/- seconds) around a partner's reported UTC when checking held frames in Recover mode. "
        "Narrows automatically to +/- 0.25 s when both stations have calibrated timing."));
    clientCacheLimitSpin_ = new QDoubleSpinBox(joinGroup);
    clientCacheLimitSpin_->setObjectName(QStringLiteral("collabClientCacheLimitSpin"));
    clientCacheLimitSpin_->setRange(0.5, 50.0);
    clientCacheLimitSpin_->setSingleStep(0.5);
    clientCacheLimitSpin_->setDecimals(1);
    clientCacheLimitSpin_->setValue(std::clamp(settings.value(QStringLiteral("collab/cacheBudgetGiB"), 5.0).toDouble(), 0.5, 50.0));
    clientCacheLimitSpin_->setSuffix(QStringLiteral(" GiB"));
    clientCacheLimitSpin_->setToolTip(QStringLiteral(
        "Maximum temporary disk space used by <output>/collab_cache/ for raw scratch holds (default 5.0 GiB). "
        "Also respects your Disk reserve and is automatically cleaned on stop/exit. Never touches events/."));
    recRow->addWidget(new QLabel(QStringLiteral("Window ±"), joinGroup));
    recRow->addWidget(clientRecoveryHalfWinSpin_);
    recRow->addWidget(makeHelpIcon(clientRecoveryHalfWinSpin_, joinGroup));
    recRow->addWidget(new QLabel(QStringLiteral("Cache cap"), joinGroup));
    recRow->addWidget(clientCacheLimitSpin_);
    recRow->addWidget(makeHelpIcon(clientCacheLimitSpin_, joinGroup));
    recRow->addStretch();
    form->addRow(QStringLiteral("Recover cache"), recRow);
    joinLayout->addLayout(form);

    auto* optRow = new QHBoxLayout;
    clientShareLiveCheck_ = new QCheckBox(QStringLiteral("Automatically share live Moon Flashes detections"), joinGroup);
    clientShareLiveCheck_->setChecked(true);
    clientShareLiveCheck_->setToolTip(QStringLiteral(
        "When checked and connected in Compare or Recover mode, Moon Flashes detections are shared with the group off the frame path. "
        "Raw frames and local events/ folders are never uploaded or modified."));
    optRow->addWidget(clientShareLiveCheck_);
    optRow->addWidget(makeHelpIcon(clientShareLiveCheck_, joinGroup));
    optRow->addStretch();
    joinLayout->addLayout(optRow);

    auto* actRow = new QHBoxLayout;
    clientJoinBtn_ = new QPushButton(QStringLiteral("Join Group"), joinGroup);
    clientJoinBtn_->setObjectName(QStringLiteral("collabClientJoinBtn"));
    clientJoinBtn_->setToolTip(QStringLiteral("Submit the single-use invite and wait for host approval."));
    clientDisconnectBtn_ = new QPushButton(QStringLiteral("Disconnect"), joinGroup);
    clientDisconnectBtn_->setObjectName(QStringLiteral("collabClientDisconnectBtn"));
    clientReportBtn_ = new QPushButton(QStringLiteral("Generate / Open My Report"), joinGroup);
    clientReportBtn_->setObjectName(QStringLiteral("collabClientReportBtn"));
    clientReportBtn_->setToolTip(QStringLiteral(
        "Write offline client_report.html, my_evidence.csv, and evidence_index.json under collab/client "
        "(linking read-only to your local clips; zero videos copied) and open the report."));
    clientFolderBtn_ = new QPushButton(QStringLiteral("Open Log Folder"), joinGroup);
    clientFolderBtn_->setObjectName(QStringLiteral("collabClientFolderBtn"));
    clientFolderBtn_->setToolTip(QStringLiteral("Open this client session's collab log and report folder."));
    actRow->addWidget(clientJoinBtn_);
    actRow->addWidget(clientDisconnectBtn_);
    actRow->addWidget(clientReportBtn_);
    actRow->addWidget(clientFolderBtn_);
    actRow->addStretch();
    joinLayout->addLayout(actRow);

    verifyCodeBanner_ = new QLabel(joinGroup);
    verifyCodeBanner_->setObjectName(QStringLiteral("collabVerifyBanner"));
    verifyCodeBanner_->setAlignment(Qt::AlignCenter);
    verifyCodeBanner_->setWordWrap(true);
    verifyCodeBanner_->hide();
    joinLayout->addWidget(verifyCodeBanner_);

    clientStatsLabel_ = new QLabel(QStringLiteral("Not connected."), joinGroup);
    clientStatsLabel_->setWordWrap(true);
    joinLayout->addWidget(clientStatsLabel_);

    clientCoordsStatusLabel_ = new QLabel(
        QStringLiteral("Lunar coordinates: Not locked (falls back to early notice + post-clip solve)"), joinGroup);
    clientCoordsStatusLabel_->setObjectName(QStringLiteral("collabClientCoordsStatus"));
    clientCoordsStatusLabel_->setWordWrap(true);
    joinLayout->addWidget(clientCoordsStatusLabel_);

    clientRecoveryStatusLabel_ = new QLabel(
        QStringLiteral("Recovery holds: Standby (requires Recover mode + Monitoring Moon Flashes + locked coordinates)"), joinGroup);
    clientRecoveryStatusLabel_->setObjectName(QStringLiteral("collabClientRecoveryStatus"));
    clientRecoveryStatusLabel_->setWordWrap(true);
    joinLayout->addWidget(clientRecoveryStatusLabel_);
    lay->addWidget(joinGroup);

    // Manual test report sender for quick live verification from Client screen.
    auto* manualGroup = new QGroupBox(QStringLiteral("Send Test Flash Report from This Station"), page);
    auto* mRow = new QHBoxLayout(manualGroup);
    manualLatSpin_ = new QDoubleSpinBox(manualGroup);
    manualLatSpin_->setRange(-85.0, 85.0);
    manualLatSpin_->setValue(18.5);
    manualLatSpin_->setSuffix(QStringLiteral("° lat"));
    manualLatSpin_->setToolTip(QStringLiteral("Selenographic latitude in degrees North (+N / -S)."));
    manualLonSpin_ = new QDoubleSpinBox(manualGroup);
    manualLonSpin_->setRange(-85.0, 85.0);
    manualLonSpin_->setValue(-24.2);
    manualLonSpin_->setSuffix(QStringLiteral("° lon"));
    manualLonSpin_->setToolTip(QStringLiteral("Selenographic longitude in degrees East (+E / -W)."));
    manualSigmaSpin_ = new QDoubleSpinBox(manualGroup);
    manualSigmaSpin_->setRange(4.0, 40.0);
    manualSigmaSpin_->setValue(10.5);
    manualSigmaSpin_->setSuffix(QStringLiteral(" σ"));
    manualSigmaSpin_->setToolTip(QStringLiteral("Reported peak signal-to-noise ratio in sigma."));
    manualSendBtn_ = new QPushButton(QStringLiteral("Send Report"), manualGroup);
    manualSendBtn_->setToolTip(QStringLiteral("Submit a solved test report from this station (Compare or Recover mode only)."));
    mRow->addWidget(manualLatSpin_);
    mRow->addWidget(manualLonSpin_);
    mRow->addWidget(manualSigmaSpin_);
    mRow->addWidget(manualSendBtn_);
    mRow->addWidget(makeHelpIcon(manualSendBtn_, manualGroup));
    lay->addWidget(manualGroup);

    // Live roster seen by Client.
    auto* rosterGroup = new QGroupBox(QStringLiteral("Group Participants (Live Roster)"), page);
    auto* rLay = new QVBoxLayout(rosterGroup);
    clientRosterTable_ = new QTableWidget(0, 6, rosterGroup);
    clientRosterTable_->setObjectName(QStringLiteral("collabClientRosterTable"));
    clientRosterTable_->setHorizontalHeaderLabels({
        QStringLiteral("Station"), QStringLiteral("Site"), QStringLiteral("Mode"),
        QStringLiteral("Aperture"), QStringLiteral("Online"), QStringLiteral("Rep / Chk")
    });
    styleCompactTable(clientRosterTable_);
    rLay->addWidget(clientRosterTable_);
    lay->addWidget(rosterGroup, 1);
    return page;
}

QWidget* CollabDialog::buildTestLabTab()
{
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(8);

    // 1. One-click demo fleet & randomness toggle.
    auto* fleetGroup = new QGroupBox(QStringLiteral("Local Test Fleet (Real SeleneWatchTestNode.exe Processes)"), page);
    auto* fleetLayout = new QVBoxLayout(fleetGroup);

    auto* quickRow = new QHBoxLayout;
    launchDemoFleetBtn_ = new QPushButton(QStringLiteral("Launch 6-Node Demo Fleet"), fleetGroup);
    launchDemoFleetBtn_->setObjectName(QStringLiteral("collabLaunchDemoBtn"));
    launchDemoFleetBtn_->setToolTip(QStringLiteral(
        "Starts the local Go server if not already running, creates single-use invites, launches 6 real "
        "SeleneWatchTestNode.exe processes across Follow, Compare, and Recover modes (5 sites + 1 co-located pair), "
        "and auto-approves them so you can watch live coordination immediately."));
    stopAllNodesBtn_ = new QPushButton(QStringLiteral("Stop All Nodes"), fleetGroup);
    stopAllNodesBtn_->setObjectName(QStringLiteral("collabStopAllNodesBtn"));
    fleetRandomCheck_ = new QCheckBox(QStringLiteral("Random background detections"), fleetGroup);
    fleetRandomCheck_->setChecked(true);
    fleetRandomCheck_->setToolTip(QStringLiteral(
        "Allow running Compare and Recover test nodes to generate occasional randomized solo detections and "
        "solve cancellations with realistic jitter."));
    quickRow->addWidget(launchDemoFleetBtn_);
    quickRow->addWidget(makeHelpIcon(launchDemoFleetBtn_, fleetGroup));
    quickRow->addWidget(stopAllNodesBtn_);
    quickRow->addWidget(fleetRandomCheck_);
    quickRow->addWidget(makeHelpIcon(fleetRandomCheck_, fleetGroup));
    quickRow->addStretch();
    fleetLayout->addLayout(quickRow);

    // Custom single node launcher.
    auto* addRow = new QHBoxLayout;
    testNodeNameEdit_ = new QLineEdit(QStringLiteral("Node-Custom"), fleetGroup);
    testNodeNameEdit_->setToolTip(QStringLiteral("Nickname for the new local test node."));
    testNodeSiteEdit_ = new QLineEdit(QStringLiteral("rhodes"), fleetGroup);
    testNodeSiteEdit_->setToolTip(QStringLiteral("Coarse site_group tag for this simulated observatory."));
    testNodeRoleCombo_ = new QComboBox(fleetGroup);
    testNodeRoleCombo_->addItem(QStringLiteral("recover"), static_cast<int>(CollabRole::Recover));
    testNodeRoleCombo_->addItem(QStringLiteral("compare"), static_cast<int>(CollabRole::Compare));
    testNodeRoleCombo_->addItem(QStringLiteral("follow"), static_cast<int>(CollabRole::Follow));
    testNodeRoleCombo_->setToolTip(QStringLiteral("Protocol mode this simulated node runs."));
    testNodeApertureSpin_ = new QSpinBox(fleetGroup);
    testNodeApertureSpin_->setRange(60, 600);
    testNodeApertureSpin_->setValue(200);
    testNodeApertureSpin_->setSuffix(QStringLiteral(" mm"));
    testNodeRandomSpin_ = new QDoubleSpinBox(fleetGroup);
    testNodeRandomSpin_->setRange(0.0, 120.0);
    testNodeRandomSpin_->setValue(22.0);
    testNodeRandomSpin_->setSuffix(QStringLiteral(" s"));
    testNodeRandomSpin_->setToolTip(QStringLiteral("Mean seconds between random solo detections (0 = manual scenario triggers only)."));
    addTestNodeBtn_ = new QPushButton(QStringLiteral("+ Start Node"), fleetGroup);
    addTestNodeBtn_->setObjectName(QStringLiteral("collabAddTestNodeBtn"));
    addTestNodeBtn_->setToolTip(QStringLiteral(
        "Spawn one additional SeleneWatchTestNode.exe process connected to the running local Host server."));
    addRow->addWidget(testNodeNameEdit_, 2);
    addRow->addWidget(testNodeSiteEdit_, 1);
    addRow->addWidget(testNodeRoleCombo_);
    addRow->addWidget(testNodeApertureSpin_);
    addRow->addWidget(testNodeRandomSpin_);
    addRow->addWidget(addTestNodeBtn_);
    fleetLayout->addLayout(addRow);
    lay->addWidget(fleetGroup);

    // 2. Coordinated live scenario triggers.
    auto* scenGroup = new QGroupBox(QStringLiteral("Live Sky Scenarios (Inject Across Running Test Nodes)"), page);
    auto* scenGrid = new QGridLayout(scenGroup);

    triggerBrightBtn_ = new QPushButton(QStringLiteral("Bright Multi-Site Flash"), scenGroup);
    triggerBrightBtn_->setObjectName(QStringLiteral("collabTriggerBrightBtn"));
    triggerBrightBtn_->setToolTip(QStringLiteral(
        "Inject a bright (11σ) flash on the lunar disk across all running test nodes. Watch early notices appear, "
        "staggered solves finish, and an emerald Confirmed multi-site marker ripple on the lunar map."));

    triggerFaintBtn_ = new QPushButton(QStringLiteral("Faint Flash (Recovery Check)"), scenGroup);
    triggerFaintBtn_->setObjectName(QStringLiteral("collabTriggerFaintBtn"));
    triggerFaintBtn_->setToolTip(QStringLiteral(
        "Inject a faint (7.2σ) flash that only larger-aperture scopes trigger directly, prompting smaller Recover "
        "nodes to inspect held buffers and submit positive_recovered or negative_clear checks."));

    triggerDualBtn_ = new QPushButton(QStringLiteral("Simultaneous Dual Flashes"), scenGroup);
    triggerDualBtn_->setToolTip(QStringLiteral(
        "Inject two simultaneous flashes at distant lunar coordinates 0.25 s apart to verify separate event grouping."));

    triggerCoLocBtn_ = new QPushButton(QStringLiteral("Co-Located Glint (1 Site)"), scenGroup);
    triggerCoLocBtn_->setToolTip(QStringLiteral(
        "Inject a local glint visible only to stations in site_group 'athens' to verify co-located reports stay amber (unconfirmed)."));

    clickInjectMapBtn_ = new QToolButton(scenGroup);
    clickInjectMapBtn_->setObjectName(QStringLiteral("collabClickInjectBtn"));
    clickInjectMapBtn_->setCheckable(true);
    clickInjectMapBtn_->setText(QStringLiteral("Click Moon Map to Inject Flash"));
    clickInjectMapBtn_->setToolTip(QStringLiteral(
        "When active, clicking anywhere on the lunar map injects a coordinated multi-site flash at that exact selenographic coordinate."));

    scenGrid->addWidget(triggerBrightBtn_, 0, 0);
    scenGrid->addWidget(triggerFaintBtn_, 0, 1);
    scenGrid->addWidget(triggerDualBtn_, 1, 0);
    scenGrid->addWidget(triggerCoLocBtn_, 1, 1);
    scenGrid->addWidget(clickInjectMapBtn_, 2, 0, 1, 2);
    lay->addWidget(scenGroup);

    // 3. Live test nodes state table.
    auto* nodesGroup = new QGroupBox(QStringLiteral("Running Local Test Nodes"), page);
    auto* nLay = new QVBoxLayout(nodesGroup);
    testNodesTable_ = new QTableWidget(0, 9, nodesGroup);
    testNodesTable_->setObjectName(QStringLiteral("collabTestNodesTable"));
    testNodesTable_->setHorizontalHeaderLabels({
        QStringLiteral("Node"), QStringLiteral("Site"), QStringLiteral("Mode"),
        QStringLiteral("Conn"), QStringLiteral("State"), QStringLiteral("Holds"),
        QStringLiteral("Rep/Chk"), QStringLiteral("Last Note"), QStringLiteral("Control")
    });
    styleCompactTable(testNodesTable_);
    testNodesTable_->setColumnWidth(0, 95);
    testNodesTable_->setColumnWidth(1, 74);
    testNodesTable_->setColumnWidth(2, 58);
    testNodesTable_->setColumnWidth(3, 76);
    testNodesTable_->setColumnWidth(4, 96);
    testNodesTable_->setColumnWidth(5, 44);
    testNodesTable_->setColumnWidth(6, 56);
    nLay->addWidget(testNodesTable_);
    lay->addWidget(nodesGroup, 1);
    return page;
}

void CollabDialog::wireSignals()
{
    // Map toolbar & interactive links.
    connect(mapPhaseBtn_, &QToolButton::toggled, this, [this](bool shaded) {
        mapPhaseBtn_->setText(shaded ? QStringLiteral("Phase + Earthshine") : QStringLiteral("Full Albedo"));
        moonMap_->setPhaseShaded(shaded);
    });
    connect(mapGridCheck_, &QCheckBox::toggled, moonMap_, &CollabMoonMapWidget::setShowGrid);
    connect(mapLandmarksCheck_, &QCheckBox::toggled, moonMap_, &CollabMoonMapWidget::setShowLandmarks);
    connect(mapErrorCheck_, &QCheckBox::toggled, moonMap_, &CollabMoonMapWidget::setShowErrorCircles);
    connect(moonMap_, &CollabMoonMapWidget::eventSelected, this, [this](const QString& evId) {
        selectedEventId_ = evId;
        refreshEventDetail();
        for (int row = 0; row < eventsTable_->rowCount(); ++row)
        {
            if (eventsTable_->item(row, 0) && eventsTable_->item(row, 0)->data(Qt::UserRole).toString() == evId)
            {
                eventsTable_->selectRow(row);
                break;
            }
        }
    });
    connect(moonMap_, &CollabMoonMapWidget::coordinateClicked, this, [this](double latDeg, double lonDeg) {
        if (testFleet_->runningCount() == 0)
        {
            appendBannerNote(QStringLiteral("Launch test nodes first before clicking the map to inject a flash."), true);
            return;
        }
        testFleet_->triggerSkyFlash(latDeg, lonDeg, 11.2);
        appendBannerNote(QStringLiteral("Injected coordinated sky flash at %1 across %2 test nodes.")
            .arg(formatCoordPair(latDeg, lonDeg)).arg(testFleet_->runningCount()));
    });

    connect(viewSourceCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshAllViews(); });
    connect(eventsTable_, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto rows = eventsTable_->selectionModel()->selectedRows();
        if (rows.isEmpty()) return;
        const int r = rows.first().row();
        if (auto* item = eventsTable_->item(r, 0))
        {
            selectedEventId_ = item->data(Qt::UserRole).toString();
            moonMap_->setSelectedEventId(selectedEventId_);
            refreshEventDetail();
        }
    });
    connect(activityTable_, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (auto* item = activityTable_->item(row, 2))
        {
            const QString evId = item->data(Qt::UserRole).toString();
            if (!evId.isEmpty())
            {
                selectedEventId_ = evId;
                moonMap_->setSelectedEventId(evId);
                refreshEventDetail();
            }
        }
    });

    // Server process signals.
    connect(serverProc_, &CollabServerProcess::started, this, [this](const QString& url, const QString& ver) {
        hostUrlEdit_->setText(url);
        appendBannerNote(QStringLiteral("Local SeleneWatchServer %1 running at %2 — creating group…").arg(ver, url));
        const QString gName = pendingHostGroupName_.trimmed().isEmpty()
            ? QStringLiteral("Lunar Flash Watch") : pendingHostGroupName_.trimmed();
        const QString closes = QDateTime::currentDateTimeUtc()
            .addSecs(std::max(1, pendingHostDurationHrs_) * 3600)
            .toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ"));
        hostClient_->createGroup(url, gName, closes);
        refreshServerControls();
    });
    connect(serverProc_, &CollabServerProcess::failed, this, [this](const QString& err) {
        launchDemoAfterHostReady_ = false;
        appendBannerNote(err, true);
        refreshServerControls();
    });
    connect(serverProc_, &CollabServerProcess::stopped, this, [this] {
        finalizeHostSession(false);
        hostClient_->disconnectSession();
        hostUrlEdit_->clear();
        refreshServerControls();
        refreshAllViews();
    });
    connect(serverProc_, &CollabServerProcess::tunnelUrlReady, this, [this](const QString& pubUrl) {
        hostUrlEdit_->setText(pubUrl);
        tunnelStatusLabel_->setText(QStringLiteral("Public HTTPS tunnel live: %1").arg(pubUrl));
        tunnelToggleBtn_->setText(QStringLiteral("Stop Quick Tunnel"));
        appendBannerNote(QStringLiteral("Public quick tunnel active: %1").arg(pubUrl));
    });
    connect(serverProc_, &CollabServerProcess::tunnelStopped, this, [this](const QString& note) {
        if (!serverProc_->localUrl().isEmpty()) hostUrlEdit_->setText(serverProc_->localUrl());
        tunnelStatusLabel_->setText(note);
        tunnelToggleBtn_->setText(QStringLiteral("Start Quick Tunnel"));
    });

    // Host client signals.
    connect(hostClient_, &CollabClient::groupCreated, this, [this](const CollabCreateGroupResult& res) {
        hostLogger_.appendRecord(QStringLiteral("group_created"), QJsonObject{
            {QStringLiteral("group_id"), res.groupId},
            {QStringLiteral("name"), res.name},
            {QStringLiteral("closes_utc"), res.closesUtc},
        });
        appendBannerNote(QStringLiteral("Hosting watch group \"%1\" (%2)").arg(res.name, serverProc_->localUrl()));
        refreshServerControls();
        refreshAllViews();
        if (launchDemoAfterHostReady_)
        {
            launchDemoAfterHostReady_ = false;
            spawnDemoFleetOnActiveHost();
        }
    });
    connect(hostClient_, &CollabClient::inviteCreated, this, [this](const CollabInviteResult& inv) {
        inviteCodeEdit_->setText(inv.inviteCode);
    });
    connect(hostClient_, &CollabClient::pendingJoinsUpdated, this, [this](const QList<CollabPendingJoin>& joins) {
        // Auto-approve local Test Lab nodes that we just spawned.
        for (const auto& j : joins)
        {
            if (autoApproveNicknames_.contains(j.nickname))
            {
                autoApproveNicknames_.remove(j.nickname);
                hostClient_->approveJoin(j.joinId, true);
            }
        }
        refreshHostTables();
    });
    connect(hostClient_, &CollabClient::snapshotUpdated, this, [this] { refreshAllViews(); });
    connect(hostClient_, &CollabClient::connectionStateChanged, this, [this](CollabConnectionState state, const QString&) {
        if (state == CollabConnectionState::Closed)
            finalizeHostSession(false);
        refreshAllViews();
        refreshServerControls();
    });
    connect(hostClient_, &CollabClient::eventUpdated, this, [this](const QString& evId, bool confirmed) {
        hostLogger_.appendRecord(QStringLiteral("event_updated"), QJsonObject{
            {QStringLiteral("event_id"), evId},
            {QStringLiteral("confirmed"), confirmed},
        });
        if (activeViewClient() == hostClient_)
            moonMap_->pulseEvent(evId, confirmed);
        refreshAllViews();
    });
    connect(hostClient_, &CollabClient::activityAdded, this, [this] {
        if (activeViewClient() == hostClient_) refreshActivityTable();
    });
    connect(hostClient_, &CollabClient::errorOccurred, this, [this](const QString& msg) { appendBannerNote(msg, true); });

    // Observer client signals.
    connect(observerClient_, &CollabClient::joinSubmitted, this, [this](const CollabJoinSubmitted& sub) {
        verifyCodeBanner_->setText(QStringLiteral(
            "Waiting for host approval — verification code:  %1").arg(sub.verificationCode));
        verifyCodeBanner_->show();
        refreshClientControls();
        refreshAllViews();
    });
    connect(observerClient_, &CollabClient::joinApproved, this, [this](const CollabJoinStatus& st) {
        verifyCodeBanner_->hide();
        checkedOrScheduledEvents_.clear();
        clientHasSimulatedNodes_ = (testFleet_ && testFleet_->runningCount() > 0);
        ensureClientLoggerStarted();
        clientLogger_.appendRecord(QStringLiteral("join_approved"), QJsonObject{
            {QStringLiteral("group_id"), st.groupId},
            {QStringLiteral("station_id"), st.stationId},
            {QStringLiteral("role"), collabRoleToString(st.role)},
        });
        syncRecoveryReadiness();
        appendBannerNote(QStringLiteral("Joined watch group as %1 (%2)").arg(collabRoleLabel(st.role), st.stationId));
        refreshClientControls();
        refreshAllViews();
    });
    connect(observerClient_, &CollabClient::joinRejected, this, [this] {
        verifyCodeBanner_->hide();
        appendBannerNote(QStringLiteral("Join request was rejected or expired."), true);
        refreshClientControls();
        refreshAllViews();
    });
    auto syncClientSnapshot = [this] {
        if (!clientLogger_.isActive()) return;
        refreshClientLocalContext();
        int fw = 0;
        int fh = 0;
        std::function<std::optional<QPointF>(double, double)> proj;
        if (fovProjector_)
        {
            (void)fovProjector_(0.0, 0.0, fw, fh);
            proj = [this](double lonDeg, double latDeg) {
                int w = 0;
                int h = 0;
                return fovProjector_(lonDeg, latDeg, w, h);
            };
        }
        clientLogger_.syncEventsFromSnapshot(
            observerClient_->snapshot(), observerClient_->stationId(), proj, fw, fh);
    };
    connect(observerClient_, &CollabClient::localReportAcknowledged, this,
        [this](const QString& obsId, const QString& eventId, bool ambiguous, const QStringList& relatedEventIds) {
            clientLogger_.recordReportAck(obsId, eventId, ambiguous, relatedEventIds);
        });
    connect(observerClient_, &CollabClient::localMessageAccepted, this,
        [this](const QString& kind, const QJsonObject& payload, const QJsonObject& ack) {
            if (!clientLogger_.isActive()) return;
            if (kind == QStringLiteral("check"))
            {
                const QString evId = payload.value(QStringLiteral("event_id")).toString(
                    ack.value(QStringLiteral("event_id")).toString());
                clientLogger_.recordCheckSent(
                    evId,
                    payload.value(QStringLiteral("result")).toString(),
                    payload.value(QStringLiteral("peak_sigma")).toDouble(),
                    payload.value(QStringLiteral("limit_sigma")).toDouble(),
                    payload.value(QStringLiteral("control_max_sigma")).toDouble());
            }
            else if (kind == QStringLiteral("notice") || kind == QStringLiteral("notice_cancel"))
            {
                clientLogger_.appendRecord(QStringLiteral("local_") + kind + QStringLiteral("_accepted"), QJsonObject{
                    {QStringLiteral("observation_id"), payload.value(QStringLiteral("observation_id")).toString()},
                    {QStringLiteral("event_id"), ack.value(QStringLiteral("event_id")).toString()},
                });
            }
        });
    connect(observerClient_, &CollabClient::snapshotUpdated, this, [this, syncClientSnapshot] {
        syncClientSnapshot();
        refreshAllViews();
        refreshClientControls();
    });
    connect(observerClient_, &CollabClient::connectionStateChanged, this, [this](CollabConnectionState state, const QString&) {
        if (state == CollabConnectionState::Live)
        {
            ensureClientLoggerStarted();
            syncRecoveryReadiness();
        }
        else if (state == CollabConnectionState::Closed || state == CollabConnectionState::Revoked)
        {
            syncRecoveryReadiness();
            finalizeClientSession();
        }
        refreshAllViews();
        refreshClientControls();
    });
    connect(observerClient_, &CollabClient::remoteNoticeReceived, this, [this](const CollabNotice& n) {
        if (!isRecoveryReady() || !recoveryBridge_.requestNoticeHold) return;
        QDateTime capDt = QDateTime::fromString(n.captureUtc.trimmed(), Qt::ISODateWithMs);
        if (!capDt.isValid()) capDt = QDateTime::fromString(n.captureUtc.trimmed(), Qt::ISODate);
        if (!capDt.isValid()) return;
        QDateTime expDt = QDateTime::fromString(n.expiresUtc.trimmed(), Qt::ISODateWithMs);
        if (!expDt.isValid()) expDt = QDateTime::fromString(n.expiresUtc.trimmed(), Qt::ISODate);
        if (!expDt.isValid()) expDt = QDateTime::currentDateTimeUtc().addSecs(120);
        const auto capTp = std::chrono::system_clock::time_point{std::chrono::milliseconds{capDt.toUTC().toMSecsSinceEpoch()}};
        const auto expTp = std::chrono::system_clock::time_point{std::chrono::milliseconds{expDt.toUTC().toMSecsSinceEpoch()}};
        const QString ownerKey = n.stationId + QLatin1Char(':') + n.observationId;
        (void)recoveryBridge_.requestNoticeHold(ownerKey, capTp, expTp, recoveryHalfWinSec());
        refreshClientControls();
    });
    connect(observerClient_, &CollabClient::remoteNoticeCancelled, this, [this](const QString& stationId, const QString& obsId) {
        if (recoveryBridge_.cancelNoticeHold)
            recoveryBridge_.cancelNoticeHold(stationId + QLatin1Char(':') + obsId);
        refreshClientControls();
    });
    connect(observerClient_, &CollabClient::remoteReportReceived, this, [this](const QString& eventId, const CollabReport& rep) {
        if (!isRecoveryReady() || !recoveryBridge_.requestRecoveryCheck) return;
        if (rep.stationId == observerClient_->stationId() || eventId.isEmpty()) return;
        if (checkedOrScheduledEvents_.contains(eventId)) return;

        // Rule 2: skip duplicate recovery check if we already reported or checked any related event.
        const CollabSnapshot& snap = observerClient_->snapshot();
        const int idx = snap.findEventIndex(eventId);
        if (idx >= 0)
        {
            const CollabEvent& ev = snap.events[idx];
            for (const auto& r : ev.reports)
                if (r.stationId == observerClient_->stationId()) return;
            if (ev.checks.contains(observerClient_->stationId())) return;
            for (const QString& rel : ev.relatedEventIds)
            {
                if (checkedOrScheduledEvents_.contains(rel)) return;
                const int ridx = snap.findEventIndex(rel);
                if (ridx >= 0)
                {
                    const CollabEvent& rev = snap.events[ridx];
                    for (const auto& r : rev.reports)
                        if (r.stationId == observerClient_->stationId()) return;
                    if (rev.checks.contains(observerClient_->stationId())) return;
                }
            }
        }

        QDateTime capDt = QDateTime::fromString(rep.captureUtc.trimmed(), Qt::ISODateWithMs);
        if (!capDt.isValid()) capDt = QDateTime::fromString(rep.captureUtc.trimmed(), Qt::ISODate);
        if (!capDt.isValid()) return;

        checkedOrScheduledEvents_.insert(eventId);
        CollabRecoveryRequest req;
        req.eventId = eventId;
        req.senderStationId = rep.stationId;
        req.observationId = rep.observationId;
        req.captureUtc = std::chrono::system_clock::time_point{std::chrono::milliseconds{capDt.toUTC().toMSecsSinceEpoch()}};
        req.latitudeDeg = rep.latitudeDeg;
        req.longitudeDeg = rep.longitudeDeg;
        req.positionErrorKm = std::max(2.0, rep.positionErrorKm);
        req.exposureMs = std::max(1.0, rep.exposureMs);
        req.senderTimeBasis = rep.timeBasis;
        req.localTimeBasis = QStringLiteral("host_arrival_estimated");
        req.configuredHalfWinSec = recoveryHalfWinSec();
        req.controlSpanSec = 1.5;
        req.apertureMm = clientApertureSpin_ ? clientApertureSpin_->value() : 200;

        // Rule 7: wait for post-event search + control window on fresh immediate reports.
        const qint64 readyAtMs = capDt.toUTC().toMSecsSinceEpoch()
            + static_cast<qint64>(std::llround((req.configuredHalfWinSec + req.controlSpanSec + 0.5) * 1000.0));
        const qint64 delayMs = readyAtMs - QDateTime::currentMSecsSinceEpoch();
        if (delayMs > 50 && delayMs <= 12000)
        {
            QTimer::singleShot(static_cast<int>(delayMs), this, [this, req = std::move(req)]() mutable {
                if (isRecoveryReady() && recoveryBridge_.requestRecoveryCheck)
                    recoveryBridge_.requestRecoveryCheck(std::move(req));
            });
        }
        else
        {
            recoveryBridge_.requestRecoveryCheck(std::move(req));
        }
    });
    connect(clientRecoveryHalfWinSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [](double v) {
        QSettings().setValue(QStringLiteral("collab/recoveryHalfWinSec"), v);
    });
    connect(clientCacheLimitSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        QSettings().setValue(QStringLiteral("collab/cacheBudgetGiB"), v);
        syncRecoveryReadiness();
    });
    connect(observerClient_, &CollabClient::eventUpdated, this, [this, syncClientSnapshot](const QString& evId, bool confirmed) {
        if (clientLogger_.isActive())
        {
            syncClientSnapshot();
            clientLogger_.appendRecord(QStringLiteral("event_updated"), QJsonObject{
                {QStringLiteral("event_id"), evId},
                {QStringLiteral("confirmed"), confirmed},
            });
        }
        if (activeViewClient() == observerClient_)
            moonMap_->pulseEvent(evId, confirmed);
        refreshAllViews();
    });
    connect(observerClient_, &CollabClient::activityAdded, this, [this] {
        if (activeViewClient() == observerClient_) refreshActivityTable();
    });
    connect(observerClient_, &CollabClient::errorOccurred, this, [this](const QString& msg) { appendBannerNote(msg, true); });

    // Server tab buttons.
    connect(hostStartBtn_, &QPushButton::clicked, this, &CollabDialog::onStartHostingClicked);
    connect(hostStopBtn_, &QPushButton::clicked, this, &CollabDialog::onStopServerClicked);
    connect(hostCloseGroupBtn_, &QPushButton::clicked, this, &CollabDialog::onCloseGroupClicked);
    connect(hostReportBtn_, &QPushButton::clicked, this, [this] {
        writeHostReportWithExport(true, hostClient_->isLive());
    });
    connect(hostFolderBtn_, &QPushButton::clicked, this, [this] {
        openLocalPath(hostLogger_.sessionDir());
    });
    connect(hostCopyUrlBtn_, &QPushButton::clicked, this, [this] {
        if (!hostUrlEdit_->text().isEmpty())
        {
            QGuiApplication::clipboard()->setText(hostUrlEdit_->text());
            appendBannerNote(QStringLiteral("Copied server URL to clipboard."));
        }
    });
    connect(tunnelToggleBtn_, &QPushButton::clicked, this, &CollabDialog::onQuickTunnelClicked);
    connect(generateInviteBtn_, &QPushButton::clicked, this, &CollabDialog::onGenerateInviteClicked);
    connect(copyInviteBtn_, &QPushButton::clicked, this, [this] {
        if (!inviteCodeEdit_->text().isEmpty())
        {
            QGuiApplication::clipboard()->setText(inviteCodeEdit_->text());
            appendBannerNote(QStringLiteral("Copied single-use invite code to clipboard."));
        }
    });
    connect(useInviteInClientBtn_, &QPushButton::clicked, this, [this] {
        if (!hostUrlEdit_->text().isEmpty()) clientUrlEdit_->setText(hostUrlEdit_->text());
        if (!inviteCodeEdit_->text().isEmpty()) clientInviteEdit_->setText(inviteCodeEdit_->text());
        tabs_->setCurrentIndex(2);
    });

    // Client tab buttons.
    connect(clientJoinBtn_, &QPushButton::clicked, this, &CollabDialog::onJoinGroupClicked);
    connect(clientDisconnectBtn_, &QPushButton::clicked, this, &CollabDialog::onDisconnectClientClicked);
    connect(clientReportBtn_, &QPushButton::clicked, this, [this] { (void)generateClientReportNow(true); });
    connect(clientFolderBtn_, &QPushButton::clicked, this, [this] { openLocalPath(clientLogger_.sessionDir()); });
    connect(manualSendBtn_, &QPushButton::clicked, this, &CollabDialog::onSendManualReportClicked);

    // Test Nodes Lab buttons & fleet signals.
    connect(launchDemoFleetBtn_, &QPushButton::clicked, this, &CollabDialog::onLaunchDemoFleetClicked);
    connect(stopAllNodesBtn_, &QPushButton::clicked, this, [this] {
        testFleet_->stopAll();
        appendBannerNote(QStringLiteral("Stopped all local test nodes."));
    });
    connect(fleetRandomCheck_, &QCheckBox::toggled, testFleet_, &CollabTestFleet::setAllRandomEnabled);
    connect(addTestNodeBtn_, &QPushButton::clicked, this, &CollabDialog::onAddCustomTestNodeClicked);
    connect(triggerBrightBtn_, &QPushButton::clicked, this, &CollabDialog::onInjectBrightFlash);
    connect(triggerFaintBtn_, &QPushButton::clicked, this, &CollabDialog::onInjectFaintFlash);
    connect(triggerDualBtn_, &QPushButton::clicked, this, &CollabDialog::onInjectDualFlashes);
    connect(triggerCoLocBtn_, &QPushButton::clicked, this, &CollabDialog::onInjectCoLocatedGlint);
    connect(clickInjectMapBtn_, &QToolButton::toggled, moonMap_, &CollabMoonMapWidget::setClickInjectMode);
    connect(testFleet_, &CollabTestFleet::nodesChanged, this, &CollabDialog::refreshTestNodesTable);
    connect(testFleet_, &CollabTestFleet::errorOccurred, this, [this](const QString& err) { appendBannerNote(err, true); });
}

CollabClient* CollabDialog::activeViewClient() const
{
    const QString pref = viewSourceCombo_ ? viewSourceCombo_->currentData().toString() : QStringLiteral("auto");
    if (pref == QStringLiteral("host")) return hostClient_;
    if (pref == QStringLiteral("client")) return observerClient_;
    // Auto: prefer observer if live/waiting and host isn't active, or host when hosting.
    if (observerClient_->isLive() && !hostClient_->isLive()) return observerClient_;
    if (hostClient_->isLive()) return hostClient_;
    if (observerClient_->connectionState() != CollabConnectionState::Offline) return observerClient_;
    return hostClient_;
}

void CollabDialog::refreshTheme(UiTheme theme)
{
    theme_ = theme;
    const bool nightRed = (theme == UiTheme::NightRed);
    const bool light = (theme == UiTheme::System);

    if (headerBanner_)
    {
        headerBanner_->setStyleSheet(nightRed
            ? QStringLiteral("#collabHeaderBanner { background:#240808; border:1px solid #6b1b1b; border-radius:8px; }")
            : (light
                ? QStringLiteral("#collabHeaderBanner { background:#eef3f9; border:1px solid #c3d0e0; border-radius:8px; }")
                : QStringLiteral("#collabHeaderBanner { background:#18212f; border:1px solid #2b3b52; border-radius:8px; }")));
    }
    if (bannerTitle_)
    {
        bannerTitle_->setStyleSheet(nightRed
            ? QStringLiteral("color:#ff9e9e;")
            : (light ? QStringLiteral("color:#162235;") : QStringLiteral("color:#eef4fc;")));
    }
    if (bannerSubtitle_)
    {
        bannerSubtitle_->setStyleSheet(nightRed
            ? QStringLiteral("color:#b34c4c;")
            : (light ? QStringLiteral("color:#4b5d73;") : QStringLiteral("color:#8ea4bf;")));
    }
    if (verifyCodeBanner_)
    {
        verifyCodeBanner_->setStyleSheet(nightRed
            ? QStringLiteral("background:#3d0e0e; border:1px solid #b33838; color:#ff9e9e; padding:8px; border-radius:6px; font-weight:700;")
            : QStringLiteral("background:#1e3a5f; border:1px solid #3b82f6; color:#e0f2fe; padding:8px; border-radius:6px; font-weight:700;"));
    }
    if (mapLegendLabel_)
    {
        const QString cConf = tierForeground(CollabEventTier::ConfirmedMultiSite, theme).name();
        const QString cRec  = tierForeground(CollabEventTier::RecoveredSupport, theme).name();
        const QString cCol  = tierForeground(CollabEventTier::CoLocatedOnly, theme).name();
        const QString cSin  = tierForeground(CollabEventTier::SingleSite, theme).name();
        mapLegendLabel_->setText(QStringLiteral(
            "<span style='font-size:11px;'>"
            "<span style='color:%1;'><b>●</b> Confirmed (≥2 sites)</span> &nbsp;&nbsp;"
            "<span style='color:%2;'><b>●</b> +Recovery</span> &nbsp;&nbsp;"
            "<span style='color:%3;'><b>●</b> Co-located</span> &nbsp;&nbsp;"
            "<span style='color:%4;'><b>●</b> Single-site</span> &nbsp;&nbsp;"
            "<span style='color:%3;'><b>┄</b> Ambiguous link</span>"
            "</span>").arg(cConf, cRec, cCol, cSin));
    }
    if (hostStartBtn_) hostStartBtn_->setStyleSheet(primaryActionStyle(theme));
    if (hostStopBtn_) hostStopBtn_->setStyleSheet(stopActionStyle(theme));
    if (clientJoinBtn_) clientJoinBtn_->setStyleSheet(primaryActionStyle(theme));
    if (launchDemoFleetBtn_) launchDemoFleetBtn_->setStyleSheet(primaryActionStyle(theme));

    if (moonMap_) moonMap_->refreshTheme(theme);
    refreshHeaderStats();
    refreshEventsTable();
}

void CollabDialog::refreshAllViews()
{
    CollabClient* view = activeViewClient();
    if (moonMap_ && view)
        moonMap_->setSnapshot(view->snapshot());
    refreshHeaderStats();
    refreshEventsTable();
    refreshEventDetail();
    refreshActivityTable();
    refreshHostTables();
    refreshClientRoster();
    refreshTestNodesTable();
    emit statusBadgeChanged(statusBadgeText(), isActiveSession());
}

void CollabDialog::refreshHeaderStats()
{
    const CollabClient* view = activeViewClient();
    const CollabSnapshot& snap = view->snapshot();
    const bool nightRed = (theme_ == UiTheme::NightRed);

    int online = 0;
    for (const auto& m : snap.roster)
        if (m.online) ++online;
    int confirmed = 0;
    int single = 0;
    for (const auto& ev : snap.events)
    {
        if (ev.tier() == CollabEventTier::ConfirmedMultiSite) ++confirmed;
        else ++single;
    }

    const bool hostLive = hostClient_->isLive();
    const bool cliLive = observerClient_->isLive();
    QString modeText = QStringLiteral("● Standby");
    QColor stateCol(130, 145, 165);
    if (hostLive && cliLive)
    {
        modeText = QStringLiteral("● Hosting + Observing");
        stateCol = tierForeground(CollabEventTier::ConfirmedMultiSite, theme_);
    }
    else if (hostLive)
    {
        modeText = QStringLiteral("● Hosting Server");
        stateCol = tierForeground(CollabEventTier::ConfirmedMultiSite, theme_);
    }
    else if (cliLive)
    {
        modeText = QStringLiteral("● Connected (%1)").arg(collabRoleToString(observerClient_->role()));
        stateCol = tierForeground(CollabEventTier::RecoveredSupport, theme_);
    }
    else if (observerClient_->connectionState() == CollabConnectionState::WaitingApproval)
    {
        modeText = QStringLiteral("● Waiting Approval");
        stateCol = tierForeground(CollabEventTier::CoLocatedOnly, theme_);
    }
    else if (observerClient_->connectionState() == CollabConnectionState::Reconnecting
        || hostClient_->connectionState() == CollabConnectionState::Reconnecting)
    {
        modeText = QStringLiteral("● Reconnecting…");
        stateCol = tierForeground(CollabEventTier::CoLocatedOnly, theme_);
    }
    else if (observerClient_->connectionState() == CollabConnectionState::Revoked)
    {
        modeText = QStringLiteral("● Revoked");
        stateCol = QColor(239, 68, 68);
    }

    if (bannerSubtitle_)
    {
        if (!snap.group.name.isEmpty())
            bannerSubtitle_->setText(QStringLiteral("%1 · cursor #%2 · %3")
                .arg(snap.group.name).arg(snap.cursor).arg(view->baseUrl()));
        else
            bannerSubtitle_->setText(QStringLiteral("Multi-site lunar impact flash coordination · /v1 protocol"));
    }

    const QColor pillBg = nightRed ? QColor(50, 14, 14, 210)
        : (theme_ == UiTheme::System ? QColor(255, 255, 255, 235) : QColor(22, 33, 48, 220));
    const QColor pillBorder = nightRed ? QColor(115, 32, 32)
        : (theme_ == UiTheme::System ? QColor(185, 200, 218) : QColor(56, 78, 108));
    const QColor pillFg = nightRed ? QColor(240, 130, 118)
        : (theme_ == UiTheme::System ? QColor(30, 41, 59) : QColor(218, 232, 248));

    statePill_->setText(modeText);
    statePill_->setStyleSheet(pillCss(pillBg, stateCol, stateCol));

    pillStations_->setText(QStringLiteral("Stations: %1/%2").arg(online).arg(snap.roster.size()));
    pillStations_->setStyleSheet(pillCss(pillBg, pillBorder, pillFg));

    const QColor confCol = confirmed > 0 ? tierForeground(CollabEventTier::ConfirmedMultiSite, theme_) : pillFg;
    pillConfirmed_->setText(QStringLiteral("Confirmed: %1").arg(confirmed));
    pillConfirmed_->setStyleSheet(pillCss(pillBg, confirmed > 0 ? confCol : pillBorder, confCol));

    pillPending_->setText(QStringLiteral("Other: %1").arg(single));
    pillPending_->setStyleSheet(pillCss(pillBg, pillBorder, pillFg));

    const int nNotices = snap.activeNotices.size();
    const QColor notCol = nNotices > 0 ? tierForeground(CollabEventTier::CoLocatedOnly, theme_) : pillFg;
    pillNotices_->setText(QStringLiteral("Notices: %1").arg(nNotices));
    pillNotices_->setStyleSheet(pillCss(pillBg, nNotices > 0 ? notCol : pillBorder, notCol));
}

void CollabDialog::refreshEventsTable()
{
    if (!eventsTable_) return;
    const CollabSnapshot& snap = activeViewClient()->snapshot();

    // Sort newest first by eventId descending (IDs are sequential).
    QList<CollabEvent> sorted = snap.events;
    std::sort(sorted.begin(), sorted.end(), [](const CollabEvent& a, const CollabEvent& b) {
        return a.eventId.toLongLong() > b.eventId.toLongLong();
    });

    if (selectedEventId_.isEmpty() && !sorted.isEmpty())
    {
        selectedEventId_ = sorted.first().eventId;
        if (moonMap_) moonMap_->setSelectedEventId(selectedEventId_);
    }
    const QSignalBlocker block(eventsTable_);
    eventsTable_->setRowCount(sorted.size());
    int selectedRow = -1;
    for (int i = 0; i < sorted.size(); ++i)
    {
        const CollabEvent& ev = sorted[i];
        const CollabEventTier tier = ev.tier();
        const QColor fg = tierForeground(tier, theme_);

        auto* idItem = new QTableWidgetItem(QStringLiteral("#%1").arg(ev.eventId));
        idItem->setData(Qt::UserRole, ev.eventId);
        QString statusText = ev.tierLabel();
        if (ev.ambiguous) statusText += QStringLiteral(" ⚠");
        auto* statusItem = new QTableWidgetItem(statusText);
        statusItem->setForeground(fg);
        QFont f = statusItem->font();
        if (tier == CollabEventTier::ConfirmedMultiSite) f.setBold(true);
        statusItem->setFont(f);

        auto* utcItem = new QTableWidgetItem(formatShortUtcTime(ev.earliestCaptureUtc()));
        auto* coordItem = new QTableWidgetItem(formatCoordPair(ev.meanLatitudeDeg(), ev.meanLongitudeDeg()));
        auto* siteItem = new QTableWidgetItem(QString::number(ev.distinctReportingSites().size()));
        siteItem->setTextAlignment(Qt::AlignCenter);
        auto* repItem = new QTableWidgetItem(QString::number(ev.reports.size()));
        repItem->setTextAlignment(Qt::AlignCenter);
        auto* chkItem = new QTableWidgetItem(QStringLiteral("+%1 / -%2 / ?%3")
            .arg(ev.effectivePositiveChecks())
            .arg(ev.effectiveNegativeChecks())
            .arg(ev.effectiveInconclusiveChecks()));
        chkItem->setTextAlignment(Qt::AlignCenter);
        auto* sigItem = new QTableWidgetItem(QStringLiteral("%1σ").arg(ev.maxPeakSigma(), 0, 'f', 1));
        sigItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        eventsTable_->setItem(i, 0, idItem);
        eventsTable_->setItem(i, 1, statusItem);
        eventsTable_->setItem(i, 2, utcItem);
        eventsTable_->setItem(i, 3, coordItem);
        eventsTable_->setItem(i, 4, siteItem);
        eventsTable_->setItem(i, 5, repItem);
        eventsTable_->setItem(i, 6, chkItem);
        eventsTable_->setItem(i, 7, sigItem);

        if (ev.eventId == selectedEventId_) selectedRow = i;
    }
    if (selectedRow >= 0) eventsTable_->selectRow(selectedRow);
}

void CollabDialog::refreshEventDetail()
{
    if (!eventDetail_) return;
    const CollabSnapshot& snap = activeViewClient()->snapshot();
    const int idx = snap.findEventIndex(selectedEventId_);
    if (idx < 0)
    {
        if (snap.events.isEmpty())
        {
            eventDetail_->setHtml(QStringLiteral(
                "<p style='color:#8899aa;'>No flash events yet. Start hosting or join a group, or use the "
                "<b>Test Nodes Lab</b> tab to launch a 6-node fleet and inject simulated lunar flashes.</p>"));
        }
        return;
    }

    const CollabEvent& ev = snap.events[idx];
    const QColor col = tierForeground(ev.tier(), theme_);
    QString html;
    html += QStringLiteral("<h3 style='margin:2px 0; color:%1;'>Event #%2 — %3</h3>")
        .arg(col.name(), ev.eventId.toHtmlEscaped(), ev.tierLabel().toHtmlEscaped());
    html += QStringLiteral("<p style='margin:2px 0 6px 0;'><b>Position:</b> %1 (±%2 km 95%) &nbsp;|&nbsp; "
        "<b>Distinct reporting sites:</b> %3 &nbsp;|&nbsp; <b>Max SNR:</b> %4σ</p>")
        .arg(formatCoordPair(ev.meanLatitudeDeg(), ev.meanLongitudeDeg()).toHtmlEscaped())
        .arg(ev.representativeErrorKm(), 0, 'f', 1)
        .arg(ev.distinctReportingSites().size())
        .arg(ev.maxPeakSigma(), 0, 'f', 1);

    if (ev.ambiguous && !ev.relatedEventIds.isEmpty())
    {
        html += QStringLiteral("<p style='color:#f59e0b; margin:4px 0;'><b>⚠ Ambiguous proximity link:</b> "
            "Related event(s) #%1 were kept separate by strict clique matching and require human review.</p>")
            .arg(ev.relatedEventIds.join(QStringLiteral(", #")).toHtmlEscaped());
    }

    html += QStringLiteral("<p style='margin:6px 0 2px 0;'><b>Station Reports (%1):</b></p><ul>").arg(ev.reports.size());
    QSet<QString> repStations;
    for (const auto& r : ev.reports)
    {
        repStations.insert(r.stationId);
        html += QStringLiteral("<li><b>%1</b> (%2) — %3 UTC [%4] at %5 (±%6 km) · <b>%7σ</b> · %8 frames (%9 ms)</li>")
            .arg(r.nickname.toHtmlEscaped(), r.siteGroup.toHtmlEscaped(),
                formatShortUtcTime(r.captureUtc).toHtmlEscaped(),
                r.timeBasis.toHtmlEscaped(),
                formatCoordPair(r.latitudeDeg, r.longitudeDeg).toHtmlEscaped())
            .arg(r.positionErrorKm, 0, 'f', 1)
            .arg(r.peakSigma, 0, 'f', 1)
            .arg(r.frameCount)
            .arg(r.durationMs, 0, 'f', 0);
    }
    html += QStringLiteral("</ul>");

    if (!ev.checks.isEmpty())
    {
        html += QStringLiteral("<p style='margin:6px 0 2px 0;'><b>Recovery Checks (%1 total, %2 effective):</b></p><ul>")
            .arg(ev.checks.size())
            .arg(ev.effectivePositiveChecks() + ev.effectiveNegativeChecks() + ev.effectiveInconclusiveChecks());
        for (auto it = ev.checks.cbegin(); it != ev.checks.cend(); ++it)
        {
            const CollabCheck& c = it.value();
            const bool superseded = repStations.contains(c.stationId);
            QString extra;
            if (c.result == QStringLiteral("supporting_signal"))
                extra = QStringLiteral(" (%1σ recovered, control max %2σ)")
                    .arg(c.peakSigma, 0, 'f', 1).arg(c.controlMaxSigma, 0, 'f', 1);
            else if (c.result == QStringLiteral("checked_negative"))
                extra = QStringLiteral(" (peak %1σ, limit %2σ)")
                    .arg(c.peakSigma, 0, 'f', 1).arg(c.limitSigma > 0.0 ? c.limitSigma : 4.3, 0, 'f', 1);
            else if (!c.reason.isEmpty())
                extra = QStringLiteral(" (%1)").arg(c.reason.toHtmlEscaped());
            html += QStringLiteral("<li><b>%1</b> (%2) — <code>%3</code>%4%5</li>")
                .arg(c.nickname.toHtmlEscaped(), c.siteGroup.toHtmlEscaped(),
                    c.result.toHtmlEscaped(), extra,
                    superseded ? QStringLiteral(" <i>[superseded by station's own report]</i>") : QString());
        }
        html += QStringLiteral("</ul>");
    }
    eventDetail_->setHtml(html);
}

void CollabDialog::refreshActivityTable()
{
    if (!activityTable_) return;
    const auto& log = activeViewClient()->activityLog();
    const int showCount = std::min(static_cast<int>(log.size()), 120);
    activityTable_->setRowCount(showCount);
    for (int i = 0; i < showCount; ++i)
    {
        // Newest at top.
        const CollabActivityItem& item = log[log.size() - 1 - i];
        auto* tItem = new QTableWidgetItem(item.utc.toString(QStringLiteral("HH:mm:ss.zzz")));
        auto* sItem = new QTableWidgetItem(item.stationLabel);
        auto* mItem = new QTableWidgetItem(item.summary);
        mItem->setData(Qt::UserRole, item.eventId);

        if (item.kind == QStringLiteral("confirmed"))
        {
            const QColor c = tierForeground(CollabEventTier::ConfirmedMultiSite, theme_);
            mItem->setForeground(c);
            QFont f = mItem->font();
            f.setBold(true);
            mItem->setFont(f);
        }
        else if (item.kind == QStringLiteral("warning"))
        {
            mItem->setForeground(tierForeground(CollabEventTier::CoLocatedOnly, theme_));
        }
        else if (item.kind == QStringLiteral("check"))
        {
            mItem->setForeground(tierForeground(CollabEventTier::RecoveredSupport, theme_));
        }
        activityTable_->setItem(i, 0, tItem);
        activityTable_->setItem(i, 1, sItem);
        activityTable_->setItem(i, 2, mItem);
    }
}

void CollabDialog::refreshHostTables()
{
    if (!pendingJoinsTable_ || !hostRosterTable_) return;

    const auto& joins = hostClient_->pendingJoins();
    pendingJoinsTable_->setRowCount(joins.size());
    for (int i = 0; i < joins.size(); ++i)
    {
        const CollabPendingJoin& j = joins[i];
        pendingJoinsTable_->setItem(i, 0, new QTableWidgetItem(j.nickname));
        pendingJoinsTable_->setItem(i, 1, new QTableWidgetItem(j.siteGroup));
        pendingJoinsTable_->setItem(i, 2, new QTableWidgetItem(collabRoleToString(j.role)));
        pendingJoinsTable_->setItem(i, 3, new QTableWidgetItem(QStringLiteral("%1 mm").arg(j.apertureMm)));
        auto* vc = new QTableWidgetItem(j.verificationCode);
        QFont vf = vc->font();
        vf.setBold(true);
        vc->setFont(vf);
        pendingJoinsTable_->setItem(i, 4, vc);

        auto* cell = new QWidget(pendingJoinsTable_);
        auto* h = new QHBoxLayout(cell);
        h->setContentsMargins(2, 1, 2, 1);
        h->setSpacing(4);
        auto* okBtn = new QPushButton(QStringLiteral("Approve"), cell);
        auto* noBtn = new QPushButton(QStringLiteral("Reject"), cell);
        const QString jid = j.joinId;
        connect(okBtn, &QPushButton::clicked, this, [this, jid] { hostClient_->approveJoin(jid, true); });
        connect(noBtn, &QPushButton::clicked, this, [this, jid] { hostClient_->approveJoin(jid, false); });
        h->addWidget(okBtn);
        h->addWidget(noBtn);
        pendingJoinsTable_->setCellWidget(i, 5, cell);
    }

    const auto& roster = hostClient_->snapshot().roster;
    hostRosterTable_->setRowCount(roster.size());
    for (int i = 0; i < roster.size(); ++i)
    {
        const CollabRosterMember& m = roster[i];
        hostRosterTable_->setItem(i, 0, new QTableWidgetItem(m.nickname));
        hostRosterTable_->setItem(i, 1, new QTableWidgetItem(m.siteGroup));
        hostRosterTable_->setItem(i, 2, new QTableWidgetItem(collabRoleToString(m.role)));
        hostRosterTable_->setItem(i, 3, new QTableWidgetItem(QStringLiteral("%1 mm").arg(m.apertureMm)));
        auto* onItem = new QTableWidgetItem(m.online ? QStringLiteral("● Online") : QStringLiteral("○ Idle"));
        onItem->setForeground(m.online ? tierForeground(CollabEventTier::ConfirmedMultiSite, theme_) : QColor(140, 150, 165));
        hostRosterTable_->setItem(i, 4, onItem);
        hostRosterTable_->setItem(i, 5, new QTableWidgetItem(QStringLiteral("%1 / %2").arg(m.reportCount).arg(m.checkCount)));

        auto* revBtn = new QPushButton(QStringLiteral("Revoke"), hostRosterTable_);
        const QString sid = m.stationId;
        connect(revBtn, &QPushButton::clicked, this, [this, sid] { hostClient_->revokeMember(sid); });
        hostRosterTable_->setCellWidget(i, 6, revBtn);
    }
}

void CollabDialog::refreshClientRoster()
{
    if (!clientRosterTable_) return;
    const auto& roster = observerClient_->snapshot().roster;
    clientRosterTable_->setRowCount(roster.size());
    for (int i = 0; i < roster.size(); ++i)
    {
        const CollabRosterMember& m = roster[i];
        clientRosterTable_->setItem(i, 0, new QTableWidgetItem(m.nickname));
        clientRosterTable_->setItem(i, 1, new QTableWidgetItem(m.siteGroup));
        clientRosterTable_->setItem(i, 2, new QTableWidgetItem(collabRoleToString(m.role)));
        clientRosterTable_->setItem(i, 3, new QTableWidgetItem(QStringLiteral("%1 mm").arg(m.apertureMm)));
        auto* onItem = new QTableWidgetItem(m.online ? QStringLiteral("● Online") : QStringLiteral("○ Idle"));
        onItem->setForeground(m.online ? tierForeground(CollabEventTier::ConfirmedMultiSite, theme_) : QColor(140, 150, 165));
        clientRosterTable_->setItem(i, 4, onItem);
        clientRosterTable_->setItem(i, 5, new QTableWidgetItem(QStringLiteral("%1 / %2").arg(m.reportCount).arg(m.checkCount)));
    }
}

void CollabDialog::refreshTestNodesTable()
{
    if (!testNodesTable_) return;
    const auto nodes = testFleet_->nodes();
    testNodesTable_->setRowCount(nodes.size());
    for (int i = 0; i < nodes.size(); ++i)
    {
        const CollabTestNodeStatus& n = nodes[i];
        auto prettyConn = [](const QString& raw, bool paused) {
            if (paused) return QStringLiteral("Paused");
            if (raw == QStringLiteral("LONG_POLLING") || raw == QStringLiteral("ONLINE_POLLING")
                || raw == QStringLiteral("LIVE"))
                return QStringLiteral("● Live");
            if (raw == QStringLiteral("WAITING_APPROVAL")) return QStringLiteral("Waiting");
            if (raw == QStringLiteral("REVOKED")) return QStringLiteral("Revoked");
            return raw;
        };
        auto prettyObs = [](const QString& raw) {
            if (raw == QStringLiteral("IDLE_MONITORING")) return QStringLiteral("Monitoring");
            if (raw == QStringLiteral("FOLLOWING")) return QStringLiteral("Following");
            if (raw == QStringLiteral("LOCAL_SOLVING")) return QStringLiteral("Solving…");
            if (raw == QStringLiteral("RECOVERY_CHECK")) return QStringLiteral("Checking…");
            return raw;
        };
        testNodesTable_->setItem(i, 0, new QTableWidgetItem(n.nickname));
        testNodesTable_->setItem(i, 1, new QTableWidgetItem(n.siteGroup));
        testNodesTable_->setItem(i, 2, new QTableWidgetItem(collabRoleToString(n.role)));
        const QString connText = prettyConn(n.connState, n.netPaused);
        auto* connItem = new QTableWidgetItem(connText);
        if (n.netPaused) connItem->setForeground(tierForeground(CollabEventTier::CoLocatedOnly, theme_));
        else if (connText.startsWith(QStringLiteral("●"))) connItem->setForeground(tierForeground(CollabEventTier::ConfirmedMultiSite, theme_));
        testNodesTable_->setItem(i, 3, connItem);
        testNodesTable_->setItem(i, 4, new QTableWidgetItem(prettyObs(n.obsState)));
        testNodesTable_->setItem(i, 5, new QTableWidgetItem(QString::number(n.holds)));
        testNodesTable_->setItem(i, 6, new QTableWidgetItem(QStringLiteral("%1/%2").arg(n.reportsSent).arg(n.checksSent)));
        testNodesTable_->setItem(i, 7, new QTableWidgetItem(n.lastNote));

        auto* cell = new QWidget(testNodesTable_);
        auto* h = new QHBoxLayout(cell);
        h->setContentsMargins(2, 1, 2, 1);
        h->setSpacing(3);
        auto* netBtn = new QPushButton(n.netPaused ? QStringLiteral("Resume") : QStringLiteral("Pause"), cell);
        auto* stopBtn = new QPushButton(QStringLiteral("Stop"), cell);
        const QString nid = n.nodeId;
        const bool paused = n.netPaused;
        connect(netBtn, &QPushButton::clicked, this, [this, nid, paused] {
            testFleet_->setNodeNetworkPaused(nid, !paused);
        });
        connect(stopBtn, &QPushButton::clicked, this, [this, nid] {
            testFleet_->stopNode(nid);
        });
        h->addWidget(netBtn);
        h->addWidget(stopBtn);
        testNodesTable_->setCellWidget(i, 8, cell);
    }

    const bool hasNodes = testFleet_->runningCount() > 0;
    stopAllNodesBtn_->setEnabled(hasNodes);
    triggerBrightBtn_->setEnabled(hasNodes);
    triggerFaintBtn_->setEnabled(hasNodes);
    triggerDualBtn_->setEnabled(hasNodes);
    triggerCoLocBtn_->setEnabled(hasNodes);
}

void CollabDialog::refreshServerControls()
{
    const bool running = serverProc_->isRunning();
    const bool hostReady = hostClient_->isLive() && !hostClient_->snapshot().group.closed;
    hostStartBtn_->setEnabled(!running);
    hostStopBtn_->setEnabled(running);
    hostCloseGroupBtn_->setEnabled(hostReady);
    hostReportBtn_->setEnabled(hostClient_->isLive() || !hostLogger_.sessionDir().isEmpty());
    hostFolderBtn_->setEnabled(!hostLogger_.sessionDir().isEmpty() && QDir(hostLogger_.sessionDir()).exists());
    generateInviteBtn_->setEnabled(hostReady);
    tunnelToggleBtn_->setEnabled(running && !CollabServerProcess::findCloudflaredExecutable().isEmpty());
}

void CollabDialog::refreshClientControls()
{
    const auto st = observerClient_->connectionState();
    const bool busy = (st != CollabConnectionState::Offline && st != CollabConnectionState::Revoked
        && st != CollabConnectionState::Closed);
    clientJoinBtn_->setEnabled(!busy);
    clientDisconnectBtn_->setEnabled(st != CollabConnectionState::Offline);
    clientReportBtn_->setEnabled(observerClient_->isLive() || !clientLogger_.sessionDir().isEmpty());
    clientFolderBtn_->setEnabled(!clientLogger_.sessionDir().isEmpty() && QDir(clientLogger_.sessionDir()).exists());

    const bool canReport = observerClient_->isLive() && observerClient_->role() != CollabRole::Follow;
    manualSendBtn_->setEnabled(canReport);

    if (observerClient_->isLive())
    {
        clientStatsLabel_->setText(QStringLiteral(
            "Connected as %1 (%2 · %3) · cursor #%4 · sent %5 notices, %6 reports, %7 checks")
            .arg(observerClient_->nickname(), collabRoleToString(observerClient_->role()),
                observerClient_->stationId())
            .arg(observerClient_->snapshot().cursor)
            .arg(observerClient_->localNoticesSent())
            .arg(observerClient_->localReportsSent())
            .arg(observerClient_->localChecksSent()));
    }
    else
    {
        clientStatsLabel_->setText(QStringLiteral("Status: %1")
            .arg(CollabClient::connectionStateLabel(st)));
    }
    if (clientRecoveryStatusLabel_)
    {
        if (isRecoveryReady())
        {
            const CollabHoldStoreStatus hs = recoveryBridge_.holdStatus ? recoveryBridge_.holdStatus() : CollabHoldStoreStatus{};
            const double mib = static_cast<double>(hs.cachedBytes) / (1024.0 * 1024.0);
            clientRecoveryStatusLabel_->setText(QStringLiteral(
                "Recovery holds: Active — RAM ring %1 frames · %2 disk hold(s) (%3 MiB / %4 GiB cap)")
                .arg(hs.liveRingFrames).arg(hs.activeHolds)
                .arg(mib, 0, 'f', 1).arg(clientCacheLimitSpin_ ? clientCacheLimitSpin_->value() : 5.0, 0, 'f', 1));
        }
        else
        {
            QString why;
            if (!observerClient_->isLive()) why = QStringLiteral("not connected");
            else if (observerClient_->role() != CollabRole::Recover) why = QStringLiteral("role is not Recover");
            else if (!monitoringFlashes_) why = QStringLiteral("start Moon Flashes Monitoring");
            else if (!lunarCoordsLocked_) why = QStringLiteral("lock Determine Lunar Coordinates");
            clientRecoveryStatusLabel_->setText(QStringLiteral("Recovery holds: Standby (%1)").arg(why));
        }
    }
}

void CollabDialog::appendBannerNote(const QString& text, bool isError)
{
    if (!feedbackLabel_) return;
    feedbackLabel_->setText(text);
    if (isError)
        feedbackLabel_->setStyleSheet(QStringLiteral("color:#ef4444; font-weight:600;"));
    else
        feedbackLabel_->setStyleSheet({});
}

void CollabDialog::onStartHostingClicked()
{
    pendingHostGroupName_ = hostGroupNameEdit_->text().trimmed();
    if (pendingHostGroupName_.isEmpty()) pendingHostGroupName_ = QStringLiteral("Lunar Flash Watch");
    pendingHostDurationHrs_ = hostDurationSpin_->value();

    const QString sessionDir = makeSessionFolder(QStringLiteral("host"));
    hostHasSimulatedNodes_ = false;
    hostReportWrittenForSession_ = false;
    lastHostExport_ = {};

    const bool useFile = (hostDbCombo_->currentData().toString() == QStringLiteral("file"));
    const QString dbPath = useFile
        ? QDir(sessionDir).filePath(QStringLiteral("server.sqlite"))
        : QStringLiteral(":memory:");
    const QString auditLogPath = QDir(sessionDir).filePath(QStringLiteral("server_audit.jsonl"));
    const QString listenAddr = hostListenEdit_->text().trimmed();

    hostLogger_.startSession(sessionDir, QJsonObject{
        {QStringLiteral("mode"), QStringLiteral("host")},
        {QStringLiteral("group_name"), pendingHostGroupName_},
        {QStringLiteral("db_mode"), useFile ? QStringLiteral("sqlite_file") : QStringLiteral("memory")},
        {QStringLiteral("listen_addr"), listenAddr},
        {QStringLiteral("duration_hours"), pendingHostDurationHrs_},
        {QStringLiteral("is_test_run"), false},
    });
    serverProc_->start(listenAddr, dbPath, 25, auditLogPath);
    refreshServerControls();
}

void CollabDialog::onStopServerClicked()
{
    finalizeHostSession(false);
    testFleet_->stopAll();
    hostClient_->disconnectSession();
    serverProc_->stop();
    refreshServerControls();
    refreshAllViews();
}

void CollabDialog::onCloseGroupClicked()
{
    hostLogger_.appendRecord(QStringLiteral("group_close_requested"), {});
    writeHostReportWithExport(false, hostClient_->isLive());
    hostClient_->closeGroup();
    refreshServerControls();
}

void CollabDialog::onGenerateInviteClicked()
{
    hostClient_->createInvite(inviteTtlSpin_->value(), inviteLabelEdit_->text().trimmed());
}

void CollabDialog::onQuickTunnelClicked()
{
    if (serverProc_->isTunnelRunning())
    {
        serverProc_->stopQuickTunnel();
        tunnelToggleBtn_->setText(QStringLiteral("Start Quick Tunnel"));
    }
    else
    {
        tunnelStatusLabel_->setText(QStringLiteral("Starting cloudflared quick tunnel…"));
        serverProc_->startQuickTunnel();
    }
}

void CollabDialog::onJoinGroupClicked()
{
    const QString url = clientUrlEdit_->text().trimmed();
    const QString inv = clientInviteEdit_->text().trimmed();
    if (url.isEmpty() || inv.isEmpty())
    {
        appendBannerNote(QStringLiteral("Enter both the Server URL and a single-use Invite code to join."), true);
        return;
    }
    const CollabRole role = static_cast<CollabRole>(clientRoleCombo_->currentData().toInt());
    observerClient_->requestJoin(url, inv,
        clientNicknameEdit_->text().trimmed().isEmpty() ? QStringLiteral("Observer") : clientNicknameEdit_->text().trimmed(),
        clientSiteEdit_->text().trimmed().isEmpty() ? QStringLiteral("my-site") : clientSiteEdit_->text().trimmed(),
        role, clientApertureSpin_->value());
    refreshClientControls();
}

void CollabDialog::onDisconnectClientClicked()
{
    finalizeClientSession();
    checkedOrScheduledEvents_.clear();
    verifyCodeBanner_->hide();
    observerClient_->disconnectSession();
    syncRecoveryReadiness();
    refreshClientControls();
    refreshAllViews();
}

void CollabDialog::onSendManualReportClicked()
{
    if (!observerClient_->isLive() || observerClient_->role() == CollabRole::Follow) return;
    CollabReport rep;
    rep.observationId = QStringLiteral("manual-%1-%2")
        .arg(QDateTime::currentMSecsSinceEpoch()).arg(localObsSeq_++);
    rep.captureUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    rep.timeBasis = QStringLiteral("host_arrival_estimated");
    rep.exposureMs = 33.0;
    rep.durationMs = 66.0;
    rep.frameCount = 2;
    rep.timeErrorMs = 50.0;
    rep.latitudeDeg = manualLatSpin_->value();
    rep.longitudeDeg = manualLonSpin_->value();
    rep.positionErrorKm = 8.0;
    rep.peakSigma = manualSigmaSpin_->value();
    ensureClientLoggerStarted();
    refreshClientLocalContext();
    clientLogger_.recordOutgoingReport(rep.observationId, QStringLiteral("manual"),
        rep.captureUtc, true, rep.latitudeDeg, rep.longitudeDeg, rep.peakSigma);
    observerClient_->postReport(rep);
    appendBannerNote(QStringLiteral("Submitted test flash report at %1 (%2σ).")
        .arg(formatCoordPair(rep.latitudeDeg, rep.longitudeDeg)).arg(rep.peakSigma, 0, 'f', 1));
}

void CollabDialog::onLaunchDemoFleetClicked()
{
    if (!hostClient_->isLive() || !serverProc_->isRunning())
    {
        launchDemoAfterHostReady_ = true;
        pendingHostGroupName_ = hostGroupNameEdit_->text().trimmed().isEmpty()
            ? QStringLiteral("Live Demo Watch") : hostGroupNameEdit_->text().trimmed();
        pendingHostDurationHrs_ = hostDurationSpin_->value();
        const QString sessionDir = makeSessionFolder(QStringLiteral("test-runs"));
        hostHasSimulatedNodes_ = true;
        hostReportWrittenForSession_ = false;
        lastHostExport_ = {};
        const QString auditLogPath = QDir(sessionDir).filePath(QStringLiteral("server_audit.jsonl"));
        hostLogger_.startSession(sessionDir, QJsonObject{
            {QStringLiteral("mode"), QStringLiteral("host")},
            {QStringLiteral("group_name"), pendingHostGroupName_},
            {QStringLiteral("db_mode"), QStringLiteral("memory")},
            {QStringLiteral("listen_addr"), QStringLiteral("127.0.0.1:0")},
            {QStringLiteral("duration_hours"), pendingHostDurationHrs_},
            {QStringLiteral("is_test_run"), true},
        });
        appendBannerNote(QStringLiteral("Starting local collaboration server for the 6-node demo fleet…"));
        serverProc_->start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 25, auditLogPath);
        return;
    }
    hostHasSimulatedNodes_ = true;
    if (observerClient_->isLive()) clientHasSimulatedNodes_ = true;
    spawnDemoFleetOnActiveHost();
}

void CollabDialog::spawnDemoFleetOnActiveHost()
{
    const double randSec = fleetRandomCheck_->isChecked() ? 22.0 : 0.0;
    struct Preset { const char* name; const char* site; CollabRole role; int ap; int latMs; int sMin; int sMax; };
    static const Preset kPresets[] = {
        {"Athens-200",   "athens",       CollabRole::Recover, 200, 110, 900,  2200},
        {"Patras-250",   "patras",       CollabRole::Recover, 250, 95,  1100, 2600},
        {"Thess-180",    "thessaloniki", CollabRole::Compare, 180, 140, 1200, 2900},
        {"Crete-150",    "crete",        CollabRole::Recover, 150, 130, 1000, 2500},
        {"Athens-East",  "athens",       CollabRole::Compare, 200, 125, 1300, 2800},
        {"Visitor-Live", "corfu",        CollabRole::Follow,  100, 100, 1000, 2000},
    };
    const qint64 baseSeed = QDateTime::currentMSecsSinceEpoch();
    int idx = 0;
    for (const Preset& p : kPresets)
    {
        CollabTestNodeConfig cfg;
        cfg.serverUrl = serverProc_->localUrl();
        cfg.nickname = QString::fromUtf8(p.name);
        cfg.siteGroup = QString::fromUtf8(p.site);
        cfg.role = p.role;
        cfg.apertureMm = p.ap;
        cfg.latencyMs = p.latMs;
        cfg.solveMinMs = p.sMin;
        cfg.solveMaxMs = p.sMax;
        cfg.randomRateSec = (p.role == CollabRole::Follow) ? 0.0 : randSec;
        cfg.seed = baseSeed + (++idx) * 97;
        spawnAutoApprovedTestNode(cfg);
    }
    appendBannerNote(QStringLiteral("Launching 6 live test nodes (auto-approving into \"%1\")…")
        .arg(hostClient_->snapshot().group.name));
}

void CollabDialog::onAddCustomTestNodeClicked()
{
    if (!hostClient_->isLive() || !serverProc_->isRunning())
    {
        appendBannerNote(QStringLiteral("Start the local Host server first (or click Launch 6-Node Demo Fleet)."), true);
        return;
    }
    CollabTestNodeConfig cfg;
    cfg.serverUrl = serverProc_->localUrl();
    cfg.nickname = testNodeNameEdit_->text().trimmed();
    cfg.siteGroup = testNodeSiteEdit_->text().trimmed();
    cfg.role = static_cast<CollabRole>(testNodeRoleCombo_->currentData().toInt());
    cfg.apertureMm = testNodeApertureSpin_->value();
    cfg.randomRateSec = (cfg.role == CollabRole::Follow) ? 0.0 : testNodeRandomSpin_->value();
    cfg.seed = QDateTime::currentMSecsSinceEpoch();
    spawnAutoApprovedTestNode(cfg);
}

void CollabDialog::spawnAutoApprovedTestNode(const CollabTestNodeConfig& cfg)
{
    hostHasSimulatedNodes_ = true;
    if (observerClient_->isLive()) clientHasSimulatedNodes_ = true;
    autoApproveNicknames_.insert(cfg.nickname);
    hostClient_->createInvite(30, QStringLiteral("testnode:") + cfg.nickname,
        [this, cfg](bool ok, const CollabInviteResult& inv, const QString& err) {
            if (!ok)
            {
                autoApproveNicknames_.remove(cfg.nickname);
                appendBannerNote(QStringLiteral("Could not create test-node invite: ") + err, true);
                return;
            }
            CollabTestNodeConfig launchCfg = cfg;
            launchCfg.inviteCode = inv.inviteCode;
            testFleet_->spawnNode(launchCfg);
            QTimer::singleShot(450, this, [this] { hostClient_->refreshPendingJoins(); });
        });
}

void CollabDialog::onInjectBrightFlash()
{
    auto* rng = QRandomGenerator::global();
    const double lat = -45.0 + rng->generateDouble() * 90.0;
    const double lon = -55.0 + rng->generateDouble() * 110.0;
    testFleet_->triggerSkyFlash(lat, lon, 11.4);
    appendBannerNote(QStringLiteral("Injected bright 11.4σ multi-site flash at %1 — watch notices & confirmation ripple!")
        .arg(formatCoordPair(lat, lon)));
}

void CollabDialog::onInjectFaintFlash()
{
    auto* rng = QRandomGenerator::global();
    const double lat = -40.0 + rng->generateDouble() * 80.0;
    const double lon = -50.0 + rng->generateDouble() * 100.0;
    testFleet_->triggerSkyFlash(lat, lon, 7.2);
    appendBannerNote(QStringLiteral("Injected faint 7.2σ flash at %1 — larger scopes report while Recover scopes check held frames.")
        .arg(formatCoordPair(lat, lon)));
}

void CollabDialog::onInjectDualFlashes()
{
    testFleet_->triggerSkyFlash(24.0, -34.0, 10.8);
    QTimer::singleShot(250, this, [this] {
        testFleet_->triggerSkyFlash(-28.0, 26.0, 10.5);
    });
    appendBannerNote(QStringLiteral("Injected simultaneous dual flashes at 24°N 34°W and 28°S 26°E (0.25 s apart)."));
}

void CollabDialog::onInjectCoLocatedGlint()
{
    auto* rng = QRandomGenerator::global();
    const double lat = -35.0 + rng->generateDouble() * 70.0;
    const double lon = -45.0 + rng->generateDouble() * 90.0;
    testFleet_->triggerSkyFlash(lat, lon, 10.2, QStringLiteral("athens"));
    appendBannerNote(QStringLiteral("Injected co-located glint (site 'athens' only) at %1 — should stay amber, not confirmed.")
        .arg(formatCoordPair(lat, lon)));
}

void CollabDialog::notifyLocalFlashCandidate(const QString& captureUtcIso, double exposureMs)
{
    if (!clientShareLiveCheck_ || !clientShareLiveCheck_->isChecked()) return;
    if (!observerClient_->isLive() || observerClient_->role() == CollabRole::Follow) return;
    activeNoticeObsId_ = QStringLiteral("sw-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(localObsSeq_++);
    observerClient_->postNotice(activeNoticeObsId_, captureUtcIso, std::max(1.0, exposureMs), 50.0, 120);
}

void CollabDialog::notifyImmediateFlashReport(const QString& captureUtcIso, double exposureMs,
    double durationMs, int frameCount, double latDeg, double lonDeg,
    double positionErrorKm, double peakSigma)
{
    if (!clientShareLiveCheck_ || !clientShareLiveCheck_->isChecked()) return;
    if (!observerClient_->isLive() || observerClient_->role() == CollabRole::Follow) return;

    CollabReport rep;
    rep.observationId = QStringLiteral("sw-imm-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(localObsSeq_++);
    rep.captureUtc = captureUtcIso;
    rep.timeBasis = QStringLiteral("host_arrival_estimated");
    rep.exposureMs = std::max(1.0, exposureMs);
    rep.durationMs = std::max(exposureMs, durationMs);
    rep.frameCount = std::max(1, frameCount);
    rep.timeErrorMs = 50.0;
    rep.latitudeDeg = latDeg;
    rep.longitudeDeg = lonDeg;
    rep.positionErrorKm = std::max(2.0, positionErrorKm);
    rep.peakSigma = std::max(3.0, peakSigma);
    ensureClientLoggerStarted();
    refreshClientLocalContext();
    clientLogger_.recordOutgoingReport(rep.observationId, QStringLiteral("immediate_locked"),
        rep.captureUtc, true, rep.latitudeDeg, rep.longitudeDeg, rep.peakSigma);
    observerClient_->postReport(rep);
}

void CollabDialog::setLunarCoordsLockStatus(bool locked, const QString& summary)
{
    if (!clientCoordsStatusLabel_) return;
    clientCoordsStatusLabel_->setText(QStringLiteral("Lunar coordinates: ") + summary);
    const UiTheme t = theme_;
    if (locked)
    {
        clientCoordsStatusLabel_->setStyleSheet(t == UiTheme::NightRed
            ? QStringLiteral("color:#ff9e9e; font-weight:600;")
            : (t == UiTheme::System ? QStringLiteral("color:#0a7f49; font-weight:600;")
                                    : QStringLiteral("color:#34d399; font-weight:600;")));
    }
    else
    {
        clientCoordsStatusLabel_->setStyleSheet(t == UiTheme::NightRed
            ? QStringLiteral("color:#b35c5c;")
            : (t == UiTheme::System ? QStringLiteral("color:#5b6b7d;")
                                    : QStringLiteral("color:#93a4b8;")));
    }
}

void CollabDialog::notifyLocalFlashClip(const QString& captureUtcIso, double exposureMs,
    double durationMs, int frameCount, std::optional<double> latDeg,
    std::optional<double> lonDeg, double positionErrorKm, double peakSigma,
    const QString& clipFolder)
{
    if (!clientShareLiveCheck_ || !clientShareLiveCheck_->isChecked()) return;
    if (!observerClient_->isLive() || observerClient_->role() == CollabRole::Follow) return;

    const QString obsId = !activeNoticeObsId_.isEmpty()
        ? activeNoticeObsId_
        : QStringLiteral("sw-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(localObsSeq_++);
    activeNoticeObsId_.clear();

    if (!latDeg || !lonDeg)
    {
        observerClient_->postNoticeCancel(obsId, QStringLiteral("solve_unavailable"));
        return;
    }

    CollabReport rep;
    rep.observationId = obsId;
    rep.captureUtc = captureUtcIso;
    rep.timeBasis = QStringLiteral("host_arrival_estimated");
    rep.exposureMs = std::max(1.0, exposureMs);
    rep.durationMs = std::max(exposureMs, durationMs);
    rep.frameCount = std::max(1, frameCount);
    rep.timeErrorMs = 50.0;
    rep.latitudeDeg = *latDeg;
    rep.longitudeDeg = *lonDeg;
    rep.positionErrorKm = std::max(2.0, positionErrorKm);
    rep.peakSigma = std::max(3.0, peakSigma);
    ensureClientLoggerStarted();
    refreshClientLocalContext();
    clientLogger_.recordOutgoingReport(rep.observationId, QStringLiteral("post_clip_solved"),
        rep.captureUtc, true, rep.latitudeDeg, rep.longitudeDeg, rep.peakSigma, clipFolder);
    observerClient_->postReport(rep);
}

void CollabDialog::notifyLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso)
{
    if (clipFolder.isEmpty()) return;
    ensureClientLoggerStarted();
    refreshClientLocalContext();
    clientLogger_.recordLocalClipSaved(clipFolder, captureUtcIso);
}

QString CollabDialog::effectiveOutputRoot() const
{
    if (!outputRoot_.isEmpty()) return outputRoot_;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString CollabDialog::makeSessionFolder(const QString& category, const QString& suffix) const
{
    const QString prefix = (category == QStringLiteral("client"))
        ? QStringLiteral("watch-") : QStringLiteral("host-");
    QString cleanSuffix;
    for (QChar ch : suffix.trimmed().toLower())
    {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-'))
            cleanSuffix.append(ch);
        if (cleanSuffix.size() >= 12) break;
    }
    while (cleanSuffix.endsWith(QLatin1Char('-'))) cleanSuffix.chop(1);

    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString baseName = cleanSuffix.isEmpty()
        ? (prefix + stamp)
        : (prefix + stamp + QLatin1Char('-') + cleanSuffix);
    const QDir parentDir(QDir(effectiveOutputRoot()).filePath(QStringLiteral("collab/") + category));
    QString candidate = parentDir.filePath(baseName);
    int n = 2;
    while (QFileInfo::exists(candidate))
        candidate = parentDir.filePath(QStringLiteral("%1-%2").arg(baseName).arg(n++));
    QDir().mkpath(candidate);
    return QDir(candidate).absolutePath();
}

QByteArray CollabDialog::captureMapPngBase64() const
{
    if (!moonMap_) return {};
    const QPixmap pm = moonMap_->grab();
    if (pm.isNull()) return {};
    QByteArray pngBytes;
    QBuffer buf(&pngBytes);
    if (!buf.open(QIODevice::WriteOnly)) return {};
    if (!pm.toImage().save(&buf, "PNG")) return {};
    return pngBytes.toBase64();
}

void CollabDialog::refreshClientLocalContext()
{
    if (localContextProvider_)
        clientLogger_.updateLocalContext(localContextProvider_());
}

void CollabDialog::ensureClientLoggerStarted()
{
    if (clientLogger_.isActive()) return;
    if (!observerClient_) return;
    if (!observerClient_->isLive() && observerClient_->groupId().isEmpty()) return;

    refreshClientLocalContext();
    clientHasSimulatedNodes_ = (testFleet_ && testFleet_->runningCount() > 0);
    clientReportWrittenForSession_ = false;
    const QString sessionDir = makeSessionFolder(QStringLiteral("client"), observerClient_->groupId());
    const CollabLocalContext& ctx = clientLogger_.localContext();
    clientLogger_.startSession(sessionDir, QJsonObject{
        {QStringLiteral("mode"), QStringLiteral("client")},
        {QStringLiteral("group_id"), observerClient_->groupId()},
        {QStringLiteral("group_name"), observerClient_->snapshot().group.name},
        {QStringLiteral("station_id"), observerClient_->stationId()},
        {QStringLiteral("nickname"), observerClient_->nickname()},
        {QStringLiteral("site_group"), observerClient_->siteGroup()},
        {QStringLiteral("role"), collabRoleToString(observerClient_->role())},
        {QStringLiteral("has_simulated_nodes"), clientHasSimulatedNodes_},
        {QStringLiteral("source_name"), ctx.sourceName},
        {QStringLiteral("is_playback_or_test"), ctx.isPlaybackOrTestSource},
    });
    refreshClientControls();
}

void CollabDialog::openLocalPath(const QString& path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
    {
        appendBannerNote(QStringLiteral("No report or log folder exists yet for this session."), true);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
}

void CollabDialog::writeHostReportWithExport(bool openBrowser, bool fetchExport)
{
    if (hostLogger_.sessionDir().isEmpty())
    {
        if (hostClient_ && hostClient_->isLive())
        {
            hostLogger_.startSession(
                makeSessionFolder(hostHasSimulatedNodes_ ? QStringLiteral("test-runs") : QStringLiteral("host")),
                QJsonObject{{QStringLiteral("mode"), QStringLiteral("host")},
                            {QStringLiteral("is_test_run"), hostHasSimulatedNodes_}});
        }
        else
        {
            return;
        }
    }
    if (fetchExport && hostClient_ && hostClient_->isLive())
    {
        hostClient_->fetchHostExport([this, openBrowser](bool ok, const QJsonObject& exp, const QString&) {
            if (ok) lastHostExport_ = exp;
            writeHostReportWithExport(openBrowser, false);
        });
        return;
    }
    QString err;
    const QString html = hostLogger_.writeHostReport(
        hostClient_->snapshot(), lastHostExport_, captureMapPngBase64(), hostHasSimulatedNodes_, err);
    if (!html.isEmpty())
    {
        hostReportWrittenForSession_ = true;
        appendBannerNote(QStringLiteral("Saved group report to %1").arg(QDir::toNativeSeparators(html)));
        if (openBrowser) openLocalPath(html);
    }
    else
    {
        appendBannerNote(QStringLiteral("Could not write group report: ") + err, true);
    }
    refreshServerControls();
}

QString CollabDialog::generateHostReportNow(bool openBrowser)
{
    if (hostLogger_.sessionDir().isEmpty() && hostClient_ && hostClient_->isLive())
    {
        hostLogger_.startSession(
            makeSessionFolder(hostHasSimulatedNodes_ ? QStringLiteral("test-runs") : QStringLiteral("host")),
            QJsonObject{{QStringLiteral("mode"), QStringLiteral("host")},
                        {QStringLiteral("is_test_run"), hostHasSimulatedNodes_}});
    }
    if (hostLogger_.sessionDir().isEmpty()) return {};
    QString err;
    const QString html = hostLogger_.writeHostReport(
        hostClient_->snapshot(), lastHostExport_, captureMapPngBase64(), hostHasSimulatedNodes_, err);
    if (!html.isEmpty())
    {
        hostReportWrittenForSession_ = true;
        appendBannerNote(QStringLiteral("Saved group report to %1").arg(QDir::toNativeSeparators(html)));
        if (openBrowser) openLocalPath(html);
    }
    else
    {
        appendBannerNote(QStringLiteral("Could not write group report: ") + err, true);
    }
    refreshServerControls();
    return html;
}

QString CollabDialog::generateClientReportNow(bool openBrowser)
{
    ensureClientLoggerStarted();
    refreshClientLocalContext();
    if (clientLogger_.sessionDir().isEmpty()) return {};
    int fw = 0;
    int fh = 0;
    std::function<std::optional<QPointF>(double, double)> proj;
    if (fovProjector_)
    {
        (void)fovProjector_(0.0, 0.0, fw, fh);
        proj = [this](double lonDeg, double latDeg) {
            int w = 0;
            int h = 0;
            return fovProjector_(lonDeg, latDeg, w, h);
        };
    }
    clientLogger_.syncEventsFromSnapshot(
        observerClient_->snapshot(), observerClient_->stationId(), proj, fw, fh);

    QStringList updatedWatches;
    QString err;
    const QString html = clientLogger_.writeClientReport(
        observerClient_->snapshot(),
        observerClient_->stationId(),
        observerClient_->nickname(),
        observerClient_->siteGroup(),
        observerClient_->role(),
        captureMapPngBase64(),
        clientHasSimulatedNodes_,
        &updatedWatches,
        err);
    if (!html.isEmpty())
    {
        clientReportWrittenForSession_ = true;
        for (const QString& wf : updatedWatches)
            emit watchCollabSummaryUpdated(wf);
        appendBannerNote(QStringLiteral("Saved client evidence report to %1").arg(QDir::toNativeSeparators(html)));
        if (openBrowser) openLocalPath(html);
    }
    else
    {
        appendBannerNote(QStringLiteral("Could not write client report: ") + err, true);
    }
    refreshClientControls();
    return html;
}

void CollabDialog::finalizeHostSession(bool fetchExport)
{
    if (hostLogger_.sessionDir().isEmpty()) return;
    if (!hostReportWrittenForSession_)
        writeHostReportWithExport(false, fetchExport && hostClient_ && hostClient_->isLive());
    if (!fetchExport)
        hostLogger_.closeSession();
}

void CollabDialog::finalizeClientSession()
{
    if (clientLogger_.sessionDir().isEmpty()) return;
    if (!clientReportWrittenForSession_)
        (void)generateClientReportNow(false);
    clientLogger_.closeSession();
}

void CollabDialog::shutdownAll()
{
    finalizeClientSession();
    finalizeHostSession(false);
    if (testFleet_) testFleet_->stopAll();
    if (observerClient_) observerClient_->disconnectSession();
    if (hostClient_) hostClient_->disconnectSession();
    if (serverProc_) serverProc_->stop();
}

QString CollabDialog::statusBadgeText() const
{
    if (hostClient_->isLive() && observerClient_->isLive())
        return QStringLiteral("Watch together (Hosting + Live)");
    if (hostClient_->isLive())
        return QStringLiteral("Watch together (Hosting)");
    if (observerClient_->isLive())
        return QStringLiteral("Watch together (Live)");
    if (observerClient_->connectionState() == CollabConnectionState::WaitingApproval)
        return QStringLiteral("Watch together (Waiting…)");
    return QStringLiteral("Watch together (experimental)…");
}

bool CollabDialog::isActiveSession() const
{
    return hostClient_->isLive() || observerClient_->isLive() || serverProc_->isRunning();
}

void CollabDialog::closeEvent(QCloseEvent* event)
{
    // Keeping the modeless window hidden on user close would leave background
    // servers running invisibly; instead shut down local test nodes/server only
    // when MainWindow shuts down or the user clicks Stop, so minimizing/reopening
    // keeps the live session running seamlessly! Wait: if this dialog is closed
    // explicitly while MainWindow stays open, hide it if live, or close cleanly
    // when shutdownAll() is called on MainWindow exit.
    QDialog::closeEvent(event);
}
