#include "ui/horizon_dialog.h"
#include "ui/polar_rehearsal_dialog.h"
#include "ui/plate_solve_settings_dialog.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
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

} // namespace

// Rectangular true-azimuth chart. Mouse positions select a field or a
// profile vertex. No paths between the markers are inferred.
class HorizonChart final : public QWidget
{
public:
    std::optional<Horizon> draft;
    VisibilityTrial trial{};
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
        for (int i = int(trial.fields.size())-2; i >= 0; --i)
        {
            const auto field = trial.fields[i];
            const bool clear = draft->opening(field.azimuth, draft->margin).obstruction(field.altitude).isEmpty();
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

HorizonDialog::HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent)
    : QDialog(parent), site_(site)
{
    setWindowTitle("Polar alignment · Horizon and sky visibility");
    auto* layout = new QVBoxLayout(this);
    auto* checklist = new QGridLayout;
    checklist->setVerticalSpacing(3);
    auto status = [&](int row, QString caption, QString name) {
        auto* heading = new QLabel(caption);
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        checklist->addWidget(heading,row,0);
        auto* line = paragraph();
        line->setObjectName(name);
        checklist->addWidget(line,row,1);
        return line;
    };
    solverStatus_ = status(0,"Plate solving","polarSolverStatus");
    mountStatus_ = status(1,"Mount","polarMountStatus");
    previewStatus_ = status(2,"Camera","polarPreviewStatus");
    auto* configure = new QPushButton("Configure…");
    configure->setObjectName("configurePolarSolver");
    configure->setAutoDefault(false);
    configure->setToolTip("Configure plate solving or test a field with the current Preview.");
    connect(configure,&QPushButton::clicked,this,&HorizonDialog::configureSolverRequested);
    checklist->addWidget(configure,0,2);
    connectMount_ = new QPushButton("Connect");
    connectMount_->setObjectName("connectPolarMount");
    connectMount_->setAutoDefault(false);
    connect(connectMount_,&QPushButton::clicked,this,&HorizonDialog::connectMountRequested);
    checklist->addWidget(connectMount_,1,2);
    checklist->setColumnStretch(1,1);
    updateSolver({});
    setEquipment("Not connected · Choose ASCOM in Guiding",false,false);
    QString error;
    const auto saved = loadHorizon(site, error);
    if (!saved)
    {
        setMinimumWidth(530);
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
    resize(970, 655);
    const auto name = QString::fromStdString(site.site).trimmed();
    auto* location = paragraph(QString("%1   ·   %2   %3   ·   %4 m")
        .arg(name.isEmpty() ? "Unnamed site" : name, coordinate(*site.latitudeDeg, "N", "S"),
            coordinate(*site.longitudeDeg, "E", "W")).arg(site.heightM.value_or(0)));
    auto* header = new QHBoxLayout;
    header->addWidget(location, 1);
    auto* clock = new QPushButton(clockRecord.isEmpty() ? "PC clock unchecked" : "Last PC clock check…");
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
    left->addLayout(checklist);
    chart_ = new HorizonChart;
    chart_->setObjectName("skyChart");
    chart_->setMinimumSize(470, 215);
    chart_->setMouseTracking(true);
    chart_->setCursor(Qt::CrossCursor);
    chart_->clicked = [this](SkyDirection p) { chartClick(p); };
    left->addWidget(chart_, 1);
    left->addWidget(paragraph("Grey hides the sky. Amber marks the margin. Red fields fall outside the opening."));
    summary_ = new QLabel;
    summary_->setObjectName("fieldSummary");
    left->addWidget(summary_);
    tabs_ = new QTabWidget;
    tabs_->setObjectName("horizonTabs");
    tabs_->setMinimumWidth(322);
    columns->addWidget(tabs_);

    auto* trial = new QWidget;
    auto* form = new QFormLayout(trial);
    tabs_->addTab(trial, "Plan polar alignment");
    auto* intro = paragraph("Click to place view 1. Numbers mark planned star fields. Make equal turns about the "
        "right ascension (RA) axis between solves.");
    intro->setToolTip("Keep declination and camera attachment unchanged. Live automatic alignment moves your ASCOM mount after approval.");
    addHelpLink(intro, intro);
    form->addRow(intro);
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
        connect(box, &QDoubleSpinBox::valueChanged, this, &HorizonDialog::preview);
    turn_ = new QComboBox;
    turn_->addItems({"West", "East"});
    azimuth_->setToolTip("Choose a clear, star-rich first view away from glare. The camera need not face the pole. "
        "Measure clockwise from true north through east (90°). Test a focused star field in Configure plate solving first.");
    altitude_->setToolTip("Aim for 15° or higher in every view. Refraction matters more near the horizon. "
        "Leave room for the entire frame below any roof. The planner checks centres only.");
    turn_->setToolTip("Try both directions. Keep the two turns in the same direction with declination fixed. "
        "Choose a sequence on one side of the meridian and check mount limits, cables and the whole route yourself.");
    step_->setToolTip("Use 10° to 45° with three views or 5° to 22.5° with five. Wide arcs help. "
        "Near the pole even a large turn moves the field centre very little.");
    connect(turn_, &QComboBox::currentIndexChanged, this, &HorizonDialog::preview);
    useMount_ = new QPushButton("Use mount position");
    useMount_->setObjectName("useMountPosition");
    useMount_->setAutoDefault(false);
    useMount_->setToolTip("Point at focused stars first. Read the connected ASCOM mount's current azimuth and altitude "
        "for view 1. This resets Start in to Now. Nothing moves.");
    connect(useMount_, &QPushButton::clicked, this, &HorizonDialog::mountPositionRequested);
    useMount_->setEnabled(false);
    auto* azimuthRow = new QHBoxLayout;
    azimuthRow->addWidget(azimuth_);
    azimuthRow->addWidget(useMount_);
    form->addRow("Azimuth", azimuthRow);
    form->addRow("Altitude", altitude_);
    form->addRow("RA direction", turn_);
    auto* turnRow = new QHBoxLayout;
    turnRow->addWidget(step_);
    suggest_ = new QPushButton("Suggest turn");
    suggest_->setObjectName("suggestPolarStep");
    suggest_->setAutoDefault(false);
    suggest_->setToolTip("Try the widest whole-degree half arc from view 1 in either direction, "
        "preferring the selected direction in a tie. Check actual limits and clearance yourself.");
    turnRow->addWidget(suggest_);
    form->addRow("Turn per step", turnRow);
    extra_ = new QCheckBox("Five views · check the arc");
    extra_->setObjectName("polarExtraChecks");
    extra_->setToolTip("Halve each turn and make four turns. Views 1, 3 and 5 give the axis. "
        "Views 2 and 4 check the fit. Allow time for two extra solves.");
    form->addRow(extra_);
    connect(extra_,&QCheckBox::toggled,this,[this](bool on) {
        step_->setValue(step_->value()*(on ? 0.5 : 2));
        preview();
    });
    connect(suggest_,&QPushButton::clicked,this,[this] {
        if (!chart_->draft) return;
        const auto start = std::chrono::system_clock::now()+std::chrono::minutes(delay_->value());
        const auto step = suggestedPolarStep(plan(),start);
        if (!step)
        {
            QMessageBox::information(this,"Suggest turn",
                "No clear turn found. Check start time, view 1, horizon and duration.");
            return;
        }
        turn_->setCurrentIndex(*step > 0 ? 0 : 1);
        step_->setValue(std::abs(*step));
        preview();
    });
    auto minutes = [this](int value, int max) {
        auto* box = new QSpinBox;
        box->setRange(0, max);
        box->setSuffix(" min");
        box->setValue(value);
        connect(box, &QSpinBox::valueChanged, this, &HorizonDialog::preview);
        return box;
    };
    delay_ = minutes(0, 1440);
    delay_->setObjectName("startDelay");
    delay_->setSpecialValueText("Now");
    delay_->setToolTip("Preview a start up to 24 hours from now. The chart follows the PC clock. This does not schedule a session.");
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
    form->addRow("Start in", delay_);
    form->addRow("", slider);
    form->addRow("Between solves", interval_);
    form->addRow("Adjust for", adjust_);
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
    form->addRow("Local air", air);
    spacing_ = paragraph();
    form->addRow(spacing_);
    form->addRow(paragraph("Choose Now for live alignment or EQMOD Simulator."));
    live_ = new QPushButton("Automatic alignment · Live ASCOM…");
    live_->setObjectName("livePolar");
    live_->setAutoDefault(false);
    live_->setToolTip("Use the equatorial mount in Guiding and fresh camera Preview solves. "
        "Check the plan and approve each physical slew. Opening this window does not move the telescope.");
    form->addRow(live_);
    connect(live_,&QPushButton::clicked,this,[this] {
        if (chart_->draft && !delay_->value()) emit liveSequenceRequested(plan());
    });
    automatic_ = new QPushButton("EQMOD simulator…");
    automatic_->setObjectName("automaticPolar");
    automatic_->setAutoDefault(false);
    automatic_->setToolTip("Test automatic moves from home with the installed EQMOD simulator and simulated star fields. "
        "Leave Guiding disconnected. No camera or physical telescope is used.");
    connect(automatic_, &QPushButton::clicked, this, [this] {
        if (chart_->draft && !delay_->value()) emit simulatorRequested(plan());
    });
    manual_ = new QPushButton("Manual polar alignment…");
    manual_->setObjectName("manualPolar");
    manual_->setAutoDefault(false);
    manual_->setToolTip("Use these views and the current horizon edits for live plate solves. You control the mount.");
    simulate_ = new QPushButton("Rehearse moves…");
    simulate_->setObjectName("simulatePolar");
    simulate_->setAutoDefault(false);
    simulate_->setToolTip("Check the predicted RA arcs and try automatic turns with a simulated mount and solves. "
        "Uses the planned start time. No equipment is needed.");
    auto* actions = new QHBoxLayout;
    form->addRow(manual_);
    actions->addWidget(automatic_);
    actions->addWidget(simulate_);
    form->addRow(actions);
    connect(manual_, &QPushButton::clicked, this, [this] {
        if (chart_->draft && !delay_->value()) emit polarRequested(plan());
    });
    connect(simulate_, &QPushButton::clicked, this, [this] {
        if (!chart_->draft) return;
        PolarRehearsalDialog rehearsal(plan(), std::chrono::system_clock::now() +
            std::chrono::minutes(delay_->value()), this);
        rehearsal.exec();
    });

    auto* edit = new QWidget;
    auto* editor = new QVBoxLayout(edit);
    tabs_->addTab(edit, "Edit horizon");
    auto* limits = new QHBoxLayout;
    auto* visible = new QLabel("Visible azimuth");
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
    all->setToolTip("Reset the visible range to 0° through 360°. Keep both edges and any blocked sectors.");
    connect(all, &QPushButton::clicked, this, [this] {
        fromAz_->setValue(0);
        toAz_->setValue(360);
    });
    limits->addWidget(all);
    editor->addLayout(limits);
    editor->addWidget(paragraph("Drag the blue handles to frame your view. The opening runs clockwise from the first value to the second."));
    chart_->changeLimit = [this](bool from, int value) { (from ? fromAz_ : toAz_)->setValue(value); };
    boundary_ = new QComboBox;
    boundary_->setObjectName("horizonBoundary");
    boundary_->addItems({"Lower edge", "Upper edge", "Blocked sectors"});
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
    margin_->setToolTip("Leave this many degrees on both sides of walls and above or below the edges. "
        "Allow for pointing uncertainty and the size of your frame. This cannot guarantee physical clearance.");
    auto* marginLabel = new QLabel("Margin");
    marginLabel->setBuddy(margin_);
    footer->addWidget(marginLabel);
    footer->addWidget(margin_);
    buttons_ = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close);
    auto* save = buttons_->button(QDialogButtonBox::Save);
    save->setToolTip("Save the edges, visible azimuth, blocked sectors and margin for this site. Keep this window open.");
    buttons_->button(QDialogButtonBox::Close)->setToolTip("Close and discard any edits since the last save.");
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons_, &QDialogButtonBox::accepted, this, [this, save] {
        if (!chart_->draft) return;
        if (saveHorizon(site_, *chart_->draft))
        {
            save->setText("Horizon saved");
            save->setEnabled(false);
        }
        else QMessageBox::warning(this, "Horizon", "Could not save this site's horizon.");
    });
    message_ = paragraph();
    message_->setObjectName("horizonMessage");
    footer->addWidget(message_, 1);
    footer->addWidget(buttons_);
    layout->addWidget(paragraph("Live ASCOM moves the telescope after approval. Check site, time and clearance. Never point near the Sun."));
    layout->addLayout(footer);
    installControlHelp(this);
    readDraft();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &HorizonDialog::preview);
    timer->start(1000);
}

