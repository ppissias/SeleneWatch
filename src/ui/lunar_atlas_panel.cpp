#include "ui/lunar_atlas_panel.h"
#include "ui/widgets/workspace_mode.h"

#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <QtGui/QShortcut>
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
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace
{

QString formatSignedKm(double km, int decimals = 2)
{
    return QString("%1%2 km").arg(km >= 0.0 ? "+" : "").arg(km, 0, 'f', decimals);
}

QString formatFeatureMetaText(const LunarFeatureDetails& details)
{
    const ProjectedLunarFeature& pf = details.projected;
    if (!pf.feature)
        return {};
    const LunarFeature& f = *pf.feature;
    QStringList lines;

    const double obliquityDeg = std::acos(std::clamp(pf.minorRatio, 0.0, 1.0)) * (180.0 / 3.14159265358979323846);
    lines << QString("Position: %1 · %2% foreshortened (%3° from center)")
                 .arg(formatSelenographicCoord({f.latDeg, f.lonDeg}))
                 .arg(std::lround(pf.minorRatio * 100.0))
                 .arg(obliquityDeg, 0, 'f', 0);

    if (f.diameterKm > 0.0)
    {
        QString sizeLine = QString("Size: %1 km (~%2″)")
            .arg(f.diameterKm, 0, 'f', f.diameterKm < 10.0 ? 1 : 0)
            .arg(pf.angularDiameterArcsec, 0, 'f', 1);
        if (f.depthKm > 0.0)
            sizeLine += QString(" · catalog depth ~%1 km").arg(f.depthKm, 0, 'f', 1);
        lines << sizeLine;
    }
    else if (f.depthKm > 0.0)
    {
        lines << QString("Catalog depth: ~%1 km").arg(f.depthKm, 0, 'f', 1);
    }

    if (details.surface.valid)
    {
        lines << QString("LOLA elevation: %1 (range %2 to %3 · relief %4 km · slope %5°)")
                     .arg(formatSignedKm(details.surface.centerElevationKm, 2))
                     .arg(formatSignedKm(details.surface.minElevationKm, 2))
                     .arg(formatSignedKm(details.surface.maxElevationKm, 2))
                     .arg(details.surface.reliefKm, 0, 'f', 2)
                     .arg(details.surface.centerSlopeDeg, 0, 'f', 1);
    }

    if (details.solar.hasSun)
    {
        const double el = details.solar.sunAltitudeDeg;
        const QString light = el < -1.0 ? "in shadow / earthshine"
            : (el < 12.0 ? "near terminator" : "sunlit");
        QString sunLine = QString("Sun: %1° from %2 (%3)")
            .arg(el, 0, 'f', 1)
            .arg(details.solar.sunCompass, light);
        if (details.solar.shadowLengthKm)
        {
            sunLine += QString(" · shadow ~%1 km %2")
                .arg(*details.solar.shadowLengthKm, 0, 'f', *details.solar.shadowLengthKm < 10.0 ? 1 : 0)
                .arg(details.solar.shadowCompass);
        }
        lines << sunLine;
    }
    else if (pf.solarElevationDeg)
    {
        const double el = *pf.solarElevationDeg;
        const QString light = el < -1.0 ? "in shadow / earthshine"
            : (el < 12.0 ? "near terminator" : "sunlit");
        lines << QString("Local Sun altitude: %1° (%2)").arg(el, 0, 'f', 1).arg(light);
    }

    lines << QString("Terminator: sunrise ~day %1 · sunset ~day %2")
                 .arg(details.solar.sunriseAgeDays, 0, 'f', 1)
                 .arg(details.solar.sunsetAgeDays, 0, 'f', 1);

    return lines.join('\n');
}

QString formatNearbyText(const std::vector<NearbyLunarFeature>& nearby)
{
    if (nearby.empty())
        return {};
    QStringList parts;
    for (const auto& n : nearby)
    {
        if (!n.feature) continue;
        parts << QString("%1 (%2 km %3)")
                     .arg(QString::fromUtf8(n.feature->name))
                     .arg(n.distanceKm, 0, 'f', 0)
                     .arg(n.compass);
    }
    if (parts.isEmpty())
        return {};
    return QString("Nearby: ") + parts.join(", ");
}

} // namespace

// ============================================================================
// LunarElevationProfileWidget
// ============================================================================

