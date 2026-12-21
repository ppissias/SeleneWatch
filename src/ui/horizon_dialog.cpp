#include "ui/horizon_dialog.h"
#include "session/polar_sequence.h"
#include "mounts/polar_turn.h"
#include <QtCore/QThreadPool>
#include "ui/polar_guide_dialog.h"
#include "ui/plate_solve_settings_dialog.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"
#include "ui/widgets/theme.h"

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QTimer>
#include <QtCore/QTimeZone>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTabWidget>

#include <cmath>
#include <functional>

namespace {

QLabel* paragraph(QString text = {})
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QString degrees(double value)
{
    return QString::number(value, 'f', 1) + "°";
}

QString coordinate(double value, const char* positive, const char* negative)
{
    return QString::number(std::abs(value), 'f', 5) + "° " + (value < 0 ? negative : positive);
}

QString siteCoordinates(double latitude, double longitude)
{
    return QString::number(std::abs(latitude), 'f', 6) + "° " + (latitude < 0 ? "S" : "N") + ", "
        + QString::number(std::abs(longitude), 'f', 6) + "° " + (longitude < 0 ? "W" : "E");
}

QString colouredText(const QString& colour, const QString& text)
{
    return QString("<span style='color:%1'>%2</span>").arg(colour, text.toHtmlEscaped());
}

// A coloured dot for the checklist: green when ready, red with the reason.
QString statusLight(bool ready, const QString& text)
{
    return QString("<span style='color:%1; font-size:large'>●</span>&nbsp; %2")
        .arg(ready ? "#3aa76d" : "#d9534f", text.toHtmlEscaped());
}

// A grey dot for a check that is not known yet.
QString statusIdle(const QString& text)
{
    return QString("<span style='color:#8a97a8; font-size:large'>●</span>&nbsp; %1").arg(text.toHtmlEscaped());
}

QString clockText(std::chrono::system_clock::time_point utc)
{
    return QDateTime::fromMSecsSinceEpoch(std::chrono::duration_cast<std::chrono::milliseconds>(
        utc.time_since_epoch()).count(), QTimeZone::UTC).toString("HH:mm:ss");
}

// Why a view centre is not in open sky, in plain words. Empty when clear.
// The same rules as the plan check: the opening with its margin, then 15°.
QString blockedReason(const Horizon& horizon, SkyDirection field)
{
    const auto limit = horizon.opening(field.azimuth, horizon.margin).obstruction(field.altitude);
    if (limit == "Below horizon") return "below the horizon";
    if (limit == "Blocked sector") return "behind an obstruction";
    if (limit == "No opening") return "no open sky at this azimuth";
    if (limit.startsWith("Needs >")) return "below the wall or railing (needs above" + limit.mid(7) + ")";
    if (limit.startsWith("Needs <")) return "above the roof edge (needs below" + limit.mid(7) + ")";
    if (!limit.isEmpty()) return limit;
    if (field.altitude < 15) return "too low (keep views above 15°)";
    return {};
}

} // namespace

// Rectangular true-azimuth chart. Mouse positions select a field or a
// profile vertex. No paths between the markers are inferred.
class HorizonChart final : public QWidget
{
public:
    std::optional<Horizon> draft;
    VisibilityTrial trial{};
    std::optional<SkyDirection> home;
    std::function<void(SkyDirection)> clicked;
    std::function<void(bool, int)> changeLimit;
    bool editing = false;
    bool sectorMode = false;

    QRectF plot() const { return QRectF(rect()).adjusted(40, 16, -25, -33); }

    // Offset the two grips vertically so each remains reachable even
    // for a narrow opening or while dragging one past the other.
    QRectF grip(bool from) const
    {
        const auto area = plot();
        const int az = from ? draft->fromAz : draft->toAz;
        const double x = area.left() + area.width() * az / 360;
        const double y = area.top() + area.height() * (from ? 0.35 : 0.65);
        return {x - 11, y - 15, 22, 30};
    }

    std::optional<bool> gripAt(QPointF pos) const
    {
        if (editing && draft)
            for (bool from : {true, false})
                if (grip(from).contains(pos)) return from;
        return {};
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const auto area = plot();
        if (event->button() != Qt::LeftButton || !draft) return;
        dragging_ = gripAt(event->position());
        if (dragging_ || !area.contains(event->position())) return;
        clicked({360 * (event->position().x() - area.left()) / area.width(),
            90 * (area.bottom() - event->position().y()) / area.height()});
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (dragging_ && event->buttons().testFlag(Qt::LeftButton))
            changeLimit(*dragging_, qRound(360 * (event->position().x() - plot().left()) / plot().width()));
        setCursor(dragging_ || gripAt(event->position()) ? Qt::SizeHorCursor
            : sectorMode ? Qt::ArrowCursor : Qt::CrossCursor);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) dragging_.reset();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const auto area = plot();
        p.fillRect(rect(), QColor("#101a28"));
        p.setPen(QColor("#caddf1"));
        if (!draft)
        {
            p.drawText(rect(), Qt::AlignCenter, "Check the horizon entries below.");
            return;
        }
        auto x = [&](double az) { return area.left() + az * area.width() / 360; };
        auto y = [&](double alt) { return area.bottom() - alt * area.height() / 90; };
        // Include sub-pixel obstructions in the displayed column. Decisions
        // for markers always use their original, unrounded coordinates.
        const double halfPixel = 180 / area.width();
        for (int col = 0; col < area.width(); ++col)
        {
            const double az = (2 * col + 1) * halfPixel;
            auto shade = [&](double padding, QColor colour) {
                auto gap = draft->opening(az, padding + halfPixel);
                const double bottom = y(gap.lower - halfPixel), top = y(gap.upper + halfPixel);
                const double left = area.left() + col;
                if (gap.blocked || top >= bottom) p.fillRect(QRectF(left, area.top(), 1, area.height()), colour);
                else
                {
                    p.fillRect(QRectF(left, area.top(), 1, top - area.top()), colour);
                    p.fillRect(QRectF(left, bottom, 1, area.bottom() - bottom), colour);
                }
            };
            shade(draft->margin, QColor("#926c3d"));
            shade(0, QColor("#4c5362"));
        }
        const QStringList compass{"N", "E", "S", "W", "N"};
        for (int az = 0; az <= 360; az += 45)
        {
            p.setPen(QColor(192, 215, 239, 60));
            p.drawLine(QPointF(x(az), area.top()), QPointF(x(az), area.bottom()));
            p.setPen(QColor("#caddf1"));
            const QString label = az % 90 ? QString::number(az) + "°" : compass[az / 90] + " " + QString::number(az) + "°";
            p.drawText(QRectF(x(az) - 27, area.bottom() + 4, 54, 22), Qt::AlignCenter, label);
        }
        for (int alt = 0; alt <= 90; alt += 15)
        {
            p.setPen(QColor(192, 215, 239, 60));
            p.drawLine(QPointF(area.left(), y(alt)), QPointF(area.right(), y(alt)));
            p.setPen(QColor("#caddf1"));
            p.drawText(QRectF(0, y(alt) - 10, 34, 20), Qt::AlignRight | Qt::AlignVCenter, QString::number(alt) + "°");
        }

        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#d5def0"));
        for (const auto* edge : {&draft->lower, &draft->upper})
            for (auto [az, alt] : *edge) p.drawEllipse(QPointF(x(az), y(alt)), 3, 3);

