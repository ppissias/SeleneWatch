#include "ui/lunar_atlas_panel.h"

#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

LunarAtlasPanel::LunarAtlasPanel(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(10);

    // --- Solve & tracking controls ---
    auto* solveBox = new QGroupBox("Lunar identification", content);
    auto* solveLayout = new QVBoxLayout(solveBox);
    solveLayout->setSpacing(6);

    auto* btnRow = new QHBoxLayout();
    identifyButton_ = new QPushButton("Identify Moon", solveBox);
    identifyButton_->setObjectName("atlasIdentifyButton");
    identifyButton_->setToolTip(
        "Stack recent steady frames and identify lunar craters & coordinates. "
        "Enabled once the view has been steady for 5 seconds (or while locked).");
    identifyButton_->setEnabled(false);
    clearButton_ = new QPushButton("Clear", solveBox);
    clearButton_->setObjectName("atlasClearButton");
    clearButton_->setToolTip("Clear the current Lunar Atlas overlay.");
    clearButton_->setEnabled(false);
    btnRow->addWidget(identifyButton_, 1);
    btnRow->addWidget(clearButton_);
    solveLayout->addLayout(btnRow);

    auto* solverRow = new QHBoxLayout();
    auto* solverLbl = new QLabel("Solver:", solveBox);
    solverCombo_ = new QComboBox(solveBox);
    solverCombo_->setObjectName("atlasSolverCombo");
    solverCombo_->addItem("Local (offline)", static_cast<int>(LunarAtlasSolverMode::LocalOffline));
    solverCombo_->addItem("Local -> SkySolver fallback", static_cast<int>(LunarAtlasSolverMode::LocalWithSkySolverFallback));
    solverCombo_->addItem("SkySolver (online)", static_cast<int>(LunarAtlasSolverMode::SkySolverOnline));
    solverCombo_->setToolTip(
        "Choose how Lunar Atlas identifies the Moon:\n"
        "- Local (offline): matches directly against bundled NASA LRO/LOLA maps using capture UTC (zero internet, no rate limits).\n"
        "- Local -> SkySolver fallback: tries the local offline solver first, then queries skysolver.app if needed.\n"
        "- SkySolver (online): queries skysolver.app/api/v1/solve/moon directly.");
    const int savedSolver = QSettings().value("lunarAtlas/solverMode", static_cast<int>(LunarAtlasSolverMode::LocalOffline)).toInt();
    const int savedIdx = solverCombo_->findData(savedSolver);
    solverCombo_->setCurrentIndex(savedIdx >= 0 ? savedIdx : 0);
    solverRow->addWidget(solverLbl);
    solverRow->addWidget(solverCombo_, 1);
    solveLayout->addLayout(solverRow);

    autoIdentifyCheck_ = new QCheckBox("Auto-identify when telescope settles", solveBox);
    autoIdentifyCheck_->setObjectName("atlasAutoIdentifyCheck");
    autoIdentifyCheck_->setToolTip(
        "Automatically stacks recent steady frames and identifies the Moon once the view has been steady for 5 seconds, "
        "then tracks live drift locally without extra solve requests.");
    solveLayout->addWidget(autoIdentifyCheck_);

    saveWithRecordingCheck_ = new QCheckBox("Save overlay && feature list with recordings", solveBox);
    saveWithRecordingCheck_->setObjectName("atlasSaveWithRecordingCheck");
    saveWithRecordingCheck_->setToolTip(
        "When recording a video in Lunar Atlas while settled and locked on a solved field, also save an annotated "
        "PNG image (lunar_atlas_overlay.png) and feature catalogs (lunar_atlas.txt and lunar_atlas.json) in the "
        "recording folder. Skipped automatically if the telescope slews or pans during the recording.");
    saveWithRecordingCheck_->setChecked(QSettings().value("lunarAtlas/saveWithRecording", true).toBool());
    solveLayout->addWidget(saveWithRecordingCheck_);

    statusLabel_ = new QLabel("Idle — start a Moon preview or recording.", solveBox);
    statusLabel_->setObjectName("atlasStatusLabel");
    statusLabel_->setWordWrap(true);
    solveLayout->addWidget(statusLabel_);

    detailLabel_ = new QLabel(solveBox);
    detailLabel_->setWordWrap(true);
    detailLabel_->setProperty("secondaryLabel", true);
    detailLabel_->hide();
    solveLayout->addWidget(detailLabel_);

    solutionLabel_ = new QLabel("Ready to identify locally offline once steady for 5 seconds.", solveBox);
    solutionLabel_->setObjectName("atlasSolutionLabel");
    solutionLabel_->setWordWrap(true);
    solveLayout->addWidget(solutionLabel_);
    root->addWidget(solveBox);

    // --- Live Feature Info Card ---
    auto* infoBox = new QGroupBox("Feature info", content);
    auto* infoLayout = new QVBoxLayout(infoBox);
    infoLayout->setSpacing(4);

    cursorLabel_ = new QLabel("Move over the solved Moon to read coordinates.", infoBox);
    cursorLabel_->setObjectName("atlasCursorLabel");
    cursorLabel_->setWordWrap(true);
    infoLayout->addWidget(cursorLabel_);

    auto* divider = new QFrame(infoBox);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    infoLayout->addWidget(divider);

    featureTitleLabel_ = new QLabel("No feature selected", infoBox);
    featureTitleLabel_->setObjectName("atlasFeatureTitleLabel");
    featureTitleLabel_->setWordWrap(true);
    QFont titleFont = featureTitleLabel_->font();
    titleFont.setBold(true);
    titleFont.setPointSize(titleFont.pointSize() + 1);
    featureTitleLabel_->setFont(titleFont);
    infoLayout->addWidget(featureTitleLabel_);

    featureMetaLabel_ = new QLabel("Click a labeled crater, mare, or landing site on the preview or list below.", infoBox);
    featureMetaLabel_->setObjectName("atlasFeatureMetaLabel");
    featureMetaLabel_->setWordWrap(true);
    infoLayout->addWidget(featureMetaLabel_);

    featureNoteLabel_ = new QLabel(infoBox);
    featureNoteLabel_->setWordWrap(true);
    featureNoteLabel_->hide();
    infoLayout->addWidget(featureNoteLabel_);
    root->addWidget(infoBox);

    // --- Overlay Layers ---
    auto* layerBox = new QGroupBox("Overlay layers", content);
    auto* layerGrid = new QGridLayout(layerBox);
    layerGrid->setHorizontalSpacing(10);
    layerGrid->setVerticalSpacing(4);

    showCratersCheck_ = new QCheckBox("Craters", layerBox);
    showMariaCheck_ = new QCheckBox("Maria && basins", layerBox);
    showMountainsCheck_ = new QCheckBox("Mountains && valleys", layerBox);
    showLandersCheck_ = new QCheckBox("Landing sites", layerBox);
    showGridCheck_ = new QCheckBox("Lat/Lon grid && N", layerBox);
    showRingsCheck_ = new QCheckBox("Crater rings", layerBox);

    showCratersCheck_->setToolTip("Show named lunar craters on the live preview overlay.");
    showMariaCheck_->setToolTip("Show lunar maria, bays, lakes, and basins on the live preview overlay.");
    showMountainsCheck_->setToolTip("Show mountain ranges, isolated peaks, valleys, rilles, and scarps.");
    showLandersCheck_->setToolTip("Show historic Apollo, Luna, Surveyor, Chang'e, and Chandrayaan landing sites.");
    showGridCheck_->setToolTip("Show a 15-degree selenographic latitude/longitude grid and Lunar North arrow.");
    showRingsCheck_->setToolTip("Draw foreshortened ellipses sized to each visible crater's real diameter.");

    showCratersCheck_->setChecked(true);
    showMariaCheck_->setChecked(true);
    showMountainsCheck_->setChecked(true);
    showLandersCheck_->setChecked(true);
    showGridCheck_->setChecked(true);
    showRingsCheck_->setChecked(true);

    layerGrid->addWidget(showCratersCheck_, 0, 0);
    layerGrid->addWidget(showMariaCheck_, 0, 1);
    layerGrid->addWidget(showMountainsCheck_, 1, 0);
    layerGrid->addWidget(showLandersCheck_, 1, 1);
    layerGrid->addWidget(showGridCheck_, 2, 0);
    layerGrid->addWidget(showRingsCheck_, 2, 1);
    root->addWidget(layerBox);

    // --- Visible features list ---
    auto* listBox = new QGroupBox("Visible features in frame", content);
    auto* listLayout = new QVBoxLayout(listBox);
    featureList_ = new QListWidget(listBox);
    featureList_->setObjectName("atlasFeatureList");
    featureList_->setMinimumHeight(140);
    featureList_->setMaximumHeight(220);
    listLayout->addWidget(featureList_);
    root->addWidget(listBox);
    root->addStretch(1);

    connect(identifyButton_, &QPushButton::clicked, this, &LunarAtlasPanel::identifyRequested);
    connect(clearButton_, &QPushButton::clicked, this, &LunarAtlasPanel::clearOverlayRequested);
    connect(solverCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
        QSettings().setValue("lunarAtlas/solverMode", static_cast<int>(solverMode()));
    });
    connect(autoIdentifyCheck_, &QCheckBox::toggled, this, &LunarAtlasPanel::autoIdentifyToggled);
    connect(saveWithRecordingCheck_, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue("lunarAtlas/saveWithRecording", on);
    });
    for (QCheckBox* cb : {showCratersCheck_, showMariaCheck_, showMountainsCheck_, showLandersCheck_, showGridCheck_, showRingsCheck_})
        connect(cb, &QCheckBox::toggled, this, &LunarAtlasPanel::emitFilterChanged);
    connect(featureList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        const QListWidgetItem* item = featureList_->item(row);
        if (item) emit featureListSelected(item->data(Qt::UserRole).toInt());
    });
}

