#include "ui/resharpen_dialog.h"

#include "timelapse/combine_exposures.h"
#include "timelapse/raw_rebuild.h"
#include "timelapse/stack_processor.h"
#include "ui/histogram_plot.h"
#include "ui/preview_widget.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"
#include "ui/widgets/elided_label.h"
#include "ui/widgets/stack_quality_plot.h"
#include "ui/widgets/theme.h"
#include "ui/widgets/workspace_mode.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QCloseEvent>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <QtGui/QScreen>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

// What a tile-aligned run measured, and the stacks it could not align.
QString alignmentSummary(const TimelapseExportResult& res, bool cropped)
{
    QStringList lines;
    const auto shake = [](const ShakeMeasurement& s) { return QString("%1 px before, %2 px after").arg(s.before, 0, 'f', 2).arg(s.after, 0, 'f', 2); };
    if (res.shake.known()) lines << QString("Shake from stack to stack: %1 (%2 places).").arg(shake(res.shake)).arg(res.shake.places);
    if (res.cropShake.known()) lines << QString("In the export crop: %1 (%2 places).").arg(shake(res.cropShake)).arg(res.cropShake.places);
    else if (cropped && res.shake.known()) lines << "The export crop is too small to measure its shake separately.";
    if (!res.notAligned.isEmpty())
    {
        constexpr int kNamed = 5;
        lines << (res.notAligned.size() == 1 ? QString("1 stack had too few usable points and keeps its saved alignment: %1%2")
            : QString("%1 stacks had too few usable points and keep their saved alignment: %2%3").arg(res.notAligned.size()))
            .arg(res.notAligned.mid(0, kNamed).join(", "), res.notAligned.size() > kNamed ? ", …" : ".");
    }
    return lines.join('\n');
}

QWidget* makeSliderRow(QWidget* parent, QDoubleSpinBox* spin, QSlider*& outSlider,
    const QString& sliderObjectName, double sliderMin, double sliderMax, double scale)
{
    auto* row = new QWidget(parent);
    auto* lay = new QHBoxLayout(row);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);
    outSlider = new QSlider(Qt::Horizontal, row);
    outSlider->setObjectName(sliderObjectName);
    outSlider->setToolTip(spin->toolTip());
    outSlider->setRange(static_cast<int>(std::lround(sliderMin * scale)),
                        static_cast<int>(std::lround(sliderMax * scale)));
    outSlider->setValue(std::clamp(static_cast<int>(std::lround(spin->value() * scale)),
                                   outSlider->minimum(), outSlider->maximum()));
    spin->setMinimumWidth(84);
    lay->addWidget(outSlider, 1);
    lay->addWidget(spin);

    QObject::connect(outSlider, &QSlider::valueChanged, spin, [spin, scale](int v) {
        spin->setValue(static_cast<double>(v) / scale);
    });
    QObject::connect(spin, &QDoubleSpinBox::valueChanged, outSlider, [outSlider, scale](double v) {
        const QSignalBlocker b(outSlider);
        outSlider->setValue(std::clamp(static_cast<int>(std::lround(v * scale)),
                                       outSlider->minimum(), outSlider->maximum()));
    });
    return row;
}

WorkspaceMode workflowPaletteMode(TimelapsePreset preset)
{
    switch (preset)
    {
    case TimelapsePreset::Moon: return WorkspaceMode::Shadows;
    case TimelapsePreset::Planet: return WorkspaceMode::Flashes;
    case TimelapsePreset::FixedCamera: return WorkspaceMode::Sky;
    }
    return WorkspaceMode::Shadows;
}