        auto marker = [&](SkyDirection pos, QString caption, QColor colour) {
            if (pos.altitude < 0) return;
            const QPointF centre(x(pos.azimuth), y(pos.altitude));
            const double radius = caption.size() == 1 ? 10 : 6;
            p.setPen(QColor("#101a28"));
            p.setBrush(colour);
            p.drawEllipse(centre, radius, radius);
            if (caption.size() == 1)
                p.drawText(QRectF(centre.x()-10, centre.y()-10, 20, 20), Qt::AlignCenter, caption);
            else
            {
                p.setPen(colour);
                p.drawText(centre + QPointF(pos.azimuth > 320 ? -47 : 9, 5), caption);
            }
        };
        marker(trial.sun, "Sun", QColor("#ffcf66"));
        marker(trial.moon, "Moon", QColor("#ecf1ff"));
        if (home && home->altitude >= 0)
        {
            const QPointF centre(x(home->azimuth), y(home->altitude));
            if (!trial.fields.empty() && trial.fields.front().altitude >= 0)
            {
                p.setPen(QPen(QColor("#ffd27f"), 1.5, Qt::DashLine));
                p.setBrush(Qt::NoBrush);
                p.drawLine(centre, QPointF(x(trial.fields.front().azimuth), y(trial.fields.front().altitude)));
            }
            p.setPen(QPen(QColor("#ffd27f"), 2));
            p.setBrush(QColor("#101a28"));
            p.drawEllipse(centre, 6, 6);
            p.setPen(QColor("#ffd27f"));
            p.drawText(centre + QPointF(9, 5), "Home");
        }
        for (int i = int(trial.fields.size())-2; i >= 0; --i)
        {
            const auto field = trial.fields[i];
            const bool clear = blockedReason(*draft, field).isEmpty();
            marker(field, QString::number(i + 1), QColor(clear ? "#78e4d6" : "#ff948f"));
        }
        if (editing)
        {
            for (bool from : {true, false})
            {
                const QRectF box = grip(from);
                const double line = box.center().x();
                const QColor colour("#94caff");
                p.setPen(QPen(colour, 2, Qt::DashLine));
                p.drawLine(QPointF(line, area.top()), QPointF(line, area.bottom()));
                p.setPen(Qt::NoPen);
                p.setBrush(colour);
                p.drawRoundedRect(box, 5, 5);
                p.setPen(QPen(QColor("#102439"), 2));
                for (int dx : {-3, 0, 3})
                    p.drawLine(QPointF(line + dx, box.top() + 8), QPointF(line + dx, box.bottom() - 8));
            }
        }
    }
private:
    std::optional<bool> dragging_; // true for the start, false for the end
};