LunarAtlasFilter LunarAtlasPanel::filter() const
{
    LunarAtlasFilter f;
    f.showCraters = showCratersCheck_->isChecked();
    f.showMaria = showMariaCheck_->isChecked();
    f.showMountainsAndValleys = showMountainsCheck_->isChecked();
    f.showLandingSites = showLandersCheck_->isChecked();
    f.showGrid = showGridCheck_->isChecked();
    f.showCraterRings = showRingsCheck_->isChecked();
    f.showLimb = true;
    return f;
}

LunarAtlasSolverMode LunarAtlasPanel::solverMode() const
{
    if (!solverCombo_)
        return LunarAtlasSolverMode::LocalOffline;
    return static_cast<LunarAtlasSolverMode>(solverCombo_->currentData().toInt());
}

void LunarAtlasPanel::setSolverMode(LunarAtlasSolverMode mode)
{
    if (!solverCombo_)
        return;
    const int idx = solverCombo_->findData(static_cast<int>(mode));
    if (idx >= 0)
        solverCombo_->setCurrentIndex(idx);
}

bool LunarAtlasPanel::autoIdentifyOnSettle() const
{
    return autoIdentifyCheck_->isChecked();
}

bool LunarAtlasPanel::saveWithRecording() const
{
    return saveWithRecordingCheck_->isChecked();
}