QPixmap renderWorkflowPixmap(TimelapsePreset preset, int logicalSize, qreal dpr,
    const QColor& fg, const QColor& accent, const QColor& bgCut)
{
    const int px = std::max(1, static_cast<int>(std::lround(logicalSize * dpr)));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(dpr);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double s = static_cast<double>(logicalSize);
    const double cx = s * 0.5;
    const double cy = s * 0.5;
    const double r = s * 0.34;

    if (preset == TimelapsePreset::Moon)
    {
        // Shaded lunar globe with curved terminator and two subtle craters.
        QColor limb = fg;
        limb.setAlpha(130);
        p.setPen(QPen(limb, std::max(1.0, s * 0.06)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx, cy), r, r);

        QPainterPath disk;
        disk.addEllipse(QPointF(cx, cy), r, r);
        QPainterPath shadow;
        shadow.addEllipse(QRectF(cx - r * 0.15, cy - r * 1.12, r * 1.55, r * 2.24));
        QPainterPath sunlit = disk.subtracted(shadow);
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawPath(sunlit);

        p.setPen(QPen(accent, std::max(0.9, s * 0.065)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx - r * 0.34, cy - r * 0.22), r * 0.22, r * 0.22);
        p.drawEllipse(QPointF(cx - r * 0.18, cy + r * 0.34), r * 0.15, r * 0.15);
    }
    else if (preset == TimelapsePreset::Planet)
    {
        // Ringed planet (Saturn) + bright moon dot (Titan).
        const double gr = r * 0.68;
        p.save();
        p.translate(cx - s * 0.04, cy + s * 0.02);
        p.rotate(-22.0);
        // Back half of ring
        p.setPen(QPen(accent, std::max(1.2, s * 0.085), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(-gr * 1.95, -gr * 0.55, gr * 3.90, gr * 1.10), 0, 180 * 16);
        // Planet globe
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawEllipse(QPointF(0.0, 0.0), gr, gr * 0.92);
        // Subtle equatorial band
        p.setPen(QPen(bgCut, std::max(0.8, s * 0.05)));
        p.drawLine(QPointF(-gr * 0.78, -gr * 0.10), QPointF(gr * 0.78, -gr * 0.10));
        // Front half of ring
        p.setPen(QPen(accent, std::max(1.2, s * 0.085), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(-gr * 1.95, -gr * 0.55, gr * 3.90, gr * 1.10), 180 * 16, 180 * 16);
        p.restore();
        // Distant moon dot
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawEllipse(QPointF(cx + r * 0.98, cy - r * 0.76), std::max(1.2, s * 0.075), std::max(1.2, s * 0.075));
    }
    else
    {
        // Fixed camera: wide framing viewfinder corners + horizon arc + stars.
        const QRectF frame(cx - r * 1.12, cy - r * 0.86, r * 2.24, r * 1.72);
        p.setPen(QPen(fg, std::max(1.0, s * 0.065), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(frame, s * 0.10, s * 0.10);

        p.setPen(QPen(accent, std::max(1.1, s * 0.07), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(frame.left() + r * 0.15, frame.bottom() - r * 0.62,
            frame.width() - r * 0.30, r * 0.85), 15 * 16, 150 * 16);

        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawEllipse(QPointF(cx - r * 0.48, cy - r * 0.30), std::max(1.0, s * 0.065), std::max(1.0, s * 0.065));
        p.drawEllipse(QPointF(cx + r * 0.42, cy - r * 0.18), std::max(1.2, s * 0.08), std::max(1.2, s * 0.08));
        p.setBrush(fg);
        p.drawEllipse(QPointF(cx + r * 0.02, cy - r * 0.44), std::max(0.9, s * 0.055), std::max(0.9, s * 0.055));
    }
    return pm;
}

// Feature-91: histogram of the displayed After preview (0–255 brightness).
PreviewHistogram displayedImageHistogram(const QImage& image)
{
    PreviewHistogram histogram;
    if (image.isNull()) return histogram;
    histogram.binCount = 256;
    histogram.rangeMinimum = 0;
    histogram.rangeMaximum = 255;
    histogram.maximumCode = 255;
    const QImage gray = image.format() == QImage::Format_Grayscale8
        ? image : image.convertToFormat(QImage::Format_Grayscale8);
    histogram.observedMinimum = 255;
    histogram.observedMaximum = 0;
    for (int y = 0; y < gray.height(); ++y)
    {
        const uchar* row = gray.constScanLine(y);
        for (int x = 0; x < gray.width(); ++x)
        {
            const int value = row[x];
            ++histogram.bins[static_cast<size_t>(value)];
            ++histogram.sampleCount;
            histogram.observedMinimum = std::min(histogram.observedMinimum, value);
            histogram.observedMaximum = std::max(histogram.observedMaximum, value);
        }
    }
    histogram.zeroCount = histogram.bins[0];
    histogram.maximumCodeCount = histogram.bins[255];
    if (histogram.sampleCount == 0) histogram.observedMinimum = histogram.observedMaximum = 0;
    return histogram;
}

int histogramMedian(const PreviewHistogram& histogram)
{
    if (histogram.sampleCount == 0 || histogram.binCount <= 0) return 0;
    const uint64_t half = histogram.sampleCount / 2;
    uint64_t seen = 0;
    for (int i = 0; i < histogram.binCount; ++i)
    {
        seen += histogram.bins[static_cast<size_t>(i)];
        if (seen > half) return histogram.rangeMinimum + i;
    }
    return histogram.rangeMaximum;
}

QIcon makeWorkflowIcon(TimelapsePreset preset, int logicalSize, bool active, UiTheme theme)
{
    const WorkspaceVisuals v = workspaceVisuals(workflowPaletteMode(preset), theme);
    const QColor fg = active ? v.activeIconFg : v.iconFg;
    const QColor acc = active ? v.activeIconAccent : v.iconAccent;
    const QColor cut = active ? v.activeBg : v.idleBg;
    QIcon icon;
    icon.addPixmap(renderWorkflowPixmap(preset, logicalSize, 1.0, fg, acc, cut));
    icon.addPixmap(renderWorkflowPixmap(preset, logicalSize, 2.0, fg, acc, cut));
    return icon;
}

} // namespace

ResharpenDialog::ResharpenDialog(QString timelapsesRoot, const QString& initialSessionDir, QWidget* parent)
    : QDialog(parent)
    , timelapsesRoot_(std::move(timelapsesRoot))
{
    setObjectName("resharpenDialog");
    setWindowTitle("Process time-lapse");
    setWindowFlags((windowFlags() & ~Qt::WindowContextHelpButtonHint) | Qt::WindowMinMaxButtonsHint);
    setSizeGripEnabled(true);
    QSize initialSize(1260, 760);
    if (const QScreen* scr = (parent && parent->screen()) ? parent->screen() : QGuiApplication::primaryScreen())
    {
        const QRect avail = scr->availableGeometry();
        if (avail.isValid())
        {
            initialSize.setWidth(std::min(initialSize.width(), std::max(960, avail.width() - 40)));
            initialSize.setHeight(std::min(initialSize.height(), std::max(560, avail.height() - 60)));
        }
    }
    resize(initialSize);

    auto* root = new QVBoxLayout(this);

    auto* topRow = new QHBoxLayout();
    sessionLabel_ = new QLabel("No session chosen", this);
    sessionLabel_->setObjectName("resharpenSessionLabel");
    browseBtn_ = new QPushButton("Open session…", this);
    browseBtn_->setObjectName("resharpenBrowse");
    stackCombo_ = new QComboBox(this);
    stackCombo_->setObjectName("resharpenStackCombo");
    stackCombo_->setToolTip("Choose which saved stack to preview. Defaults to the sharpest clear stack (used as the "
        "reference for brightness levelling).");
    browseBtn_->setToolTip("Open a finished time-lapse or a previous processing run with saved FITS stacks.");
    auto* previewStackLabel = new QLabel("Preview stack:", this);
    previewStackLabel->setBuddy(stackCombo_);
    topRow->addWidget(sessionLabel_, 1);
    topRow->addWidget(previewStackLabel);
    topRow->addWidget(stackCombo_);
    rebuildRawBtn_ = new QPushButton("Rebuild stacks from raw SER…", this);
    rebuildRawBtn_->setObjectName("resharpenRebuildRaw");
    rebuildRawBtn_->setEnabled(false);
    topRow->addWidget(browseBtn_);
    topRow->addWidget(rebuildRawBtn_);
    combineBtn_ = new QPushButton("Combine the two exposures…", this);
    combineBtn_->setObjectName("resharpenCombine");
    combineBtn_->hide();
    topRow->addWidget(combineBtn_);
    root->addLayout(topRow);

    auto* mainSplitter = new QSplitter(Qt::Horizontal, this);
    mainSplitter->setObjectName("resharpenSplitter");
    mainSplitter->setChildrenCollapsible(false);

    // Left: full-height stack/frame list for quick inspection and keep/drop overrides
    stackListBox_ = new QGroupBox("Frames / stacks", mainSplitter);
    stackListBox_->setObjectName("resharpenStackListBox");
    stackListBox_->setMinimumWidth(240);
    auto* stackListLay = new QVBoxLayout(stackListBox_);
    stackListLay->setContentsMargins(6, 6, 6, 6);
    stackTable_ = new QTableWidget(0, 5, stackListBox_);
    stackTable_->setObjectName("resharpenStackTable");
    stackTable_->setHorizontalHeaderLabels({"Keep", "Stack", "Quality", "Ref", "Status"});
    stackTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    stackTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    stackTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    stackTable_->setAlternatingRowColors(true);
    stackTable_->verticalHeader()->setVisible(false);
    stackTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    stackTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    stackTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    stackTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    stackTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    stackTable_->setToolTip("Every stack in the session with its sharpness score and keep/drop status. Click or use "
        "Up/Down arrow keys to inspect a frame in the Before/After preview, or tick/untick Keep to override the quality filter.");
    stackListLay->addWidget(stackTable_);
    mainSplitter->addWidget(stackListBox_);

    // Center: synchronized full-resolution before / after previews with zoom & pan
    auto* previewPane = new QWidget(mainSplitter);
    auto* previewCol = new QVBoxLayout(previewPane);
    previewCol->setContentsMargins(0, 0, 0, 0);
    auto* zoomRow = new QHBoxLayout();
    zoomRow->setContentsMargins(0, 0, 0, 0);
    zoomRow->setSpacing(4);
    auto makeZoomBtn = [&](const QString& text, const QString& objName, const QString& tip) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(objName);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setToolTip(tip);
        zoomRow->addWidget(btn);
        return btn;
    };
    zoomFitBtn_ = makeZoomBtn("Fit", "resharpenZoomFit", "Fit the stack to the preview pane.");
    zoomFitBtn_->setChecked(true);
    zoom100Btn_ = makeZoomBtn("100%", "resharpenZoom100", "Show actual pixels (1:1) to judge sharpening.");
    zoom200Btn_ = makeZoomBtn("200%", "resharpenZoom200", "Zoom to 200% of actual pixels.");
    zoom400Btn_ = makeZoomBtn("400%", "resharpenZoom400", "Zoom to 400% of actual pixels.");
    zoomReadout_ = new QLabel("Fit", this);
    zoomReadout_->setObjectName("resharpenZoomLabel");
    blinkBtn_ = new QToolButton(this);
    blinkBtn_->setObjectName("resharpenBlink");
    blinkBtn_->setText("Blink");
    blinkBtn_->setCheckable(true);
    blinkBtn_->setToolTip("Alternates the After pane between After and Before, twice a second, so the change "
        "made by the sharpening stands out. Best at 100% or 200%.");
    showPoints_ = new QCheckBox("Show alignment points", this);
    showPoints_->setObjectName("resharpenShowPoints");
    showPoints_->setChecked(true);
    showPoints_->setToolTip("Draws the alignment points and the exclusion zones on Before and After. Untick it to judge "
        "the sharpening on the picture alone: the alignment uses them all the same. Edit points and Draw exclusion zone "
        "tick it again.");
    auto* zoomHint = new ElidedLabel("Mouse wheel: zoom · Drag: pan (synced)", Qt::ElideRight, this);
    zoomHint->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    zoomHint->setShortForms({"Wheel: zoom · Drag: pan", "Wheel: zoom", ""}); // nothing rather than half a word
    zoomHint->setStyleSheet("color: #888888;");
    zoomRow->addSpacing(6);
    zoomRow->addWidget(zoomReadout_);
    zoomRow->addSpacing(10);
    zoomRow->addWidget(blinkBtn_);
    zoomRow->addSpacing(10);
    zoomRow->addWidget(showPoints_);
    zoomRow->addWidget(zoomHint, 1);
    previewCol->addLayout(zoomRow);

    auto makePreviewView = [](QWidget* parent, const QString& objName) {
        auto* view = new PreviewWidget(parent);
        view->setObjectName(objName);
        view->setDragMode(PreviewWidget::DragMode::Pan);
        view->setPixelSelectionEnabled(false);
        view->setEmptyText("No FITS stacks found");
        view->setMinimumSize(280, 150);
        view->setToolTip("Mouse wheel: zoom · Drag: pan. Before and After stay synchronized.");
        return view;
    };

    auto* beforeBox = new QGroupBox("Before (saved stack)", previewPane);
    auto* beforeLay = new QVBoxLayout(beforeBox);
    beforeLay->setContentsMargins(4, 4, 4, 4);
    beforeView_ = makePreviewView(beforeBox, "resharpenBefore");
    beforeLay->addWidget(beforeView_);

    afterBox_ = new QGroupBox("After (processing preview)", previewPane);
    afterBox_->setObjectName("resharpenAfterBox");
    auto* afterLay = new QVBoxLayout(afterBox_);
    afterLay->setContentsMargins(4, 4, 4, 4);
    afterView_ = makePreviewView(afterBox_, "resharpenAfter");
    afterLay->addWidget(afterView_);

    previewCol->addWidget(beforeBox, 1);
    previewCol->addWidget(afterBox_, 1);

    // Feature-91: the displayed After preview's histogram, below the After image.
    afterHistogramBox_ = new QGroupBox("After histogram", previewPane);
    afterHistogramBox_->setObjectName("resharpenAfterHistogramBox");
    auto* histLay = new QVBoxLayout(afterHistogramBox_);
    histLay->setContentsMargins(4, 4, 4, 4);
    histLay->setSpacing(2);
    afterHistogram_ = new HistogramPlot(afterHistogramBox_);
    afterHistogram_->setObjectName("resharpenAfterHistogram");
    afterHistogram_->setAxisLabel("After preview brightness (0–255)");
    afterHistogram_->setMinimumHeight(76);
    afterHistogram_->setMaximumHeight(96);
    afterHistogram_->setToolTip("Brightness distribution of the displayed After preview from 0 to 255. "
        "Updates as sharpening, stretching and brightness settings change.");
    histLay->addWidget(afterHistogram_);
    afterHistogramStats_ = new QLabel(afterHistogramBox_);
    afterHistogramStats_->setObjectName("resharpenAfterHistogramStats");
    afterHistogramStats_->setStyleSheet("color: #888888; font-size: 11px;");
    histLay->addWidget(afterHistogramStats_);
    previewCol->addWidget(afterHistogramBox_, 0);
    mainSplitter->addWidget(previewPane);

    // Right: controls (scrollable so everything stays accessible on compact displays)
    auto* ctrlScroll = new QScrollArea(mainSplitter);
    ctrlScroll->setFrameShape(QFrame::NoFrame);
    ctrlScroll->setWidgetResizable(true);
    ctrlScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ctrlScroll->setMinimumWidth(380);
    auto* ctrlHost = new QWidget(ctrlScroll);
    auto* ctrlCol = new QVBoxLayout(ctrlHost);
    ctrlCol->setContentsMargins(0, 0, 8, 0);

    auto checkboxRowWithHelp = [](QCheckBox* cb, QWidget* parent) {
        auto* row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(6);
        row->addWidget(cb);
        row->addWidget(makeHelpIcon(cb, parent));
        row->addStretch(1);
        return row;
    };

    // Top card: Target workflow selector (auto-detected from session FITS) + saved profiles.
    auto* workflowBox = new QGroupBox("Workflow && profiles", ctrlHost);
    auto* workflowLay = new QVBoxLayout(workflowBox);
    workflowLay->setContentsMargins(8, 8, 8, 8);
    workflowLay->setSpacing(6);

    auto* wfBtnRow = new QHBoxLayout();
    wfBtnRow->setContentsMargins(0, 0, 0, 0);
    wfBtnRow->setSpacing(6);
    const UiTheme theme = currentUiTheme();
    auto makeWfBtn = [&](TimelapsePreset preset, const QString& label, const QString& objName, const QString& tip) {
        auto* btn = new QToolButton(workflowBox);
        btn->setObjectName(objName);
        btn->setText(label);
        btn->setCheckable(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(18, 18));
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setStyleSheet(workspaceButtonStyle(workflowPaletteMode(preset), theme));
        btn->setIcon(makeWorkflowIcon(preset, 18, false, theme));
        btn->setToolTip(tip);
        wfBtnRow->addWidget(btn);
        return btn;
    };
    workflowMoonBtn_ = makeWfBtn(TimelapsePreset::Moon, "Moon", "resharpenWorkflowMoon",
        "Moon workflow: multi-point or feature-box alignment, global or patchy-cloud brightness "
        "levelling, and lunar sharpening. Dual-region stretch stays collapsed unless needed (e.g. earthshine).");
    workflowPlanetBtn_ = makeWfBtn(TimelapsePreset::Planet, "Planet", "resharpenWorkflowPlanet",
        "Planet workflow: shift-only feature-box alignment, planet-disc brightness levelling, wavelets/USM, and "
        "dual-region planet + moons stretch.");
    workflowFixedBtn_ = makeWfBtn(TimelapsePreset::FixedCamera, "Fixed camera", "resharpenWorkflowFixed",
        "Fixed camera workflow: preserves camera framing and natural brightness progression for wide-field, twilight, "
        "or sky time-lapses.");
    workflowLay->addLayout(wfBtnRow);

    workflowHint_ = new QLabel(workflowBox);
    workflowHint_->setObjectName("resharpenWorkflowHint");
    workflowHint_->setWordWrap(true);
    workflowHint_->setStyleSheet("color: #888888; font-size: 11px;");
    workflowLay->addWidget(workflowHint_);

    auto* profLay = new QHBoxLayout();
    profLay->setContentsMargins(0, 2, 0, 0);
    profLay->setSpacing(4);
    profileCombo_ = new QComboBox(workflowBox);
    profileCombo_->setObjectName("resharpenProfileCombo");
    profileCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    profileCombo_->setMinimumContentsLength(14);
    profileCombo_->setToolTip("Load a saved sharpening and stretch profile.");
    saveProfileBtn_ = new QPushButton("Save…", workflowBox);
    saveProfileBtn_->setToolTip("Save the current sharpening, stretch, and dual-region settings as a reusable profile.");
    deleteProfileBtn_ = new QPushButton("Delete", workflowBox);
    deleteProfileBtn_->setToolTip("Delete the currently selected saved profile.");
    profLay->addWidget(profileCombo_, 1);
    profLay->addWidget(saveProfileBtn_);
    profLay->addWidget(deleteProfileBtn_);
    workflowLay->addLayout(profLay);
    ctrlCol->addWidget(workflowBox);

    // 1. Frames & alignment (applies to FITS, MP4, GIF, and SER).
    framesSection_ = new CollapsibleSection("1. Frames && alignment", QString(), true, ctrlHost);
    framesSection_->setObjectName("resharpenFramesSection");
    QWidget* framesHost = framesSection_->content();
    QVBoxLayout* framesLay = framesSection_->contentLayout();

    qualForm_ = new QFormLayout();
    qualForm_->setContentsMargins(0, 0, 0, 0);
    qualForm_->setSpacing(4);
    qualityMode_ = new QComboBox(framesHost);
    qualityMode_->setObjectName("resharpenQualityMode");
    qualityMode_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    qualityMode_->setMinimumContentsLength(16);
    qualityMode_->addItem("Off (keep all stacks)", -1);
    qualityMode_->addItem("Local rolling median (best for long runs)", static_cast<int>(QualityFilterMode::LocalMedian));
    qualityMode_->addItem("Session median (global)", static_cast<int>(QualityFilterMode::GlobalMedian));
    qualityMode_->addItem("Keep sharpest %", static_cast<int>(QualityFilterMode::KeepBestPct));
    qualityMode_->addItem("Minimum quality (absolute)", static_cast<int>(QualityFilterMode::AbsoluteMinimum));
    qualityMode_->setToolTip("How blurry or cloudy stacks are excluded before building the time-lapse (applies to MP4, "
        "GIF, and SER). Local rolling median compares each stack to its surrounding neighbors. Minimum quality "
        "drops every stack below a fixed quality threshold, which you can drag on the quality graph. Use Inspect "
        "stacks or Dropped buttons below to inspect or override every stack.");
    minQualityPct_ = new QDoubleSpinBox(framesHost);
    minQualityPct_->setObjectName("resharpenMinQuality");
    minQualityPct_->setToolTip("Drops stacks whose sharpness score is below this percentage of the local or session "
        "median quality.");
    minQualityPct_->setRange(1.0, 95.0);
    minQualityPct_->setDecimals(0);
    minQualityPct_->setValue(75.0);
    minQualityPct_->setSuffix(" % of nearby median");
    keepBestPct_ = new QDoubleSpinBox(framesHost);
    keepBestPct_->setObjectName("resharpenKeepBestPct");
    keepBestPct_->setToolTip("Keeps only this percentage of the sharpest stacks in the session.");
    keepBestPct_->setRange(5.0, 100.0);
    keepBestPct_->setDecimals(0);
    keepBestPct_->setValue(80.0);
    keepBestPct_->setSuffix(" % sharpest");
    minQualityAbs_ = new QDoubleSpinBox(framesHost);
    minQualityAbs_->setObjectName("resharpenMinQualityAbsolute");
    minQualityAbs_->setToolTip("Drops every stack whose quality score is below this absolute value. Drag the "
        "horizontal line on the quality graph to change it, or type a value here.");
    minQualityAbs_->setRange(0.0, 1.0e6);
    minQualityAbs_->setDecimals(5);
    // Session scores can span less than 0.01 (0.007 to 0.017 on a real one),
    // so each arrow step is a tenth of the current value's power of ten.
    minQualityAbs_->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    minQualityAbs_->setPrefix("Q ≥ ");
    qualThreshRow_ = new QWidget(framesHost);
    auto* qualThreshLay = new QHBoxLayout(qualThreshRow_);
    qualThreshLay->setContentsMargins(0, 0, 0, 0);
    qualThreshLay->addWidget(minQualityPct_);
    qualThreshLay->addWidget(keepBestPct_);
    qualThreshLay->addWidget(minQualityAbs_);
    qualThreshLay->addStretch(1);

    auto* qualInspectCol = new QVBoxLayout();
    qualInspectCol->setContentsMargins(0, 0, 0, 0);
    qualInspectCol->setSpacing(4);
    qualityPlot_ = new StackQualityPlot(framesHost);
    qualityPlot_->setObjectName("resharpenQualityPlot");
    qualityPlot_->setMinimumHeight(118);
    qualInspectCol->addWidget(qualityPlot_);
    qualitySummary_ = new QLabel("No stacks loaded", framesHost);
    qualitySummary_->setObjectName("resharpenQualitySummary");
    auto* qualBtnRow = new QHBoxLayout();
    qualBtnRow->setContentsMargins(0, 0, 0, 0);
    qualBtnRow->setSpacing(4);
    prevDroppedBtn_ = new QToolButton(framesHost);
    prevDroppedBtn_->setObjectName("resharpenPrevDropped");
    prevDroppedBtn_->setText("◀ Dropped");
    prevDroppedBtn_->setToolTip("Jump the Before/After preview to the previous dropped stack.");
    prevDroppedBtn_->setEnabled(false);
    nextDroppedBtn_ = new QToolButton(framesHost);
    nextDroppedBtn_->setObjectName("resharpenNextDropped");
    nextDroppedBtn_->setText("Dropped ▶");
    nextDroppedBtn_->setToolTip("Jump the Before/After preview to the next dropped stack.");
    nextDroppedBtn_->setEnabled(false);
    inspectStacksBtn_ = new QToolButton(framesHost);
    inspectStacksBtn_->setObjectName("resharpenInspectStacks");
    inspectStacksBtn_->setText("Inspect stacks");
    inspectStacksBtn_->setCheckable(true);
    inspectStacksBtn_->setChecked(true);
    inspectStacksBtn_->setToolTip("Show or hide the full-height frames/stacks list on the left.");
    resetOverridesBtn_ = new QToolButton(framesHost);
    resetOverridesBtn_->setObjectName("resharpenResetOverrides");
    resetOverridesBtn_->setText("Reset");
    resetOverridesBtn_->setToolTip("Clear any manual per-stack keep/drop overrides.");
    resetOverridesBtn_->setEnabled(false);
    qualBtnRow->addWidget(prevDroppedBtn_);
    qualBtnRow->addWidget(nextDroppedBtn_);
    qualBtnRow->addWidget(inspectStacksBtn_);
    qualBtnRow->addWidget(resetOverridesBtn_);
    qualBtnRow->addStretch(1);
    qualInspectCol->addWidget(qualitySummary_);
    qualInspectCol->addLayout(qualBtnRow);
    qualForm_->addRow("Quality filter", qualityMode_);
    qualForm_->addRow("Filter threshold", qualThreshRow_);
    qualForm_->addRow(qualInspectCol);
    framesLay->addLayout(qualForm_);

    realignGroupWidget_ = new QWidget(framesHost);
    auto* realignLay = new QVBoxLayout(realignGroupWidget_);
    realignLay->setContentsMargins(0, 4, 0, 0);
    realignLay->setSpacing(6);
    auto* realignModeForm = new QFormLayout();
    realignModeForm->setContentsMargins(0, 0, 0, 0);
    realignMode_ = new QComboBox(realignGroupWidget_);
    realignMode_->setObjectName("resharpenRealignMode");
    realignMode_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    realignMode_->setMinimumContentsLength(16);
    realignMode_->setToolTip("Re-aligns every saved stack in stacks/ onto a reference stack before sharpening and "
        "exporting (original stacks/ are never modified). Feature box moves the whole picture: one shift and "
        "turn, measured in the box you drag around a planet or a crater on the Before preview. Multi-point (tile alignment), "
        "for the Moon, matches many small squares of ground and puts each part of the picture in place by itself.");
    realignModeForm->addRow("Re-align", realignMode_);
    realignLay->addLayout(realignModeForm);

    realignBoxRow_ = new QWidget(realignGroupWidget_);
    auto* realignBoxRowLay = new QHBoxLayout(realignBoxRow_);
    realignBoxRowLay->setContentsMargins(0, 0, 0, 0);
    realignBoxRowLay->setSpacing(6);
    drawFeatureBoxBtn_ = new QToolButton(realignBoxRow_);
    drawFeatureBoxBtn_->setObjectName("resharpenDrawFeatureBox");
    drawFeatureBoxBtn_->setText("Draw feature box");
    drawFeatureBoxBtn_->setCheckable(true);
    drawFeatureBoxBtn_->setToolTip("Click, then drag a box around the planet or a crisp lunar crater on the "
        "Before preview. The currently displayed stack becomes the reference stack.");
    clearFeatureBoxBtn_ = new QToolButton(realignBoxRow_);
    clearFeatureBoxBtn_->setObjectName("resharpenClearFeatureBox");
    clearFeatureBoxBtn_->setText("Clear");
    clearFeatureBoxBtn_->setEnabled(false);
    clearFeatureBoxBtn_->setToolTip("Clear the drawn feature box.");
    realignBoxRowLay->addWidget(drawFeatureBoxBtn_);
    realignBoxRowLay->addWidget(clearFeatureBoxBtn_);
    realignBoxRowLay->addStretch(1);
    realignLay->addWidget(realignBoxRow_);

    // Feature-87: hide a shifting shadow area from the alignment points.
    realignExclusionRow_ = new QWidget(realignGroupWidget_);
    auto* realignExclusionLay = new QHBoxLayout(realignExclusionRow_);
    realignExclusionLay->setContentsMargins(0, 0, 0, 0);
    realignExclusionLay->setSpacing(6);
    drawExclusionBtn_ = new QToolButton(realignExclusionRow_);
    drawExclusionBtn_->setObjectName("resharpenDrawExclusion");
    drawExclusionBtn_->setText("Draw exclusion zone");
    drawExclusionBtn_->setCheckable(true);
    drawExclusionBtn_->setToolTip("Click, then drag a box on the Before preview around an area whose shadow or "
        "brightness changes between stacks, such as the moving terminator. No alignment point's square may touch a "
        "zone. Several zones are possible. While this is on, click a zone to remove it.");
    clearExclusionBtn_ = new QToolButton(realignExclusionRow_);
    clearExclusionBtn_->setObjectName("resharpenClearExclusion");
    clearExclusionBtn_->setText("Clear zones");
    clearExclusionBtn_->setEnabled(false);
    clearExclusionBtn_->setToolTip("Remove every exclusion zone.");
    realignExclusionLay->addWidget(drawExclusionBtn_);
    realignExclusionLay->addWidget(clearExclusionBtn_);
    realignExclusionLay->addStretch(1);
    realignLay->addWidget(realignExclusionRow_);

    // Feature-91 and Feature-96: how dense the automatic alignment points are,
    // and the points the observer places.
    realignPointsRow_ = new QWidget(realignGroupWidget_);
    auto* realignPointsForm = new QFormLayout(realignPointsRow_);
    realignPointsForm->setContentsMargins(0, 0, 0, 0);
    realignPointsForm->setSpacing(4);
    const auto pointSpin = [this](const char* name, int maximum, int step, const QString& tip) {
        auto* spin = new QSpinBox(realignPointsRow_);
        spin->setObjectName(name);
        spin->setRange(0, maximum);
        spin->setSingleStep(step);
        spin->setSpecialValueText("Auto");
        spin->setValue(0);
        spin->setToolTip(tip);
        return spin;
    };
    autoPointSpacing_ = pointSpin("resharpenAutoPointSpacing", 2000, 8, "Distance between automatic alignment points, in "
        "pixels. Auto is 24 px.");
    autoPointCount_ = pointSpin("resharpenAutoPointCount", StackAlignment::kMaxPoints, 50, "The most automatic alignment "
        "points to use, up to 2,000. If the spacing gives more, it is widened evenly until they fit. With the spacing on "
        "Auto, the spacing follows from this number. Fewer points can be found, because dark ground gets none.");
    autoPointRectangleSize_ = pointSpin("resharpenAutoPointSize", 256, 2, "Side of the square matched around each "
        "alignment point, in pixels (8–256, even). Auto is 40 px. The whole square is matched, so beside a crater a smaller "
        "one keeps the shadow out.");
    realignPointsForm->addRow("Point spacing (px)", autoPointSpacing_);
    realignPointsForm->addRow("Number of points", autoPointCount_);
    realignPointsForm->addRow("Rectangle size (px)", autoPointRectangleSize_);
    auto* editRow = new QHBoxLayout();
    editRow->setSpacing(4);
    const auto pointButton = [this, editRow](const char* name, const QString& text, const QString& tip) {
        auto* button = new QToolButton(realignPointsRow_);
        button->setObjectName(name);
        button->setText(text);
        button->setToolTip(tip);
        editRow->addWidget(button);
        return button;
    };
    editPointsBtn_ = pointButton("resharpenEditPoints", "Edit points", "Shows the reference on Before. Click to add a "
        "point exactly there, or click a point to remove it; drag with the right button to pan. A stack in which fewer than 3 "
        "of the points, or fewer than a quarter of them, can be used keeps its saved alignment.");
    editPointsBtn_->setCheckable(true);
    undoPointsBtn_ = pointButton("resharpenUndoPoints", "Undo", "Takes back the last change of the points or zones.");
    clearPointsBtn_ = pointButton("resharpenClearPoints", "Clear all", "Removes every point, to start from none.");
    automaticPointsBtn_ = pointButton("resharpenAutomaticPoints", "Back to automatic", "Drops the points placed by hand. The exclusion zones stay.");
    editRow->addStretch(1);
    realignPointsForm->addRow(editRow);
    realignLay->addWidget(realignPointsRow_);

    realignRefRow_ = new QWidget(realignGroupWidget_);
    auto* realignRefRowLay = new QHBoxLayout(realignRefRow_);
    realignRefRowLay->setContentsMargins(0, 0, 0, 0);
    realignRefRowLay->setSpacing(6);
    setRealignRefBtn_ = new QToolButton(realignRefRow_);
    setRealignRefBtn_->setObjectName("resharpenSetRealignRef");
    setRealignRefBtn_->setText("Use current stack as reference");
    setRealignRefBtn_->setToolTip("Align all stacks to the stack currently selected in Preview stack.");
    realignRefRowLay->addWidget(setRealignRefBtn_);
    realignRefRowLay->addStretch(1);
    realignLay->addWidget(realignRefRow_);

    realignOptsBox_ = new QWidget(realignGroupWidget_);
    auto* realignOptsLay = new QVBoxLayout(realignOptsBox_);
    realignOptsLay->setContentsMargins(0, 0, 0, 0);
    realignOptsLay->setSpacing(4);
    correctRotation_ = new QCheckBox("Correct rotation", realignOptsBox_);
    correctRotation_->setObjectName("resharpenCorrectRotation");
    correctRotation_->setChecked(true);
    correctRotation_->setToolTip("Fits both shift and rigid rotation (recommended for Moon field rotation). Uncheck "
        "for shift-only alignment (for example on planets or an equatorial mount with no field rotation).");
    saveAlignedStacks_ = new QCheckBox("Save re-aligned FITS stacks", realignOptsBox_);
    saveAlignedStacks_->setObjectName("resharpenSaveAlignedStacks");
    saveAlignedStacks_->setChecked(false);
    saveAlignedStacks_->setToolTip("Also writes the unsharpened re-aligned FITS stacks into the new run folder's "
        "stacks/ subfolder so you can open it later to tweak sharpening without re-aligning again. Uses extra disk space.");
    realignStatus_ = new QLabel(realignOptsBox_);
    realignStatus_->setObjectName("resharpenRealignStatus");
    realignStatus_->setWordWrap(true);
    realignStatus_->setStyleSheet("color: #888888;");
    correctRotationRow_ = new QWidget(realignOptsBox_);
    correctRotationRow_->setLayout(checkboxRowWithHelp(correctRotation_, correctRotationRow_));
    correctRotationRow_->layout()->setContentsMargins(0, 0, 0, 0);
    realignOptsLay->addWidget(correctRotationRow_);
    realignOptsLay->addLayout(checkboxRowWithHelp(saveAlignedStacks_, realignOptsBox_));
    realignOptsLay->addWidget(realignStatus_);
    realignLay->addWidget(realignOptsBox_);
    framesLay->addWidget(realignGroupWidget_);
    ctrlCol->addWidget(framesSection_);

    // 2. Sharpening (applied linearly to sharpened/*.fits and all exports).
    sharpeningSection_ = new CollapsibleSection("2. Sharpening (FITS + all exports)", QString(), true, ctrlHost);
    sharpeningSection_->setObjectName("resharpenSharpeningSection");
    QWidget* sharpBox = sharpeningSection_->content();
    QVBoxLayout* sharpLay = sharpeningSection_->contentLayout();
    sharpLay->setSpacing(6);

    // Feature-84: deconvolution runs first, on the (optionally denoised) linear stack.
    auto* deconvTopForm = new QFormLayout();
    deconvTopForm->setContentsMargins(0, 0, 0, 0);
    deconvMethod_ = new QComboBox(sharpBox);
    deconvMethod_->setObjectName("resharpenDeconvMethod");
    deconvMethod_->addItem("Off", static_cast<int>(DeconvolutionMethod::Off));
    deconvMethod_->addItem("Lucy–Richardson", static_cast<int>(DeconvolutionMethod::LucyRichardson));
    deconvMethod_->addItem("Wiener", static_cast<int>(DeconvolutionMethod::Wiener));
    deconvMethod_->setToolTip("Undoes the blur left by seeing and the optics before the wavelets. Lucy–Richardson "
        "repeats a correction a set number of times; Wiener divides the blur out in one step. Both need the blur's "
        "size: measure it on the limb or set it by eye at 100%.");
    deconvTopForm->addRow("Deconvolution", deconvMethod_);
    sharpLay->addLayout(deconvTopForm);

    deconvBox_ = new QWidget(sharpBox);
    deconvBox_->setObjectName("resharpenDeconvBox");
    deconvForm_ = new QFormLayout(deconvBox_);
    deconvForm_->setContentsMargins(0, 0, 0, 0);
    deconvForm_->setSpacing(4);
    psfShape_ = new QComboBox(deconvBox_);
    psfShape_->setObjectName("resharpenPsfShape");
    psfShape_->addItem("Gaussian", static_cast<int>(PsfShape::Gaussian));
    psfShape_->addItem("Moffat", static_cast<int>(PsfShape::Moffat));
    psfShape_->addItem("Star image", static_cast<int>(PsfShape::Image));
    psfShape_->setToolTip("The shape of the blur. Gaussian suits most lunar stacks; Moffat has wider wings, as "
        "seeing often does; Star image uses a picture of a star taken with the same optics.");
    deconvForm_->addRow("Blur shape", psfShape_);

    psfSigma_ = new QDoubleSpinBox(deconvBox_);
    psfSigma_->setObjectName("resharpenPsfSigma");
    psfSigma_->setRange(0.3, 8.0);
    psfSigma_->setDecimals(2);
    psfSigma_->setSingleStep(0.05);
    psfSigma_->setValue(1.5);
    psfSigma_->setToolTip("The blur's size in pixels (Gaussian sigma; Moffat uses the same width at half "
        "height). Too large a value makes dark rings and noise; Measure on limb gives a starting value.");
    psfSigmaRow_ = new QWidget(deconvBox_);
    auto* psfSigmaLay = new QHBoxLayout(psfSigmaRow_);
    psfSigmaLay->setContentsMargins(0, 0, 0, 0);
    psfSigmaLay->setSpacing(4);
    psfSigmaLay->addWidget(makeSliderRow(psfSigmaRow_, psfSigma_, psfSigmaSlider_, "resharpenPsfSigmaSlider", 0.30, 4.00, 100.0), 1);
    measureLimbBtn_ = new QToolButton(psfSigmaRow_);
    measureLimbBtn_->setObjectName("resharpenMeasureLimb");
    measureLimbBtn_->setText("Measure on limb");
    measureLimbBtn_->setToolTip("Measures the blur across the sharp sunlit limb of the unsharpened stack shown "
        "and sets Blur size to it. The limb is not a perfect edge, so the value is an upper bound.");
    psfSigmaLay->addWidget(measureLimbBtn_);
    deconvForm_->addRow("Blur size (px)", psfSigmaRow_);
    psfStatus_ = new QLabel(deconvBox_);
    psfStatus_->setObjectName("resharpenPsfStatus");
    psfStatus_->setWordWrap(true);
    psfStatus_->setStyleSheet("color: #888888;");
    psfStatus_->hide();
    deconvForm_->addRow(psfStatus_);

    moffatBeta_ = new QDoubleSpinBox(deconvBox_);
    moffatBeta_->setObjectName("resharpenMoffatBeta");
    moffatBeta_->setRange(1.0, 10.0);
    moffatBeta_->setDecimals(1);
    moffatBeta_->setSingleStep(0.1);
    moffatBeta_->setValue(3.0);
    moffatBeta_->setToolTip("Moffat beta: smaller values give wider wings (2–3 is typical for seeing; large "
        "values approach a Gaussian).");
    moffatBetaRow_ = makeSliderRow(deconvBox_, moffatBeta_, moffatBetaSlider_, "resharpenMoffatBetaSlider", 1.0, 10.0, 10.0);
    deconvForm_->addRow("Moffat beta", moffatBetaRow_);

    psfImageRow_ = new QWidget(deconvBox_);
    auto* psfImageLay = new QHBoxLayout(psfImageRow_);
    psfImageLay->setContentsMargins(0, 0, 0, 0);
    psfImageLay->setSpacing(4);
    psfImageLabel_ = new QLabel("No star image", psfImageRow_);
    psfImageLabel_->setObjectName("resharpenPsfImageLabel");
    psfImageLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    psfImageBrowse_ = new QToolButton(psfImageRow_);
    psfImageBrowse_->setObjectName("resharpenPsfImageBrowse");
    psfImageBrowse_->setText("Choose…");
    psfImageBrowse_->setToolTip("A FITS, PNG or TIFF image of a single unsaturated star, stacked with the same "
        "camera and optics. It is centred, its background removed and its sum set to 1.");
    psfImageLay->addWidget(psfImageLabel_, 1);
    psfImageLay->addWidget(psfImageBrowse_);
    deconvForm_->addRow("Star image", psfImageRow_);

    deconvIterations_ = new QSpinBox(deconvBox_);
    deconvIterations_->setObjectName("resharpenDeconvIterations");
    deconvIterations_->setRange(1, 100);
    deconvIterations_->setValue(30);
    deconvIterations_->setToolTip("Lucy–Richardson repeats its correction this many times. More recovers more "
        "detail and more noise; 20–50 is typical.");
    deconvIterationsRow_ = deconvIterations_;
    deconvForm_->addRow("Iterations", deconvIterations_);

    deconvRegularization_ = new QDoubleSpinBox(deconvBox_);
    deconvRegularization_->setObjectName("resharpenDeconvRegularization");
    deconvRegularization_->setRange(0.0, 0.1);
    deconvRegularization_->setDecimals(4);
    deconvRegularization_->setSingleStep(0.0005);
    deconvRegularization_->setValue(0.002);
    deconvRegularization_->setToolTip("Holds back noise. Lucy–Richardson: total-variation weight (0 = none, "
        "0.001–0.005 typical). Wiener: the noise-to-signal ratio (0.001–0.02 typical).");
    deconvForm_->addRow("Regularisation", makeSliderRow(deconvBox_, deconvRegularization_, deconvRegularizationSlider_,
        "resharpenDeconvRegularizationSlider", 0.0, 0.02, 10000.0));

    deconvDeringing_ = new QCheckBox("Prevent ringing at the limb", deconvBox_);
    deconvDeringing_->setObjectName("resharpenDeconvDeringing");
    deconvDeringing_->setChecked(true);
    deconvDeringing_->setToolTip("Across strong edges, such as the limb against the sky, keeps the result within "
        "the brightness the stack has there, so no dark or bright rings appear beside them.");
    deconvForm_->addRow(checkboxRowWithHelp(deconvDeringing_, deconvBox_));

    deconvBox_->hide();
    sharpLay->addWidget(deconvBox_);

    auto* methodForm = new QFormLayout();
    methodForm->setContentsMargins(0, 0, 0, 0);
    sharpMethod_ = new QComboBox(sharpBox);
    sharpMethod_->setObjectName("resharpenSharpMethod");
    sharpMethod_->addItem("Unsharp mask", static_cast<int>(SharpeningMethod::UnsharpMask));
    sharpMethod_->addItem("Wavelets (à trous)", static_cast<int>(SharpeningMethod::Wavelets));
    sharpMethod_->addItem("Wavelets + Unsharp mask", static_cast<int>(SharpeningMethod::WaveletsAndUsm));
    sharpMethod_->setToolTip("Choose linear sharpening engine: Unsharp mask (single radius), six à trous "
        "B3-spline Wavelet layers (ideal for planets such as Saturn/Jupiter and fine lunar detail), or Wavelets "
        "followed by a mild Unsharp mask finish. Runs after any deconvolution.");
    methodForm->addRow("Method", sharpMethod_);
    sharpLay->addLayout(methodForm);

    waveletsBox_ = new QWidget(sharpBox);
    waveletsBox_->setObjectName("resharpenWaveletsBox");
    auto* wavLay = new QVBoxLayout(waveletsBox_);
    wavLay->setContentsMargins(0, 0, 0, 0);
    wavLay->setSpacing(4);
    auto* wavPresetRow = new QHBoxLayout();
    wavPresetRow->setContentsMargins(0, 0, 0, 0);
    wavPresetRow->addWidget(new QLabel("Starter:", waveletsBox_));
    waveletPreset_ = new QComboBox(waveletsBox_);
    waveletPreset_->setObjectName("resharpenWaveletPreset");
    waveletPreset_->addItem("(Choose wavelet starter…)", -1);
    waveletPreset_->addItem("Saturn / planet smooth", 0);
    waveletPreset_->addItem("Planet crisp", 1);
    waveletPreset_->addItem("Moon fine", 2);
    waveletPreset_->addItem("Reset flat (all 0)", 3);
    waveletPreset_->setToolTip("Loads sensible starting wavelet layer gains and noise suppression for planets or the Moon.");
    wavPresetRow->addWidget(waveletPreset_, 1);
    wavLay->addLayout(wavPresetRow);

    auto* wavScaleRow = new QHBoxLayout();
    wavScaleRow->setContentsMargins(0, 0, 0, 0);
    wavScaleRow->addWidget(new QLabel("Layer sizes:", waveletsBox_));
    waveletScales_ = new QComboBox(waveletsBox_);
    waveletScales_->setObjectName("resharpenWaveletScales");
    waveletScales_->addItem("Doubling (1, 2, 4 … 32 px)", static_cast<int>(WaveletScales::Dyadic));
    waveletScales_->addItem("Linear (1, 2, 3 … 6 px)", static_cast<int>(WaveletScales::Linear));
    waveletScales_->setToolTip("Doubling covers fine to broad detail; Linear spreads all six layers over fine "
        "detail, for when the blur falls between 1 and 4 pixels.");
    wavScaleRow->addWidget(waveletScales_, 1);
    wavLay->addLayout(wavScaleRow);

    auto* wavForm = new QFormLayout();
    wavForm->setContentsMargins(0, 0, 0, 0);
    wavForm->setSpacing(4);
    static constexpr const char* kLayerTips[SharpeningSettings::kWaveletLayers] = {
        "Finest detail (smallest craterlets, Cassini division). Pair with this layer's noise suppression if grain appears.",
        "Fine detail (ring structure, narrow cloud bands, crater rims).",
        "Medium detail (planetary belts, medium lunar terrain).",
        "Broader detail (large craters' walls and floors).",
        "Broad contrast (globe shading, maria edges).",
        "Broadest contrast (large-scale shading)."
    };
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        auto* row = new QWidget(waveletsBox_);
        auto* rLay = new QHBoxLayout(row);
        rLay->setContentsMargins(0, 0, 0, 0);
        rLay->setSpacing(4);

        auto* sb = new QDoubleSpinBox(row);
        sb->setObjectName(QString("resharpenWaveletL%1").arg(i + 1));
        sb->setRange(0.0, 5.0);
        sb->setDecimals(2);
        sb->setSingleStep(0.1);
        sb->setValue(0.0);
        sb->setToolTip(kLayerTips[i]);
        waveletStrength_[static_cast<size_t>(i)] = sb;

        QSlider* sl = nullptr;
        QWidget* sliderPart = makeSliderRow(row, sb, sl, QString("resharpenWaveletL%1Slider").arg(i + 1), 0.0, 4.0, 100.0);
        sb->setMinimumWidth(68);
        waveletStrengthSlider_[static_cast<size_t>(i)] = sl;
        rLay->addWidget(sliderPart, 1);

        auto* dn = new QDoubleSpinBox(row);
        dn->setObjectName(QString("resharpenWaveletD%1").arg(i + 1));
        dn->setRange(0.0, 1.0);
        dn->setDecimals(2);
        dn->setSingleStep(0.05);
        dn->setValue(0.0);
        dn->setPrefix("dn ");
        dn->setMinimumWidth(78);
        dn->setToolTip(QString("Layer %1 noise suppression: 0 = off (all detail is boosted); 1 = detail below three "
            "times this layer's measured noise is removed.").arg(i + 1));
        waveletDenoise_[static_cast<size_t>(i)] = dn;
        rLay->addWidget(dn);

        auto* label = new QLabel(waveletsBox_);
        waveletLayerLabels_[static_cast<size_t>(i)] = label;
        wavForm->addRow(label, row);
    }
    wavLay->addLayout(wavForm);
    waveletSharedThreshold_ = new QCheckBox("Use the Noise threshold for wavelets (earlier versions)", waveletsBox_);
    waveletSharedThreshold_->setObjectName("resharpenWaveletSharedThreshold");
    waveletSharedThreshold_->setToolTip("Before 17 December 2026 every wavelet layer kept detail below the Noise "
        "threshold unboosted. Profiles saved then keep this ticked so they give the same result. Untick it to "
        "measure each layer's noise instead, which sharpens the finest detail.");
    wavLay->addLayout(checkboxRowWithHelp(waveletSharedThreshold_, waveletsBox_));
    waveletsBox_->hide();
    sharpLay->addWidget(waveletsBox_);
    updateWaveletLayerLabels();

    usmBox_ = new QWidget(sharpBox);
    usmBox_->setObjectName("resharpenUsmBox");
    auto* usmForm = new QFormLayout(usmBox_);
    usmForm->setContentsMargins(0, 0, 0, 0);
    radius_ = new QDoubleSpinBox(usmBox_);
    radius_->setObjectName("resharpenRadius");
    radius_->setToolTip("Size of details to sharpen (Gaussian blur radius in pixels). Small values (1–2 px) crisp "
        "fine crater edges; larger values (2.5–5 px) boost broader lunar or planetary structure.");
    radius_->setRange(0.3, 15.0);
    radius_->setDecimals(2);
    radius_->setSingleStep(0.1);
    radius_->setValue(1.4);
    amount_ = new QDoubleSpinBox(usmBox_);
    amount_->setObjectName("resharpenAmount");
    amount_->setToolTip("Strength of unsharp-mask sharpening (0 = off). Higher values increase edge contrast, while "
        "too much creates bright/dark halos and amplifies grain. Zoom to 100% or 200% to judge accurately.");
    amount_->setRange(0.0, 6.0);
    amount_->setDecimals(2);
    amount_->setSingleStep(0.1);
    amount_->setValue(0.6);
    usmForm->addRow("USM radius (px)", makeSliderRow(usmBox_, radius_, radiusSlider_, "resharpenRadiusSlider", 0.30, 6.00, 100.0));
    usmForm->addRow("USM amount", makeSliderRow(usmBox_, amount_, amountSlider_, "resharpenAmountSlider", 0.00, 4.00, 100.0));
    sharpLay->addWidget(usmBox_);

    auto* sharedSharpForm = new QFormLayout();
    sharedSharpForm->setContentsMargins(0, 0, 0, 0);
    threshold_ = new QDoubleSpinBox(sharpBox);
    threshold_->setObjectName("resharpenThreshold");
    threshold_->setToolTip("Unsharp mask: ignores brightness differences below this level (on a 0–1 scale) so "
        "sharpening enhances real features instead of background noise. Set to 0 to sharpen all detail; values "
        "above ~0.01 suppress most fine texture. Wavelets measure their own noise instead, unless the earlier "
        "behaviour is ticked.");
    threshold_->setRange(0.0, 0.25);
    threshold_->setDecimals(4);
    threshold_->setSingleStep(0.001);
    threshold_->setValue(0.004);
    denoise_ = new QDoubleSpinBox(sharpBox);
    denoise_->setObjectName("resharpenDenoise");
    denoise_->setToolTip("Gentle edge-preserving smoothing applied before sharpening to reduce grain without blurring "
        "sharp crater rims (0 = off).");
    denoise_->setRange(0.0, 1.0);
    denoise_->setDecimals(2);
    denoise_->setSingleStep(0.05);
    denoise_->setValue(0.0);
    haloGuard_ = new QDoubleSpinBox(sharpBox);
    haloGuard_->setObjectName("resharpenHaloGuard");
    haloGuard_->setToolTip("Limits bright and dark halos: 0 = off; 1 = no pixel brighter or darker than the "
        "unsharpened image within 2 pixels of it. Between them the allowed overshoot shrinks.");
    haloGuard_->setRange(0.0, 1.0);
    haloGuard_->setDecimals(2);
    haloGuard_->setSingleStep(0.05);
    haloGuard_->setValue(0.0);
    sharedSharpForm->addRow("Noise threshold", makeSliderRow(sharpBox, threshold_, thresholdSlider_, "resharpenThresholdSlider", 0.0000, 0.0500, 10000.0));
    sharedSharpForm->addRow("Pre-denoise", makeSliderRow(sharpBox, denoise_, denoiseSlider_, "resharpenDenoiseSlider", 0.00, 1.00, 100.0));
    sharedSharpForm->addRow("Halo guard", makeSliderRow(sharpBox, haloGuard_, haloGuardSlider_, "resharpenHaloGuardSlider", 0.00, 1.00, 100.0));
    luminanceOnlyRow_ = new QWidget(sharpBox);
    luminanceOnly_ = new QCheckBox("Sharpen brightness only (keeps colours)", luminanceOnlyRow_);
    luminanceOnly_->setObjectName("resharpenLuminanceOnly");
    luminanceOnly_->setChecked(true);
    luminanceOnly_->setToolTip("Colour stacks: sharpens the brightness and keeps each pixel's colour, so colour "
        "noise is not amplified and edges do not fringe. Untick to sharpen red, green and blue separately.");
    luminanceOnlyRow_->setLayout(checkboxRowWithHelp(luminanceOnly_, luminanceOnlyRow_));
    luminanceOnlyRow_->hide();
    sharedSharpForm->addRow(luminanceOnlyRow_);
    sharpLay->addLayout(sharedSharpForm);
    ctrlCol->addWidget(sharpeningSection_);

    // 3. Stretch & brightness (applies to MP4, GIF, and stretched SER).
    stretchSection_ = new CollapsibleSection("3. Stretch && brightness (MP4, GIF, stretched SER)", QString(), true, ctrlHost);
    stretchSection_->setObjectName("resharpenStretchSection");
    QWidget* stretchBox = stretchSection_->content();
    stretchForm_ = new QFormLayout();
    stretchForm_->setContentsMargins(0, 0, 0, 0);
    stretchForm_->setSpacing(4);
    stretchSection_->contentLayout()->addLayout(stretchForm_);

    brightnessLevel_ = new QComboBox(stretchBox);
    brightnessLevel_->setObjectName("resharpenBrightnessLevel");
    brightnessLevel_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    brightnessLevel_->setMinimumContentsLength(16);
    brightnessLevel_->setToolTip("Equalizes brightness and haze across stacks against the sharpest clear stack "
        "(applies to MP4, GIF, and SER). Planet brightness matches the auto-detected planet disc and surrounding sky "
        "without being swamped by empty dark sky; Global matches overall frame brightness; Patchy clouds smooths "
        "uneven clouds crossing an aligned Moon. Pick a non-reference stack in Preview stack to see its effect.");

    autoStretch_ = new QCheckBox("Auto stretch black/white", stretchBox);
    autoStretch_->setObjectName("resharpenAutoStretch");
    autoStretch_->setToolTip("Automatically chooses black and white display levels from the sharpest clear stack "
        "(ignoring alignment borders and capturing small planets accurately). Uncheck to set Black and White manually.");
    autoStretch_->setChecked(true);
    neutralizeBgRow_ = new QWidget(stretchBox);
    auto* neutralizeBgLay = checkboxRowWithHelp(
        (neutralizeBg_ = new QCheckBox("Neutralize colour background", neutralizeBgRow_)), neutralizeBgRow_);
    neutralizeBg_->setObjectName("resharpenNeutralizeBg");
    neutralizeBg_->setChecked(true);
    neutralizeBg_->setToolTip("For colour (RGB) stacks, subtracts each channel's own additive sky/background floor "
        "while keeping a shared contrast span, so daytime blue sky or light pollution does not tint the Moon during "
        "auto or manual stretching, while planets like Mars keep their true colour. Uncheck for raw linked RGB stretch.");
    neutralizeBgRow_->setLayout(neutralizeBgLay);
    neutralizeBgRow_->hide();
    blackLevel_ = new QDoubleSpinBox(stretchBox);
    blackLevel_->setToolTip("Normalized pixel brightness mapped to pure black in the exported video/stretched SER "
        "(used when Auto stretch is off).");
    blackLevel_->setRange(0.0, 0.98);
    blackLevel_->setDecimals(3);
    blackLevel_->setSingleStep(0.01);
    blackLevel_->setValue(0.0);
    whiteLevel_ = new QDoubleSpinBox(stretchBox);
    whiteLevel_->setToolTip("Normalized pixel brightness mapped to pure white in the exported video/stretched SER "
        "(used when Auto stretch is off).");
    whiteLevel_->setRange(0.02, 1.0);
    whiteLevel_->setDecimals(3);
    whiteLevel_->setSingleStep(0.01);
    whiteLevel_->setValue(1.0);
    stretchCurve_ = new QComboBox(stretchBox);
    stretchCurve_->setObjectName("resharpenStretchCurve");
    stretchCurve_->addItem("Gamma", static_cast<int>(StretchCurve::Gamma));
    stretchCurve_->addItem("Asinh (colour-preserving)", static_cast<int>(StretchCurve::Asinh));
    stretchCurve_->setToolTip("Main tone curve for the whole frame (or for the inner planet region when Dual-region "
        "is active). Asinh lifts faint detail smoothly while preserving planetary colour ratios.");
    gamma_ = new QDoubleSpinBox(stretchBox);
    gamma_->setObjectName("resharpenGamma");
    gamma_->setToolTip("Midtone brightness curve (1.0 = linear; above 1.0 brightens shadows and midtones, below 1.0 "
        "darkens them).");
    gamma_->setRange(0.2, 3.5);
    gamma_->setDecimals(2);
    gamma_->setSingleStep(0.05);
    gamma_->setValue(1.0);
    gammaRow_ = makeSliderRow(stretchBox, gamma_, gammaSlider_, "resharpenGammaSlider", 0.20, 2.50, 100.0);

    asinhStretch_ = new QDoubleSpinBox(stretchBox);
    asinhStretch_->setObjectName("resharpenAsinh");
    asinhStretch_->setToolTip("Colour-preserving Lupton asinh stretch factor (0 = linear; higher values lift faint "
        "midtones and shadow detail without blowing out bright highlights or desaturating planet colours).");
    asinhStretch_->setRange(0.0, 1000.0);
    asinhStretch_->setDecimals(1);
    asinhStretch_->setSingleStep(2.0);
    asinhStretch_->setValue(10.0);
    asinhRow_ = makeSliderRow(stretchBox, asinhStretch_, asinhSlider_, "resharpenAsinhSlider", 0.0, 300.0, 10.0);

    stretchForm_->addRow("Brightness levelling", brightnessLevel_);
    stretchForm_->addRow(checkboxRowWithHelp(autoStretch_, stretchBox));
    stretchForm_->addRow(neutralizeBgRow_);
    stretchForm_->addRow("Black level", makeSliderRow(stretchBox, blackLevel_, blackSlider_, "resharpenBlackSlider", 0.00, 0.98, 1000.0));
    stretchForm_->addRow("White level", makeSliderRow(stretchBox, whiteLevel_, whiteSlider_, "resharpenWhiteSlider", 0.02, 1.00, 1000.0));
    stretchForm_->addRow("Stretch curve", stretchCurve_);
    stretchForm_->addRow("Gamma", gammaRow_);
    stretchForm_->addRow("Asinh stretch", asinhRow_);
    ctrlCol->addWidget(stretchSection_);

    // 4. Dual-region (all target-mask sharpening & outer-stretch controls together in one place).
    dualRegionSection_ = new CollapsibleSection("4. Dual-region (earthshine / faint surround)", QString(), false, ctrlHost);
    dualRegionSection_->setObjectName("resharpenDualRegionSection");
    QWidget* dualHost = dualRegionSection_->content();
    auto* dualForm = new QFormLayout();
    dualForm->setContentsMargins(0, 0, 0, 0);
    dualForm->setSpacing(4);
    dualRegionSection_->contentLayout()->addLayout(dualForm);

    regionMaskMode_ = new QComboBox(dualHost);
    regionMaskMode_->setObjectName("resharpenRegionMaskMode");
    regionMaskMode_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    regionMaskMode_->setMinimumContentsLength(16);
    regionMaskMode_->addItem("Off (whole frame)", static_cast<int>(RegionMaskMode::Off));
    regionMaskMode_->addItem("Auto bright target (planet & rings)", static_cast<int>(RegionMaskMode::AutoBrightTarget));
    regionMaskMode_->addItem("Manual ellipse", static_cast<int>(RegionMaskMode::ManualEllipse));
    regionMaskMode_->addItem("Manual box", static_cast<int>(RegionMaskMode::ManualBox));
    regionMaskMode_->setToolTip("Applies the main stretch inside the bright target (e.g., Saturn's disc and rings) and "
        "an independent outer asinh stretch outside to reveal faint moons (Titan, Rhea, Dione, Tethys, Enceladus) or "
        "lunar earthshine, blended across a smooth outward feather with automatic sky-floor matching.");

    regionControlsBox_ = new QWidget(dualHost);
    regionControlsBox_->setObjectName("resharpenRegionControlsBox");
    auto* regForm = new QFormLayout(regionControlsBox_);
    regForm->setContentsMargins(0, 2, 0, 2);
    regForm->setSpacing(4);

    autoMaskThreshold_ = new QDoubleSpinBox(regionControlsBox_);
    autoMaskThreshold_->setObjectName("resharpenAutoMaskThreshold");
    autoMaskThreshold_->setRange(0.002, 0.500);
    autoMaskThreshold_->setDecimals(3);
    autoMaskThreshold_->setSingleStep(0.005);
    autoMaskThreshold_->setValue(0.040);
    autoMaskThreshold_->setToolTip("Brightness cutoff (fraction of planet peak above sky floor) for Auto bright target. "
        "Lower values include dimmer outer rings; only the largest connected object is masked so nearby moons stay in "
        "the outer region.");
    autoMaskRow_ = makeSliderRow(regionControlsBox_, autoMaskThreshold_, autoMaskSlider_, "resharpenAutoMaskSlider", 0.005, 0.250, 1000.0);

    manualMaskRow_ = new QWidget(regionControlsBox_);
    auto* manLay = new QVBoxLayout(manualMaskRow_);
    manLay->setContentsMargins(0, 0, 0, 0);
    manLay->setSpacing(3);
    auto* manBtns = new QHBoxLayout();
    manBtns->setContentsMargins(0, 0, 0, 0);
    manBtns->setSpacing(4);
    drawRegionBtn_ = new QToolButton(manualMaskRow_);
    drawRegionBtn_->setObjectName("resharpenDrawRegion");
    drawRegionBtn_->setText("Draw region");
    drawRegionBtn_->setCheckable(true);
    drawRegionBtn_->setToolTip("Drag on the preview to draw the inner target ellipse or box (e.g., around Saturn and its rings). "
        "When Re-align is active, drag on the re-aligned After pane so the zone stays locked on the aligned target across all stacks.");
    clearRegionBtn_ = new QToolButton(manualMaskRow_);
    clearRegionBtn_->setObjectName("resharpenClearRegion");
    clearRegionBtn_->setText("Clear");
    clearRegionBtn_->setToolTip("Clear the manual target region.");
    clearRegionBtn_->setEnabled(false);
    manBtns->addWidget(drawRegionBtn_);
    manBtns->addWidget(clearRegionBtn_);
    manBtns->addStretch(1);
    manualMaskStatus_ = new QLabel("Click Draw region and drag around the planet.", manualMaskRow_);
    manualMaskStatus_->setObjectName("resharpenManualMaskStatus");
    manualMaskStatus_->setWordWrap(true);
    manualMaskStatus_->setStyleSheet("color: #888888;");
    manLay->addLayout(manBtns);
    manLay->addWidget(manualMaskStatus_);

    auto* geomRow = new QHBoxLayout();
    geomRow->setContentsMargins(0, 0, 0, 0);
    geomRow->setSpacing(6);
    maskMarginPx_ = new QSpinBox(regionControlsBox_);
    maskMarginPx_->setObjectName("resharpenMaskMargin");
    maskMarginPx_->setRange(0, 120);
    maskMarginPx_->setValue(8);
    maskMarginPx_->setSuffix(" px");
    maskMarginPx_->setToolTip("Extra outward padding around the planet/rings before the feather transition begins, "
        "preventing outer moon boost from creating a halo on the bright limb.");
    maskFeatherPx_ = new QSpinBox(regionControlsBox_);
    maskFeatherPx_->setObjectName("resharpenMaskFeather");
    maskFeatherPx_->setRange(0, 120);
    maskFeatherPx_->setValue(16);
    maskFeatherPx_->setSuffix(" px");
    maskFeatherPx_->setToolTip("Width of the smooth cosine transition from inner planet stretch to outer background/moon stretch.");
    geomRow->addWidget(new QLabel("Margin:", regionControlsBox_));
    geomRow->addWidget(maskMarginPx_);
    geomRow->addWidget(new QLabel("Feather:", regionControlsBox_));
    geomRow->addWidget(maskFeatherPx_);
    geomRow->addStretch(1);

    sharpenRegionOnlyRow_ = new QWidget(regionControlsBox_);
    auto* sharpenRegLay = checkboxRowWithHelp(
        (sharpenRegionOnly_ = new QCheckBox("Sharpen target region only (keep sky/moons clean)", sharpenRegionOnlyRow_)),
        sharpenRegionOnlyRow_);
    sharpenRegionOnly_->setObjectName("resharpenSharpenRegionOnly");
    sharpenRegionOnly_->setToolTip("Restricts linear sharpening (wavelets / USM) strictly to the feathered target "
        "region so dark sky noise is not amplified and faint moons do not get ringing halos.");
    sharpenRegionOnlyRow_->setLayout(sharpenRegLay);
    sharpenRegionOnlyRow_->hide();

    outerAsinh_ = new QDoubleSpinBox(regionControlsBox_);
    outerAsinh_->setObjectName("resharpenOuterAsinh");
    outerAsinh_->setRange(0.0, 1000.0);
    outerAsinh_->setDecimals(1);
    outerAsinh_->setSingleStep(5.0);
    outerAsinh_->setValue(80.0);
    outerAsinh_->setToolTip("Colour-preserving asinh stretch applied outside the target mask to bring out faint moons "
        "like Titan, Rhea, Dione, Tethys, and Enceladus without affecting the planet disc.");

    outerGain_ = new QDoubleSpinBox(regionControlsBox_);
    outerGain_->setObjectName("resharpenOuterGain");
    outerGain_->setRange(0.5, 50.0);
    outerGain_->setDecimals(1);
    outerGain_->setSingleStep(0.5);
    outerGain_->setValue(2.0);
    outerGain_->setSuffix("×");
    outerGain_->setToolTip("Linear pre-gain multiplier applied outside the target mask before asinh compression. "
        "Raise to 4×–15× to pull out very faint moons (such as Enceladus or Mimas) while brighter moons like Titan "
        "stay smoothly compressed.");

    outerBlackOffset_ = new QDoubleSpinBox(regionControlsBox_);
    outerBlackOffset_->setObjectName("resharpenOuterBlackOffset");
    outerBlackOffset_->setRange(0.0, 0.500);
    outerBlackOffset_->setDecimals(3);
    outerBlackOffset_->setSingleStep(0.005);
    outerBlackOffset_->setValue(0.0);
    outerBlackOffset_->setToolTip("Extra black-floor trim applied only outside the mask. The outer sky floor is already "
        "matched automatically to the sky background (median + 3σ) so both zones blend seamlessly; raise slightly only "
        "to suppress a faint residual planet halo or noisy sky grain.");

    outerDenoise_ = new QDoubleSpinBox(regionControlsBox_);
    outerDenoise_->setObjectName("resharpenOuterDenoise");
    outerDenoise_->setRange(0.0, 1.0);
    outerDenoise_->setDecimals(2);
    outerDenoise_->setSingleStep(0.05);
    outerDenoise_->setValue(0.0);
    outerDenoise_->setToolTip("Optional light edge-preserving sky smoothing outside the target mask before outer asinh "
        "stretching (0 = off). Automatically scales to the measured sky noise so read grain smooths cleanly while keeping "
        "point-like moons sharp.");

    removePlanetGlowRow_ = new QWidget(regionControlsBox_);
    removePlanetGlow_ = new QCheckBox("Remove the planet's glow", removePlanetGlowRow_);
    removePlanetGlow_->setObjectName("resharpenRemovePlanetGlow");
    removePlanetGlow_->setToolTip("The outer stretch then lifts only what stands above the planet's own glow, such as moons. "
        "Without it, the glow is lifted too, which can draw a dark and a bright ring around the planet. "
        "A bright moon such as Ganymede keeps its detail. Moons very close to the planet can stay hidden.");
    removePlanetGlowRow_->setLayout(checkboxRowWithHelp(removePlanetGlow_, removePlanetGlowRow_));

    showMaskOverlay_ = new QCheckBox("Show mask boundary overlay", regionControlsBox_);
    showMaskOverlay_->setObjectName("resharpenShowMaskOverlay");
    showMaskOverlay_->setToolTip("Draws the inner target boundary (cyan) and outer feather boundary (amber) on the "
        "preview so you can tune threshold, margin, and feather accurately (display only, never exported). When Re-align "
        "is active on a shifted stack, the aligned overlay is shown on After only.");

    regForm->addRow("Target threshold", autoMaskRow_);
    regForm->addRow("Manual shape", manualMaskRow_);
    regForm->addRow("Transition", geomRow);
    regForm->addRow(sharpenRegionOnlyRow_);
    regForm->addRow(removePlanetGlowRow_);
    regForm->addRow("Outer asinh (moons)", makeSliderRow(regionControlsBox_, outerAsinh_, outerAsinhSlider_, "resharpenOuterAsinhSlider", 0.0, 500.0, 10.0));
    regForm->addRow("Outer gain", makeSliderRow(regionControlsBox_, outerGain_, outerGainSlider_, "resharpenOuterGainSlider", 1.0, 25.0, 10.0));
    regForm->addRow("Outer black offset", makeSliderRow(regionControlsBox_, outerBlackOffset_, outerBlackSlider_, "resharpenOuterBlackSlider", 0.0, 0.200, 1000.0));
    regForm->addRow("Outer sky denoise", makeSliderRow(regionControlsBox_, outerDenoise_, outerDenoiseSlider_, "resharpenOuterDenoiseSlider", 0.0, 1.0, 100.0));
    regForm->addRow(checkboxRowWithHelp(showMaskOverlay_, regionControlsBox_));
    regionControlsBox_->hide();

    dualForm->addRow("Region mask", regionMaskMode_);
    dualForm->addRow(regionControlsBox_);
    ctrlCol->addWidget(dualRegionSection_);

    // 5. Export (MP4 / GIF / SER).
    exportSection_ = new CollapsibleSection("5. Export (MP4 / GIF / SER)", QString(), true, ctrlHost);
    exportSection_->setObjectName("resharpenExportSection");
    QWidget* exportBox = exportSection_->content();
    auto* exportForm = new QFormLayout();
    exportForm->setContentsMargins(0, 0, 0, 0);
    exportForm->setSpacing(4);
    exportSection_->contentLayout()->addLayout(exportForm);

    cropOverlap_ = new QCheckBox("Crop to valid overlap", exportBox);
    cropOverlap_->setObjectName("resharpenCropOverlap");
    cropOverlap_->setToolTip("Crops the exported MP4, GIF, and SER to the region covered by every stack so drifting "
        "black borders do not appear.");
    cropOverlap_->setChecked(true);
    fps_ = new QSpinBox(exportBox);
    fps_->setObjectName("resharpenFps");
    fps_->setToolTip("Playback frame rate of the exported MP4/GIF video (applies on export, not preview).");
    fps_->setRange(1, 60);
    fps_->setValue(12);
    fps_->setSuffix(" fps");
    auto* fmtRow = new QHBoxLayout();
    writeMp4_ = new QCheckBox("MP4", exportBox);
    writeMp4_->setObjectName("resharpenWriteMp4");
    writeMp4_->setToolTip("Export an H.264 MP4 video.");
    writeMp4_->setChecked(true);
    mp4Quality_ = new QComboBox(exportBox);
    mp4Quality_->setObjectName("resharpenMp4Quality");
    mp4Quality_->addItem("Medium", static_cast<int>(Mp4Quality::Medium));
    mp4Quality_->addItem("High", static_cast<int>(Mp4Quality::High));
    mp4Quality_->addItem("Very high", static_cast<int>(Mp4Quality::VeryHigh));
    mp4Quality_->setToolTip("Medium uses the standard encoding. High and Very high preserve more detail and can make larger files.");
    writeGif_ = new QCheckBox("GIF", exportBox);
    writeGif_->setObjectName("resharpenWriteGif");
    writeGif_->setToolTip("Also export a looping animated GIF.");
    writeSer_ = new QCheckBox("SER", exportBox);
    writeSer_->setObjectName("resharpenWriteSer");
    writeSer_->setToolTip("Also export timelapse.ser (one lossless frame per kept stack with UTC timestamps) for "
        "SER Player or further processing.");
    fmtRow->addWidget(writeMp4_);
    fmtRow->addWidget(writeGif_);
    fmtRow->addWidget(writeSer_);
    stretchSerRow_ = new QWidget(exportBox);
    auto* stretchSerLay = checkboxRowWithHelp(
        (stretchSer_ = new QCheckBox("Stretch SER (match MP4)", stretchSerRow_)), stretchSerRow_);
    stretchSer_->setObjectName("resharpenStretchSer");
    stretchSer_->setToolTip("Off (default) writes unclipped linear 16-bit mono / RGB stacks to timelapse.ser for "
        "further processing in SER Player. On applies the same stretch, brightness levelling, and dual-region tone-"
        "mapping as timelapse.mp4.");
    stretchSerRow_->setLayout(stretchSerLay);
    stretchSerRow_->hide();
    rebuildVideoOnly_ = new QCheckBox("Rebuild video only (reuse sharpened/)", exportBox);
    rebuildVideoOnly_->setObjectName("resharpenRebuildOnly");
    rebuildVideoOnly_->setToolTip("Re-encodes the video directly from the existing sharpened/ FITS stacks without "
        "re-running sharpening.");

    auto* cropRow = new QHBoxLayout();
    drawExportCropBtn_ = new QToolButton(exportBox);
    drawExportCropBtn_->setObjectName("resharpenDrawExportCrop");
    drawExportCropBtn_->setText("Draw export crop");
    drawExportCropBtn_->setCheckable(true);
    drawExportCropBtn_->setToolTip("Drag a box on After. Its displayed size sets the export dimensions. Right- or middle-drag to pan while drawing.");
    clearExportCropBtn_ = new QToolButton(exportBox);
    clearExportCropBtn_->setObjectName("resharpenClearExportCrop");
    clearExportCropBtn_->setText("Clear crop");
    cropRow->addWidget(drawExportCropBtn_);
    cropRow->addWidget(clearExportCropBtn_);
    cropRow->addStretch(1);

    exportCropOptions_ = new QWidget(exportBox);
    auto* cropForm = new QFormLayout(exportCropOptions_);
    cropForm->setContentsMargins(0, 0, 0, 0);
    exportSampling_ = new QComboBox(exportCropOptions_);
    exportSampling_->setObjectName("resharpenExportSampling");
    exportSampling_->addItem("Lanczos", false);
    exportSampling_->addItem("Nearest", true);
    exportCropScope_ = new QComboBox(exportCropOptions_);
    exportCropScope_->setObjectName("resharpenExportCropScope");
    exportCropScope_->addItem("GIF only", true);
    exportCropScope_->addItem("MP4 and GIF", false);
    exportCropScope_->setToolTip("Applies the crop to the selected formats. SER uses its existing overlap setting.");
    exportCropStatus_ = new QLabel(exportCropOptions_);
    exportCropStatus_->setObjectName("resharpenExportCropStatus");
    exportCropStatus_->setWordWrap(true);
    cropForm->addRow("Scaling filter", exportSampling_);
    cropForm->addRow("Apply crop to", exportCropScope_);
    cropForm->addRow(exportCropStatus_);
    exportCropOptions_->hide();

    exportForm->addRow(checkboxRowWithHelp(cropOverlap_, exportBox));
    exportForm->addRow("Frame rate", fps_);
    exportForm->addRow("Formats", fmtRow);
    exportForm->addRow("MP4 quality", mp4Quality_);
    exportForm->addRow(stretchSerRow_);
    exportForm->addRow(checkboxRowWithHelp(rebuildVideoOnly_, exportBox));
    exportForm->addRow(cropRow);
    exportForm->addRow(exportCropOptions_);
    ctrlCol->addWidget(exportSection_);

    ctrlCol->addStretch(1);
    ctrlScroll->setWidget(ctrlHost);
    mainSplitter->addWidget(ctrlScroll);
    mainSplitter->setStretchFactor(0, 1);
    mainSplitter->setStretchFactor(1, 3);
    mainSplitter->setStretchFactor(2, 2);
    mainSplitter->setSizes({270, 580, 410});
    root->addWidget(mainSplitter, 1);

    progressBar_ = new QProgressBar(this);
    progressBar_->setRange(0, 100);
    root->addWidget(progressBar_);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("resharpenStatus");
    root->addWidget(statusLabel_);

    auto* btnRow = new QHBoxLayout();
    applyBtn_ = new QPushButton("Process time-lapse", this);
    applyBtn_->setObjectName("resharpenApply");
    applyBtn_->setAutoDefault(false);
    applyBtn_->setMinimumHeight(30);
    applyBtn_->setStyleSheet(primaryActionStyle(currentUiTheme()));
    applyBtn_->setToolTip("Process the stacks with the selected settings and save the results in a new folder.");
    cancelBtn_ = new QPushButton("Cancel", this);
    cancelBtn_->setObjectName("resharpenCancel");
    cancelBtn_->setEnabled(false);
    openDirBtn_ = new QPushButton("Open output folder", this);
    openDirBtn_->setObjectName("resharpenOpenFolder");
    openDirBtn_->setEnabled(false);
    openReportBtn_ = new QPushButton("Open report", this);
    openReportBtn_->setObjectName("resharpenOpenReport");
    openReportBtn_->setToolTip("Open the report of the processed Moon time-lapse in your browser: how the Moon's distance and size "
                               "changed, calculated and measured, and the first and last picture to compare. It is written together with an MP4, GIF or SER.");
    openReportBtn_->setEnabled(false);
    auto* closeBtn = new QPushButton("Close", this);
    closeBtn->setObjectName("resharpenClose");
    btnRow->addWidget(applyBtn_);
    btnRow->addWidget(cancelBtn_);
    btnRow->addWidget(openDirBtn_);
    btnRow->addWidget(openReportBtn_);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    connect(zoomFitBtn_, &QToolButton::clicked, this, [this] { beforeView_->setFitToWindow(); });
    connect(zoom100Btn_, &QToolButton::clicked, this, [this] { beforeView_->setZoom(1.0); });
    connect(zoom200Btn_, &QToolButton::clicked, this, [this] { beforeView_->setZoom(2.0); });
    connect(zoom400Btn_, &QToolButton::clicked, this, [this] { beforeView_->setZoom(4.0); });
    connect(beforeView_, &PreviewWidget::viewChanged, this, [this](bool fit, double zoom, QPointF pan) {
        syncPreviewView(afterView_, fit, zoom, pan);
    });
    connect(afterView_, &PreviewWidget::viewChanged, this, [this](bool fit, double zoom, QPointF pan) {
        syncPreviewView(beforeView_, fit, zoom, pan);
    });
    connect(beforeView_, &PreviewWidget::zoomChanged, this, &ResharpenDialog::updateZoomControls);
    connect(afterView_, &PreviewWidget::zoomChanged, this, [this] {
        if (exportCrop_) updateExportCropControls();
    });

    connect(browseBtn_, &QPushButton::clicked, this, [this] {
        const QString start = sessionDir_.isEmpty() ? timelapsesRoot_ : sessionDir_;
        const QString chosen = QFileDialog::getExistingDirectory(this, "Open time-lapse session folder", start);
        if (!chosen.isEmpty()) openSession(chosen);
    });
    connect(rebuildRawBtn_, &QPushButton::clicked, this, &ResharpenDialog::rebuildFromRaw);
    connect(combineBtn_, &QPushButton::clicked, this, &ResharpenDialog::combineBothExposures);
    connect(stackCombo_, &QComboBox::currentIndexChanged, this, [this] {
        userChangedStackSinceOpen_ = true;
        loadSelectedStack();
        if (qualityPlot_) qualityPlot_->setSelectedIndex(stackCombo_->currentIndex());
    });

    connect(realignMode_, &QComboBox::currentIndexChanged, this, [this] {
        if (updating_) return;
        invalidateRealignCache();
        if (currentRealignMode() == StackRealignMode::Off)
        {
            realignRefRaw_.reset();
            realignRefRawIdx_ = -1;
        }
        else
        {
            loadedSharpened_.reset();
            loadedSharpenedIdx_ = -1;
            bestSharpened_.reset();
            bestSharpenedIdx_ = -1;
        }
        if (currentAlignment().usesPoints() && realignRefIndex_ < 0)
            realignRefIndex_ = bestStackIndex_;
        updateRealignControls();
        updatePreview();
    });
    const auto drawButtons = {drawFeatureBoxBtn_, drawExclusionBtn_, editPointsBtn_, drawRegionBtn_, drawExportCropBtn_};
    for (QToolButton* button : drawButtons)
    {
        connect(button, &QToolButton::toggled, this, [this, button](bool on) {
            if (on)
            {
                for (QToolButton* other : {drawFeatureBoxBtn_, drawExclusionBtn_, editPointsBtn_, drawRegionBtn_, drawExportCropBtn_})
                {
                    if (other == button) continue;
                    const QSignalBlocker block(other);
                    other->setChecked(false);
                }
                if (button == editPointsBtn_ || button == drawExclusionBtn_)
                {
                    showReferenceForEditing();
                    showPoints_->setChecked(true);
                }
            }
            updatePreviewDragTools();
        });
    }
    connect(showPoints_, &QCheckBox::toggled, this, [this](bool on) {
        // Nobody edits what is not shown.
        if (!on)
            for (QToolButton* tool : {drawExclusionBtn_, editPointsBtn_}) tool->setChecked(false);
        updateRealignControls();
        updateRealignPointOverlay();
    });
    connect(clearExportCropBtn_, &QToolButton::clicked, this, [this] {
        drawExportCropBtn_->setChecked(false);
        exportCrop_.reset();
        updateExportCropControls();
    });
    for (QComboBox* option : {exportSampling_, exportCropScope_})
        connect(option, &QComboBox::currentIndexChanged, this, [this] {
            if (!updating_) updateExportCropControls();
        });
    connect(writeMp4_, &QCheckBox::toggled, mp4Quality_, &QWidget::setEnabled);
    for (QCheckBox* format : {writeMp4_, writeGif_})
        connect(format, &QCheckBox::toggled, this, [this] {
            if (!updating_) updateExportCropControls();
        });
    connect(clearRegionBtn_, &QToolButton::clicked, this, [this] {
        manualRegion_.reset();
        updateToneControls();
        updatePreview();
    });
    connect(clearFeatureBoxBtn_, &QToolButton::clicked, this, [this] {
        realignBox_.reset();
        invalidateRealignCache();
        updateRealignControls();
        updatePreview();
    });
    connect(clearExclusionBtn_, &QToolButton::clicked, this, [this] { pointEditor_.clearZones(); afterPointEdit(); });
    connect(undoPointsBtn_, &QToolButton::clicked, this, [this] { pointEditor_.undo(); afterPointEdit(); });
    connect(clearPointsBtn_, &QToolButton::clicked, this, [this] {
        showReferenceForEditing();
        pointEditor_.clearAllPoints();
        afterPointEdit();
    });
    connect(automaticPointsBtn_, &QToolButton::clicked, this, [this] { pointEditor_.backToAutomatic(); afterPointEdit(); });
    connect(beforeView_, &PreviewWidget::pointClicked, this, [this](QPoint place, int reach) {
        if (!editPointsBtn_->isChecked() || !loadedRaw_ || !realignPointsValid_) return;
        std::vector<QPoint> shown;
        for (const AlignmentPoint& p : realignRefPoints_.points) shown.push_back(p.centre);
        // Zoomed out, a few screen pixels can span several points: then a click
        // between them would always remove one and never add one.
        reach = std::min(reach, std::max(1, realignRefPoints_.side / 4));
        QString reason;
        if (pointEditor_.click(place, reach, realignRefPoints_.side, QSize(loadedRaw_->width, loadedRaw_->height), shown, reason))
            afterPointEdit();
        else
            statusLabel_->setText(reason);
    });
    connect(beforeView_, &PreviewWidget::positionSelected, this, [this](QPoint place) {
        if (drawExclusionBtn_->isChecked() && pointEditor_.removeZoneAt(place)) afterPointEdit();
    });
    connect(setRealignRefBtn_, &QToolButton::clicked, this, [this] {
        const int cur = stackCombo_->currentIndex();
        if (cur >= 0 && cur < static_cast<int>(stackFiles_.size()))
        {
            if (pointEditor_.touched())
            {
                QMessageBox box(this);
                box.setObjectName("resharpenReferencePrompt");
                box.setIcon(QMessageBox::Question);
                box.setWindowTitle("Change the reference");
                box.setText("Your points and exclusion zones belong to the present reference.");
                box.setInformativeText("On another stack the ground lies elsewhere. Changing the reference clears them.");
                QPushButton* clear = box.addButton("Clear them and change", QMessageBox::AcceptRole);
                box.setDefaultButton(box.addButton("Keep the reference", QMessageBox::RejectRole));
                box.exec();
                if (box.clickedButton() != clear) return;
                pointEditor_.reset();
            }
            userChangedRealignRefSinceOpen_ = true;
            realignRefIndex_ = cur;
            if (loadedRaw_ && loadedRawIdx_ == cur)
            {
                realignRefRaw_ = loadedRaw_;
                realignRefRawIdx_ = cur;
            }
            else
            {
                realignRefRaw_.reset();
                realignRefRawIdx_ = -1;
            }
            invalidateRealignCache();
            updateRealignControls();
            updatePreview();
        }
    });
    connect(correctRotation_, &QCheckBox::toggled, this, [this] {
        if (updating_) return;
        invalidateRealignCache();
        updatePreview();
    });
    connect(beforeView_, &PreviewWidget::regionSelected, this, [this](QRect region) {
        if (drawRegionBtn_ && drawRegionBtn_->isChecked())
        {
            if (!isRealignActive())
                handleManualRegionDrawn(region);
            return;
        }
        if (drawExclusionBtn_->isChecked())
        {
            if (!loadedRaw_) return;
            const QRect clamped = region.intersected(QRect(0, 0, loadedRaw_->width, loadedRaw_->height));
            if (clamped.width() < 8 || clamped.height() < 8) return;
            pointEditor_.addZone(clamped);
            drawExclusionBtn_->setChecked(false);
            afterPointEdit();
            return;
        }
        if (!drawFeatureBoxBtn_->isChecked() || !loadedRaw_) return;
        const QRect clamped = region.intersected(QRect(0, 0, loadedRaw_->width, loadedRaw_->height));
        if (clamped.width() < 16 || clamped.height() < 16) return;
        userChangedRealignRefSinceOpen_ = true;
        realignBox_ = clamped;
        realignRefIndex_ = stackCombo_->currentIndex();
        realignRefRaw_ = loadedRaw_;
        realignRefRawIdx_ = realignRefIndex_;
        invalidateRealignCache();
        drawFeatureBoxBtn_->setChecked(false);
        updateRealignControls();
        updatePreview();
    });
    connect(afterView_, &PreviewWidget::regionSelected, this, [this](QRect region) {
        if (drawExportCropBtn_->isChecked())
            setExportCropFromPreview(region);
        else if (drawRegionBtn_->isChecked())
            handleManualRegionDrawn(region);
    });

    previewTimer_ = new QTimer(this);
    previewTimer_->setSingleShot(true);
    connect(previewTimer_, &QTimer::timeout, this, &ResharpenDialog::updatePreview);

    connect(sharpMethod_, &QComboBox::currentIndexChanged, this, [this] {
        updateSharpeningControls();
        if (!updating_) updatePreview();
    });
    connect(waveletPreset_, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (updating_ || idx <= 0) return;
        const int presetId = waveletPreset_->currentData().toInt();
        std::array<double, SharpeningSettings::kWaveletLayers> str{};
        std::array<double, SharpeningSettings::kWaveletLayers> dn{};
        if (presetId == 0) { str = {0.60, 1.20, 0.80, 0.30, 0.0, 0.0}; dn = {0.35, 0.15, 0.00, 0.00, 0.0, 0.0}; }
        else if (presetId == 1) { str = {1.40, 1.80, 1.00, 0.40, 0.0, 0.0}; dn = {0.25, 0.10, 0.00, 0.00, 0.0, 0.0}; }
        else if (presetId == 2) { str = {1.20, 1.00, 0.50, 0.20, 0.0, 0.0}; dn = {0.15, 0.05, 0.00, 0.00, 0.0, 0.0}; }
        updating_ = true;
        for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
        {
            waveletStrength_[static_cast<size_t>(i)]->setValue(str[static_cast<size_t>(i)]);
            waveletDenoise_[static_cast<size_t>(i)]->setValue(dn[static_cast<size_t>(i)]);
        }
        waveletPreset_->setCurrentIndex(0);
        updating_ = false;
        updatePreview();
    });
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        connect(waveletStrength_[static_cast<size_t>(i)], &QDoubleSpinBox::valueChanged, this, [this] {
            if (!updating_) schedulePreviewUpdate();
        });
        connect(waveletDenoise_[static_cast<size_t>(i)], &QDoubleSpinBox::valueChanged, this, [this] {
            if (!updating_) schedulePreviewUpdate();
        });
    }
    connect(sharpenRegionOnly_, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    connect(waveletScales_, &QComboBox::currentIndexChanged, this, [this] {
        updateWaveletLayerLabels();
        if (!updating_) updatePreview();
    });
    for (QCheckBox* box : {waveletSharedThreshold_, luminanceOnly_, deconvDeringing_})
        connect(box, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    for (QSpinBox* spin : {autoPointSpacing_, autoPointCount_, autoPointRectangleSize_})
        connect(spin, &QSpinBox::valueChanged, this, [this] {
            if (updating_) return;
            invalidateRealignCache();
            updatePreview();
        });
    for (QComboBox* combo : {deconvMethod_, psfShape_})
        connect(combo, &QComboBox::currentIndexChanged, this, [this] {
            updateSharpeningControls();
            if (!updating_) updatePreview();
        });
    connect(deconvIterations_, &QSpinBox::valueChanged, this, [this] { if (!updating_) schedulePreviewUpdate(); });
    connect(measureLimbBtn_, &QToolButton::clicked, this, &ResharpenDialog::measurePsfFromLimb);
    connect(psfImageBrowse_, &QToolButton::clicked, this, &ResharpenDialog::choosePsfImage);
    blinkTimer_ = new QTimer(this);
    blinkTimer_->setInterval(500);
    connect(blinkTimer_, &QTimer::timeout, this, [this] {
        blinkShowsBefore_ = !blinkShowsBefore_;
        afterView_->setImage(blinkShowsBefore_ ? beforeView_->image() : afterImage_);
        afterBox_->setTitle(blinkShowsBefore_ ? "After pane — showing Before" : "After pane — showing After");
    });
    connect(blinkBtn_, &QToolButton::toggled, this, &ResharpenDialog::setBlink);

    for (auto* sb : {radius_, amount_, threshold_, denoise_, haloGuard_, psfSigma_, moffatBeta_, deconvRegularization_,
                     blackLevel_, whiteLevel_, gamma_,
                     asinhStretch_, autoMaskThreshold_, outerAsinh_, outerGain_, outerBlackOffset_, outerDenoise_})
        connect(sb, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) schedulePreviewUpdate(); });
    for (auto* sp : {maskMarginPx_, maskFeatherPx_})
        connect(sp, &QSpinBox::valueChanged, this, [this] { if (!updating_) schedulePreviewUpdate(); });
    connect(stretchCurve_, &QComboBox::currentIndexChanged, this, [this] {
        updateToneControls();
        if (!updating_) updatePreview();
    });
    connect(regionMaskMode_, &QComboBox::currentIndexChanged, this, [this] {
        updateToneControls();
        updateSharpeningControls();
        if (!updating_) updatePreview();
    });
    connect(showMaskOverlay_, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    connect(removePlanetGlow_, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    connect(autoStretch_, &QCheckBox::toggled, this, [this](bool on) {
        blackLevel_->setEnabled(!on);
        blackSlider_->setEnabled(!on);
        whiteLevel_->setEnabled(!on);
        whiteSlider_->setEnabled(!on);
        if (!updating_ && !on && cachedBeforeBlack_ >= 0.0 && cachedBeforeWhite_ > cachedBeforeBlack_
            && std::abs(blackLevel_->value()) < 1e-6 && std::abs(whiteLevel_->value() - 1.0) < 1e-6)
        {
            updating_ = true;
            blackLevel_->setValue(std::clamp(cachedBeforeBlack_, blackLevel_->minimum(), blackLevel_->maximum()));
            whiteLevel_->setValue(std::clamp(cachedBeforeWhite_, whiteLevel_->minimum(), whiteLevel_->maximum()));
            updating_ = false;
        }
        if (!updating_) updatePreview();
    });
    connect(neutralizeBg_, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    connect(rebuildVideoOnly_, &QCheckBox::toggled, this, [this](bool on) {
        if (!on)
        {
            loadedSharpened_.reset();
            loadedSharpenedIdx_ = -1;
            bestSharpened_.reset();
            bestSharpenedIdx_ = -1;
        }
        else
        {
            cachedBestApplied_.reset();
            cachedBestAppliedValid_ = false;
        }
        updateSharpeningControls();
        if (!updating_) updatePreview();
    });
    connect(cropOverlap_, &QCheckBox::toggled, this, [this] { if (!updating_) updatePreview(); });
    connect(writeSer_, &QCheckBox::toggled, this, [this](bool on) { stretchSerRow_->setVisible(on); });
    connect(brightnessLevel_, &QComboBox::currentIndexChanged, this, [this] { if (!updating_) updatePreview(); });
    connect(qualityMode_, &QComboBox::currentIndexChanged, this, [this] {
        updateQualityFilterControls();
        if (!updating_) refreshQualityFilter();
    });
    connect(minQualityPct_, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) refreshQualityFilter(); });
    connect(keepBestPct_, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) refreshQualityFilter(); });
    connect(minQualityAbs_, &QDoubleSpinBox::valueChanged, this, [this] { if (!updating_) refreshQualityFilter(); });
    connect(qualityPlot_, &StackQualityPlot::thresholdDragged, this, [this](double value) {
        if (updating_) return;
        const QSignalBlocker block(minQualityAbs_);
        minQualityAbs_->setValue(std::clamp(value, minQualityAbs_->minimum(), minQualityAbs_->maximum()));
        refreshQualityFilter();
    });
    connect(qualityPlot_, &StackQualityPlot::stackClicked, this, [this](int index) {
        if (index >= 0 && index < stackCombo_->count() && stackCombo_->currentIndex() != index)
            stackCombo_->setCurrentIndex(index);
    });
    connect(prevDroppedBtn_, &QToolButton::clicked, this, [this] { stepDroppedStack(-1); });
    connect(nextDroppedBtn_, &QToolButton::clicked, this, [this] { stepDroppedStack(1); });
    connect(inspectStacksBtn_, &QToolButton::toggled, this, [this](bool on) { stackListBox_->setVisible(on); });
    connect(resetOverridesBtn_, &QToolButton::clicked, this, [this] {
        std::fill(stackManualOverrides_.begin(), stackManualOverrides_.end(), std::nullopt);
        refreshQualityFilter();
    });
    connect(stackTable_, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (row >= 0 && row < stackCombo_->count() && stackCombo_->currentIndex() != row)
            stackCombo_->setCurrentIndex(row);
    });
    connect(stackTable_, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) {
        if (updatingTable_) return;
        if (row >= 0 && row < stackCombo_->count() && stackCombo_->currentIndex() != row)
            stackCombo_->setCurrentIndex(row);
    });
    connect(stackTable_, &QTableWidget::itemChanged, this, &ResharpenDialog::onStackTableItemChanged);

    connect(profileCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (updating_ || idx < 0) return;
        const QString name = profileCombo_->currentData().toString();
        for (const auto& p : savedProfiles_)
        {
            if (p.name == name)
            {
                VideoToneSettings tone = p.video;
                tone.exportCrop = exportCrop_;
                setControlsFromSettings(p.sharpening, tone);
                updatePreview();
                break;
            }
        }
    });
    connect(saveProfileBtn_, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Save sharpening profile",
            "Profile name (for example \"Moon - strong\"):", QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        SavedSharpeningProfile prof;
        prof.name = name;
        prof.sharpening = currentSharpening();
        prof.sharpening.profileName = name;
        prof.video = currentTone();
        saveNamedSharpeningProfile(prof);
        refreshSavedProfiles();
        const int idx = profileCombo_->findData(name);
        if (idx >= 0) profileCombo_->setCurrentIndex(idx);
    });
    connect(deleteProfileBtn_, &QPushButton::clicked, this, [this] {
        const QString name = profileCombo_->currentData().toString();
        if (name.isEmpty()) return;
        removeNamedSharpeningProfile(name);
        refreshSavedProfiles();
    });

    connect(workflowMoonBtn_, &QToolButton::clicked, this, [this] {
        setWorkflow(TimelapsePreset::Moon, /*fromUser=*/true);
    });
    connect(workflowPlanetBtn_, &QToolButton::clicked, this, [this] {
        setWorkflow(TimelapsePreset::Planet, /*fromUser=*/true);
    });
    connect(workflowFixedBtn_, &QToolButton::clicked, this, [this] {
        setWorkflow(TimelapsePreset::FixedCamera, /*fromUser=*/true);
    });

    connect(applyBtn_, &QPushButton::clicked, this, &ResharpenDialog::onApplyAll);
    connect(cancelBtn_, &QPushButton::clicked, this, [this] {
        cancelFlag_.store(true);
        cancelPendingExport();
    });
    connect(this, &QDialog::finished, this, &ResharpenDialog::cancelPendingExport);
    connect(openDirBtn_, &QPushButton::clicked, this, [this] {
        const QString target = lastOutputDir_.isEmpty() ? sessionDir_ : lastOutputDir_;
        if (!target.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    });
    connect(openReportBtn_, &QPushButton::clicked, this, [this] {
        if (const QString report = reportFile(); !report.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(report));
    });
    connect(closeBtn, &QPushButton::clicked, this, [this] {
        cancelFlag_.store(true);
        accept();
    });

    refreshSavedProfiles();
    setWorkflow(TimelapsePreset::Moon, /*fromUser=*/false);
    blackLevel_->setEnabled(!autoStretch_->isChecked());
    blackSlider_->setEnabled(!autoStretch_->isChecked());
    whiteLevel_->setEnabled(!autoStretch_->isChecked());
    whiteSlider_->setEnabled(!autoStretch_->isChecked());
    updateToneControls();
    updateSharpeningControls();
    updateQualityFilterControls();
    updateRealignControls();
    installControlHelp(this);

    QString startDir = initialSessionDir;
    if (startDir.isEmpty() && !timelapsesRoot_.isEmpty())
    {
        const QDir rootDir(timelapsesRoot_);
        const QStringList sessions = rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        for (const QString& name : sessions)
        {
            const QDir stacks(rootDir.filePath(name + "/stacks"));
            if (stacks.entryList({"*.fits", "*.fit"}, QDir::Files | QDir::Readable).isEmpty()) continue;
            startDir = rootDir.filePath(name);
            break;
        }
    }
    if (!startDir.isEmpty()) openSession(startDir);
    else
    {
        applyBtn_->setEnabled(false);
        updateRealignControls();
        updateExportCropControls();
    }
    updateAfterHistogram();
}