HorizonDialog::HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent, Guider* guider)
    : QDialog(parent), site_(site), guider_(guider)
{
    setWindowTitle("Polar alignment assistant");
    auto* layout = new QVBoxLayout(this);
    auto* titleRow = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    auto* title = new QLabel("Polar alignment assistant");
    title->setObjectName("polarTitle");
    auto titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF()*1.8);
    titleFont.setBold(true);
    title->setFont(titleFont);
    titles->addWidget(title);
    auto* subtitle = paragraph("Point your mount's axis at the celestial pole: SeleneWatch measures how far off it is "
        "and guides your knob adjustments.");
    subtitle->setObjectName("polarSubtitle");
    titles->addWidget(subtitle);
    titleRow->addLayout(titles,1);
    auto* guide = new QPushButton("How it works");
    guide->setObjectName("polarHowItWorks");
    guide->setAutoDefault(false);
    guide->setMinimumHeight(34);
    guide->setToolTip("A step-by-step picture of the automatic alignment, from home to the knob adjustment.");
    connect(guide,&QPushButton::clicked,this,[this] {
        PolarGuideDialog how(site_.latitudeDeg.value_or(45),this);
        how.exec();
    });
    titleRow->addWidget(guide,0,Qt::AlignTop);
    layout->addLayout(titleRow);
    auto* checklist = new QGridLayout;
    checklist->setVerticalSpacing(3);
    auto status = [&](int row, QString caption, QString name) {
        auto* heading = new QLabel(caption);
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        checklist->addWidget(heading,row,0);
        auto* line = new QLabel;
        line->setTextFormat(Qt::RichText);
        line->setWordWrap(true);
        line->setObjectName(name);
        checklist->addWidget(line,row,1);
        return line;
    };
    previewStatus_ = status(0,"Camera","polarPreviewStatus");
    solverStatus_ = status(1,"Plate solving","polarSolverStatus");
    mountStatus_ = status(2,"Mount","polarMountStatus");
    homeStatus_ = status(3,"Home position","polarHomeStatus");
    siteStatus_ = status(4,"Observing site","polarSiteStatus");
    viewsStatus_ = status(5,"Planned views","polarViewsStatus");
    auto* configure = new QPushButton("Configure…");
    configure->setObjectName("configurePolarSolver");
    configure->setAutoDefault(false);
    configure->setToolTip("Configure plate solving or test a field with the current Preview.");
    connect(configure,&QPushButton::clicked,this,&HorizonDialog::configureSolverRequested);
    checklist->addWidget(configure,1,2);
    connectMount_ = new QPushButton("Connect");
    connectMount_->setObjectName("connectPolarMount");
    connectMount_->setAutoDefault(false);
    connect(connectMount_,&QPushButton::clicked,this,&HorizonDialog::connectMountRequested);
    checklist->addWidget(connectMount_,2,2);
    siteActions_ = new QWidget;
    auto* siteButtons = new QHBoxLayout(siteActions_);
    siteButtons->setContentsMargins(0,0,0,0);
    copySite_ = new QPushButton("Copy saved coordinates");
    copySite_->setObjectName("copySavedSite");
    copySite_->setAutoDefault(false);
    copySite_->setToolTip("Copy the saved site latitude and longitude in decimal degrees, east positive, "
        "for the driver's site settings.");
    useMountSite_ = new QPushButton("Use mount's coordinates");
    useMountSite_->setObjectName("useMountSite");
    useMountSite_->setAutoDefault(false);
    useMountSite_->setToolTip("Replace the saved site latitude and longitude with the mount's ASCOM values. "
        "The obstruction map is kept for this site. Nothing is sent to the mount.");
    siteButtons->addWidget(copySite_);
    siteButtons->addWidget(useMountSite_);
    checklist->addWidget(siteActions_,4,2);
    siteActions_->hide();
    connect(copySite_,&QPushButton::clicked,this,[this] {
        if (!site_.hasPosition()) return;
        QGuiApplication::clipboard()->setText(QString("%1, %2").arg(*site_.latitudeDeg,0,'f',6).arg(*site_.longitudeDeg,0,'f',6));
        QToolTip::showText(copySite_->mapToGlobal(QPoint(0,copySite_->height())),
            "Saved coordinates copied: latitude, longitude in decimal degrees, east positive.");
    });
    connect(useMountSite_,&QPushButton::clicked,this,[this] {
        if (!mountReading_ || !site_.hasPosition()) return;
        const auto& m = *mountReading_;
        if (!(std::abs(m.latitude) <= 90 && std::abs(m.longitude) <= 180)) return;
        QMessageBox ask(QMessageBox::Question,"Use mount coordinates",
            QString("Replace the saved site coordinates with the mount's ASCOM values?\n\nSaved site      %1\nMount (ASCOM)   %2\n\n"
                    "The obstruction map is kept for this site. Nothing is sent to the mount.")
                .arg(siteCoordinates(*site_.latitudeDeg,*site_.longitudeDeg),siteCoordinates(m.latitude,m.longitude)),
            QMessageBox::NoButton,this);
        ask.setTextFormat(Qt::PlainText);
        auto* use = ask.addButton("Use mount coordinates",QMessageBox::AcceptRole);
        ask.addButton(QMessageBox::Cancel);
        ask.exec();
        if (ask.clickedButton() == use) emit siteFromMountRequested(m.latitude,m.longitude);
    });
    checklist->setColumnStretch(1,1);
    updateSolver({});
    setEquipment("Not connected · Choose ASCOM in Guiding",false,false,false);
    QString error;
    const auto saved = loadHorizon(site, error);
    if (!saved)
    {
        setMinimumWidth(560);
        layout->addLayout(checklist);
        layout->addWidget(paragraph(error));
        auto* configureSite = new QPushButton("Site and instrument…");
        connect(configureSite,&QPushButton::clicked,this,&HorizonDialog::siteRequested);
        layout->addWidget(configureSite);
        auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
        connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(close);
        return;
    }
    resize(1010, 800);
    layout->addLayout(checklist);
    const auto name = QString::fromStdString(site.site).trimmed();
    auto* location = paragraph(QString("%1   ·   %2   %3   ·   %4 m")
        .arg(name.isEmpty() ? "Unnamed site" : name, coordinate(*site.latitudeDeg, "N", "S"),
            coordinate(*site.longitudeDeg, "E", "W")).arg(site.heightM.value_or(0)));
    auto* header = new QHBoxLayout;
    header->addWidget(location, 1);
    auto* clock = new QPushButton(clockRecord.isEmpty() ? "PC clock unchecked" : "Last PC clock check…");
    clock->setAutoDefault(false);
    clock->setEnabled(!clockRecord.isEmpty());
    connect(clock, &QPushButton::clicked, this, [this, clockRecord] {
        QMessageBox info(QMessageBox::Information, "Last session clock check", "", QMessageBox::Ok, this);
        info.setTextFormat(Qt::PlainText);
        info.setText(clockRecord);
        info.exec();
    });
    header->addWidget(clock);
    layout->addLayout(header);
    time_ = new QLabel;
    layout->addWidget(time_);
    auto* columns = new QHBoxLayout;
    layout->addLayout(columns, 1);
    auto* left = new QVBoxLayout;
    columns->addLayout(left, 1);
    auto heading = [](QString text, const char* name) {
        auto* label = new QLabel(text);
        label->setObjectName(name);
        auto font = label->font();
        font.setPointSizeF(font.pointSizeF()*1.2);
        font.setBold(true);
        label->setFont(font);
        return label;
    };
    left->addWidget(heading("Your sky tonight: open sky and planned star fields","skyChartTitle"));
    left->addWidget(paragraph("Grey = blocked · Amber = safety margin · Numbered circles = where the telescope "
        "will point (red if blocked) · Home = start position, dashed line to View 1. Click the chart to move view 1."));
    chart_ = new HorizonChart;
    chart_->setObjectName("skyChart");
    chart_->setMinimumSize(470, 215);
    chart_->setMouseTracking(true);
    chart_->setCursor(Qt::CrossCursor);
    chart_->clicked = [this](SkyDirection p) { chartClick(p); };
    left->addWidget(chart_, 1);
    left->addWidget(heading("Where the telescope will point","fieldSummaryTitle"));
    summary_ = new QLabel;
    summary_->setObjectName("fieldSummary");
    left->addWidget(summary_);
    bodies_ = new QLabel;
    bodies_->setObjectName("skyBodies");
    left->addWidget(bodies_);
    tabs_ = new QTabWidget;
    tabs_->setObjectName("horizonTabs");
    tabs_->setMinimumWidth(390);
    columns->addWidget(tabs_);

    auto* trial = new QWidget;
    auto* planLayout = new QVBoxLayout(trial);
    auto* form = new QFormLayout;
    planLayout->addLayout(form);
    tabs_->addTab(trial, "Plan polar alignment");
    recommend_ = new QPushButton("Recommended views");
    recommend_->setObjectName("recommendViews");
    recommend_->setAutoDefault(false);
    recommend_->setToolTip("Choose the first field and equal RA turns together. No telescope movement.");
    form->addRow("Recommended views",recommend_);
    recommendation_ = paragraph();
    recommendation_->setObjectName("recommendedPlan");
    form->addRow(recommendation_);
    visibilityAction_ = new QPushButton("My map is visibility only…");
    visibilityAction_->setObjectName("visibilityOnlyAction");
    visibilityAction_->setAutoDefault(false);
    visibilityAction_->setToolTip("Explain what changes and allow the telescope to leave pole home and move between "
        "views through hidden sky. Every exposure field must still be in open sky.");
    visibilityAction_->hide();
    form->addRow(visibilityAction_);
    connect(visibilityAction_,&QPushButton::clicked,this,&HorizonDialog::askVisibilityOnly);
    manual_ = new CollapsibleSection("Adjust views");
    auto* manualFields = new QWidget;
    auto* fields = new QFormLayout(manualFields);
    fields->setContentsMargins(0,0,0,0);
    manual_->contentLayout()->addWidget(manualFields);
    form->addRow(manual_);
    connect(recommend_,&QPushButton::clicked,this,[this] {
        if (automatic_ && choices_.views.size() > 1 && !checking_)
        {
            index_ = (index_+1) % choices_.views.size();
            skipped_.clear();
            checkChoice();
        }
        else
        {
            automatic_ = true;
            schedulePlan();
        }
    });
    auto angle = [](const char* name, double max, double value) {
        auto* box = new QDoubleSpinBox;
        box->setObjectName(name);
        box->setRange(0, max);
        box->setDecimals(1);
        box->setSuffix("°");
        box->setValue(value);
        return box;
    };
    azimuth_ = angle("trialAzimuth", 360, 90);
    altitude_ = angle("trialAltitude", 90, 45);
    step_ = angle("trialStep", 45, 15);
    step_->setMinimum(1);
    for (auto* box : {azimuth_, altitude_, step_})
        connect(box, &QDoubleSpinBox::valueChanged, this, &HorizonDialog::editViews);
    turn_ = new QComboBox;
    turn_->addItems({"West", "East"});
    azimuth_->setToolTip("Choose a clear, star-rich first view away from glare. The camera need not face the pole. "
        "Measure clockwise from true north through east (90°). Test a focused star field in Configure plate solving first.");
    altitude_->setToolTip("Aim for 15° or higher in every view. Refraction matters more near the horizon. "
        "Leave room for the entire frame below any roof. The planner checks centres only.");
    turn_->setToolTip("Try both directions. Keep the two turns in the same direction with declination fixed. "
        "Choose a sequence on one side of the meridian and check mount limits, cables and the whole route yourself.");
    step_->setToolTip("Use 10° to 45° with three views or 5° to 22.5° with five. Wider turns measure the axis more "
        "accurately. Near the pole even a large turn moves the field centre very little.");
    connect(turn_, &QComboBox::currentIndexChanged, this, &HorizonDialog::editViews);
    fields->addRow("View 1 azimuth", azimuth_);
    fields->addRow("View 1 altitude", altitude_);
    fields->addRow("RA direction", turn_);
    auto* turnRow = new QHBoxLayout;
    turnRow->addWidget(step_);
    suggest_ = new QPushButton("Widest clear turn");
    suggest_->setObjectName("suggestPolarStep");
    suggest_->setAutoDefault(false);
    suggest_->setToolTip("Wider turns measure the axis more accurately. This tries 45° down to 10° in both directions, "
        "your chosen direction first, and keeps the widest turn that meets the chart and meridian checks. The answer changes with view 1, the start time and the obstructions.");
    turnRow->addWidget(suggest_);
    fields->addRow("Turn per step", turnRow);
    accuracy_ = new QLabel;
    accuracy_->setObjectName("turnAccuracy");
    accuracy_->setWordWrap(true);
    accuracy_->setTextFormat(Qt::RichText);
    form->addRow(accuracy_);
    turnNote_ = paragraph();
    turnNote_->setObjectName("turnExplanation");
    turnNote_->hide();
    form->addRow(turnNote_);
    connect(suggest_,&QPushButton::clicked,this,&HorizonDialog::widestTurn);

    auto* advanced = new CollapsibleSection("Advanced");
    advanced->setObjectName("polarAdvanced");
    auto* more = new QWidget;
    auto* extraForm = new QFormLayout(more);
    extraForm->setContentsMargins(0,0,0,0);
    advanced->contentLayout()->addWidget(more);
    planLayout->addWidget(advanced);
    auto minutes = [this](int value, int max) {
        auto* box = new QSpinBox;
        box->setRange(0, max);
        box->setSuffix(" min");
        box->setValue(value);
        connect(box, &QSpinBox::valueChanged, this, [this] { schedulePlan(); preview(); });
        return box;
    };
    delay_ = minutes(0, 1440);
    delay_->setObjectName("startDelay");
    delay_->setSpecialValueText("Now");
    delay_->setToolTip("Preview a start up to 24 hours from now. The chart follows the PC clock. This does not schedule "
        "a session. Return to Now to start.");
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setObjectName("startDelaySlider");
    slider->setAccessibleName("Start in minutes");
    slider->setRange(0, delay_->maximum());
    slider->setPageStep(60);
    slider->setToolTip(delay_->toolTip());
    connect(slider, &QSlider::valueChanged, delay_, &QSpinBox::setValue);
    connect(delay_, &QSpinBox::valueChanged, slider, &QSlider::setValue);
    interval_ = minutes(2, 30);
    interval_->setMinimum(1);
    interval_->setToolTip("Estimate the time between images, including the turn, settling, exposure and solving. "
        "The sky keeps moving as the mount tracks.");
    adjust_ = minutes(5, 60);
    adjust_->setToolTip("Allow time for physical adjustments after the final solve. For clearer correction feedback, avoid ending "
        "directly overhead or exactly east or west. The table shows the last field after this interval.");
    extraForm->addRow("Start in", delay_);
    extraForm->addRow("", slider);
    extraForm->addRow("Between solves", interval_);
    extraForm->addRow("Adjust for", adjust_);
    pressure_ = new QSpinBox;
    pressure_->setObjectName("polarPressure");
    pressure_->setRange(0,1100);
    pressure_->setSuffix(" hPa");
    pressure_->setSpecialValueText("Off");
    pressure_->setValue(int(Atmosphere{}.pressureHpa));
    pressure_->setToolTip("Use local station pressure, without sea-level correction. Zero disables atmospheric "
        "refraction for this plan. The reference is the geometric celestial pole.");
    temperature_ = new QSpinBox;
    temperature_->setObjectName("polarTemperature");
    temperature_->setRange(-60,60);
    temperature_->setSuffix(" °C");
    temperature_->setValue(int(Atmosphere{}.temperatureC));
    temperature_->setToolTip("Outdoor air temperature for the refraction estimate. Conditions apply to this plan only.");
    auto* air = new QHBoxLayout;
    air->addWidget(pressure_);
    air->addWidget(temperature_);
    extraForm->addRow("Local air", air);
    extra_ = new QCheckBox("Five views · check the arc");
    extra_->setObjectName("polarExtraChecks");
    extra_->setToolTip("Halve each turn and make four turns. Views 1, 3 and 5 give the axis. "
        "Views 2 and 4 check the fit. Allow time for two extra solves.");
    extraForm->addRow(extra_);
    connect(extra_,&QCheckBox::toggled,this,[this](bool on) {
        const QSignalBlocker block(step_);
        step_->setValue(step_->value()*(on ? 0.5 : 2));
        schedulePlan();
        preview();
    });
    planLayout->addStretch();
    start_ = new QPushButton("Check home and review slews");
    start_->setObjectName("startPolar");
    start_->setAutoDefault(false);
    start_->setMinimumHeight(48);
    auto startFont = start_->font();
    startFont.setPointSizeF(startFont.pointSizeF()*1.3);
    startFont.setBold(true);
    start_->setFont(startFont);
    start_->setStyleSheet(primaryActionStyle());
    start_->setToolTip("Opens the live run with the mount in Guiding and fresh camera Preview solves. "
        "You check the start position and approve each slew. Opening it does not move the telescope.");
    planLayout->addWidget(start_);
    connect(start_,&QPushButton::clicked,this,[this] {
        if (!chart_->draft || delay_->value() || checking_) return;
        running_ = true;
        emit startRequested(plan(), home_);
        running_ = false;
        schedulePlan();
    });
    startReason_ = paragraph();
    startReason_->setObjectName("startPolarReason");
    planLayout->addWidget(startReason_);
    planLayout->addWidget(paragraph("The telescope moves after you approve each slew. Stay at the mount, keep clear of "
        "the Sun and keep a way to stop it that does not need the computer."));

    auto* edit = new QWidget;
    auto* editor = new QVBoxLayout(edit);
    tabs_->addTab(edit, "Obstructions (walls, roofs, trees)");
    auto* explain = paragraph("Mark where buildings, the balcony, trees or walls block your view. "
        "Polar alignment only uses star fields in the open sky.");
    explain->setObjectName("obstructionsIntro");
    editor->addWidget(explain);
    visibilityOnly_ = new QCheckBox("Allow the telescope to move through hidden sky (this map is about what the camera can see)");
    visibilityOnly_->setObjectName("visibilityOnly");
    visibilityOnly_->setChecked(saved->visibilityOnly);
    editor->addWidget(visibilityOnly_);
    editor->addWidget(paragraph("Tick only if the map describes what the camera can see. With this ticked, pole home "
        "and moves between views may pass through hidden sky; every exposure field must still be in open sky. "
        "Leave it unticked if any entry restricts travel. Always verify physical clearance."));
    connect(visibilityOnly_,&QCheckBox::toggled,this,&HorizonDialog::readDraft);
    editor->addWidget(paragraph("Drag the two blue handles on the chart to the edges of your open view. Then choose "
        "Lower edge and click the chart along a railing or wall top, Upper edge along a roof, or Blocked sectors for "
        "a tree or building that hides everything at those azimuths."));
    auto* limits = new QHBoxLayout;
    auto* visible = new QLabel("Open from");
    visible->setToolTip("Drag the two blue grips or enter the start and end of the opening clockwise from true north. "
        "For a north-facing balcony, try 315° to 45°. All resets only these two limits. Blocked sectors still apply.");
    addHelpLink(visible, visible);
    limits->addWidget(visible);
    auto azLimit = [&](const char* name, int min, int max, int value) {
        auto* box = new QSpinBox;
        box->setObjectName(name);
        box->setRange(min, max);
        box->setSuffix("°");
        box->setValue(value);
        box->setToolTip(visible->toolTip());
        limits->addWidget(box);
        connect(box, &QSpinBox::valueChanged, this, &HorizonDialog::readDraft);
        return box;
    };
    fromAz_ = azLimit("visibleFrom", 0, 359, saved->fromAz);
    fromAz_->setAccessibleName("Visible azimuth from");
    limits->addWidget(new QLabel("to"));
    toAz_ = azLimit("visibleTo", 1, 360, saved->toAz);
    toAz_->setAccessibleName("Visible azimuth to");
    auto* all = new QPushButton("All");
    all->setObjectName("allAzimuths");
    all->setAutoDefault(false);
    all->setToolTip("Reset the visible range to 0° through 360°. Keep both edges and any blocked sectors.");
    connect(all, &QPushButton::clicked, this, [this] {
        fromAz_->setValue(0);
        toAz_->setValue(360);
    });
    limits->addWidget(all);
    editor->addLayout(limits);
    chart_->changeLimit = [this](bool from, int value) { (from ? fromAz_ : toAz_)->setValue(value); };
    boundary_ = new QComboBox;
    boundary_->setObjectName("horizonBoundary");
    boundary_->addItems({"Lower edge (railing, wall)", "Upper edge (roof)", "Blocked sectors (tree, building)"});
    boundary_->setToolTip("Use the lower edge for a railing and the upper edge for a roof. "
        "The chart joins points across north. A blocked sector hides every altitude, even within the visible azimuth range.");
    auto* edgeRow = new QHBoxLayout;
    edgeRow->addWidget(boundary_, 1);
    edgeRow->addWidget(makeHelpIcon(boundary_));
    editor->addLayout(edgeRow);
    hint_ = paragraph();
    editor->addWidget(hint_);
    auto* stack = new QStackedWidget;
    editor->addWidget(stack, 1);
    auto page = [&](QString name, QString text, QString example) {
        auto* rows = new QPlainTextEdit(text);
        rows->setObjectName(name);
        rows->setPlaceholderText(example);
        rows->setTabChangesFocus(true);
        stack->addWidget(rows);
        connect(rows, &QPlainTextEdit::textChanged, this, &HorizonDialog::readDraft);
        return rows;
    };
    lower_ = page("lowerEdge", Horizon::pairs(saved->lower), "0 25\n90 30");
    upper_ = page("upperEdge", Horizon::pairs(saved->upper), "0 60");
    blocked_ = page("sectors", saved->sectorPairs(), "225 315\n350 10");
    auto* importButton = new QPushButton;
    importButton->setObjectName("importEdge");
    importButton->setAutoDefault(false);
    importButton->setToolTip("Replace only the selected edge with a text file. Use at least two lines of azimuth and altitude "
        "in degrees separated by spaces or tabs, as in a N.I.N.A. horizon. A roof file gives the highest visible altitude.");
    auto* importRow = new QHBoxLayout;
    importRow->addWidget(importButton, 1);
    auto* importHelp = makeHelpIcon(importButton);
    importRow->addWidget(importHelp);
    editor->addLayout(importRow);
    connect(importButton, &QPushButton::clicked, this, &HorizonDialog::importEdge);
    auto select = [=, this](int index) {
        stack->setCurrentIndex(index);
        hint_->setText(index == 2 ? "Enter start and end azimuth, clockwise. Use one pair per line, e.g. 350 10 across north."
            : "Click the chart or enter azimuth and altitude, one pair per line. One point sets a flat edge.");
        importButton->setText(index == 0 ? "Import lower edge…" : "Import upper edge…");
        importButton->setVisible(index != 2);
        importHelp->setVisible(index != 2);
        chart_->editing = tabs_->currentIndex() == 1;
        chart_->sectorMode = chart_->editing && index == 2;
        chart_->setCursor(chart_->sectorMode ? Qt::ArrowCursor : Qt::CrossCursor);
        chart_->update();
    };
    connect(boundary_, &QComboBox::currentIndexChanged, this, select);
    connect(tabs_, &QTabWidget::currentChanged, this, [=, this] { select(boundary_->currentIndex()); });
    select(0);
    auto* footer = new QHBoxLayout;
    margin_ = angle("skyMargin", 30, saved->margin);
    connect(margin_, &QDoubleSpinBox::valueChanged, this, &HorizonDialog::readDraft);
    margin_->setToolTip("Leave this many degrees on both sides of walls and above or below the edges (amber on the chart). "
        "Allow for pointing uncertainty and the size of your frame. This cannot guarantee physical clearance.");
    auto* marginLabel = new QLabel("Safety margin");
    marginLabel->setBuddy(margin_);
    footer->addWidget(marginLabel);
    footer->addWidget(margin_);
    buttons_ = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close);
    auto* save = buttons_->button(QDialogButtonBox::Save);
    save->setToolTip("Save the obstructions and margin for this site. Keep this window open.");
    buttons_->button(QDialogButtonBox::Close)->setToolTip("Close and discard any edits since the last save.");
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons_, &QDialogButtonBox::accepted, this, [this, save] {
        if (!chart_->draft) return;
        if (saveHorizon(site_, *chart_->draft))
        {
            save->setText("Obstructions saved");
            save->setEnabled(false);
        }
        else QMessageBox::warning(this, "Obstructions", "Could not save this site's obstructions.");
    });
    message_ = paragraph();
    message_->setObjectName("horizonMessage");
    footer->addWidget(message_, 1);
    footer->addWidget(buttons_);
    layout->addLayout(footer);
    installControlHelp(this);
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    connect(debounce_,&QTimer::timeout,this,&HorizonDialog::pollPlan);
    readDraft();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &HorizonDialog::preview);
    timer->start(1000);
}