void HorizonDialog::setEquipment(QString mount, bool connected, bool live, QString connectDriver)
{
    mountStatus_->setText((connected ? "✓  " : "○  ")+mount);
    mountStatus_->setToolTip("Use the ASCOM driver selected in Guiding. A connection is optional for manual solves. "
        "Leave guiding off during alignment.");
    connectMount_->setVisible(!connectDriver.isEmpty());
    connectMount_->setToolTip("Connect through Guiding to "+connectDriver+". This does not start guiding.");
    previewStatus_->setText(live ? "✓  Live Preview" : "○  Start idle live camera Preview for measurements");
    if (useMount_) useMount_->setEnabled(connected);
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
    solverStatus_->setText((lastTest.value_or(configured) ? "✓  " : "○  ")+text);
    solverStatus_->setToolTip("Configuration checks the program and nearby catalogue files. A passed solve applies "
        "only to these settings and this Preview. A test can use a position hint or a different exposure.");
}

PolarPlan HorizonDialog::plan() const
{
    return {*site_.latitudeDeg, *site_.longitudeDeg, {azimuth_->value(), altitude_->value()},
        step_->value() * (turn_->currentIndex() == 0 ? 1 : -1),
        std::chrono::minutes(interval_->value()), std::chrono::minutes(adjust_->value()), *chart_->draft,
        {double(pressure_->value()),double(temperature_->value())}, extra_->isChecked()};
}