ResharpenDialog::~ResharpenDialog()
{
    cancelReferenceProbe();
    cancelFlag_.store(true);
    if (worker_.joinable()) worker_.join();
}

void ResharpenDialog::closeEvent(QCloseEvent* event)
{
    ++probeGeneration_;
    if (probeCancel_) probeCancel_->store(true, std::memory_order_relaxed);
    cancelFlag_.store(true);
    QDialog::closeEvent(event);
}

size_t ResharpenDialog::retainedFitsBytes() const
{
    const std::array<const FitsImage*, 7> candidates{
        loadedRaw_.get(),
        loadedSharpened_.get(),
        bestRaw_.get(),
        bestSharpened_.get(),
        realignRefRaw_.get(),
        cachedBestApplied_ ? &*cachedBestApplied_ : nullptr,
        cachedAlignedResult_.aligned.valid() ? &cachedAlignedResult_.aligned : nullptr,
    };
    std::array<const FitsImage*, 7> unique{};
    size_t count = 0;
    size_t bytes = 0;
    for (const FitsImage* img : candidates)
    {
        if (!img || !img->valid()) continue;
        if (std::find(unique.begin(), unique.begin() + static_cast<ptrdiff_t>(count), img)
            != unique.begin() + static_cast<ptrdiff_t>(count))
            continue;
        unique[count++] = img;
        bytes += img->pixels.size() * sizeof(float);
    }
    return bytes;
}