void HorizonDialog::setEquipment(QString mount, bool connected, bool mountReady, bool live, QString connectDriver)
{
    const bool changed = mountReady_ != mountReady;
    mountReady_ = mountReady;
    cameraReady_ = live;
    mountStatus_->setText(statusLight(mountReady,mount));
    mountStatus_->setToolTip("Use the ASCOM driver selected in Guiding, unparked and tracking. "
        "Leave guiding off during alignment.");
    connectMount_->setVisible(!connectDriver.isEmpty());
    connectMount_->setToolTip("Connect through Guiding to "+connectDriver+". This does not start guiding.");
    previewStatus_->setText(statusLight(live,live ? "Live Preview" : "Start idle live camera Preview for measurements"));
    if (changed && guider_) schedulePlan();
    if (start_) preview();
}

void HorizonDialog::updateSolver(std::optional<bool> lastTest)
{
    const auto settings = savedPlateSolveSettings();
    bool configured = false;
    auto describe = [&](bool watney) -> QString {
        const auto files = inspectSolver(watney ? settings.watney : settings.astap,watney);
        const QString name = watney ? "Watney" : "ASTAP";
        if (!files.executable) return name+" missing";
        configured |= files.database;
        return name+(files.database ? " configured" : " · check database");
    };
    auto text = describe(settings.useWatney);
    if (settings.fallback) text += " → "+describe(!settings.useWatney);
    if (lastTest) text += *lastTest ? " · Solve passed" : " · Solve failed or cancelled";
    else text += " · Untested";
    solverReady_ = lastTest.value_or(configured);
    solverStatus_->setText(statusLight(solverReady_,text));
    solverStatus_->setToolTip("Configuration checks the program and nearby catalogue files. A passed solve applies "
        "only to these settings and this Preview. A test can use a position hint or a different exposure.");
    if (start_) preview();
}