LunarElevationProfileWidget::LunarElevationProfileWidget(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(58);
    setMinimumWidth(160);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void LunarElevationProfileWidget::setProfile(const std::vector<double>& profileKm, double spanKm)
{
    profileKm_ = profileKm;
    spanKm_ = spanKm;
    update();
}

void LunarElevationProfileWidget::clear()
{
    profileKm_.clear();
    spanKm_ = 0.0;
    update();
}

void LunarElevationProfileWidget::paintEvent(QPaintEvent* /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QColor bg = palette().color(QPalette::Base);
    const QColor border = palette().color(QPalette::Mid);
    const QColor textCol = palette().color(QPalette::WindowText);
    const QColor accent = palette().color(QPalette::Link);

    p.fillRect(r, bg);
    p.setPen(border);
    p.drawRect(r);

    if (profileKm_.size() < 2)
        return;

    const auto [minIt, maxIt] = std::minmax_element(profileKm_.begin(), profileKm_.end());
    const double minKm = *minIt;
    const double maxKm = *maxIt;
    const double span = std::max(0.25, maxKm - minKm);
    const double lo = minKm - 0.08 * span;
    const double hi = maxKm + 0.12 * span;

    const QRectF plot = r.adjusted(6.0, 14.0, -6.0, -13.0);
    if (plot.width() <= 4.0 || plot.height() <= 4.0)
        return;

    const auto mapY = [&](double km) {
        return plot.bottom() - ((km - lo) / (hi - lo)) * plot.height();
    };

    // Mean lunar radius (0 km) reference line if inside the plotted elevation range.
    if (lo < 0.0 && hi > 0.0)
    {
        const double y0 = mapY(0.0);
        QColor refCol = textCol;
        refCol.setAlpha(60);
        p.setPen(QPen(refCol, 1.0, Qt::DotLine));
        p.drawLine(QPointF(plot.left(), y0), QPointF(plot.right(), y0));
    }

    // Center marker vertical dashed line.
    {
        QColor midCol = textCol;
        midCol.setAlpha(55);
        p.setPen(QPen(midCol, 1.0, Qt::DashLine));
        const double xm = plot.center().x();
        p.drawLine(QPointF(xm, plot.top()), QPointF(xm, plot.bottom()));
    }

    QPainterPath linePath;
    QPainterPath fillPath;
    const int n = static_cast<int>(profileKm_.size());
    for (int i = 0; i < n; ++i)
    {
        const double x = plot.left() + (i / double(n - 1)) * plot.width();
        const double y = mapY(profileKm_[static_cast<size_t>(i)]);
        if (i == 0)
        {
            linePath.moveTo(x, y);
            fillPath.moveTo(x, plot.bottom());
            fillPath.lineTo(x, y);
        }
        else
        {
            linePath.lineTo(x, y);
            fillPath.lineTo(x, y);
        }
    }
    fillPath.lineTo(plot.right(), plot.bottom());
    fillPath.closeSubpath();

    QColor fillCol = accent;
    fillCol.setAlpha(55);
    p.fillPath(fillPath, fillCol);
    p.setPen(QPen(accent, 1.6));
    p.drawPath(linePath);

    QFont f = p.font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() - 1.5));
    p.setFont(f);
    QColor labelCol = textCol;
    labelCol.setAlpha(200);
    p.setPen(labelCol);

    const QString topText = QString("LOLA W→E profile (%1 km) · max %2")
        .arg(spanKm_, 0, 'f', 0)
        .arg(formatSignedKm(maxKm, 1));
    p.drawText(QRectF(r.left() + 5, r.top() + 1, r.width() - 10, 12), Qt::AlignLeft | Qt::AlignVCenter, topText);
    p.drawText(QRectF(r.left() + 5, r.bottom() - 12, r.width() - 10, 11), Qt::AlignLeft | Qt::AlignVCenter,
        QString("W · min %1").arg(formatSignedKm(minKm, 1)));
    p.drawText(QRectF(r.left() + 5, r.bottom() - 12, r.width() - 10, 11), Qt::AlignRight | Qt::AlignVCenter,
        QStringLiteral("E"));
}

// ============================================================================
// LunarFeaturePopup
// ============================================================================