int ResharpenDialog::retainedFitsImageCount() const
{
    const std::array<const FitsImage*, 7> candidates{
        loadedRaw_.get(),
        loadedSharpened_.get(),
        bestRaw_.get(),
        bestSharpened_.get(),
        realignRefRaw_.get(),
        cachedBestApplied_ ? &*cachedBestApplied_ : nullptr,
        cachedAlignedResult_.aligned.valid() ? &cachedAlignedResult_.aligned : nullptr,
    };
    std::array<const FitsImage*, 7> unique{};
    size_t count = 0;
    for (const FitsImage* img : candidates)
    {
        if (!img || !img->valid()) continue;
        if (std::find(unique.begin(), unique.begin() + static_cast<ptrdiff_t>(count), img)
            != unique.begin() + static_cast<ptrdiff_t>(count))
            continue;
        unique[count++] = img;
    }
    return static_cast<int>(count);
}

void ResharpenDialog::releaseTransientPreviewBuffers()
{
    if (previewTimer_ && previewTimer_->isActive()) previewTimer_->stop();
    cachedBestApplied_.reset();
    cachedBestAppliedValid_ = false;
    invalidateRealignCache();
    cachedBeforeImg_ = {};
    realignRefRaw_.reset();
    realignRefRawIdx_ = -1;
    loadedSharpened_.reset();
    loadedSharpenedIdx_ = -1;
    bestSharpened_.reset();
    bestSharpenedIdx_ = -1;
    if (bestRaw_ && bestRaw_.get() != loadedRaw_.get())
        bestRaw_.reset();
}