PolarPlan HorizonDialog::plan() const
{
    return {*site_.latitudeDeg, *site_.longitudeDeg, {azimuth_->value(), altitude_->value()},
        step_->value() * (turn_->currentIndex() == 0 ? 1 : -1),
        std::chrono::minutes(interval_->value()), std::chrono::minutes(adjust_->value()), *chart_->draft,
        {double(pressure_->value()),double(temperature_->value())}, extra_->isChecked()};
}

void HorizonDialog::editViews()
{
    automatic_ = false;
    schedulePlan();
    preview();
}

void HorizonDialog::schedulePlan()
{
    if (!debounce_ || running_) return;
    // The background task owns only a copy of the draft. Dropping its
    // future invalidates a stale result without waiting for the worker.
    debounce_->stop();
    reading_ = {};
    search_ = {};
    home_.reset();
    mountReading_.reset();
    choices_ = {};
    index_ = 0;
    planIssue_.clear();
    siteIssue_.clear();
    homeIssue_.clear();
    skipped_.clear();
    homeTracked_ = false;
    checking_ = chart_->draft && fromAz_->value() != toAz_->value();
    recommendation_->setText(checking_ ? "Checking the observing window…" : "Correct the map first.");
    if (checking_) debounce_->start(220);
    preview();
}

