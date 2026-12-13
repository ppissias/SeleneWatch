#include "ui/horizon_dialog.h"

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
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

    QRectF plot() const { return QRectF(rect()).adjusted(40, 16, -25, -33); }

    void mousePressEvent(QMouseEvent* event) override
    {
        const auto area = plot();
        if (event->button() != Qt::LeftButton || !area.contains(event->position()) || !draft) return;
        clicked({360 * (event->position().x() - area.left()) / area.width(),
            90 * (area.bottom() - event->position().y()) / area.height()});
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
        for (int i = 2; i >= 0; --i)
        {
            const auto field = trial.fields[i];
            const bool clear = draft->opening(field.azimuth, draft->margin).obstruction(field.altitude).isEmpty();
            marker(field, QString::number(i + 1), QColor(clear ? "#78e4d6" : "#ff948f"));
        }
    }
};

HorizonDialog::HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent)
    : QDialog(parent), site_(site)
{
    setWindowTitle("Horizon and sky visibility");
    auto* layout = new QVBoxLayout(this);
    QString error;
    const auto saved = loadHorizon(site, error);
    if (!saved)
    {
        layout->addWidget(paragraph(error));
        auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
        connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(close);
        return;
    }
    resize(940, 620);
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
    chart_ = new HorizonChart;
    chart_->setObjectName("skyChart");
    chart_->setMinimumSize(470, 215);
    chart_->setCursor(Qt::CrossCursor);
    chart_->clicked = [this](SkyDirection p) { chartClick(p); };
    left->addWidget(chart_, 1);
    left->addWidget(paragraph("Grey hides the sky. Amber marks the margin. Red fields fall outside the opening."));
    summary_ = new QLabel;
    summary_->setObjectName("fieldSummary");
    left->addWidget(summary_);
    tabs_ = new QTabWidget;
    tabs_->setObjectName("horizonTabs");
    tabs_->setMinimumWidth(295);
    columns->addWidget(tabs_);

    auto* trial = new QWidget;
    auto* form = new QFormLayout(trial);
    tabs_->addTab(trial, "Try fields");
    form->addRow(paragraph("Click the chart to place field 1. Azimuth runs east from true north."));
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
    connect(turn_, &QComboBox::currentIndexChanged, this, &HorizonDialog::preview);
    form->addRow("Azimuth", azimuth_);
    form->addRow("Altitude", altitude_);
    form->addRow("RA direction", turn_);
    form->addRow("Turn per step", step_);
    auto minutes = [this](int value, int max) {
        auto* box = new QSpinBox;
        box->setRange(0, max);
        box->setSuffix(" min");
        box->setValue(value);
        connect(box, &QSpinBox::valueChanged, this, &HorizonDialog::preview);
        return box;
    };
    delay_ = minutes(0, 1440);
    delay_->setSpecialValueText("Now");
    interval_ = minutes(2, 30);
    interval_->setMinimum(1);
    adjust_ = minutes(5, 60);
    form->addRow("Start in", delay_);
    form->addRow("Between solves", interval_);
    form->addRow("Adjust for", adjust_);
    spacing_ = paragraph();
    form->addRow(spacing_);
    form->addRow(paragraph("Allow time for each turn, settling and exposure. Estimates assume sidereal tracking and a correctly aligned polar axis."));

    auto* edit = new QWidget;
    auto* editor = new QVBoxLayout(edit);
    tabs_->addTab(edit, "Edit horizon");
    boundary_ = new QComboBox;
    boundary_->addItems({"Lower edge", "Upper edge", "Blocked sectors"});
    editor->addWidget(boundary_);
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
    auto* importButton = new QPushButton("Import lower edge…");
    editor->addWidget(importButton);
    connect(importButton, &QPushButton::clicked, this, &HorizonDialog::importLower);
    auto select = [=, this](int index) {
        stack->setCurrentIndex(index);
        hint_->setText(index == 2 ? "Enter start and end azimuth, clockwise. Use one pair per line, e.g. 350 10 across north."
            : "Click the chart or enter azimuth and altitude, one pair per line. One point sets a flat edge.");
        importButton->setVisible(index == 0);
        chart_->setCursor(index == 2 && tabs_->currentIndex() == 1 ? Qt::ArrowCursor : Qt::CrossCursor);
    };
    connect(boundary_, &QComboBox::currentIndexChanged, this, select);
    connect(tabs_, &QTabWidget::currentChanged, this, [=, this] { select(boundary_->currentIndex()); });
    select(0);
    auto* footer = new QHBoxLayout;
    margin_ = angle("skyMargin", 30, saved->margin);
    connect(margin_, &QDoubleSpinBox::valueChanged, this, &HorizonDialog::readDraft);
    footer->addWidget(new QLabel("Margin"));
    footer->addWidget(margin_);
    buttons_ = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons_->button(QDialogButtonBox::Save)->setText("Save horizon");
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons_, &QDialogButtonBox::accepted, this, [this] {
        if (!chart_->draft) return;
        if (saveHorizon(site_, *chart_->draft)) accept();
        else QMessageBox::warning(this, "Horizon", "Could not save this site's horizon.");
    });
    message_ = paragraph();
    message_->setObjectName("horizonMessage");
    footer->addWidget(message_, 1);
    footer->addWidget(buttons_);
    layout->addWidget(paragraph("Planning only. Check site and time. No mount data, motion, path or collision checks. Never point near the Sun."));
    layout->addLayout(footer);
    readDraft();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &HorizonDialog::preview);
    timer->start(1000);
}