void ResharpenDialog::cancelPendingExport()
{
    if (!pendingAutoExport_) return;
    pendingAutoExport_ = {};
    setBusy(false);
    statusLabel_->setText("Processing cancelled.");
}

void ResharpenDialog::cancelReferenceProbe()
{
    ++probeGeneration_;
    probeRunning_ = false;
    if (probeCancel_)
    {
        probeCancel_->store(true, std::memory_order_relaxed);
        probeCancel_.reset();
    }
    if (probeWorker_.joinable()) probeWorker_.join();
}

void ResharpenDialog::startReferenceProbe(const QRect& statsCrop)
{
    cancelReferenceProbe();
    if (stackFiles_.size() <= 1) return;

    const uint64_t gen = ++probeGeneration_;
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    probeCancel_ = cancel;
    probeRunning_ = true;

    std::vector<QString> paths = stackFiles_;
    std::vector<double> qualities = stackQualities_;
    probeWorker_ = std::jthread([this, gen, paths = std::move(paths), qualities = std::move(qualities),
                                 statsCrop, cancel]() {
        ClearReferenceProbeResult res;
        try
        {
            res = probeClearReferenceStack(
                paths, qualities, statsCrop, /*maxSamples=*/120, /*failOnReadError=*/false, cancel.get());
        }
        catch (...)
        {
            res = {};
        }

        QMetaObject::invokeMethod(this, [this, gen, res]() {
            if (gen != probeGeneration_) return;
            probeRunning_ = false;
            auto pending = std::exchange(pendingAutoExport_, {});
            if (pending) setBusy(false);
            if (res.cancelled || !res.ok || res.referenceIndex < 0
                || res.referenceIndex >= static_cast<int>(stackFiles_.size()))
            {
                if (pending)
                    statusLabel_->setText("Could not select an alignment reference. Choose a reference stack and try again.");
                else if (!exportBusy_ && !stackFiles_.empty())
                    statusLabel_->setText(QString("Loaded %1 stacks.").arg(stackFiles_.size()));
                return;
            }

            if (res.referenceIndex != bestStackIndex_)
            {
                bestStackIndex_ = res.referenceIndex;
                bestRaw_.reset();
                bestSharpened_.reset();
                bestSharpenedIdx_ = -1;
                cachedBestApplied_.reset();
                cachedBestAppliedValid_ = false;
                if (loadedRaw_ && loadedRawIdx_ == bestStackIndex_)
                    bestRaw_ = loadedRaw_;
                if (!userChangedRealignRefSinceOpen_ && !realignBox_.has_value() && !pointEditor_.touched())
                {
                    realignRefIndex_ = bestStackIndex_;
                    realignRefRaw_.reset();
                    realignRefRawIdx_ = -1;
                    invalidateRealignCache();
                }
                if (!userChangedStackSinceOpen_ && !exportBusy_)
                {
                    {
                        const QSignalBlocker b(stackCombo_);
                        stackCombo_->setCurrentIndex(bestStackIndex_);
                    }
                    loadSelectedStack();
                }
                else if (!exportBusy_)
                {
                    updateRealignControls();
                    updatePreview();
                }
            }
            if (pending)
                pending();
            else if (!exportBusy_ && statusLabel_->text().startsWith("Loaded ")) // not over what a job has made
            {
                statusLabel_->setText(
                    QString("Loaded %1 stacks (defaulting preview to sharpest clear stack).").arg(stackFiles_.size()));
            }
        }, Qt::QueuedConnection);
    });
}

void ResharpenDialog::refreshSavedProfiles()
{
    const QSignalBlocker b(profileCombo_);
    const QString prev = profileCombo_->currentData().toString();
    profileCombo_->clear();
    profileCombo_->addItem("(Choose saved profile…)", QString());
    savedProfiles_ = loadSavedSharpeningProfiles();
    for (const auto& p : savedProfiles_)
        profileCombo_->addItem(p.name, p.name);
    const int idx = profileCombo_->findData(prev);
    profileCombo_->setCurrentIndex(std::max(0, idx));
}

void ResharpenDialog::setControlsFromSettings(const SharpeningSettings& sharp, const VideoToneSettings& tone)
{
    updating_ = true;
    const int mIdx = sharpMethod_->findData(static_cast<int>(sharp.method));
    sharpMethod_->setCurrentIndex(std::max(0, mIdx));
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        waveletStrength_[static_cast<size_t>(i)]->setValue(sharp.waveletStrength[static_cast<size_t>(i)]);
        waveletDenoise_[static_cast<size_t>(i)]->setValue(sharp.waveletDenoise[static_cast<size_t>(i)]);
    }
    sharpenRegionOnly_->setChecked(sharp.sharpenRegionOnly);
    waveletScales_->setCurrentIndex(std::max(0, waveletScales_->findData(static_cast<int>(sharp.waveletScales))));
    waveletSharedThreshold_->setChecked(sharp.waveletNoiseFloor == WaveletNoiseFloor::Shared);
    luminanceOnly_->setChecked(sharp.luminanceOnly);
    haloGuard_->setValue(sharp.haloGuard);
    deconvMethod_->setCurrentIndex(std::max(0, deconvMethod_->findData(static_cast<int>(sharp.deconvolution))));
    psfShape_->setCurrentIndex(std::max(0, psfShape_->findData(static_cast<int>(sharp.psfShape))));
    psfSigma_->setValue(sharp.psfSigma);
    moffatBeta_->setValue(sharp.moffatBeta);
    psfImagePath_ = sharp.psfImagePath;
    psfImageLabel_->setText(psfImagePath_.isEmpty() ? QString("No star image") : QFileInfo(psfImagePath_).fileName());
    psfImageLabel_->setToolTip(QDir::toNativeSeparators(psfImagePath_));
    deconvIterations_->setValue(std::clamp(sharp.deconvIterations, 1, 100));
    deconvRegularization_->setValue(sharp.deconvRegularization);
    deconvDeringing_->setChecked(sharp.deconvDeringing);
    psfStatus_->hide();
    radius_->setValue(sharp.radius);
    amount_->setValue(sharp.amount);
    threshold_->setValue(sharp.threshold);
    denoise_->setValue(sharp.denoise);
    autoStretch_->setChecked(tone.autoStretch);
    if (neutralizeBg_) neutralizeBg_->setChecked(tone.neutralizeBackground);
    blackLevel_->setValue(tone.blackLevel);
    whiteLevel_->setValue(tone.whiteLevel);
    blackLevel_->setEnabled(!tone.autoStretch);
    blackSlider_->setEnabled(!tone.autoStretch);
    whiteLevel_->setEnabled(!tone.autoStretch);
    whiteSlider_->setEnabled(!tone.autoStretch);
    const int cIdx = stretchCurve_->findData(static_cast<int>(tone.stretchCurve));
    stretchCurve_->setCurrentIndex(std::max(0, cIdx));
    gamma_->setValue(tone.gamma);
    asinhStretch_->setValue(tone.asinhStretch);
    const int rIdx = regionMaskMode_->findData(static_cast<int>(tone.regionMaskMode));
    regionMaskMode_->setCurrentIndex(std::max(0, rIdx));
    autoMaskThreshold_->setValue(tone.autoMaskThreshold);
    maskMarginPx_->setValue(tone.maskMarginPx);
    maskFeatherPx_->setValue(tone.maskFeatherPx);
    manualRegion_ = tone.manualRegion;
    outerAsinh_->setValue(tone.outerAsinhStretch);
    outerGain_->setValue(tone.outerGain);
    outerBlackOffset_->setValue(tone.outerBlackOffset);
    outerDenoise_->setValue(tone.outerDenoise);
    removePlanetGlow_->setChecked(tone.removePlanetGlow);
    rebuildBrightnessOptions(tone.brightnessMode);
    if (tone.regionMaskMode != RegionMaskMode::Off && dualRegionSection_)
        dualRegionSection_->setExpanded(true);
    const bool filterActive = (tone.qualityFilterMode == QualityFilterMode::KeepBestPct)
        ? (tone.keepBestPercent < 100.0)
        : (tone.qualityFilterMode == QualityFilterMode::AbsoluteMinimum)
            ? true
            : (tone.minQualityRatio > 0.0);
    if (!filterActive)
    {
        qualityMode_->setCurrentIndex(0);
    }
    else
    {
        const int qIdx = qualityMode_->findData(static_cast<int>(tone.qualityFilterMode));
        qualityMode_->setCurrentIndex(std::max(0, qIdx));
        if (framesSection_) framesSection_->setExpanded(true);
    }
    if (tone.minQualityRatio > 0.0) minQualityPct_->setValue(tone.minQualityRatio * 100.0);
    if (tone.keepBestPercent < 100.0) keepBestPct_->setValue(tone.keepBestPercent);
    minQualityAbs_->setValue(std::clamp(tone.minQualityAbsolute, minQualityAbs_->minimum(), minQualityAbs_->maximum()));
    updateToneControls();
    updateSharpeningControls();
    updateQualityFilterControls();
    cropOverlap_->setChecked(tone.cropToOverlap);
    exportCrop_ = tone.exportCrop;
    exportSampling_->setCurrentIndex(tone.exportNearest ? 1 : 0);
    exportCropScope_->setCurrentIndex(tone.cropGifOnly ? 0 : 1);
    fps_->setValue(tone.fps);
    writeMp4_->setChecked(tone.writeMp4);
    mp4Quality_->setCurrentIndex(mp4Quality_->findData(static_cast<int>(tone.mp4Quality)));
    writeGif_->setChecked(tone.writeGif);
    writeSer_->setChecked(tone.writeSer);
    stretchSer_->setChecked(tone.stretchSer);
    stretchSerRow_->setVisible(tone.writeSer);
    updating_ = false;
    refreshQualityFilter();
}

void ResharpenDialog::openSession(const QString& sessionDir)
{
    cancelPendingExport();
    cancelReferenceProbe();
    userChangedStackSinceOpen_ = false;
    userChangedRealignRefSinceOpen_ = false;

    sessionDir_ = QDir::cleanPath(sessionDir);
    lastOutputDir_ = sessionDir_;
    sessionLabel_->setText(QDir::toNativeSeparators(sessionDir_));
    openDirBtn_->setEnabled(QDir(sessionDir_).exists());
    openReportBtn_->setEnabled(!reportFile().isEmpty());
    const QString obstacle = rawRebuildObstacle(sessionDir_);
    canRebuildRaw_ = obstacle.isEmpty();
    rebuildRawBtn_->setEnabled(canRebuildRaw_);
    rebuildRawBtn_->setToolTip(canRebuildRaw_
        ? "Makes the stacks again from the raw recordings of this session, with or without multi-point alignment in each burst. "
          "They go to a new session folder. The recordings and the stacks of this one stay as they are."
        : obstacle);
    // Feature-141: only a session with two exposures has the second folder.
    const bool twoExposures = QDir(QDir(sessionDir_).filePath("stacks_long")).exists();
    const QString noPairs = twoExposures ? combineObstacle(sessionDir_) : QString();
    canCombine_ = twoExposures && noPairs.isEmpty();
    combineBtn_->setVisible(twoExposures);
    combineBtn_->setEnabled(canCombine_);
    combineBtn_->setToolTip(canCombine_
        ? "Joins the stacks of both exposures: the planet from the short ones, the faint moons from the long ones. "
          "They go to a new session folder, which then opens. The stacks of this one stay as they are."
        : noPairs);

    sessionOverlap_.reset();
    manualRegion_.reset();
    exportCrop_.reset();
    {
        const QSignalBlocker profileBlock(profileCombo_);
        profileCombo_->setCurrentIndex(0);
    }
    bool loadedProfile = false;
    const QString profFile = QDir(sessionDir_).filePath("sharpening_profile.json");
    if (QFileInfo::exists(profFile))
    {
        SharpeningSettings s;
        VideoToneSettings v;
        QString err;
        if (loadProfileJson(profFile, s, v, err, &sessionOverlap_))
        {
            setControlsFromSettings(s, v);
            loadedProfile = true;
        }
    }

    stackFiles_.clear();
    stackQualities_.clear();
    stackManualOverrides_.clear();
    filterDecisions_.clear();
    bestStackIndex_ = -1;
    loadedRaw_.reset();
    loadedRawIdx_ = -1;
    loadedSharpened_.reset();
    loadedSharpenedIdx_ = -1;
    bestRaw_.reset();
    bestSharpened_.reset();
    bestSharpenedIdx_ = -1;
    cachedBestApplied_.reset();
    cachedBestAppliedValid_ = false;
    cachedBeforeImg_ = {};
    realignBox_.reset();
    pointEditor_.reset();
    realignRefIndex_ = -1;
    realignRefRaw_.reset();
    realignRefRawIdx_ = -1;
    realignRefPoints_ = {};
    realignPointsValid_ = false;
    realignPointsRefIdx_ = -1;
    invalidateRealignCache();
    {
        const QSignalBlocker br(realignMode_);
        realignMode_->setCurrentIndex(0);
        const QSignalBlocker bs(autoPointSpacing_);
        const QSignalBlocker bn(autoPointCount_);
        const QSignalBlocker bz(autoPointRectangleSize_);
        autoPointSpacing_->setValue(0);
        autoPointCount_->setValue(0);
        autoPointRectangleSize_->setValue(0);
    }
    drawFeatureBoxBtn_->setChecked(false);
    drawExclusionBtn_->setChecked(false);
    editPointsBtn_->setChecked(false);
    drawRegionBtn_->setChecked(false);
    drawExportCropBtn_->setChecked(false);
    beforeView_->setExclusionZones({});
    afterView_->setExclusionZones({});
    beforeView_->setAnchorBox(std::nullopt);
    afterView_->setAnchorBox(std::nullopt);
    beforeView_->setControlPoints({}, {});
    afterView_->setControlPoints({}, {});
    beforeView_->setDetectionOverlay({}, {});
    afterView_->setDetectionOverlay({}, {});
    beforeView_->setDragMode(PreviewWidget::DragMode::Pan);
    afterView_->setDragMode(PreviewWidget::DragMode::Pan);
    saveAlignedStacks_->setChecked(false);
    const QSignalBlocker b(stackCombo_);
    stackCombo_->clear();
    const QDir session(sessionDir_);
    const QDir originalDir(session.filePath("stacks"));
    const QDir sharpenedDir(session.filePath("sharpened"));
    const QStringList filters{"*.fits", "*.fit"};
    const auto originalNames = originalDir.entryList(filters, QDir::Files | QDir::Readable, QDir::Name);
    const auto sharpenedNames = sharpenedDir.entryList(filters, QDir::Files | QDir::Readable, QDir::Name);
    hasOriginalStacks_ = !originalNames.isEmpty();
    // A processed run saves its profile only after all of its FITS stacks are written.
    hasSharpenedStacks_ = !sharpenedNames.isEmpty()
        && (hasOriginalStacks_ ? originalNames == sharpenedNames : loadedProfile);
    const QDir& stacksDir = hasOriginalStacks_ ? originalDir : sharpenedDir;
    const auto names = hasOriginalStacks_ ? originalNames
        : (hasSharpenedStacks_ ? sharpenedNames : QStringList{});
    {
        const QSignalBlocker rebuildBlock(rebuildVideoOnly_);
        rebuildVideoOnly_->setChecked(!hasOriginalStacks_ && hasSharpenedStacks_);
    }
    std::vector<double> qualities;
    qualities.reserve(names.size());
    const QRect statsCrop = (sessionOverlap_ && sessionOverlap_->isValid() && !sessionOverlap_->isEmpty())
        ? *sessionOverlap_ : QRect{};
    for (int i = 0; i < names.size(); ++i)
    {
        const QString full = stacksDir.filePath(names[i]);
        stackFiles_.push_back(full);
        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QString err;
        double q = 0.0;
        if (readFitsMetadata(full, meta, w, h, ch, err)) q = meta.qualityScore;
        qualities.push_back(q);
        stackCombo_->addItem(QString("%1 (Q=%2)").arg(names[i]).arg(q, 0, 'g', 3));
    }
    stackQualities_ = qualities;
    stackManualOverrides_.assign(stackFiles_.size(), std::nullopt);
    // A processed folder remembers what was kept and dropped by hand, so that a
    // rebuilt video has the same stacks.
    if (const auto record = loadProcessingRecord(sessionDir_))
        for (size_t i = 0; i < stackFiles_.size(); ++i)
            if (const auto chosen = record->chosenByHand.find(names[static_cast<qsizetype>(i)]); chosen != record->chosenByHand.end())
                stackManualOverrides_[i] = chosen->second;
    refreshQualityFilter();
    if (!stackFiles_.empty())
    {
        // Show the sharpest-by-header stack immediately on the GUI thread and
        // run the multi-file contrast probe asynchronously off the GUI thread.
        const int bestIndex = std::max(0, selectClearReferenceStack(qualities, {}));
        bestStackIndex_ = bestIndex;
        auto bestImg = std::make_shared<FitsImage>();
        QString bestErr;
        if (readFitsFloat(stackFiles_[static_cast<size_t>(bestIndex)], *bestImg, bestErr))
            bestRaw_ = std::move(bestImg);

        stackCombo_->setCurrentIndex(bestIndex);
        realignRefIndex_ = bestIndex;

        // Auto-detect workflow from FITS OBJECT / targetPreset metadata.
        TimelapsePreset detected = TimelapsePreset::Moon;
        bool hasMetaPreset = false;
        if (bestRaw_ && !bestRaw_->meta.targetPreset.empty())
        {
            const QString tag = QString::fromStdString(bestRaw_->meta.targetPreset).trimmed().toLower();
            if (tag == "planet") { detected = TimelapsePreset::Planet; hasMetaPreset = true; }
            else if (tag == "fixed" || tag == "fixed_camera") { detected = TimelapsePreset::FixedCamera; hasMetaPreset = true; }
            else if (tag == "moon") { detected = TimelapsePreset::Moon; hasMetaPreset = true; }
        }
        if (!hasMetaPreset && loadedProfile)
        {
            const auto loadedRegion = static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt());
            const auto loadedBright = static_cast<BrightnessLevellingMode>(brightnessLevel_->currentData().toInt());
            if (loadedRegion != RegionMaskMode::Off || loadedBright == BrightnessLevellingMode::PlanetTarget)
                detected = TimelapsePreset::Planet;
        }
        setWorkflow(detected, /*fromUser=*/false, hasMetaPreset);
        if (!loadedProfile)
            setControlsFromSettings(sharpeningForPreset(SharpeningPreset::Off), defaultTimelapseTone(detected));
        {
            const QSignalBlocker bc(correctRotation_);
            correctRotation_->setChecked(detected == TimelapsePreset::Moon);
        }
        loadSelectedStack();
        if (stackFiles_.size() > 1)
        {
            statusLabel_->setText(
                QString("Loaded %1 stacks (checking for clearest reference stack…)").arg(stackFiles_.size()));
            startReferenceProbe(statsCrop);
        }
        else
        {
            statusLabel_->setText(
                QString("Loaded %1 stacks (defaulting preview to sharpest clear stack).").arg(stackFiles_.size()));
        }
    }
    else
    {
        loadedRaw_.reset();
        loadedRawIdx_ = -1;
        loadedSharpened_.reset();
        loadedSharpenedIdx_ = -1;
        beforeView_->clear();
        afterView_->clear();
        afterImage_ = {};
        updateRealignControls();
        updateAfterHistogram();
        statusLabel_->setText(sharpenedNames.isEmpty() ? "No time-lapse FITS stacks found in this folder."
            : "No completed processing run found in this folder.");
    }
    applyBtn_->setEnabled(!stackFiles_.empty());
    updateToneControls();
    updateSharpeningControls();
    updateExportCropControls();
}