void HorizonDialog::pollPlan()
{
    using namespace std::chrono;
    if (!checking_ || running_) return;
    const auto fail = [this](const QString& issue) {
        checking_ = false;
        planIssue_ = issue;
        recommendation_->setText(issue);
        preview();
    };
    try
    {
        if (reading_.valid())
        {
            if (reading_.wait_for(0s) != std::future_status::ready) return debounce_->start(50);
            const auto p = reading_.get();
            if (!p.setupConnection || p.setupConnection != guider_->status().guide.liveConnection || p.slewing)
                return fail("Mount connection changed or the mount is moving. Recheck the plan.");
            mountReading_ = p;
            siteIssue_ = siteProblem(p,*site_.latitudeDeg,*site_.longitudeDeg);
            homeIssue_ = homeProblem(p,home_ ? &*home_ : nullptr,&homeTracked_);
            if (!siteIssue_.isEmpty()) return fail(siteIssue_);
            if (auto issue = pointingProblem(p,*site_.latitudeDeg,*site_.longitudeDeg,system_clock::now()); !issue.isEmpty())
                return fail(issue);
            if (!homeIssue_.isEmpty()) return fail(homeIssue_);
            if (home_)
            {
                if (home_->setupConnection != p.setupConnection || home_->pier != p.pier)
                    return fail("Mount or pointing state changed. Recheck the plan.");
                checking_ = false;
                planIssue_.clear();
                recommendation_->setText(recommendation_->text()+" Driver check passed.");
                preview();
                return;
            }
            home_ = p;
        }
        if (search_.valid())
        {
            if (search_.wait_for(0s) != std::future_status::ready) return debounce_->start(50);
            choices_ = search_.get();
            if (choices_.views.empty()) return fail(choices_.problem);
            return checkChoice();
        }
        if (guider_ && mountReady_ && !delay_->value() && !home_)
        {
            reading_ = guider_->requestPointing();
            return debounce_->start(50);
        }
        if (!automatic_) return checkChoice();
        const auto start = system_clock::now()+minutes(delay_->value());
        std::packaged_task<PolarChoices()> task([draft=plan(),start,hour=home_ ? home_->hourAngleDeg : std::nullopt] {
            return recommendedPolarViews(draft,start,hour);
        });
        search_ = task.get_future();
        QThreadPool::globalInstance()->start([job=std::move(task)]() mutable { job(); });
        debounce_->start(50);
    }
    catch (const PredictedFlip& e)
    {
        if (automatic_ && index_+1 < choices_.views.size())
        {
            skipped_ = QString(" Skipped plan %1: %2").arg(index_+1).arg(QString::fromUtf8(e.what()).trimmed());
            ++index_;
            return checkChoice();
        }
        fail(QString::fromUtf8(e.what()));
    }
    catch (const std::exception& e) { fail(QString::fromUtf8(e.what())); }
}

void HorizonDialog::checkChoice()
{
    checking_ = false;
    planIssue_.clear();
    QString summary = "Manual views.";
    if (automatic_)
    {
        const auto choice = choices_.views.at(index_);
        const QSignalBlocker az(azimuth_), alt(altitude_), step(step_), turn(turn_);
        azimuth_->setValue(choice.first.azimuth);
        altitude_->setValue(choice.first.altitude);
        step_->setValue(std::abs(choice.step));
        turn_->setCurrentIndex(choice.step > 0 ? 0 : 1);
        const auto draft = plan();
        const auto trial = visibilityTrial(draft.latitude,draft.longitude,std::chrono::system_clock::now(),
            draft.first,draft.step,draft.interval,draft.adjustment,draft.extraChecks);
        double lowest = 90, highest = 0;
        for (size_t i = 0; i < draft.views() && i < trial.fields.size(); ++i)
        {
            lowest = std::min(lowest,trial.fields[i].altitude);
            highest = std::max(highest,trial.fields[i].altitude);
        }
        summary = QString("Plan %1 of %2 · %3 views · %4° %5 per turn · altitude %6° to %7° · "
                          "nearest planned field is %8° from the meridian.")
            .arg(index_+1).arg(choices_.views.size()).arg(draft.views()).arg(std::abs(choice.step))
            .arg(choice.step > 0 ? "west" : "east").arg(lowest,0,'f',0).arg(highest,0,'f',0)
            .arg(choice.meridianDistance,0,'f',1);
        if (!skipped_.isEmpty()) summary += skipped_;
    }
    recommendation_->setText(summary);
    if (home_)
    {
        const auto draft = plan();
        const auto departure = checkedPolarDeparture(draft,*home_,home_->utc);
        if (!departure.problem.isEmpty())
        {
            planIssue_ = departure.problem;
            recommendation_->setText(planIssue_);
        }
        else
        {
            checking_ = true;
            reading_ = guider_->requestPointing(polarPrediction(draft,*home_,departure));
            debounce_->start(50);
        }
    }
    else recommendation_->setText(summary+" Provisional until checked with the mount.");
    preview();
}