void HorizonDialog::useMountPosition(SkyDirection field)
{
    delay_->setValue(0);
    tabs_->setCurrentIndex(0);
    azimuth_->setValue(field.azimuth);
    altitude_->setValue(field.altitude);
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
    }
    auto* save = buttons_->button(QDialogButtonBox::Save);
    save->setText("Save horizon");
    save->setEnabled(chart_->draft && fromAz_->value() != toAz_->value());
    if (!chart_->draft)
    {
        message_->setText(error);
        summary_->clear();
        chart_->update();
    }
    preview();
}

void HorizonDialog::preview()
{
    using namespace std::chrono;
    const auto utc = QDateTime::currentDateTimeUtc().addSecs(60 * delay_->value());
    const QString format = "ddd d MMM yyyy  HH:mm:ss";
    time_->setText("Start    " + utc.toLocalTime().toString(format) + " local     /     " + utc.toString(format) + " UTC");
    manual_->setEnabled(chart_->draft && !delay_->value() && fromAz_->value() != toAz_->value());
    automatic_->setEnabled(manual_->isEnabled());
    live_->setEnabled(manual_->isEnabled());
    simulate_->setEnabled(chart_->draft && fromAz_->value() != toAz_->value());
    suggest_->setEnabled(simulate_->isEnabled());
    if (!chart_->draft) return;
    const auto at = system_clock::time_point{milliseconds(utc.toMSecsSinceEpoch())};
    const double lat = *site_.latitudeDeg, lon = *site_.longitudeDeg;
    const double step = step_->value() * (turn_->currentIndex() == 0 ? 1 : -1);
    chart_->trial = visibilityTrial(lat, lon, at, {azimuth_->value(), altitude_->value()},
        step, minutes(interval_->value()), minutes(adjust_->value()), extra_->isChecked());
    const auto& trial = chart_->trial;
    spacing_->setText("Field centres are " + degrees(trial.spacing) + " apart."
        + (trial.spacing < 5 ? " Try a larger turn or a field farther from the pole."
            : QString(" A 1′ slip across the arc at view %1 can shift the result by %2′.")
                .arg(plan().views()/2+1).arg(qRound(polarSensitivity(plan())))));
    const auto& horizon = *chart_->draft;
    QString html = "<table cellspacing='2' width='100%'><tr><th align='left'>View</th><th align='left'>Time</th>"
        "<th align='left'>Azimuth</th><th align='left'>Altitude</th><th align='left'>Sight line</th></tr>";
    bool obstructed = false;
    auto row = [&](QString label, SkyDirection point, minutes elapsed) {
        const auto limit = horizon.opening(point.azimuth, horizon.margin).obstruction(point.altitude);
        html += QString("<tr><td>%1</td><td>+%2 min</td><td>%3</td><td>%4</td><td>%5</td></tr>")
            .arg(label).arg(elapsed.count()).arg(degrees(point.azimuth), degrees(point.altitude),
                limit.isEmpty() ? "In opening" : limit.toHtmlEscaped());
        return !limit.isEmpty();
    };
    for (size_t i = 0; i < trial.fields.size(); ++i)
        obstructed |= row(i+1 == trial.fields.size() ? "After adjustment" : QString("Field %1").arg(i + 1), trial.fields[i], trial.times[i]);
    row("Moon", trial.moon, 0min);
    row("Sun", trial.sun, 0min);
    summary_->setText(html + "</table>");
    message_->setText(horizon.fromAz == horizon.toAz ? "Separate the two azimuth limits or choose All."
        : trial.daylight ? "Sun above the horizon during this trial. Choose a later start."
        : obstructed ? "Try another first field, direction or spacing."
        : horizon.lower.empty() && horizon.upper.empty() && horizon.sectors.empty() && horizon.fromAz == 0 && horizon.toAz == 360
            ? "No obstructions entered. Check the actual view."
            : "All sample positions fit the opening.");
    chart_->update();
}

void HorizonDialog::chartClick(SkyDirection point)
{
    if (!tabs_->currentIndex())
    {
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