void ResharpenDialog::loadSelectedStack()
{
    const int idx = stackCombo_->currentIndex();
    if (idx < 0 || idx >= static_cast<int>(stackFiles_.size())) return;
    const QString& path = stackFiles_[static_cast<size_t>(idx)];
    if (idx == bestStackIndex_ && bestRaw_)
    {
        loadedRaw_ = bestRaw_;
    }
    else if (idx == realignRefRawIdx_ && realignRefRaw_)
    {
        loadedRaw_ = realignRefRaw_;
    }
    else if (idx != loadedRawIdx_ || !loadedRaw_)
    {
        auto img = std::make_shared<FitsImage>();
        QString err;
        if (!readFitsFloat(path, *img, err))
        {
            statusLabel_->setText(err);
            return;
        }
        loadedRaw_ = std::move(img);
    }
    loadedRawIdx_ = idx;
    if (idx == bestStackIndex_ && !bestRaw_)
        bestRaw_ = loadedRaw_;

    if (loadedSharpenedIdx_ != idx)
    {
        loadedSharpened_.reset();
        loadedSharpenedIdx_ = -1;
    }
    if (cachedAlignedValid_ && cachedAlignedStackIdx_ != idx)
        invalidateRealignCache();

    cachedBeforeImg_ = {};
    if (stackTable_ && idx < stackTable_->rowCount())
    {
        const QSignalBlocker bt(stackTable_);
        stackTable_->selectRow(idx);
    }
    updateRealignControls();
    updatePreview();
}

SharpeningSettings ResharpenDialog::currentSharpening() const
{
    SharpeningSettings s;
    s.method = static_cast<SharpeningMethod>(sharpMethod_->currentData().toInt());
    s.radius = radius_->value();
    s.amount = amount_->value();
    s.threshold = threshold_->value();
    s.denoise = denoise_->value();
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        s.waveletStrength[static_cast<size_t>(i)] = waveletStrength_[static_cast<size_t>(i)]->value();
        s.waveletDenoise[static_cast<size_t>(i)] = waveletDenoise_[static_cast<size_t>(i)]->value();
    }
    s.sharpenRegionOnly = sharpenRegionOnly_->isChecked();
    s.waveletScales = static_cast<WaveletScales>(waveletScales_->currentData().toInt());
    s.waveletNoiseFloor = waveletSharedThreshold_->isChecked() ? WaveletNoiseFloor::Shared : WaveletNoiseFloor::Measured;
    s.luminanceOnly = luminanceOnly_->isChecked();
    s.haloGuard = haloGuard_->value();
    s.deconvolution = static_cast<DeconvolutionMethod>(deconvMethod_->currentData().toInt());
    s.psfShape = static_cast<PsfShape>(psfShape_->currentData().toInt());
    s.psfSigma = psfSigma_->value();
    s.moffatBeta = moffatBeta_->value();
    s.psfImagePath = psfImagePath_;
    s.deconvIterations = deconvIterations_->value();
    s.deconvRegularization = deconvRegularization_->value();
    s.deconvDeringing = deconvDeringing_->isChecked();
    s.preset = SharpeningPreset::Custom;
    if (!s.hasUsm() && !s.hasWavelets() && !s.hasDeconvolution() && s.denoise <= 0.0)
        s.preset = SharpeningPreset::Off;
    const QString sel = profileCombo_->currentData().toString();
    s.profileName = sel.isEmpty() ? QString("Custom") : sel;
    return s;
}

VideoToneSettings ResharpenDialog::currentTone() const
{
    VideoToneSettings v;
    v.autoStretch = autoStretch_->isChecked();
    v.neutralizeBackground = neutralizeBg_ ? neutralizeBg_->isChecked() : true;
    v.blackLevel = blackLevel_->value();
    v.whiteLevel = std::max(v.blackLevel + 0.01, whiteLevel_->value());
    v.stretchCurve = static_cast<StretchCurve>(stretchCurve_->currentData().toInt());
    v.gamma = gamma_->value();
    v.asinhStretch = asinhStretch_->value();
    v.regionMaskMode = static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt());
    v.autoMaskThreshold = autoMaskThreshold_->value();
    v.maskMarginPx = maskMarginPx_->value();
    v.maskFeatherPx = maskFeatherPx_->value();
    v.manualRegion = manualRegion_;
    v.outerAsinhStretch = outerAsinh_->value();
    v.outerGain = outerGain_->value();
    v.outerBlackOffset = outerBlackOffset_->value();
    v.outerDenoise = outerDenoise_->value();
    v.removePlanetGlow = workflow_ == TimelapsePreset::Planet && removePlanetGlow_->isChecked();
    v.brightnessMode = static_cast<BrightnessLevellingMode>(brightnessLevel_->currentData().toInt());
    const int qMode = qualityMode_->currentData().toInt();
    if (qMode < 0)
    {
        v.qualityFilterMode = QualityFilterMode::LocalMedian;
        v.minQualityRatio = 0.0;
        v.keepBestPercent = 100.0;
        v.minQualityAbsolute = 0.0;
    }
    else
    {
        v.qualityFilterMode = static_cast<QualityFilterMode>(qMode);
        if (v.qualityFilterMode == QualityFilterMode::KeepBestPct)
        {
            v.minQualityRatio = 0.0;
            v.keepBestPercent = keepBestPct_->value();
            v.minQualityAbsolute = 0.0;
        }
        else if (v.qualityFilterMode == QualityFilterMode::AbsoluteMinimum)
        {
            v.minQualityRatio = 0.0;
            v.keepBestPercent = 100.0;
            v.minQualityAbsolute = minQualityAbs_->value();
        }
        else
        {
            v.minQualityRatio = minQualityPct_->value() / 100.0;
            v.keepBestPercent = 100.0;
            v.minQualityAbsolute = 0.0;
        }
    }
    v.cropToOverlap = cropOverlap_->isChecked();
    v.exportCrop = exportCrop_;
    v.exportNearest = exportSampling_->currentData().toBool();
    v.cropGifOnly = exportCropScope_->currentData().toBool();
    v.fps = fps_->value();
    v.writeMp4 = writeMp4_->isChecked();
    v.mp4Quality = static_cast<Mp4Quality>(mp4Quality_->currentData().toInt());
    v.writeGif = writeGif_->isChecked();
    v.writeSer = writeSer_->isChecked();
    v.stretchSer = stretchSer_->isChecked();
    return v;
}

void ResharpenDialog::schedulePreviewUpdate()
{
    if (previewTimer_) previewTimer_->start(25);
}

void ResharpenDialog::updatePreview()
{
    if (!loadedRaw_) return;
    if (previewTimer_ && previewTimer_->isActive()) previewTimer_->stop();

    const VideoToneSettings tone = currentTone();
    const SharpeningSettings sharp = currentSharpening();
    const StackRealignMode realignMode = currentRealignMode();
    const bool realignActive = isRealignActive();
    const bool rebuildOnly = rebuildVideoOnly_->isChecked() && !realignActive;
    const StackAlignment alignment = currentAlignment();

    // Match exportTimelapseFromFits overlap cropping (even dimensions).
    // When re-aligning, show the full uncropped frame so drawn feature-box
    // coordinates match full FITS coordinates and the old overlap does not clip.
    QRect crop;
    if (realignMode == StackRealignMode::Off && tone.cropToOverlap && sessionOverlap_)
    {
        const QRect clipped = sessionOverlap_->intersected(QRect(0, 0, loadedRaw_->width, loadedRaw_->height));
        if (clipped.width() >= 2 && clipped.height() >= 2)
            crop = timelapseProcessingArea(QSize(loadedRaw_->width, loadedRaw_->height), clipped);
    }

    // Optional live stack re-alignment for After preview (cached per stack/options
    // so sharpening/tone sliders stay instant).
    const FitsImage* baseForAfter = loadedRaw_.get();
    const int curIdx = stackCombo_->currentIndex();
    const int refIdx = effectiveRealignRefIndex();
    if (realignActive && refIdx >= 0 && refIdx < static_cast<int>(stackFiles_.size()))
    {
        const QString refName = QFileInfo(stackFiles_[static_cast<size_t>(refIdx)]).fileName();
        if (curIdx == refIdx)
        {
            if (cachedAlignedValid_ || cachedAlignedResult_.aligned.valid())
                invalidateRealignCache();
            if (realignMode == StackRealignMode::FeatureBox && realignBox_)
            {
                realignStatus_->setText(QString("Reference: %1 · Box %2×%3 at (%4,%5). Switch Preview stack to check alignment.")
                    .arg(refName).arg(realignBox_->width()).arg(realignBox_->height())
                    .arg(realignBox_->x()).arg(realignBox_->y()));
            }
            else
            {
                realignStatus_->setText(QString("Reference: %1. Switch Preview stack to check alignment.").arg(refName));
            }
        }
        else
        {
            const bool cacheHit = cachedAlignedValid_
                && cachedAlignedStackIdx_ == curIdx
                && cachedAlignedRefIdx_ == refIdx
                && cachedAlignment_ == alignment;
            if (!cacheHit)
            {
                if (const FitsImage* refImg = ensureRealignReferenceLoaded(refIdx))
                {
                    cachedAlignedResult_ = realignStackToReference(*loadedRaw_, *refImg, alignment);
                    cachedAlignedStackIdx_ = curIdx;
                    cachedAlignedRefIdx_ = refIdx;
                    cachedAlignment_ = alignment;
                    cachedAlignedValid_ = true;
                }
            }
            if (cachedAlignedValid_)
            {
                baseForAfter = &cachedAlignedResult_.aligned;
                QString msg = QString("Aligned to %1: dx %2%3 px, dy %4%5 px")
                    .arg(refName)
                    .arg(cachedAlignedResult_.shiftX >= 0 ? "+" : "")
                    .arg(cachedAlignedResult_.shiftX, 0, 'f', 1)
                    .arg(cachedAlignedResult_.shiftY >= 0 ? "+" : "")
                    .arg(cachedAlignedResult_.shiftY, 0, 'f', 1);
                if (alignment.allowRotation || realignMode == StackRealignMode::Tiles)
                {
                    msg += QString(", rot %1%2°")
                        .arg(cachedAlignedResult_.rotationDeg >= 0 ? "+" : "")
                        .arg(cachedAlignedResult_.rotationDeg, 0, 'f', 2);
                }
                if (alignment.usesPoints() && cachedAlignedResult_.totalPoints > 0)
                {
                    msg += QString(" (%1 of %2 points used)")
                        .arg(cachedAlignedResult_.inliers)
                        .arg(cachedAlignedResult_.totalPoints);
                }
                if (cachedAlignedResult_.usedFallback)
                    msg += " [fallback]";
                if (cachedAlignedResult_.keptSavedAlignment)
                    msg = QString("Only %1 of %2 points can be used in this stack, and %3 are needed. It keeps its saved alignment.")
                        .arg(cachedAlignedResult_.inliers).arg(cachedAlignedResult_.totalPoints).arg(cachedAlignedResult_.pointsNeeded);
                realignStatus_->setText(msg);
            }
        }
    }
    else
    {
        if (cachedAlignedValid_ || cachedAlignedResult_.aligned.valid())
            invalidateRealignCache();
        if (realignMode == StackRealignMode::FeatureBox)
            realignStatus_->setText("Pick a reference stack above, then click Draw feature box and drag on Before.");
    }
    updateRealignPointOverlay();
    if (realignActive && alignment.usesPoints() && curIdx == refIdx
        && realignPointsValid_ && realignStatus_ && refIdx >= 0 && refIdx < static_cast<int>(stackFiles_.size()))
    {
        realignStatus_->setText(QString("Reference: %1 (%2 points%3). Switch Preview stack to see which of them it can use.")
            .arg(QFileInfo(stackFiles_[static_cast<size_t>(refIdx)]).fileName()).arg(realignRefPoints_.points.size())
            .arg(alignment.placedPoints ? ", edited by hand" : ""));
    }

    // Build the exact linear After stack (loading sharpened/ on demand only when Rebuild video only is checked).
    lastPreviewCrop_ = crop;
    FitsImage computedAfter;
    const FitsImage* afterFits = nullptr;
    if (rebuildOnly)
    {
        const FitsImage* sharpLoaded = ensureLoadedSharpened(curIdx);
        afterFits = sharpLoaded ? sharpLoaded : loadedRaw_.get();
        cachedBestApplied_.reset();
        cachedBestAppliedValid_ = false;
    }
    else
    {
        computedAfter = applyLinearSharpening(*baseForAfter, sharp, &tone);
        afterFits = &computedAfter;
    }

    auto sameMaskSettings = [](const VideoToneSettings& a, const VideoToneSettings& b) {
        return a.regionMaskMode == b.regionMaskMode
            && a.autoMaskThreshold == b.autoMaskThreshold
            && a.maskMarginPx == b.maskMarginPx
            && a.maskFeatherPx == b.maskFeatherPx
            && a.manualRegion == b.manualRegion;
    };

    // Use the sharpened highest-quality stack (or re-align reference) for auto-stretch
    // and brightness levelling, matching exportTimelapseFromFits.
    const bool viewingBest = (curIdx == bestStackIndex_) || (bestStackIndex_ < 0);
    const FitsImage* refFits = afterFits;
    FitsImage customRefSharp;
    if (realignActive && curIdx != refIdx && refIdx != bestStackIndex_)
    {
        if (const FitsImage* refRaw = ensureRealignReferenceLoaded(refIdx))
        {
            customRefSharp = applyLinearSharpening(*refRaw, sharp, &tone);
            refFits = &customRefSharp;
        }
    }
    else if (!viewingBest)
    {
        if (rebuildOnly)
        {
            if (const FitsImage* bestSharp = ensureBestSharpened())
                refFits = bestSharp;
            else if (const FitsImage* best = ensureBestRawLoaded())
                refFits = best;
        }
        else if (const FitsImage* best = ensureBestRawLoaded())
        {
            const bool maskChanged = sharp.sharpenRegionOnly && !sameMaskSettings(cachedBestMaskTone_, tone);
            if (!cachedBestAppliedValid_ || cachedBestSharpSettings_ != sharp || maskChanged)
            {
                cachedBestApplied_ = applyLinearSharpening(*best, sharp, &tone);
                cachedBestSharpSettings_ = sharp;
                cachedBestMaskTone_ = tone;
                cachedBestAppliedValid_ = true;
            }
            refFits = &*cachedBestApplied_;
        }
    }

    if (neutralizeBgRow_)
        neutralizeBgRow_->setVisible(refFits->channels == 3);
    if (luminanceOnlyRow_)
        luminanceOnlyRow_->setVisible(loadedRaw_->channels == 3);

    // Feature-84: the stretch levels come from the unsharpened reference, as in
    // the exporter, so Before does not change and After does not dim when only
    // the sharpening changes.
    const FitsImage* levelsFits = baseForAfter;
    if (realignActive && curIdx != refIdx && refIdx != bestStackIndex_)
    {
        if (const FitsImage* refRaw = ensureRealignReferenceLoaded(refIdx)) levelsFits = refRaw;
    }
    else if (!viewingBest)
    {
        if (const FitsImage* best = ensureBestRawLoaded()) levelsFits = best;
    }
    double black = tone.blackLevel;
    double white = tone.whiteLevel;
    std::array<double, 3> channelBlack{black, black, black};
    const bool useChBlack = resolveStretchLevels(*levelsFits, tone, crop, black, white, channelBlack);
    const std::array<double, 3>* chBlackPtr = useChBlack ? &channelBlack : nullptr;

    const bool alignedPixels = refFits->meta.targetPreset != "planet";

    // Before shows the loaded FITS pixels with the main base stretch (no
    // sharpening, brightness levelling, or dual-region outer moon boost).
    VideoToneSettings beforeTone = tone;
    beforeTone.regionMaskMode = RegionMaskMode::Off;
    if (cachedBeforeImg_.isNull() || cachedBeforeBlack_ != black
        || cachedBeforeWhite_ != white || cachedBeforeGamma_ != tone.gamma
        || cachedBeforeCurve_ != tone.stretchCurve || cachedBeforeAsinh_ != tone.asinhStretch
        || cachedBeforeAutoStretch_ != (tone.autoStretch || useChBlack)
        || cachedBeforeChannelBlack_ != channelBlack
        || cachedBeforeCrop_ != crop)
    {
        cachedBeforeImg_ = toneMapFitsToImage(*loadedRaw_, black, white, tone.gamma, 1.0, crop, 0,
            nullptr, BrightnessLevellingMode::Off, true, chBlackPtr, &beforeTone);
        cachedBeforeBlack_ = black;
        cachedBeforeWhite_ = white;
        cachedBeforeGamma_ = tone.gamma;
        cachedBeforeCurve_ = tone.stretchCurve;
        cachedBeforeAsinh_ = tone.asinhStretch;
        cachedBeforeAutoStretch_ = (tone.autoStretch || useChBlack);
        cachedBeforeChannelBlack_ = channelBlack;
        cachedBeforeCrop_ = crop;
        beforeView_->setImage(cachedBeforeImg_);
    }

    afterImage_ = toneMapFitsToImage(*afterFits, black, white, tone.gamma, 1.0, crop, 0,
        refFits, tone.brightnessMode, alignedPixels, chBlackPtr, &tone);
    afterView_->setImage(blinkShowsBefore_ ? beforeView_->image() : afterImage_);

    if (showMaskOverlay_ && showMaskOverlay_->isChecked() && tone.regionMaskMode != RegionMaskMode::Off)
    {
        const QImage ov = buildRegionMaskOverlayImage(*afterFits, tone, crop);
        if (!ov.isNull())
        {
            const QRect box(0, 0, ov.width(), ov.height());
            const bool shiftedFromBefore = realignActive && curIdx != refIdx;
            if (shiftedFromBefore)
                beforeView_->setDetectionOverlay({}, {});
            else
                beforeView_->setDetectionOverlay(ov, box);
            afterView_->setDetectionOverlay(ov, box);
        }
        else
        {
            beforeView_->setDetectionOverlay({}, {});
            afterView_->setDetectionOverlay({}, {});
        }
    }
    else
    {
        beforeView_->setDetectionOverlay({}, {});
        afterView_->setDetectionOverlay({}, {});
    }
    updateAfterHistogram();
    updateExportCropControls();
}

void ResharpenDialog::updateAfterHistogram()
{
    if (!afterHistogram_) return;
    const PreviewHistogram histogram = displayedImageHistogram(afterImage_);
    afterHistogram_->setHistogram(histogram);
    if (!afterHistogramStats_) return;
    if (histogram.sampleCount == 0)
    {
        afterHistogramStats_->setText("No preview");
        return;
    }
    const double total = static_cast<double>(histogram.sampleCount);
    afterHistogramStats_->setText(QString("At 0: %1% · At 255: %2% · median %3")
        .arg(100.0 * static_cast<double>(histogram.zeroCount) / total, 0, 'f', 1)
        .arg(100.0 * static_cast<double>(histogram.maximumCodeCount) / total, 0, 'f', 1)
        .arg(histogramMedian(histogram)));
}

void ResharpenDialog::updateRealignPointOverlay()
{
    if (!beforeView_ || !afterView_) return;
    const StackAlignment alignment = currentAlignment();
    if (!alignment.usesPoints() || !isRealignActive())
    {
        beforeView_->setControlPoints({}, {});
        afterView_->setControlPoints({}, {});
        return;
    }
    const int refIdx = effectiveRealignRefIndex();
    const int curIdx = stackCombo_->currentIndex();
    if (!realignPointsValid_ || realignPointsRefIdx_ != refIdx || realignPointsFor_ != alignment)
    {
        realignRefPoints_ = {};
        realignPointsValid_ = false;
        if (const FitsImage* refImg = ensureRealignReferenceLoaded(refIdx))
        {
            realignRefPoints_ = alignmentPoints(*refImg, alignment);
            realignPointsRefIdx_ = refIdx;
            realignPointsFor_ = alignment;
            realignPointsValid_ = true;
        }
    }
    if (!showPoints_->isChecked())
    {
        beforeView_->setControlPoints({}, {});
        afterView_->setControlPoints({}, {});
        return;
    }
    const auto show = [](PreviewWidget* view, const AlignmentPoints& points, bool inStack) {
        std::vector<QRect> squares;
        std::vector<PreviewWidget::PointNote> notes;
        for (const AlignmentPoint& p : points.points)
        {
            squares.push_back(alignmentSquare(inStack ? p.inStack : p.centre, points.side));
            notes.push_back({p.state == AlignmentPointState::Used, alignmentPointReason(p.state)});
        }
        const size_t all = points.points.size();
        const int used = points.used();
        view->setControlPoints(std::move(squares), all == 0 ? QString()
            : static_cast<size_t>(used) == all ? QString("Alignment points (%1)").arg(all)
            : QString("Alignment points (%1 of %2 used)").arg(used).arg(all), std::move(notes));
    };
    const bool aligned = cachedAlignedValid_ && cachedAlignedStackIdx_ == curIdx && curIdx != refIdx;
    show(afterView_, aligned ? cachedAlignedResult_.points : realignRefPoints_, false);
    if (curIdx == refIdx) show(beforeView_, realignRefPoints_, false);
    else if (aligned) show(beforeView_, cachedAlignedResult_.points, true);
    else beforeView_->setControlPoints({}, {});
}

void ResharpenDialog::syncPreviewView(PreviewWidget* target, bool fitToWindow, double zoom, QPointF pan)
{
    if (syncingView_) return;
    syncingView_ = true;
    if (fitToWindow)
        target->setFitToWindow();
    else
        target->setZoomAndPan(zoom, pan);
    updateZoomControls(zoom, fitToWindow);
    syncingView_ = false;
}

void ResharpenDialog::updateZoomControls(double effectiveZoom, bool fitToWindow)
{
    if (!zoomFitBtn_ || !zoom100Btn_ || !zoom200Btn_ || !zoom400Btn_ || !zoomReadout_) return;
    const QSignalBlocker bFit(zoomFitBtn_);
    const QSignalBlocker b100(zoom100Btn_);
    const QSignalBlocker b200(zoom200Btn_);
    const QSignalBlocker b400(zoom400Btn_);
    zoomFitBtn_->setChecked(fitToWindow);
    zoom100Btn_->setChecked(!fitToWindow && std::abs(effectiveZoom - 1.0) < 0.01);
    zoom200Btn_->setChecked(!fitToWindow && std::abs(effectiveZoom - 2.0) < 0.01);
    zoom400Btn_->setChecked(!fitToWindow && std::abs(effectiveZoom - 4.0) < 0.01);
    const int pct = std::max(1, static_cast<int>(std::lround(effectiveZoom * 100.0)));
    zoomReadout_->setText(fitToWindow ? QString("Fit (%1%)").arg(pct) : QString("%1%").arg(pct));
}