void HorizonDialog::updateChecklist()
{
    if (!guider_ || delay_->value() || !mountReady_)
    {
        const auto note = delay_->value() ? QString("Preview only. Set Start in to Now to check the mount.")
            : !guider_ ? QString("Mount readings are not available.") : QString("Waiting for a ready mount.");
        siteStatus_->setText(statusIdle(note));
        homeStatus_->setText(statusIdle(note));
    }
    else if (!mountReading_)
    {
        siteStatus_->setText(statusIdle("Checking the mount…"));
        homeStatus_->setText(statusIdle("Checking the mount…"));
    }
    else
    {
        siteStatus_->setText(siteIssue_.isEmpty() ? statusLight(true,"Matches the saved site.")
            : statusLight(false,siteIssue_));
        if (!homeIssue_.isEmpty()) homeStatus_->setText(statusLight(false,homeIssue_));
        else
        {
            QString text = QString("Confirmed at pole home · hour angle %1°")
                .arg(mountReading_->hourAngleDeg.value_or(0),0,'f',1);
            if (homeTracked_ && home_)
                text += QString(" · followed sidereal tracking since the home check at %1 UTC").arg(clockText(home_->utc));
            homeStatus_->setText(statusLight(true,text));
        }
    }
    if (siteActions_)
    {
        siteActions_->setVisible(!siteIssue_.isEmpty());
        if (useMountSite_)
            useMountSite_->setEnabled(mountReading_ && std::abs(mountReading_->latitude) <= 90 &&
                std::abs(mountReading_->longitude) <= 180);
    }
}

void HorizonDialog::askVisibilityOnly()
{
    QMessageBox ask(QMessageBox::Question,"Obstructions and travel",
        "This obstruction map hides pole home or the route from the mount.\n\n"
        "Does this map describe only what the camera can see?\n\n"
        "If yes, the telescope may leave pole home and move between views through hidden sky. "
        "Every planned view and every settled exposure field must still be in open sky. "
        "The Sun, altitude, meridian, mount limit, stop and approval checks stay in force.\n\n"
        "Leave it off if any entry restricts where the telescope may travel.",
        QMessageBox::NoButton,this);
    ask.setTextFormat(Qt::PlainText);
    auto* allow = ask.addButton("Yes, allow travel through hidden sky",QMessageBox::AcceptRole);
    ask.addButton("No, keep travel restrictions",QMessageBox::RejectRole);
    ask.exec();
    tabs_->setCurrentIndex(1);
    if (ask.clickedButton() == allow) visibilityOnly_->setChecked(true);
    visibilityOnly_->setFocus();
}

void HorizonDialog::readDraft()
{
    QString error;
    chart_->draft = parseHorizon(lower_->toPlainText(), upper_->toPlainText(), blocked_->toPlainText(),
        margin_->value(), error);
    if (chart_->draft)
    {
        chart_->draft->fromAz = fromAz_->value();
        chart_->draft->toAz = toAz_->value();
        chart_->draft->visibilityOnly = visibilityOnly_->isChecked();
    }
    auto* save = buttons_->button(QDialogButtonBox::Save);
    save->setText("Save obstructions");
    save->setEnabled(chart_->draft && fromAz_->value() != toAz_->value());
    if (!chart_->draft)
    {
        message_->setText(error);
        summary_->clear();
        bodies_->clear();
        chart_->update();
    }
    schedulePlan();
    preview();
}

QString HorizonDialog::planKey() const
{
    return QString("%1 %2 %3 %4 %5 %6").arg(azimuth_->value()).arg(altitude_->value()).arg(step_->value())
        .arg(turn_->currentIndex()).arg(extra_->isChecked()).arg(delay_->value());
}

void HorizonDialog::widestTurn()
{
    if (!chart_->draft) return;
    editViews();
    const auto start = std::chrono::system_clock::now()+std::chrono::minutes(delay_->value());
    auto trial = plan();
    const double divisor = trial.extraChecks ? 2 : 1;
    const auto name = [](double step) {
        return QString("%1° %2").arg(std::abs(step)).arg(step > 0 ? "west" : "east");
    };
    const auto found = suggestedPolarStep(trial,start);
    QString note;
    if (!found)
    {
        trial.step = std::copysign(10/divisor,trial.step);
        note = QString("No clear turn between %1° and %2° from this view 1. At %3: %4 Try another view 1 or a later start.")
            .arg(10/divisor).arg(45/divisor).arg(name(trial.step),checkPolarRoute(trial,start));
    }
    else
    {
        turn_->setCurrentIndex(*found > 0 ? 0 : 1);
        step_->setValue(std::abs(*found));
        const int angle = qRound(std::abs(*found)*divisor);
        if (angle >= 45)
            note = name(*found)+" is the widest turn SeleneWatch plans, and passes the chart checks.";
        else
        {
            trial.step = std::copysign((angle+1)/divisor,*found);
            note = QString("%1 is the widest clear turn. At %2: %3").arg(name(*found),name(trial.step),
                checkPolarRoute(trial,start));
        }
    }
    turnNote_->setText(note+" The answer changes with view 1, the start time and the obstructions.");
    turnNote_->show();
    noted_ = planKey();
    preview();
}