void LunarAtlasPanel::setSaveWithRecording(bool enabled)
{
    saveWithRecordingCheck_->setChecked(enabled);
}

void LunarAtlasPanel::emitFilterChanged()
{
    emit filterChanged(filter());
}

void LunarAtlasPanel::setStreamRunning(bool running)
{
    streamRunning_ = running;
    identifyButton_->setEnabled(streamRunning_ && identifyAllowed_ && !solving_);
}

void LunarAtlasPanel::setIdentifyAllowed(bool allowed)
{
    identifyAllowed_ = allowed;
    identifyButton_->setEnabled(streamRunning_ && identifyAllowed_ && !solving_);
}

void LunarAtlasPanel::setSolving(bool solving)
{
    solving_ = solving;
    identifyButton_->setEnabled(streamRunning_ && identifyAllowed_ && !solving_);
    identifyButton_->setText(solving_ ? "Solving…" : "Identify Moon");
}

void LunarAtlasPanel::setStatus(const QString& stateText, const QString& detailText)
{
    statusLabel_->setText(stateText);
    detailLabel_->setText(detailText);
    detailLabel_->setVisible(!detailText.isEmpty());
}

void LunarAtlasPanel::setSolution(const std::optional<LunarView>& view, std::optional<double> arcsecPerPixel)
{
    clearButton_->setEnabled(view.has_value() && view->valid);
    if (!view || !view->valid)
    {
        if (view && !view->error.isEmpty())
            solutionLabel_->setText("Not solved: " + view->error);
        else
            solutionLabel_->setText("Ready to identify locally offline once steady for 5 seconds.");
        return;
    }

    QStringList lines;
    if (view->frameCenter)
        lines << "Center: " + formatSelenographicCoord(*view->frameCenter);
    if (!view->phaseName.isEmpty())
        lines << QString("Phase: %1 (%2% lit)").arg(view->phaseName).arg(view->phaseFraction * 100.0, 0, 'f', 0);
    QString scaleNote;
    const bool scaleOk = view->scaleConsistentWith(arcsecPerPixel, &scaleNote);
    lines << QString("Scale: %1 km/px (%2)").arg(view->scaleKmPerPx, 0, 'f', 3).arg(scaleNote);
    const QString solverLabel = view->path.startsWith(QStringLiteral("local"))
        ? QStringLiteral("Local offline")
        : QStringLiteral("SkySolver");
    lines << QString("Solver: %1 · %2 (%3) · conf %4 vs %5 · %6")
                 .arg(solverLabel, view->verdict, view->path)
                 .arg(view->confidence, 0, 'f', 3)
                 .arg(view->runnerUp, 0, 'f', 3)
                 .arg(view->variant);
    if (view->undatedEstimate)
        lines << "Note: capture UTC unknown — libration assumed (0°, 0°); coordinates are approximate.";
    if (!scaleOk)
        lines << "Warning: fitted scale disagrees with configured optics; verify crater overlay.";
    solutionLabel_->setText(lines.join('\n'));
}