void ResharpenDialog::updateSharpeningControls()
{
    if (!sharpMethod_) return;
    const auto method = static_cast<SharpeningMethod>(sharpMethod_->currentData().toInt());
    const bool showWavelets = (method != SharpeningMethod::UnsharpMask);
    const bool showUsm = (method != SharpeningMethod::Wavelets);
    const bool rebuildOnly = rebuildVideoOnly_ && rebuildVideoOnly_->isChecked() && !isRealignActive();
    const bool hasRegion = regionMaskMode_
        && static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt()) != RegionMaskMode::Off;

    waveletsBox_->setVisible(showWavelets);
    usmBox_->setVisible(showUsm);
    sharpenRegionOnlyRow_->setVisible(hasRegion);
    const auto deconv = static_cast<DeconvolutionMethod>(deconvMethod_->currentData().toInt());
    const auto psf = static_cast<PsfShape>(psfShape_->currentData().toInt());
    deconvBox_->setVisible(deconv != DeconvolutionMethod::Off);
    deconvForm_->setRowVisible(psfSigmaRow_, psf != PsfShape::Image);
    deconvForm_->setRowVisible(moffatBetaRow_, psf == PsfShape::Moffat);
    deconvForm_->setRowVisible(psfImageRow_, psf == PsfShape::Image);
    deconvForm_->setRowVisible(deconvIterationsRow_, deconv == DeconvolutionMethod::LucyRichardson);
    deconvMethod_->setEnabled(!rebuildOnly);
    deconvBox_->setEnabled(!rebuildOnly);
    luminanceOnly_->setEnabled(!rebuildOnly);
    waveletScales_->setEnabled(!rebuildOnly && showWavelets);
    waveletSharedThreshold_->setEnabled(!rebuildOnly && showWavelets);

    sharpMethod_->setEnabled(!rebuildOnly);
    waveletPreset_->setEnabled(!rebuildOnly && showWavelets);
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        waveletStrength_[static_cast<size_t>(i)]->setEnabled(!rebuildOnly && showWavelets);
        waveletStrengthSlider_[static_cast<size_t>(i)]->setEnabled(!rebuildOnly && showWavelets);
        waveletDenoise_[static_cast<size_t>(i)]->setEnabled(!rebuildOnly && showWavelets);
    }
    for (QWidget* w : std::initializer_list<QWidget*>{
             radius_, radiusSlider_, amount_, amountSlider_})
        w->setEnabled(!rebuildOnly && showUsm);
    for (QWidget* w : std::initializer_list<QWidget*>{
             threshold_, thresholdSlider_, denoise_, denoiseSlider_, haloGuard_, haloGuardSlider_})
        w->setEnabled(!rebuildOnly);
    sharpenRegionOnly_->setEnabled(!rebuildOnly && hasRegion);
}

void ResharpenDialog::updateWaveletLayerLabels()
{
    const bool linear = waveletScales_
        && static_cast<WaveletScales>(waveletScales_->currentData().toInt()) == WaveletScales::Linear;
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        if (QLabel* label = waveletLayerLabels_[static_cast<size_t>(i)])
            label->setText(QString("L%1 (%2 px)").arg(i + 1).arg(linear ? i + 1 : 1 << i));
    }
}

void ResharpenDialog::measurePsfFromLimb()
{
    if (!loadedRaw_) return;
    // The unsharpened stack shown, inside the processing area when there is one.
    const LimbPsfMeasurement m = measureLimbPsf(*loadedRaw_, lastPreviewCrop_);
    psfStatus_->show();
    if (!m.ok)
    {
        psfStatus_->setText(QString("Not measured: %1").arg(m.error));
        return;
    }
    psfSigma_->setValue(std::clamp(m.sigma, psfSigma_->minimum(), psfSigma_->maximum()));
    psfStatus_->setText(QString("Measured on the limb: %1 px (middle half of %2 profiles: %3–%4 px). The limb is not "
        "a perfect edge, so this is an upper bound; try slightly less.")
        .arg(m.sigma, 0, 'f', 2).arg(m.profiles).arg(m.lowerQuartile, 0, 'f', 2).arg(m.upperQuartile, 0, 'f', 2));
}

void ResharpenDialog::choosePsfImage()
{
    const QString start = psfImagePath_.isEmpty() ? sessionDir_ : QFileInfo(psfImagePath_).absolutePath();
    const QString chosen = QFileDialog::getOpenFileName(this, "Choose a star image for the blur", start,
        "Star images (*.fits *.fit *.fts *.png *.tif *.tiff);;All files (*)");
    if (chosen.isEmpty()) return;
    FitsImage psf;
    QString error;
    psfStatus_->show();
    if (!loadPsfImage(chosen, psf, error))
    {
        psfStatus_->setText(QString("Not used: %1").arg(error));
        return;
    }
    psfImagePath_ = chosen;
    psfImageLabel_->setText(QFileInfo(chosen).fileName());
    psfImageLabel_->setToolTip(QDir::toNativeSeparators(chosen));
    psfStatus_->setText(QString("Star image: %1 × %2 px around its centre.").arg(psf.width).arg(psf.height));
    updatePreview();
}

void ResharpenDialog::setBlink(bool on)
{
    blinkShowsBefore_ = false;
    if (on)
    {
        blinkTimer_->start();
        return;
    }
    blinkTimer_->stop();
    if (!afterImage_.isNull()) afterView_->setImage(afterImage_);
    updateRealignControls(); // Restores the After pane's title.
}

void ResharpenDialog::updateToneControls()
{
    if (!stretchCurve_ || !regionMaskMode_) return;
    const auto curve = static_cast<StretchCurve>(stretchCurve_->currentData().toInt());
    const bool isAsinh = (curve == StretchCurve::Asinh);
    if (stretchForm_)
    {
        stretchForm_->setRowVisible(gammaRow_, !isAsinh);
        stretchForm_->setRowVisible(asinhRow_, isAsinh);
    }

    const auto maskMode = static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt());
    const bool maskOn = (maskMode != RegionMaskMode::Off);
    const bool isAuto = (maskMode == RegionMaskMode::AutoBrightTarget);
    const bool isManual = (maskMode == RegionMaskMode::ManualEllipse || maskMode == RegionMaskMode::ManualBox);
    regionControlsBox_->setVisible(maskOn);
    if (auto* regForm = qobject_cast<QFormLayout*>(regionControlsBox_->layout()))
    {
        regForm->setRowVisible(autoMaskRow_, isAuto);
        regForm->setRowVisible(manualMaskRow_, isManual);
        regForm->setRowVisible(removePlanetGlowRow_, workflow_ == TimelapsePreset::Planet);
    }
    if (!isManual && drawRegionBtn_->isChecked())
        drawRegionBtn_->setChecked(false);
    drawRegionBtn_->setEnabled(isManual && !stackFiles_.empty());
    clearRegionBtn_->setEnabled(isManual && manualRegion_.has_value());
    if (isManual)
    {
        if (manualRegion_)
        {
            const QString shape = (maskMode == RegionMaskMode::ManualEllipse) ? "Ellipse" : "Box";
            manualMaskStatus_->setText(QString("%1: %2×%3 px at (%4, %5)")
                .arg(shape).arg(manualRegion_->width()).arg(manualRegion_->height())
                .arg(manualRegion_->x()).arg(manualRegion_->y()));
        }
        else
        {
            manualMaskStatus_->setText(isRealignActive()
                ? "Click Draw region and drag on After (re-aligned) around the planet."
                : "Click Draw region and drag around the planet.");
        }
    }
}

void ResharpenDialog::handleManualRegionDrawn(QRect region)
{
    if (!loadedRaw_) return;
    QRect full = (lastPreviewCrop_.isValid() && !lastPreviewCrop_.isEmpty())
        ? region.translated(lastPreviewCrop_.topLeft())
        : region;
    full = full.intersected(QRect(0, 0, loadedRaw_->width, loadedRaw_->height));
    if (full.width() < 8 || full.height() < 8) return;
    manualRegion_ = full;
    drawRegionBtn_->setChecked(false);
    updateToneControls();
    updatePreview();
}

void ResharpenDialog::updateQualityFilterControls()
{
    if (!qualityMode_ || !minQualityPct_ || !keepBestPct_ || !minQualityAbs_) return;
    const int mode = qualityMode_->currentData().toInt();
    const bool isOff = (mode < 0);
    const auto filterMode = isOff ? QualityFilterMode::LocalMedian : static_cast<QualityFilterMode>(mode);
    const bool isKeepBest = (!isOff && filterMode == QualityFilterMode::KeepBestPct);
    const bool isAbsolute = (!isOff && filterMode == QualityFilterMode::AbsoluteMinimum);
    const bool isMedian = (!isOff && !isKeepBest && !isAbsolute);
    if (qualForm_ && qualThreshRow_)
        qualForm_->setRowVisible(qualThreshRow_, !isOff);
    minQualityPct_->setVisible(isMedian);
    minQualityPct_->setEnabled(isMedian);
    if (isMedian)
    {
        minQualityPct_->setSuffix(filterMode == QualityFilterMode::LocalMedian
            ? " % of nearby median" : " % of session median");
    }
    keepBestPct_->setVisible(isKeepBest);
    keepBestPct_->setEnabled(isKeepBest);
    minQualityAbs_->setVisible(isAbsolute);
    minQualityAbs_->setEnabled(isAbsolute);
    if (qualityPlot_) qualityPlot_->setThreshold(minQualityAbs_->value(), isAbsolute);
}

void ResharpenDialog::refreshQualityFilter()
{
    if (!qualitySummary_ || !stackTable_ || !stackCombo_) return;
    const size_t n = stackFiles_.size();
    if (n == 0)
    {
        filterDecisions_.clear();
        qualitySummary_->setText("No stacks loaded");
        prevDroppedBtn_->setEnabled(false);
        nextDroppedBtn_->setEnabled(false);
        resetOverridesBtn_->setEnabled(false);
        if (qualityPlot_) qualityPlot_->setData({}, {}, {}, -1, -1);
        updatingTable_ = true;
        stackTable_->setRowCount(0);
        updatingTable_ = false;
        return;
    }

    filterDecisions_ = evaluateStackQualityFilter(stackQualities_, currentTone(), stackManualOverrides_);
    int keptCount = 0;
    int droppedCount = 0;
    int overrideCount = 0;
    std::vector<bool> keptFlags(n, true);
    std::vector<bool> overrideFlags(n, false);
    for (size_t i = 0; i < n; ++i)
    {
        if (filterDecisions_[i].kept) ++keptCount;
        else ++droppedCount;
        if (stackManualOverrides_[i].has_value()) ++overrideCount;
        keptFlags[i] = filterDecisions_[i].kept;
        overrideFlags[i] = stackManualOverrides_[i].has_value();
    }
    if (qualityPlot_)
    {
        int bestQualityIdx = 0;
        for (size_t i = 1; i < n; ++i)
            if (stackQualities_[i] > stackQualities_[bestQualityIdx]) bestQualityIdx = static_cast<int>(i);
        qualityPlot_->setData(stackQualities_, keptFlags, overrideFlags, stackCombo_->currentIndex(), bestQualityIdx);
        qualityPlot_->setThreshold(minQualityAbs_ ? minQualityAbs_->value() : 0.0,
            qualityMode_ && qualityMode_->currentData().toInt() == static_cast<int>(QualityFilterMode::AbsoluteMinimum));
    }

    QString summary = droppedCount == 0
        ? QString("All %1 stacks kept").arg(n)
        : QString("Keeps %1 of %2 stacks · drops %3").arg(keptCount).arg(n).arg(droppedCount);
    if (overrideCount > 0)
        summary += QString(" (%1 manual)").arg(overrideCount);
    qualitySummary_->setText(summary);
    prevDroppedBtn_->setEnabled(droppedCount > 0);
    nextDroppedBtn_->setEnabled(droppedCount > 0);
    resetOverridesBtn_->setEnabled(overrideCount > 0);

    // Update combo box prefixes so dropped stacks stand out even when the table is hidden.
    {
        const QSignalBlocker bc(stackCombo_);
        for (size_t i = 0; i < n && static_cast<int>(i) < stackCombo_->count(); ++i)
        {
            const QString base = QFileInfo(stackFiles_[i]).fileName();
            const QString prefix = filterDecisions_[i].kept ? QString() : QString("[DROP] ");
            stackCombo_->setItemText(static_cast<int>(i),
                QString("%1%2 (Q=%3)").arg(prefix, base).arg(stackQualities_[i], 0, 'g', 3));
        }
    }

    // Rebuild / update the stack inspector table.
    updatingTable_ = true;
    stackTable_->setRowCount(static_cast<int>(n));
    const QBrush droppedBg(QColor(130, 38, 38, 70));
    const QBrush clearBg;
    for (size_t i = 0; i < n; ++i)
    {
        const int row = static_cast<int>(i);
        const StackFilterDecision& d = filterDecisions_[i];
        auto* checkItem = stackTable_->item(row, 0);
        if (!checkItem)
        {
            checkItem = new QTableWidgetItem();
            checkItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            stackTable_->setItem(row, 0, checkItem);
        }
        checkItem->setCheckState(d.kept ? Qt::Checked : Qt::Unchecked);

        auto setTextCell = [&](int col, const QString& text) {
            auto* item = stackTable_->item(row, col);
            if (!item)
            {
                item = new QTableWidgetItem();
                stackTable_->setItem(row, col, item);
            }
            item->setText(text);
            item->setBackground(d.kept ? clearBg : droppedBg);
        };
        checkItem->setBackground(d.kept ? clearBg : droppedBg);
        setTextCell(1, QFileInfo(stackFiles_[i]).fileName());
        setTextCell(2, QString::number(stackQualities_[i], 'g', 4));
        setTextCell(3, d.referenceQuality > 0.0 ? QString::number(d.referenceQuality, 'g', 4) : QString("--"));
        const QString status = d.overridden
            ? (d.kept ? "Kept (manual)" : "Dropped (manual)")
            : (d.kept ? "Kept" : "Dropped");
        setTextCell(4, status);
    }
    const int cur = stackCombo_->currentIndex();
    if (cur >= 0 && cur < stackTable_->rowCount()) stackTable_->selectRow(cur);
    updatingTable_ = false;
}

void ResharpenDialog::stepDroppedStack(int direction)
{
    const int n = static_cast<int>(filterDecisions_.size());
    if (n == 0) return;
    const int start = std::clamp(stackCombo_->currentIndex(), 0, n - 1);
    for (int step = 1; step <= n; ++step)
    {
        const int idx = (start + direction * step + n) % n;
        if (!filterDecisions_[static_cast<size_t>(idx)].kept)
        {
            stackCombo_->setCurrentIndex(idx);
            return;
        }
    }
}

void ResharpenDialog::onStackTableItemChanged(QTableWidgetItem* item)
{
    if (updatingTable_ || !item || item->column() != 0) return;
    const int row = item->row();
    if (row < 0 || row >= static_cast<int>(stackManualOverrides_.size())) return;
    const bool wantKeep = (item->checkState() == Qt::Checked);
    stackManualOverrides_[static_cast<size_t>(row)] = wantKeep;
    refreshQualityFilter();
}

std::map<QString, bool> ResharpenDialog::currentStackOverrides() const
{
    std::map<QString, bool> out;
    for (size_t i = 0; i < std::min(stackFiles_.size(), stackManualOverrides_.size()); ++i)
        if (stackManualOverrides_[i].has_value())
            out[QFileInfo(stackFiles_[i]).fileName()] = *stackManualOverrides_[i];
    return out;
}

StackRealignMode ResharpenDialog::currentRealignMode() const
{
    if (!realignMode_) return StackRealignMode::Off;
    return static_cast<StackRealignMode>(realignMode_->currentData().toInt());
}

bool ResharpenDialog::isRealignActive() const
{
    const StackRealignMode mode = currentRealignMode();
    if (mode == StackRealignMode::Tiles) return !stackFiles_.empty();
    if (mode == StackRealignMode::FeatureBox) return !stackFiles_.empty() && realignBox_.has_value();
    return false;
}

StackAlignment ResharpenDialog::currentAlignment() const
{
    StackAlignment out;
    out.mode = currentRealignMode();
    out.allowRotation = correctRotation_->isChecked();
    out.featureBox = realignBox_;
    out.exclusionZones = pointEditor_.zones();
    out.pointSpacing = autoPointSpacing_->value();
    out.maxPoints = autoPointCount_->value();
    out.rectangleSize = autoPointRectangleSize_->value();
    out.placedPoints = pointEditor_.placed();
    return out;
}

void ResharpenDialog::showReferenceForEditing()
{
    const int reference = effectiveRealignRefIndex();
    if (reference < 0) return;
    realignRefIndex_ = reference;
    userChangedRealignRefSinceOpen_ = true;
    if (stackCombo_->currentIndex() != reference) stackCombo_->setCurrentIndex(reference);
}

void ResharpenDialog::afterPointEdit()
{
    invalidateRealignCache();
    updateRealignControls();
    updatePreview();
}

int ResharpenDialog::effectiveRealignRefIndex() const
{
    if (realignRefIndex_ >= 0 && realignRefIndex_ < static_cast<int>(stackFiles_.size()))
        return realignRefIndex_;
    return bestStackIndex_;
}

const FitsImage* ResharpenDialog::ensureBestRawLoaded()
{
    if (bestStackIndex_ < 0 || bestStackIndex_ >= static_cast<int>(stackFiles_.size())) return nullptr;
    if (bestRaw_) return bestRaw_.get();
    if (loadedRaw_ && loadedRawIdx_ == bestStackIndex_)
    {
        bestRaw_ = loadedRaw_;
        return bestRaw_.get();
    }
    if (realignRefRaw_ && realignRefRawIdx_ == bestStackIndex_)
    {
        bestRaw_ = realignRefRaw_;
        return bestRaw_.get();
    }
    auto img = std::make_shared<FitsImage>();
    QString err;
    if (!readFitsFloat(stackFiles_[static_cast<size_t>(bestStackIndex_)], *img, err)) return nullptr;
    bestRaw_ = std::move(img);
    return bestRaw_.get();
}

const FitsImage* ResharpenDialog::ensureLoadedSharpened(int idx)
{
    if (!hasOriginalStacks_ || !hasSharpenedStacks_) return nullptr;
    if (idx < 0 || idx >= static_cast<int>(stackFiles_.size())) return nullptr;
    if (loadedSharpened_ && loadedSharpenedIdx_ == idx) return loadedSharpened_.get();
    if (idx == bestStackIndex_ && bestSharpened_ && bestSharpenedIdx_ == idx)
    {
        loadedSharpened_ = bestSharpened_;
        loadedSharpenedIdx_ = idx;
        return loadedSharpened_.get();
    }
    const QString sharpPath = QDir(QDir(sessionDir_).filePath("sharpened"))
        .filePath(QFileInfo(stackFiles_[static_cast<size_t>(idx)]).fileName());
    if (!QFileInfo::exists(sharpPath)) return nullptr;
    auto img = std::make_shared<FitsImage>();
    QString err;
    if (!readFitsFloat(sharpPath, *img, err)) return nullptr;
    loadedSharpened_ = std::move(img);
    loadedSharpenedIdx_ = idx;
    if (idx == bestStackIndex_)
    {
        bestSharpened_ = loadedSharpened_;
        bestSharpenedIdx_ = idx;
    }
    return loadedSharpened_.get();
}

const FitsImage* ResharpenDialog::ensureBestSharpened()
{
    if (!hasOriginalStacks_ || !hasSharpenedStacks_) return nullptr;
    if (bestStackIndex_ < 0 || bestStackIndex_ >= static_cast<int>(stackFiles_.size())) return nullptr;
    if (bestSharpened_ && bestSharpenedIdx_ == bestStackIndex_) return bestSharpened_.get();
    if (loadedSharpened_ && loadedSharpenedIdx_ == bestStackIndex_)
    {
        bestSharpened_ = loadedSharpened_;
        bestSharpenedIdx_ = bestStackIndex_;
        return bestSharpened_.get();
    }
    const QString sharpPath = QDir(QDir(sessionDir_).filePath("sharpened"))
        .filePath(QFileInfo(stackFiles_[static_cast<size_t>(bestStackIndex_)]).fileName());
    if (!QFileInfo::exists(sharpPath)) return nullptr;
    auto img = std::make_shared<FitsImage>();
    QString err;
    if (!readFitsFloat(sharpPath, *img, err)) return nullptr;
    bestSharpened_ = std::move(img);
    bestSharpenedIdx_ = bestStackIndex_;
    return bestSharpened_.get();
}

const FitsImage* ResharpenDialog::ensureRealignReferenceLoaded(int refIdx)
{
    if (refIdx < 0 || refIdx >= static_cast<int>(stackFiles_.size())) return nullptr;
    if (refIdx == bestStackIndex_ && bestRaw_) return bestRaw_.get();
    if (refIdx == loadedRawIdx_ && loadedRaw_)
    {
        realignRefRaw_ = loadedRaw_;
        realignRefRawIdx_ = refIdx;
        return realignRefRaw_.get();
    }
    if (realignRefRaw_ && realignRefRawIdx_ == refIdx) return realignRefRaw_.get();
    auto img = std::make_shared<FitsImage>();
    QString err;
    if (!readFitsFloat(stackFiles_[static_cast<size_t>(refIdx)], *img, err)) return nullptr;
    realignRefRaw_ = std::move(img);
    realignRefRawIdx_ = refIdx;
    return realignRefRaw_.get();
}

void ResharpenDialog::invalidateRealignCache()
{
    cachedAlignedValid_ = false;
    cachedAlignedStackIdx_ = -1;
    cachedAlignedRefIdx_ = -1;
    cachedAlignedResult_ = {};
    ++realignRevision_;
}

void ResharpenDialog::updateRealignControls()
{
    if (!realignMode_) return;
    const StackRealignMode mode = currentRealignMode();
    const bool isOff = (mode == StackRealignMode::Off);
    const bool isBox = (mode == StackRealignMode::FeatureBox);
    const bool isTiles = (mode == StackRealignMode::Tiles);
    const bool hasStacks = !stackFiles_.empty();

    realignBoxRow_->setVisible(isBox);
    realignExclusionRow_->setVisible(isTiles);
    realignPointsRow_->setVisible(isTiles);
    realignRefRow_->setVisible(isTiles);
    showPoints_->setVisible(isTiles);
    realignOptsBox_->setVisible(!isOff);
    // Tiles bend the ground onto the reference, which includes any rotation.
    correctRotationRow_->setVisible(!isTiles);

    drawFeatureBoxBtn_->setEnabled(hasStacks);
    clearFeatureBoxBtn_->setEnabled(realignBox_.has_value());
    if (!isBox && drawFeatureBoxBtn_->isChecked())
        drawFeatureBoxBtn_->setChecked(false);
    const int refIdx = effectiveRealignRefIndex();
    // Points and zones are drawn on the reference only.
    for (QToolButton* tool : {drawExclusionBtn_, editPointsBtn_})
        if (tool->isChecked() && (!isTiles || stackCombo_->currentIndex() != refIdx)) tool->setChecked(false);
    const bool canEdit = hasStacks && isTiles && !exportBusy_;
    clearExclusionBtn_->setEnabled(canEdit && !pointEditor_.zones().empty());
    for (QWidget* control : std::initializer_list<QWidget*>{drawExclusionBtn_, autoPointRectangleSize_, editPointsBtn_, clearPointsBtn_})
        control->setEnabled(canEdit);
    // The density belongs to automatic points; placed ones stay where they are.
    autoPointSpacing_->setEnabled(canEdit && !pointEditor_.placed());
    autoPointCount_->setEnabled(canEdit && !pointEditor_.placed());
    undoPointsBtn_->setEnabled(canEdit && pointEditor_.canUndo());
    automaticPointsBtn_->setEnabled(canEdit && pointEditor_.placed().has_value());
    setRealignRefBtn_->setEnabled(hasStacks && stackCombo_->currentIndex() >= 0 && stackCombo_->currentIndex() != refIdx);

    const std::optional<QRect> shownBox = isBox ? realignBox_ : std::nullopt;
    beforeView_->setAnchorBox(shownBox, featureBoxLegendLabel());
    afterView_->setAnchorBox(shownBox, featureBoxLegendLabel());
    // The zones lie where they were drawn: on the reference, and on every
    // stack once it is aligned to it.
    const std::vector<QRect> zones = isTiles && showPoints_->isChecked() ? pointEditor_.zones() : std::vector<QRect>{};
    beforeView_->setExclusionZones(stackCombo_->currentIndex() == refIdx ? zones : std::vector<QRect>{});
    afterView_->setExclusionZones(zones);

    if (afterBox_)
    {
        afterBox_->setTitle(isRealignActive()
            ? "After (re-aligned processing preview)"
            : "After (processing preview)");
    }

    const bool canRebuild = isOff && hasSharpenedStacks_;
    rebuildVideoOnly_->setEnabled(!exportBusy_ && canRebuild && hasOriginalStacks_);
    if (!canRebuild && rebuildVideoOnly_->isChecked()) rebuildVideoOnly_->setChecked(false);
    realignMode_->setEnabled(!exportBusy_ && hasOriginalStacks_);
    updatePreviewDragTools();
    updateToneControls();
}