LunarFeaturePopup::LunarFeaturePopup(QWidget* parent)
    : QFrame(parent)
{
    setObjectName("atlasFeaturePopup");
    setFrameShape(QFrame::StyledPanel);
    setFrameShadow(QFrame::Raised);
    setAutoFillBackground(true);
    setFocusPolicy(Qt::ClickFocus);
    setMinimumWidth(330);
    setMaximumWidth(420);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(6);

    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(6);
    titleLabel_ = new QLabel(this);
    titleLabel_->setObjectName("atlasPopupTitleLabel");
    titleLabel_->setWordWrap(true);
    QFont tf = titleLabel_->font();
    tf.setBold(true);
    tf.setPointSize(tf.pointSize() + 1);
    titleLabel_->setFont(tf);
    headerRow->addWidget(titleLabel_, 1);

    closeButton_ = new QToolButton(this);
    closeButton_->setObjectName("atlasFeaturePopupClose");
    closeButton_->setText(QString::fromUtf8("×"));
    closeButton_->setToolTip("Close feature card (Esc)");
    closeButton_->setAutoRaise(true);
    closeButton_->setFixedSize(22, 22);
    headerRow->addWidget(closeButton_, 0, Qt::AlignTop);
    root->addLayout(headerRow);

    auto* bodyRow = new QHBoxLayout();
    bodyRow->setSpacing(10);

    auto* thumbCol = new QVBoxLayout();
    thumbCol->setSpacing(2);
    thumbnailLabel_ = new QLabel(this);
    thumbnailLabel_->setObjectName("atlasPopupThumbLabel");
    thumbnailLabel_->setFixedSize(128, 128);
    thumbnailLabel_->setAlignment(Qt::AlignCenter);
    thumbnailLabel_->setFrameShape(QFrame::Box);
    thumbnailLabel_->hide();
    thumbCol->addWidget(thumbnailLabel_, 0, Qt::AlignTop);

    thumbnailCaptionLabel_ = new QLabel(this);
    thumbnailCaptionLabel_->setAlignment(Qt::AlignCenter);
    thumbnailCaptionLabel_->setWordWrap(true);
    thumbnailCaptionLabel_->setMaximumWidth(128);
    QFont cf = thumbnailCaptionLabel_->font();
    cf.setPointSizeF(std::max(7.0, cf.pointSizeF() - 1.5));
    thumbnailCaptionLabel_->setFont(cf);
    thumbnailCaptionLabel_->setProperty("secondaryLabel", true);
    thumbnailCaptionLabel_->hide();
    thumbCol->addWidget(thumbnailCaptionLabel_, 0, Qt::AlignTop);
    thumbCol->addStretch(1);
    bodyRow->addLayout(thumbCol);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(4);
    metaLabel_ = new QLabel(this);
    metaLabel_->setObjectName("atlasPopupMetaLabel");
    metaLabel_->setWordWrap(true);
    metaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    textCol->addWidget(metaLabel_);

    noteLabel_ = new QLabel(this);
    noteLabel_->setObjectName("atlasPopupNoteLabel");
    noteLabel_->setWordWrap(true);
    noteLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont nf = noteLabel_->font();
    nf.setItalic(true);
    noteLabel_->setFont(nf);
    noteLabel_->hide();
    textCol->addWidget(noteLabel_);
    textCol->addStretch(1);
    bodyRow->addLayout(textCol, 1);
    root->addLayout(bodyRow);

    profileWidget_ = new LunarElevationProfileWidget(this);
    profileWidget_->setObjectName("atlasPopupProfileWidget");
    profileWidget_->hide();
    root->addWidget(profileWidget_);

    nearbyLabel_ = new QLabel(this);
    nearbyLabel_->setObjectName("atlasPopupNearbyLabel");
    nearbyLabel_->setWordWrap(true);
    nearbyLabel_->setProperty("secondaryLabel", true);
    nearbyLabel_->hide();
    root->addWidget(nearbyLabel_);

    connect(closeButton_, &QToolButton::clicked, this, [this] {
        hide();
        emit closed();
    });

    auto* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escShortcut->setContext(Qt::WindowShortcut);
    connect(escShortcut, &QShortcut::activated, this, [this] {
        if (isVisible())
        {
            hide();
            emit closed();
        }
    });
}