void LunarAtlasPanel::setVisibleFeatures(const std::vector<ProjectedLunarFeature>& features, int selectedIndex)
{
    const QSignalBlocker blocked(featureList_);
    featureList_->clear();
    int selectRow = -1;
    for (int i = 0; i < static_cast<int>(features.size()); ++i)
    {
        const auto& p = features[static_cast<size_t>(i)];
        if (!p.feature) continue;
        QString label = QString::fromUtf8(p.feature->name);
        if (p.feature->diameterKm > 0.0)
            label += QString("  (%1 km)").arg(p.feature->diameterKm, 0, 'f', p.feature->diameterKm < 10.0 ? 1 : 0);
        else
            label += QString("  [%1]").arg(lunarFeatureKindName(p.feature->kind));
        auto* item = new QListWidgetItem(label, featureList_);
        item->setData(Qt::UserRole, i);
        if (i == selectedIndex)
            selectRow = featureList_->count() - 1;
    }
    if (selectRow >= 0)
        featureList_->setCurrentRow(selectRow);
}

void LunarAtlasPanel::setSelectedFeature(const std::optional<ProjectedLunarFeature>& feature)
{
    if (!feature || !feature->feature)
    {
        featureTitleLabel_->setText("No feature selected");
        featureMetaLabel_->setText("Click or hover a labeled crater, mare, or landing site on the preview.");
        featureNoteLabel_->hide();
        return;
    }

    const LunarFeature& f = *feature->feature;
    featureTitleLabel_->setText(QString("%1  ·  %2").arg(QString::fromUtf8(f.name), lunarFeatureKindName(f.kind)));

    QStringList meta;
    meta << "Position: " + formatSelenographicCoord({f.latDeg, f.lonDeg});
    if (f.diameterKm > 0.0)
    {
        meta << QString("Diameter: %1 km (~%2″)")
                    .arg(f.diameterKm, 0, 'f', f.diameterKm < 10.0 ? 1 : 0)
                    .arg(feature->angularDiameterArcsec, 0, 'f', 1);
    }
    if (f.depthKm > 0.0)
        meta << QString("Depth: ~%1 km").arg(f.depthKm, 0, 'f', 1);
    if (feature->solarElevationDeg)
    {
        const double el = *feature->solarElevationDeg;
        const QString light = el < -1.0 ? "in shadow / earthshine"
            : (el < 12.0 ? "near terminator (long shadows)" : "sunlit");
        meta << QString("Local Sun altitude: %1° (%2)").arg(el, 0, 'f', 1).arg(light);
    }
    featureMetaLabel_->setText(meta.join('\n'));

    if (f.note && f.note[0] != '\0')
    {
        featureNoteLabel_->setText(QString::fromUtf8(f.note));
        featureNoteLabel_->show();
    }
    else
    {
        featureNoteLabel_->hide();
    }
}

void LunarAtlasPanel::setCursorReadout(const std::optional<SelenographicCoord>& coord,
    std::optional<double> solarElevationDeg, const QString& nearestName)
{
    if (!coord)
    {
        cursorLabel_->setText("Cursor: off lunar disk (or unsolved)");
        return;
    }
    QString text = "Cursor: " + formatSelenographicCoord(*coord);
    if (solarElevationDeg)
        text += QString(" · Sun %1°").arg(*solarElevationDeg, 0, 'f', 1);
    if (!nearestName.isEmpty())
        text += " · near " + nearestName;
    cursorLabel_->setText(text);
}