void HorizonDialog::preview()
{
    using namespace std::chrono;
    const auto utc = QDateTime::currentDateTimeUtc().addSecs(60 * delay_->value());
    const QString format = "ddd d MMM yyyy  HH:mm:ss";
    time_->setText("Start    " + utc.toLocalTime().toString(format) + " local     /     " + utc.toString(format) + " UTC");
    const bool usable = chart_->draft && fromAz_->value() != toAz_->value();
    suggest_->setEnabled(usable);
    recommend_->setEnabled(usable && !checking_);
    recommend_->setText(!automatic_ || choices_.views.size() <= 1 ? "Recommended views"
        : QString("Find another plan (%1 of %2)").arg(index_+1).arg(choices_.views.size()));
    if (!noted_.isEmpty() && noted_ != planKey())
    {
        noted_.clear();
        turnNote_->hide();
    }
    QString reason = !chart_->draft ? "Correct the obstruction entries first."
        : !usable ? "Separate the two open-sky limits on the Obstructions tab."
        : delay_->value() ? "Set Start in to Now (under Advanced) to begin."
        : !solverReady_ ? "Configure plate solving first."
        : !mountReady_ ? "Connect the mount in Guiding, unparked and tracking."
        : !cameraReady_ ? "Start live camera Preview."
        : checking_ ? "Checking the plan…" : !planIssue_.isEmpty() ? planIssue_
        : !siteIssue_.isEmpty() ? siteIssue_ : !homeIssue_.isEmpty() ? homeIssue_ : QString{};
    if (!chart_->draft)
    {
        start_->setEnabled(false);
        startReason_->setText(reason);
        viewsStatus_->setText(statusIdle(reason));
        updateChecklist();
        return;
    }
    const auto at = system_clock::time_point{milliseconds(utc.toMSecsSinceEpoch())};
    const double lat = *site_.latitudeDeg, lon = *site_.longitudeDeg;
    const double step = step_->value() * (turn_->currentIndex() == 0 ? 1 : -1);
    chart_->trial = visibilityTrial(lat, lon, at, {azimuth_->value(), altitude_->value()},
        step, minutes(interval_->value()), minutes(adjust_->value()), extra_->isChecked());
    chart_->home = SkyDirection{lat >= 0 ? 0. : 180., std::abs(lat)};
    chart_->setProperty("homeAzimuth",chart_->home->azimuth);
    chart_->setProperty("homeAltitude",chart_->home->altitude);
    const auto& trial = chart_->trial;
    if (trial.spacing < 5)
        accuracy_->setText(colouredText("#d9534f",QString("Too close: views are only %1 apart. Try a wider turn or "
            "a view 1 farther from the pole.").arg(degrees(trial.spacing))));
    else
    {
        const int shift = qRound(polarSensitivity(plan()));
        const auto [colour, grade] = shift <= 10 ? std::pair{"#3aa76d","Good"}
            : shift <= 30 ? std::pair{"#d89a2b","Fair"} : std::pair{"#d9534f","Poor"};
        accuracy_->setText(colouredText(colour,QString("%1: a 1′ error in one image shifts the result by about %2′.")
            .arg(grade).arg(shift)) + (shift > 10 ? " A wider turn helps." : ""));
    }
    const auto& horizon = *chart_->draft;
    QString html = "<table cellspacing='3' width='100%'><tr><th align='left'>View</th><th align='left'>When</th>"
        "<th align='left'>Az</th><th align='left'>Alt</th><th align='left'>In open sky</th></tr>";
    bool obstructed = false;
    const auto views = trial.fields.size()-1;
    for (size_t i = 0; i < trial.fields.size(); ++i)
    {
        const auto label = i == views ? QString("While you adjust the knobs")
            : i == 0 ? QString("View 1 (start)") : QString("View %1").arg(i+1);
        const auto when = i == 0 ? QString("Start") : i == views ? QString("until +%1 min").arg(trial.times[i].count())
            : QString("+%1 min").arg(trial.times[i].count());
        const auto problem = blockedReason(horizon,trial.fields[i]);
        obstructed |= !problem.isEmpty();
        html += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>")
            .arg(label,when,degrees(trial.fields[i].azimuth),degrees(trial.fields[i].altitude),
                problem.isEmpty() ? colouredText("#3aa76d","✓") : colouredText("#d9534f","✗ "+problem));
    }
    summary_->setText(html + "</table>");
    const auto moonLimit = horizon.opening(trial.moon.azimuth,horizon.margin).obstruction(trial.moon.altitude);
    const auto moon = trial.moon.altitude < 0 ? QString("below the horizon")
        : moonLimit.isEmpty() ? QString("in open sky") : QString("hidden by an obstruction");
    const auto sun = trial.sun.altitude < 0 ? colouredText("#3aa76d","below the horizon (safe)")
        : colouredText("#d9534f","above the horizon: wait for night");
    bodies_->setText("Moon: "+moon.toHtmlEscaped()+" · Sun: "+sun);
    message_->setText(horizon.fromAz == horizon.toAz ? "Separate the two azimuth limits or choose All."
        : trial.daylight ? "Sun above the horizon during this plan. Choose a later start."
        : obstructed ? "Try Find another plan or adjust the views."
        : horizon.lower.empty() && horizon.upper.empty() && horizon.sectors.empty() && horizon.fromAz == 0 && horizon.toAz == 360
            ? "No obstructions entered. Check the actual view."
        : horizon.visibilityOnly && !blockedReason(horizon,poleHomeField(plan(),0)).isEmpty()
            ? "Home is outside the observing window. The first exposure is at View 1."
            : "Every planned view is in open sky.");
    const auto route = checkPolarRoute(plan(), at);
    if (reason.isEmpty() && !route.isEmpty()) reason = "Route not clear: " + route;
    if (checking_) viewsStatus_->setText(statusIdle("Checking the observing window…"));
    else if (!planIssue_.isEmpty() && planIssue_ != siteIssue_ && planIssue_ != homeIssue_)
        viewsStatus_->setText(statusLight(false, planIssue_));
    else if (!route.isEmpty()) viewsStatus_->setText(statusLight(false, "Route not clear: " + route));
    else viewsStatus_->setText(statusLight(true, QString("All %1 planned views are in open sky.").arg(plan().views())));
    start_->setEnabled(reason.isEmpty());
    startReason_->setText(reason.isEmpty() ? "Ready. The next window shows the start position and asks before each slew."
        : reason);
    const bool mapBlocksHome = !visibilityOnly_->isChecked() &&
        !blockedReason(*chart_->draft, poleHomeField(plan(), 0)).isEmpty();
    visibilityAction_->setVisible(mapBlocksHome || (!visibilityOnly_->isChecked() && planIssue_.contains("Home route blocked")));
    chart_->update();
    updateChecklist();
}

void HorizonDialog::chartClick(SkyDirection point)
{
    if (!tabs_->currentIndex())
    {
        manual_->setExpanded(true);
        azimuth_->setValue(point.azimuth);
        altitude_->setValue(point.altitude);
        return;
    }
    if (!chart_->draft || boundary_->currentIndex() == 2) return;
    const bool lower = boundary_->currentIndex() == 0;
    auto profile = lower ? chart_->draft->lower : chart_->draft->upper;
    profile[std::fmod(std::round(point.azimuth), 360)] = std::round(point.altitude * 10) / 10;
    (lower ? lower_ : upper_)->setPlainText(Horizon::pairs(profile));
}

void HorizonDialog::importEdge()
{
    const bool lower = boundary_->currentIndex() == 0;
    const auto path = QFileDialog::getOpenFileName(this, lower ? "Replace lower edge" : "Replace upper edge",
        {}, "Horizon (*.txt *.hrz);;All files (*)");
    if (path.isEmpty()) return;
    QFile file(path);
    QString error;
    std::optional<Horizon::Profile> imported;
    if (!file.open(QIODevice::ReadOnly)) error = file.errorString();
    else
    {
        const auto bytes = file.read(256 * 1024 + 1);
        if (file.error() != QFile::NoError) error = file.errorString();
        else if (bytes.size() > 256 * 1024) error = "Choose a horizon file up to 256 KiB.";
        else imported = importHorizonEdge(QString::fromUtf8(bytes), error);
    }
    if (!imported) QMessageBox::warning(this, "Import edge", error);
    else (lower ? lower_ : upper_)->setPlainText(Horizon::pairs(*imported));
}