void LunarFeaturePopup::setFeatureDetails(const LunarFeatureDetails& details)
{
    if (!details.projected.feature)
    {
        hide();
        return;
    }
    const LunarFeature& f = *details.projected.feature;
    titleLabel_->setText(QString("%1  ·  %2")
        .arg(QString::fromUtf8(f.name), lunarFeatureKindName(f.kind)));
    metaLabel_->setText(formatFeatureMetaText(details));

    if (f.note && f.note[0] != '\0')
    {
        noteLabel_->setText(QString::fromUtf8(f.note));
        noteLabel_->show();
    }
    else
    {
        noteLabel_->hide();
    }

    if (details.surface.valid && !details.surface.referenceImage.isNull())
    {
        thumbnailLabel_->setPixmap(QPixmap::fromImage(details.surface.referenceImage)
            .scaled(thumbnailLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        thumbnailLabel_->show();
        thumbnailCaptionLabel_->setText(details.surface.usedLiveSun
            ? QStringLiteral("NASA LRO · live Sun")
            : QStringLiteral("NASA LRO · relief view"));
        thumbnailCaptionLabel_->show();
    }
    else
    {
        thumbnailLabel_->clear();
        thumbnailLabel_->hide();
        thumbnailCaptionLabel_->hide();
    }

    if (details.surface.valid && details.surface.profileKm.size() >= 2)
    {
        profileWidget_->setProfile(details.surface.profileKm, details.surface.profileSpanKm);
        profileWidget_->show();
    }
    else
    {
        profileWidget_->clear();
        profileWidget_->hide();
    }

    const QString nearbyText = formatNearbyText(details.nearby);
    if (!nearbyText.isEmpty())
    {
        nearbyLabel_->setText(nearbyText);
        nearbyLabel_->show();
    }
    else
    {
        nearbyLabel_->hide();
    }

    adjustSize();
}

void LunarFeaturePopup::positionNear(QPointF anchorWidgetPos, const QRect& bounds)
{
    const int margin = 10;
    const int maxW = std::max(240, bounds.width() - 2 * margin);
    const int w = std::clamp(std::max(sizeHint().width(), 340), 240, std::min(420, maxW));
    setFixedWidth(w);
    if (layout())
        layout()->activate();
    const int h = (layout() && layout()->hasHeightForWidth())
        ? layout()->heightForWidth(w)
        : sizeHint().height();
    resize(w, std::min(h, std::max(140, bounds.height() - 2 * margin)));

    int x = static_cast<int>(std::lround(anchorWidgetPos.x())) + 18;
    if (x + width() > bounds.right() - margin)
        x = static_cast<int>(std::lround(anchorWidgetPos.x())) - 18 - width();
    x = std::clamp(x, bounds.left() + margin, std::max(bounds.left() + margin, bounds.right() - width() - margin));

    int y = static_cast<int>(std::lround(anchorWidgetPos.y())) - height() / 2;
    y = std::clamp(y, bounds.top() + margin, std::max(bounds.top() + margin, bounds.bottom() - height() - margin));

    move(x, y);
}

void LunarFeaturePopup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        hide();
        emit closed();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

void LunarFeaturePopup::mousePressEvent(QMouseEvent* event)
{
    // Absorb clicks inside the card so they do not dismiss it or pan the preview behind it.
    event->accept();
}

void LunarFeaturePopup::mouseReleaseEvent(QMouseEvent* event)
{
    event->accept();
}

// ============================================================================
// LunarAtlasPanel
// ============================================================================

LunarAtlasPanel::LunarAtlasPanel(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* headerWrap = new QHBoxLayout;
    headerWrap->setContentsMargins(6, 6, 6, 2);
    modeHeader_ = new ModeHeaderBadge(ModeHeaderBadge::Variant::SidebarBanner, WorkspaceMode::LunarAtlas, this);
    modeHeader_->setObjectName("lunarAtlasModeHeader");
    headerWrap->addWidget(modeHeader_);
    outer->addLayout(headerWrap);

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
        "Identify lunar features in the open image or in recent steady preview frames.");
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

    captureUtcButton_ = new QPushButton("Capture UTC…", solveBox);
    captureUtcButton_->setObjectName("atlasCaptureUtcButton");
    captureUtcButton_->setToolTip("Set the capture time for this image to help the offline solver match the lighting.");
    captureUtcButton_->hide();
    connect(captureUtcButton_, &QPushButton::clicked, this, &LunarAtlasPanel::captureUtcRequested);
    solveLayout->addWidget(captureUtcButton_);

    autoIdentifyCheck_ = new QCheckBox("Auto-identify when telescope settles", solveBox);
    autoIdentifyCheck_->setObjectName("atlasAutoIdentifyCheck");
    autoIdentifyCheck_->setToolTip(
        "Automatically stacks recent steady frames and identifies the Moon once the view has been steady for 2.5 seconds, "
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

    statusLabel_ = new QLabel("Open a Moon image or start preview.", solveBox);
    statusLabel_->setObjectName("atlasStatusLabel");
    statusLabel_->setWordWrap(true);
    solveLayout->addWidget(statusLabel_);

    detailLabel_ = new QLabel(solveBox);
    detailLabel_->setTextFormat(Qt::PlainText);
    detailLabel_->setWordWrap(true);
    detailLabel_->setProperty("secondaryLabel", true);
    detailLabel_->hide();
    solveLayout->addWidget(detailLabel_);

    solutionLabel_ = new QLabel(solveBox);
    solutionLabel_->setObjectName("atlasSolutionLabel");
    solutionLabel_->setWordWrap(true);
    solveLayout->addWidget(solutionLabel_);
    root->addWidget(solveBox);

    // --- Live Feature Info Card ---
    auto* infoBox = new QGroupBox("Feature info", content);
    auto* infoLayout = new QVBoxLayout(infoBox);
    infoLayout->setSpacing(5);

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

    auto* visualRow = new QHBoxLayout();
    visualRow->setSpacing(8);
    auto* thumbBox = new QVBoxLayout();
    thumbBox->setSpacing(2);
    featureThumbLabel_ = new QLabel(infoBox);
    featureThumbLabel_->setObjectName("atlasFeatureThumbLabel");
    featureThumbLabel_->setFixedSize(112, 112);
    featureThumbLabel_->setAlignment(Qt::AlignCenter);
    featureThumbLabel_->setFrameShape(QFrame::Box);
    featureThumbLabel_->hide();
    thumbBox->addWidget(featureThumbLabel_, 0, Qt::AlignTop);

    featureThumbCaption_ = new QLabel(infoBox);
    featureThumbCaption_->setAlignment(Qt::AlignCenter);
    featureThumbCaption_->setMaximumWidth(112);
    QFont capF = featureThumbCaption_->font();
    capF.setPointSizeF(std::max(7.0, capF.pointSizeF() - 1.5));
    featureThumbCaption_->setFont(capF);
    featureThumbCaption_->setProperty("secondaryLabel", true);
    featureThumbCaption_->hide();
    thumbBox->addWidget(featureThumbCaption_, 0, Qt::AlignTop);
    visualRow->addLayout(thumbBox);

    featureMetaLabel_ = new QLabel("Click any labeled crater, mare, mountain, or landing site on the preview or list below.", infoBox);
    featureMetaLabel_->setObjectName("atlasFeatureMetaLabel");
    featureMetaLabel_->setWordWrap(true);
    visualRow->addWidget(featureMetaLabel_, 1, Qt::AlignTop);
    infoLayout->addLayout(visualRow);

    featureProfileWidget_ = new LunarElevationProfileWidget(infoBox);
    featureProfileWidget_->setObjectName("atlasFeatureProfileWidget");
    featureProfileWidget_->hide();
    infoLayout->addWidget(featureProfileWidget_);

    featureNearbyLabel_ = new QLabel(infoBox);
    featureNearbyLabel_->setObjectName("atlasFeatureNearbyLabel");
    featureNearbyLabel_->setWordWrap(true);
    featureNearbyLabel_->setProperty("secondaryLabel", true);
    featureNearbyLabel_->hide();
    infoLayout->addWidget(featureNearbyLabel_);

    featureNoteLabel_ = new QLabel(infoBox);
    featureNoteLabel_->setWordWrap(true);
    featureNoteLabel_->hide();
    infoLayout->addWidget(featureNoteLabel_);

    topographyNoteLabel_ = new QLabel(infoBox);
    topographyNoteLabel_->setObjectName("atlasTopographyNoteLabel");
    topographyNoteLabel_->setWordWrap(true);
    topographyNoteLabel_->setProperty("secondaryLabel", true);
    topographyNoteLabel_->hide();
    infoLayout->addWidget(topographyNoteLabel_);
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
    showGuidingLockCheck_ = new QCheckBox("Show guiding lock", layerBox);
    showGuidingLockCheck_->setObjectName("atlasShowGuidingLockCheck");

    showCratersCheck_->setToolTip("Show named lunar craters on the live preview overlay.");
    showMariaCheck_->setToolTip("Show lunar maria, bays, lakes, and basins on the live preview overlay.");
    showMountainsCheck_->setToolTip("Show mountain ranges, isolated peaks, valleys, rilles, and scarps.");
    showLandersCheck_->setToolTip("Show historic Apollo, Luna, Surveyor, Chang'e, and Chandrayaan landing sites.");
    showGridCheck_->setToolTip("Show a 15-degree selenographic latitude/longitude grid and Lunar North arrow.");
    showRingsCheck_->setToolTip("Draw foreshortened ellipses sized to each visible crater's real diameter.");
    showGuidingLockCheck_->setToolTip("Show the guiding lock box and its tracked position on the Lunar Atlas preview.");

    showCratersCheck_->setChecked(true);
    showMariaCheck_->setChecked(true);
    showMountainsCheck_->setChecked(true);
    showLandersCheck_->setChecked(true);
    showGridCheck_->setChecked(true);
    showRingsCheck_->setChecked(true);
    showGuidingLockCheck_->setChecked(QSettings().value("lunarAtlas/showGuidingLock", false).toBool());

    layerGrid->addWidget(showCratersCheck_, 0, 0);
    layerGrid->addWidget(showMariaCheck_, 0, 1);
    layerGrid->addWidget(showMountainsCheck_, 1, 0);
    layerGrid->addWidget(showLandersCheck_, 1, 1);
    layerGrid->addWidget(showGridCheck_, 2, 0);
    layerGrid->addWidget(showRingsCheck_, 2, 1);
    layerGrid->addWidget(showGuidingLockCheck_, 3, 0, 1, 2);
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
    connect(showGuidingLockCheck_, &QCheckBox::toggled, this, [this](bool show) {
        QSettings().setValue("lunarAtlas/showGuidingLock", show);
        emit showGuidingLockToggled(show);
    });
    connect(featureList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        const QListWidgetItem* item = featureList_->item(row);
        if (!item) return;
        const auto* feature = reinterpret_cast<const LunarFeature*>(item->data(Qt::UserRole).value<quintptr>());
        emit featureListSelected(feature);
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

bool LunarAtlasPanel::showGuidingLock() const
{
    return showGuidingLockCheck_->isChecked();
}

void LunarAtlasPanel::emitFilterChanged()
{
    emit filterChanged(filter());
}

void LunarAtlasPanel::setStreamRunning(bool running)
{
    streamRunning_ = running;
    setIdentifyAllowed(identifyAllowed_);
}

void LunarAtlasPanel::setStillImage(bool loaded, bool opening)
{
    stillImage_ = loaded;
    captureUtcButton_->setVisible(loaded);
    captureUtcButton_->setEnabled(!opening);
    autoIdentifyCheck_->setEnabled(!loaded && !opening);
    saveWithRecordingCheck_->setEnabled(!loaded && !opening);
    setIdentifyAllowed(identifyAllowed_);
}

void LunarAtlasPanel::setIdentifyAllowed(bool allowed)
{
    identifyAllowed_ = allowed;
    identifyButton_->setEnabled((streamRunning_ || stillImage_) && identifyAllowed_ && !solving_);
}

void LunarAtlasPanel::setSolving(bool solving)
{
    solving_ = solving;
    setIdentifyAllowed(identifyAllowed_);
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
            solutionLabel_->clear();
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
    if (view->undatedEstimate && view->librationFitted)
        lines << QString("Note: capture UTC unknown — libration fitted from the image (%1° lat, %2° lon); "
                         "coordinates are approximate.")
                     .arg(view->lat0Deg, 0, 'f', 1).arg(view->lon0Deg, 0, 'f', 1);
    else if (view->undatedEstimate)
        lines << "Note: capture UTC unknown — libration assumed (0°, 0°); coordinates are approximate.";
    if (!scaleOk)
        lines << "Warning: fitted scale disagrees with configured optics; verify crater overlay.";
    solutionLabel_->setText(lines.join('\n'));
}

void LunarAtlasPanel::setVisibleFeatures(const std::vector<ProjectedLunarFeature>& features,
    const LunarFeature* selectedFeature)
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
        item->setData(Qt::UserRole, QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(p.feature)));
        if (selectedFeature && p.feature == selectedFeature)
            selectRow = featureList_->count() - 1;
    }
    if (selectRow >= 0)
        featureList_->setCurrentRow(selectRow);
}

void LunarAtlasPanel::setTopographyNote(const QString& note)
{
    if (!topographyNoteLabel_)
        return;
    topographyNoteLabel_->setText(note);
    topographyNoteLabel_->setVisible(!note.isEmpty());
}

void LunarAtlasPanel::setSelectedFeature(const std::optional<ProjectedLunarFeature>& feature)
{
    if (!feature || !feature->feature)
    {
        setSelectedFeatureDetails(std::nullopt);
        return;
    }
    LunarFeatureDetails d;
    d.projected = *feature;
    d.solar = computeLunarFeatureSolarInfo(LunarView{}, feature->feature->lonDeg, feature->feature->latDeg, feature->feature->depthKm);
    d.nearby = nearestLunarFeatures(feature->feature->lonDeg, feature->feature->latDeg, feature->feature, 3);
    setSelectedFeatureDetails(d);
}

void LunarAtlasPanel::setSelectedFeatureDetails(const std::optional<LunarFeatureDetails>& details)
{
    if (!details || !details->projected.feature)
    {
        featureTitleLabel_->setText("No feature selected");
        featureMetaLabel_->setText("Click any labeled crater, mare, mountain, or landing site on the preview or list below.");
        featureThumbLabel_->clear();
        featureThumbLabel_->hide();
        featureThumbCaption_->hide();
        featureProfileWidget_->clear();
        featureProfileWidget_->hide();
        featureNearbyLabel_->hide();
        featureNoteLabel_->hide();
        return;
    }

    const LunarFeature& f = *details->projected.feature;
    featureTitleLabel_->setText(QString("%1  ·  %2").arg(QString::fromUtf8(f.name), lunarFeatureKindName(f.kind)));
    featureMetaLabel_->setText(formatFeatureMetaText(*details));

    if (details->surface.valid && !details->surface.referenceImage.isNull())
    {
        featureThumbLabel_->setPixmap(QPixmap::fromImage(details->surface.referenceImage)
            .scaled(featureThumbLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        featureThumbLabel_->show();
        featureThumbCaption_->setText(details->surface.usedLiveSun
            ? QStringLiteral("LRO · live Sun")
            : QStringLiteral("LRO · relief view"));
        featureThumbCaption_->show();
    }
    else
    {
        featureThumbLabel_->clear();
        featureThumbLabel_->hide();
        featureThumbCaption_->hide();
    }

    if (details->surface.valid && details->surface.profileKm.size() >= 2)
    {
        featureProfileWidget_->setProfile(details->surface.profileKm, details->surface.profileSpanKm);
        featureProfileWidget_->show();
    }
    else
    {
        featureProfileWidget_->clear();
        featureProfileWidget_->hide();
    }

    const QString nearbyText = formatNearbyText(details->nearby);
    if (!nearbyText.isEmpty())
    {
        featureNearbyLabel_->setText(nearbyText);
        featureNearbyLabel_->show();
    }
    else
    {
        featureNearbyLabel_->hide();
    }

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
    std::optional<double> solarElevationDeg, const QString& nearestName,
    std::optional<double> elevationKm)
{
    if (!coord)
    {
        cursorLabel_->setText("Cursor: off lunar disk (or unsolved)");
        return;
    }
    QString text = "Cursor: " + formatSelenographicCoord(*coord);
    if (elevationKm)
        text += " · Elev " + formatSignedKm(*elevationKm, 2);
    if (solarElevationDeg)
        text += QString(" · Sun %1°").arg(*solarElevationDeg, 0, 'f', 1);
    if (!nearestName.isEmpty())
        text += " · near " + nearestName;
    cursorLabel_->setText(text);
}

void LunarAtlasPanel::refreshTheme()
{
    if (modeHeader_) modeHeader_->refreshTheme();
}