void HorizonDialog::readDraft()
{
    QString error;
    chart_->draft = parseHorizon(lower_->toPlainText(), upper_->toPlainText(), blocked_->toPlainText(),
        margin_->value(), error);
    buttons_->button(QDialogButtonBox::Save)->setEnabled(chart_->draft.has_value());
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
    if (!chart_->draft) return;
    const auto at = system_clock::time_point{milliseconds(utc.toMSecsSinceEpoch())};
    const double lat = *site_.latitudeDeg, lon = *site_.longitudeDeg;
    const double step = step_->value() * (turn_->currentIndex() == 0 ? 1 : -1);
    chart_->trial = visibilityTrial(lat, lon, at, {azimuth_->value(), altitude_->value()},
        step, minutes(interval_->value()), minutes(adjust_->value()));
    const auto& trial = chart_->trial;
    spacing_->setText("Field centres are " + degrees(trial.spacing) + " apart."
        + (trial.spacing < 5 ? " Try a larger turn or a field farther from the pole." : ""));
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
    for (int i = 0; i < 4; ++i)
        obstructed |= row(i == 3 ? "After adjustment" : QString("Field %1").arg(i + 1), trial.fields[i], trial.times[i]);
    row("Moon", trial.moon, 0min);
    row("Sun", trial.sun, 0min);
    summary_->setText(html + "</table>");
    message_->setText(trial.daylight ? "Sun above the horizon during this trial. Choose a later start."
        : obstructed ? "Try another first field, direction or spacing."
        : horizon.lower.empty() && horizon.upper.empty() && horizon.sectors.empty()
            ? "No obstructions entered. Check the actual view."
            : "All four sample positions fit the opening.");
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

void HorizonDialog::importLower()
{
    const auto path = QFileDialog::getOpenFileName(this, "Replace lower edge with a N.I.N.A. horizon",
        {}, "Horizon (*.txt *.hrz);;All files (*)");
    if (path.isEmpty()) return;
    QFile file(path);
    QString error;
    std::optional<Horizon> imported;
    if (!file.open(QIODevice::ReadOnly)) error = file.errorString();
    else
    {
        const auto bytes = file.read(256 * 1024 + 1);
        if (file.error() != QFile::NoError) error = file.errorString();
        else if (bytes.size() > 256 * 1024) error = "Choose a horizon file up to 256 KiB.";
        else imported = parseHorizon(QString::fromUtf8(bytes), {}, {}, 0, error, true);
    }
    if (!imported) QMessageBox::warning(this, "Import lower edge", error);
    else lower_->setPlainText(Horizon::pairs(imported->lower));
}