void ResharpenDialog::updatePreviewDragTools()
{
    const bool feature = drawFeatureBoxBtn_->isChecked();
    const bool exclusion = drawExclusionBtn_->isChecked();
    const bool targetRegion = drawRegionBtn_->isChecked();
    const bool exportRegion = drawExportCropBtn_->isChecked();
    const bool drawOnBefore = feature || exclusion || (targetRegion && !isRealignActive());
    beforeView_->setPointEditing(editPointsBtn_->isChecked());
    beforeView_->setDragMode(drawOnBefore ? PreviewWidget::DragMode::Region : PreviewWidget::DragMode::Pan);
    afterView_->setDragMode(targetRegion || exportRegion ? PreviewWidget::DragMode::Region : PreviewWidget::DragMode::Pan);
    if (drawOnBefore) beforeView_->setDragColour(QColor(exclusion ? "#e07a5f" : PreviewWidget::kLockColour));
    if (targetRegion || exportRegion)
        afterView_->setDragColour(QColor(exportRegion ? PreviewWidget::kExportCropColour : PreviewWidget::kLockColour));
}

void ResharpenDialog::setExportCropFromPreview(const QRect& region)
{
    if (exportBusy_ || !loadedRaw_) return;
    const QRect previewBounds(QPoint{}, afterView_->image().size());
    const QRect clamped = region.intersected(previewBounds);
    if (clamped.width() < 2 || clamped.height() < 2) return;
    const QSize displaySize = afterView_->frameRegionScreenSize(clamped);
    if (displaySize.isEmpty()) return;
    exportCrop_ = TimelapseExportCrop{clamped.translated(lastPreviewCrop_.topLeft()), displaySize};
    drawExportCropBtn_->setChecked(false);
    updateExportCropControls();
}

QRect ResharpenDialog::exportProcessingArea(const VideoToneSettings& tone) const
{
    if (!loadedRaw_) return {};
    const bool realign = isRealignActive();
    const bool useSharpened = !realign && rebuildVideoOnly_->isChecked() && loadedSharpened_;
    const auto& stack = useSharpened ? *loadedSharpened_ : *loadedRaw_;
    return timelapseProcessingArea(QSize(stack.width, stack.height),
        tone.cropToOverlap ? sessionOverlap_.value_or(QRect{}) : QRect{}, realign && tone.cropToOverlap);
}

void ResharpenDialog::updateExportCropControls()
{
    const QSize imageSize = afterView_->image().size();
    const bool canDraw = !exportBusy_ && !imageSize.isEmpty();
    drawExportCropBtn_->setEnabled(canDraw);
    clearExportCropBtn_->setEnabled(!exportBusy_ && exportCrop_.has_value());
    exportCropOptions_->setVisible(exportCrop_.has_value());
    exportCropOptions_->setEnabled(!exportBusy_);

    const VideoToneSettings tone = currentTone();
    const QRect area = exportProcessingArea(tone);
    const QRect displayed(lastPreviewCrop_.topLeft(), imageSize);
    const QRect shown = exportCrop_ ? exportCrop_->region.intersected(area).intersected(displayed) : QRect{};
    const std::optional<QRect> box = shown.isEmpty() ? std::nullopt
        : std::optional<QRect>(shown.translated(-displayed.topLeft()));
    beforeView_->setExportCropBox(isRealignActive() ? std::nullopt : box);
    afterView_->setExportCropBox(box);
    if (!exportCrop_) return;

    const auto plan = croppedVideoExports(tone, area);
    if (!plan.gif && !plan.mp4)
    {
        const QString instruction = tone.cropGifOnly
            ? (tone.writeMp4 ? "Enable GIF or choose MP4 and GIF under Apply crop to." : "Enable GIF to use this crop.")
            : "Enable GIF or MP4 to use this crop.";
        exportCropStatus_->setText(QString("%1 × %2 px crop. %3")
            .arg(exportCrop_->displaySize.width()).arg(exportCrop_->displaySize.height()).arg(instruction));
        return;
    }
    const bool overlapPending = isRealignActive() && tone.cropToOverlap;
    const QString error = plan.error(overlapPending);
    if (!error.isEmpty())
    {
        exportCropStatus_->setText(error);
        return;
    }
    if (overlapPending && !plan.error().isEmpty())
    {
        exportCropStatus_->setText("The crop size will be checked against the new overlap after re-alignment.");
        return;
    }
    const QRect crop = plan.gif ? plan.gif->crop : plan.mp4->crop;
    QStringList formats;
    if (plan.gif) formats << QString("GIF %1 × %2 px").arg(plan.gif->size.width()).arg(plan.gif->size.height());
    if (plan.mp4) formats << QString("MP4 %1 × %2 px").arg(plan.mp4->size.width()).arg(plan.mp4->size.height());
    QString dimensions = QString("%1 × %2 px crop → %3").arg(crop.width()).arg(crop.height()).arg(formats.join(" · "));
    // Feature-84: the magnification the crop was drawn at, which the video keeps.
    const QSize scaled = plan.gif ? plan.gif->scaledSize : plan.mp4->scaledSize;
    const double magnification = crop.width() > 0 ? scaled.width() / static_cast<double>(crop.width()) : 1.0;
    const int percent = static_cast<int>(std::lround(magnification * 100.0));
    dimensions += QString(", at %1% of the stack's pixels, as drawn.").arg(percent);
    if (percent < 100)
        dimensions += " Smaller than the stack, so detail is lost: zoom to 100% and draw the crop again for full resolution.";
    const int viewPercent = static_cast<int>(std::lround(afterView_->zoom() * 100.0));
    if (std::abs(viewPercent - percent) > 1)
        dimensions += QString(" The view is now at %1%; draw the crop again to export at that zoom.").arg(viewPercent);
    if (overlapPending) dimensions += " Re-alignment can trim the crop.";
    exportCropStatus_->setText(dimensions);
}

void ResharpenDialog::setBusy(bool busy)
{
    exportBusy_ = busy;
    if (busy)
        for (QToolButton* tool : {drawExportCropBtn_, drawExclusionBtn_, editPointsBtn_}) tool->setChecked(false);
    updateRealignControls();
    updateExportCropControls();
    applyBtn_->setEnabled(!busy && !stackFiles_.empty());
    browseBtn_->setEnabled(!busy);
    rebuildRawBtn_->setEnabled(!busy && canRebuildRaw_);
    combineBtn_->setEnabled(!busy && canCombine_);
    stackCombo_->setEnabled(!busy);
    if (workflowMoonBtn_) workflowMoonBtn_->setEnabled(!busy);
    if (workflowPlanetBtn_) workflowPlanetBtn_->setEnabled(!busy);
    if (workflowFixedBtn_) workflowFixedBtn_->setEnabled(!busy);
    profileCombo_->setEnabled(!busy);
    saveProfileBtn_->setEnabled(!busy);
    deleteProfileBtn_->setEnabled(!busy);
    realignMode_->setEnabled(!busy && hasOriginalStacks_);
    rebuildVideoOnly_->setEnabled(!busy && !isRealignActive() && hasOriginalStacks_ && hasSharpenedStacks_);
    drawFeatureBoxBtn_->setEnabled(!busy && !stackFiles_.empty());
    clearFeatureBoxBtn_->setEnabled(!busy && realignBox_.has_value());
    setRealignRefBtn_->setEnabled(!busy && !stackFiles_.empty()
        && stackCombo_->currentIndex() >= 0 && stackCombo_->currentIndex() != effectiveRealignRefIndex());
    correctRotation_->setEnabled(!busy);
    saveAlignedStacks_->setEnabled(!busy);
    drawRegionBtn_->setEnabled(!busy && !stackFiles_.empty()
        && (static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt()) == RegionMaskMode::ManualEllipse
            || static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt()) == RegionMaskMode::ManualBox));
    clearRegionBtn_->setEnabled(!busy && manualRegion_.has_value());
    cancelBtn_->setEnabled(busy);
}

QString ResharpenDialog::featureBoxLegendLabel() const
{
    switch (workflow_)
    {
    case TimelapsePreset::Planet: return QStringLiteral("Planet feature box");
    case TimelapsePreset::Moon: return QStringLiteral("Lunar feature box");
    case TimelapsePreset::FixedCamera: return QStringLiteral("Re-align feature box");
    }
    return QStringLiteral("Re-align feature box");
}

int ResharpenDialog::highestQualityStackIndex() const
{
    if (stackQualities_.empty()) return -1;
    int best = 0;
    for (int i = 1; i < static_cast<int>(stackQualities_.size()); ++i)
        if (stackQualities_[static_cast<size_t>(i)] > stackQualities_[static_cast<size_t>(best)]) best = i;
    return best;
}

void ResharpenDialog::rebuildBrightnessOptions(BrightnessLevellingMode preferred)
{
    if (!brightnessLevel_) return;
    const QSignalBlocker b(brightnessLevel_);
    brightnessLevel_->clear();
    brightnessLevel_->addItem("Off", static_cast<int>(BrightnessLevellingMode::Off));
    if (workflow_ == TimelapsePreset::Planet)
    {
        brightnessLevel_->addItem("Match planet brightness (disc & sky)", static_cast<int>(BrightnessLevellingMode::PlanetTarget));
        brightnessLevel_->addItem("Match brightness (global)", static_cast<int>(BrightnessLevellingMode::Global));
    }
    else if (workflow_ == TimelapsePreset::Moon)
    {
        brightnessLevel_->addItem("Match brightness (global)", static_cast<int>(BrightnessLevellingMode::Global));
        brightnessLevel_->addItem("Match brightness + patchy clouds (Moon)", static_cast<int>(BrightnessLevellingMode::GlobalAndPatchy));
    }
    else
    {
        brightnessLevel_->addItem("Match brightness (global)", static_cast<int>(BrightnessLevellingMode::Global));
    }

    int idx = brightnessLevel_->findData(static_cast<int>(preferred));
    if (idx < 0)
    {
        // Preserve any mode loaded from a saved profile without silently discarding it.
        if (preferred == BrightnessLevellingMode::PlanetTarget)
            brightnessLevel_->addItem("Match planet brightness (disc & sky)", static_cast<int>(BrightnessLevellingMode::PlanetTarget));
        else if (preferred == BrightnessLevellingMode::GlobalAndPatchy)
            brightnessLevel_->addItem("Match brightness + patchy clouds (Moon)", static_cast<int>(BrightnessLevellingMode::GlobalAndPatchy));
        idx = brightnessLevel_->findData(static_cast<int>(preferred));
    }
    brightnessLevel_->setCurrentIndex(std::max(0, idx));
}

void ResharpenDialog::rebuildRealignOptions(StackRealignMode preferred)
{
    if (!realignMode_) return;
    const QSignalBlocker b(realignMode_);
    realignMode_->clear();
    realignMode_->addItem("Off (keep existing alignment)", static_cast<int>(StackRealignMode::Off));
    realignMode_->addItem("Feature box (draw on Before)", static_cast<int>(StackRealignMode::FeatureBox));
    if (workflow_ == TimelapsePreset::Moon)
        realignMode_->addItem("Multi-point (tile alignment)", static_cast<int>(StackRealignMode::Tiles));

    const int idx = realignMode_->findData(static_cast<int>(preferred));
    if (idx >= 0)
    {
        realignMode_->setCurrentIndex(idx);
    }
    else
    {
        realignMode_->setCurrentIndex(0);
        invalidateRealignCache();
    }
}

void ResharpenDialog::setWorkflow(TimelapsePreset preset, bool fromUser, bool detectedFromSession)
{
    workflow_ = preset;
    if (!fromUser)
        workflowDetectedFromSession_ = detectedFromSession;
    else
        workflowDetectedFromSession_ = false;

    const UiTheme theme = currentUiTheme();
    auto syncBtn = [&](QToolButton* btn, TimelapsePreset p) {
        if (!btn) return;
        const bool active = (preset == p);
        const QSignalBlocker b(btn);
        btn->setChecked(active);
        btn->setIcon(makeWorkflowIcon(p, 18, active, theme));
    };
    syncBtn(workflowMoonBtn_, TimelapsePreset::Moon);
    syncBtn(workflowPlanetBtn_, TimelapsePreset::Planet);
    syncBtn(workflowFixedBtn_, TimelapsePreset::FixedCamera);

    const QString prefix = workflowDetectedFromSession_ ? QStringLiteral("Auto-detected: ") : QString();
    if (workflowHint_)
    {
        if (preset == TimelapsePreset::Planet)
            workflowHint_->setText(prefix + "Planet · wavelets, planet brightness levelling & dual-region moons");
        else if (preset == TimelapsePreset::Moon)
            workflowHint_->setText(prefix + "Moon · alignment, patchy-cloud levelling & lunar detail");
        else
            workflowHint_->setText(prefix + "Fixed camera · original framing & natural brightness");
    }

    // Update Re-align and Brightness options while preserving compatible selections.
    const StackRealignMode prevRealign = realignMode_ && realignMode_->count() > 0
        ? static_cast<StackRealignMode>(realignMode_->currentData().toInt())
        : StackRealignMode::Off;
    rebuildRealignOptions(prevRealign);

    BrightnessLevellingMode prevBright = brightnessLevel_ && brightnessLevel_->count() > 0
        ? static_cast<BrightnessLevellingMode>(brightnessLevel_->currentData().toInt())
        : (preset == TimelapsePreset::Planet ? BrightnessLevellingMode::PlanetTarget
            : (preset == TimelapsePreset::FixedCamera ? BrightnessLevellingMode::Off : BrightnessLevellingMode::Global));
    if (fromUser)
    {
        if (preset == TimelapsePreset::Planet && prevBright == BrightnessLevellingMode::GlobalAndPatchy)
            prevBright = BrightnessLevellingMode::PlanetTarget;
        else if (preset == TimelapsePreset::Moon && prevBright == BrightnessLevellingMode::PlanetTarget)
            prevBright = BrightnessLevellingMode::Global;
        else if (preset == TimelapsePreset::FixedCamera
            && (prevBright == BrightnessLevellingMode::GlobalAndPatchy || prevBright == BrightnessLevellingMode::PlanetTarget))
            prevBright = BrightnessLevellingMode::Off;
    }
    rebuildBrightnessOptions(prevBright);

    if (fromUser && preset == TimelapsePreset::Planet)
    {
        const QSignalBlocker blocked(removePlanetGlow_);
        removePlanetGlow_->setChecked(true);
    }
    if (fromUser && currentRealignMode() == StackRealignMode::Off && correctRotation_)
    {
        const QSignalBlocker bc(correctRotation_);
        correctRotation_->setChecked(preset == TimelapsePreset::Moon);
    }

    const bool hasRegionActive = regionMaskMode_
        && static_cast<RegionMaskMode>(regionMaskMode_->currentData().toInt()) != RegionMaskMode::Off;
    const bool hasFilterActive = qualityMode_ && qualityMode_->currentData().toInt() >= 0;
    const bool hasRealignActive = currentRealignMode() != StackRealignMode::Off;

    if (realignGroupWidget_)
        realignGroupWidget_->setVisible(preset != TimelapsePreset::FixedCamera || hasRealignActive);
    if (framesSection_)
        framesSection_->setExpanded(preset != TimelapsePreset::FixedCamera || hasFilterActive || hasRealignActive);
    if (dualRegionSection_)
    {
        dualRegionSection_->toggleButton()->setText(preset == TimelapsePreset::Planet
            ? QStringLiteral("4. Dual-region (planet && moons)")
            : QStringLiteral("4. Dual-region (earthshine / faint surround)"));
        dualRegionSection_->setExpanded(preset == TimelapsePreset::Planet || hasRegionActive);
    }

    updateRealignControls();
    updateToneControls();
    updateSharpeningControls();
    if (fromUser && loadedRaw_)
        updatePreview();
}

QString ResharpenDialog::reportFile() const
{
    if (lastOutputDir_.isEmpty()) return {};
    const QFileInfo report(QDir(lastOutputDir_).filePath("report.html"));
    return report.isFile() ? report.absoluteFilePath() : QString();
}

void ResharpenDialog::rebuildFromRaw()
{
    if (exportBusy_ || !canRebuildRaw_) return;
    QMessageBox box(this);
    box.setObjectName("resharpenRebuildPrompt");
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle("Rebuild stacks from raw SER");
    box.setText("Make new stacks from the raw recordings of this session?");
    box.setInformativeText("All the frames that were saved are used. The new stacks go to a new session folder beside this one, "
        "which then opens here. Nothing in this session is changed.");
    const bool offerTiles = rawRebuildOffersTiles(sessionDir_);
    QPushButton* tilesButton = offerTiles ? box.addButton("Multi-point alignment in each burst", QMessageBox::AcceptRole) : nullptr;
    QPushButton* singleButton = box.addButton(offerTiles ? "One shift per frame" : "Rebuild", QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(tilesButton ? tilesButton : singleButton);
    box.exec();
    const bool tiles = tilesButton && box.clickedButton() == tilesButton;
    if (!tiles && box.clickedButton() != singleButton) return;

    makeNewSession("Rebuilding stacks from the raw recordings", [this, session = sessionDir_, tiles](const JobProgress& progress) {
        const RawRebuildResult made = rebuildStacksFromRaw(session, tiles, progress, &cancelFlag_);
        QString text = made.stacks == 1 ? QString("1 stack rebuilt") : QString("%1 stacks rebuilt").arg(made.stacks);
        if (tiles) text += QString(", %1 of them with multi-point alignment").arg(made.withTiles);
        return NewSession{made.ok ? made.folder : QString(), made.error, text, made.leftOut};
    });
}

void ResharpenDialog::combineBothExposures()
{
    if (exportBusy_ || !canCombine_) return;
    makeNewSession("Combining the two exposures", [this, session = sessionDir_](const JobProgress& progress) {
        const CombineResult made = combineExposures(session, progress, &cancelFlag_);
        return NewSession{made.ok ? made.folder : QString(), made.error,
            made.stacks == 1 ? QString("1 pair combined") : QString("%1 pairs combined").arg(made.stacks), made.leftOut};
    });
}

void ResharpenDialog::makeNewSession(const QString& doing, std::function<NewSession(const JobProgress&)> job)
{
    if (worker_.joinable()) worker_.join();
    cancelReferenceProbe();
    cancelFlag_.store(false);
    releaseTransientPreviewBuffers();
    setBusy(true);
    progressBar_->setValue(0);
    statusLabel_->setText(doing + "…");
    worker_ = std::jthread([this, doing, job = std::move(job)] {
        const auto progress = [this, doing](int done, int total) {
            QMetaObject::invokeMethod(this, [this, doing, done, total] {
                progressBar_->setRange(0, std::max(1, total));
                progressBar_->setValue(done);
                statusLabel_->setText(QString("%1: %2 of %3").arg(doing).arg(done).arg(total));
            }, Qt::QueuedConnection);
        };
        NewSession made;
        try { made = job(progress); }
        catch (const std::exception& ex) { made.error = QString::fromUtf8(ex.what()).trimmed(); }
        QMetaObject::invokeMethod(this, [this, doing, made] {
            setBusy(false);
            if (made.folder.isEmpty())
            {
                statusLabel_->setText(made.error == "cancelled" ? doing + ": cancelled." : "Failed: " + made.error);
                loadSelectedStack();
                return;
            }
            openSession(made.folder);
            QString text = made.done + ". Saved to " + QDir::toNativeSeparators(made.folder) + ".";
            if (!made.leftOut.isEmpty())
                text += QString("\n%1 left out, listed in timelapse.txt. The first: %2").arg(made.leftOut.size()).arg(made.leftOut.front());
            statusLabel_->setText(text);
        }, Qt::QueuedConnection);
    });
}

void ResharpenDialog::onApplyAll()
{
    if (sessionDir_.isEmpty() || stackFiles_.empty()) return;
    const StackRealignMode mode = currentRealignMode();
    if (mode == StackRealignMode::FeatureBox && !realignBox_.has_value())
    {
        statusLabel_->setText("Draw a feature box on the Before preview first, or switch Re-align to another choice.");
        return;
    }
    const VideoToneSettings preTone = currentTone();
    if ((preTone.regionMaskMode == RegionMaskMode::ManualEllipse || preTone.regionMaskMode == RegionMaskMode::ManualBox)
        && !preTone.manualRegion.has_value())
    {
        statusLabel_->setText("Draw a target region on the preview first, or switch Region stretch to Auto bright target / Off.");
        return;
    }
    const auto cropPlan = croppedVideoExports(preTone, exportProcessingArea(preTone));
    const QString cropError = cropPlan.error(isRealignActive() && preTone.cropToOverlap);
    if (!cropError.isEmpty())
    {
        statusLabel_->setText(cropError);
        return;
    }
    if (worker_.joinable()) worker_.join();
    cancelFlag_.store(false);
    progressBar_->setValue(0);

    const QString dir = sessionDir_;
    const SharpeningSettings sharp = currentSharpening();
    const VideoToneSettings tone = preTone;
    const bool rebuildOnly = rebuildVideoOnly_->isChecked() && mode == StackRealignMode::Off;
    const std::map<QString, bool> overrides = currentStackOverrides();
    auto process = [this, dir, sharp, tone, rebuildOnly, overrides](const RealignOptions& realign) {
        QString outDir;
        TimelapseExportResult res;
        // This thread's exception boundary: a failure ends this run with a
        // message instead of terminating the program.
        try
        {
            res = resharpenTimelapseSession(
                dir, {}, sharp, tone, rebuildOnly, outDir,
                [this](int done, int total, const QString& stage) {
                    QMetaObject::invokeMethod(this, [this, done, total, stage] {
                        progressBar_->setRange(0, std::max(1, total));
                        progressBar_->setValue(done);
                        statusLabel_->setText(QString("%1 (%2/%3)").arg(stage).arg(done).arg(total));
                    }, Qt::QueuedConnection);
                },
                &cancelFlag_, overrides, realign);
        }
        catch (const std::exception& ex)
        {
            res = {};
            res.error = QString("internal error: %1").arg(QString::fromUtf8(ex.what()).trimmed());
        }
        catch (...)
        {
            res = {};
            res.error = "internal error";
        }

        QMetaObject::invokeMethod(this, [this, res, outDir] {
            setBusy(false);
            if (!outDir.isEmpty()) lastOutputDir_ = outDir;
            openDirBtn_->setEnabled(!lastOutputDir_.isEmpty());
            openReportBtn_->setEnabled(!reportFile().isEmpty());
            if (res.ok)
            {
                progressBar_->setValue(progressBar_->maximum());
                const QString droppedNote = res.stacksDropped > 0
                    ? QString(" (%1 dropped)").arg(res.stacksDropped) : QString();
                QString aligned = alignmentSummary(res, currentTone().exportCrop.has_value());
                if (!res.reportProblem.isEmpty())
                    aligned += (aligned.isEmpty() ? "" : "\n") + QString("The report could not be written: %1").arg(res.reportProblem);
                statusLabel_->setText(QString("Done: %1 stacks processed%2. Saved to %3.%4")
                    .arg(res.stacksUsed).arg(droppedNote, QDir::toNativeSeparators(lastOutputDir_),
                        aligned.isEmpty() ? QString() : "\n" + aligned));
                if (!lastOutputDir_.isEmpty() && qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen")
                {
                    QMessageBox box(this);
                    box.setObjectName("resharpenDonePrompt");
                    box.setIcon(QMessageBox::Information);
                    box.setWindowTitle("Time-lapse ready");
                    box.setText(QString("Processed time-lapse from %1 stacks%2.%3").arg(res.stacksUsed).arg(droppedNote,
                        aligned.isEmpty() ? QString() : "\n\n" + aligned));
                    box.setInformativeText(QString("Saved to:\n%1\n\nWould you like to open the output folder?")
                        .arg(QDir::toNativeSeparators(lastOutputDir_)));
                    QPushButton* openBtn = box.addButton("Open output folder", QMessageBox::AcceptRole);
                    QPushButton* reportBtn = res.reportPath.isEmpty() ? nullptr : box.addButton("Open report", QMessageBox::ActionRole);
                    box.addButton("Not now", QMessageBox::RejectRole);
                    box.setDefaultButton(openBtn);
                    box.exec();
                    if (box.clickedButton() == openBtn)
                        QDesktopServices::openUrl(QUrl::fromLocalFile(lastOutputDir_));
                    else if (reportBtn && box.clickedButton() == reportBtn)
                        openReportBtn_->click();
                }
            }
            else
            {
                statusLabel_->setText(QString("Failed: %1").arg(res.error));
            }
        }, Qt::QueuedConnection);
    };

    RealignOptions realign;
    realign.alignment = currentAlignment();
    realign.saveAlignedStacks = saveAlignedStacks_->isChecked();
    auto startExport = [this, process = std::move(process), realign]() mutable {
        const int refIdx = effectiveRealignRefIndex();
        if (refIdx >= 0 && refIdx < static_cast<int>(stackFiles_.size()))
            realign.referenceFileName = QFileInfo(stackFiles_[static_cast<size_t>(refIdx)]).fileName();
        setBusy(true);
        releaseTransientPreviewBuffers();
        statusLabel_->setText("Starting…");
        worker_ = std::jthread(std::move(process), std::move(realign));
    };
    if (probeRunning_ && realign.alignment.usesPoints() && !userChangedRealignRefSinceOpen_)
    {
        pendingAutoExport_ = std::move(startExport);
        setBusy(true);
        statusLabel_->setText("Checking for the clearest alignment reference…");
        return;
    }
    cancelReferenceProbe();
    startExport();
}
