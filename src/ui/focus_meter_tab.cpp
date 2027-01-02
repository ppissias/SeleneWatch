#include "ui/focus_meter_tab.h"
#include "ui/widgets/theme.h"

#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
QString nameOf(FocusMeter::Mark mark)
{
    switch (mark)
    {
    case FocusMeter::Mark::OtherStar: return "other star";
    case FocusMeter::Mark::PictureMoved: return "picture moved";
    case FocusMeter::Mark::CameraChanged: return "camera changed";
    }
    return {};
}

using Words = std::pair<QString, QString>;

Words wordsFor(const FocusMeter::View& v)
{
    const QString saturated = "The Moon's edge is overexposed. Shorten the exposure, or click a star.";
    const QString colour = "The Moon's edge needs a mono camera. Click a star.";
    if (v.badClick) return {"No star here", "Click the middle of a star. Far out of focus it cannot be measured."};
    if (v.target == FocusMeter::Target::Looking)
    {
        if (v.nothing) return {"Nothing to measure", v.colour ? colour : v.saturated ? saturated :
            "Click a star, or move the Moon's edge into the picture."};
        return {"Looking…", v.colour ? colour : "For the Moon's edge, then for a star."};
    }
    if (v.target == FocusMeter::Target::Edge)
    {
        if (v.missing) return {"No reading", v.saturated ? saturated : "The edge is out of the picture, or too far out of focus."};
        return {"Measuring the edge", "Of the Moon or a planet. Keep the same part of it in the picture."};
    }
    if (v.missing) return {"No reading", "The star is gone, or too far out of focus. Looking for it…"};
    if (v.star->overexposed) return {"Measuring a star", "The star is overexposed and looks wider than it is. Shorten the exposure."};
    if (v.star->tiny()) return {"Measuring a star", "Very small: a very sharp star, or a hot pixel."};
    return {"Measuring a star", v.colour ? colour : "Click another star to measure it."};
}
} // namespace

// Width in native pixels versus time at the computer. Expand the first few seconds to
// use the available space, then scroll through the last three minutes.
class FocusPlot final : public QWidget
{
public:
    explicit FocusPlot(QWidget* parent) : QWidget(parent)
    {
        setMinimumSize(300, 160);
        setObjectName("meterGraph");
        setToolTip("Dots are individual readings. The line is their median over 2.5 seconds. The graph shows up to three minutes.");
    }

    void showReadings(const FocusMeter::View& view, FocusMeter::Time now)
    {
        view_ = view;
        now_ = now;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool red = currentUiTheme() == UiTheme::NightRed;
        const QColor dots(red ? "#b64242" : "#829caf"), line(red ? "#ff9696" : "#65e5ff");
        const QColor ink(red ? "#ff7373" : "#dde5ee"), best(red ? "#ff5959" : "#ffd166");
        p.fillRect(rect(), red ? Qt::black : QColor("#101a24"));
        const int row = fontMetrics().height() + 2;
        const QRectF box = QRectF(rect()).adjusted(fontMetrics().horizontalAdvance("000.0") + 12, row + 6, -8, -row - 6);
        if (!view_.best && view_.readings.empty()) return;
        const double base = view_.best ? *view_.best : view_.readings.front().width;
        constexpr double bottom = 0.7, top = 2.0, band = 1.2; // Axis limits and 20% above Best.
        const double low = bottom * base;
        double high = top * base;
        for (const auto& r : view_.readings) high = std::max(high, r.width);
        const auto ago = [&](FocusMeter::Time t) { return std::chrono::duration<double>(now_ - t).count(); };
        constexpr double initial = 10; // Seconds visible at the start.
        const double seconds = view_.readings.empty() ? std::chrono::duration<double>(FocusMeter::history).count()
            : std::max(initial, ago(view_.readings.front().time));
        const auto x = [&](FocusMeter::Time t) { return box.right() - box.width() * ago(t) / seconds; };
        const auto y = [&](double value) { return box.bottom() - box.height() * (value - low) / (high - low); };
        const auto label = [&](double value, QColor colour, double offset = 0) {
            p.setPen(colour);
            p.drawText(QRectF(0, y(value) - row / 2 + offset, box.left() - 6, row), Qt::AlignRight | Qt::AlignVCenter,
                QString::number(value, 'f', 1));
        };
        p.setPen(ink);
        p.drawText(QRectF(0, 2, box.left() - 6, row), Qt::AlignRight, "px");
        const QRectF axis(box.left(), box.bottom() + 4, box.width(), row);
        p.drawText(axis, Qt::AlignLeft, QString("%1 s ago").arg(std::lround(seconds)));
        p.drawText(axis, Qt::AlignRight, "Now");
        label(high, ink);
        if (view_.best)
        {
            QColor shade = best;
            shade.setAlpha(45);
            p.fillRect(QRectF(box.left(), y(base * band), box.width(), y(base) - y(base * band)), shade);
            p.setPen(best);
            p.drawLine(QPointF(box.left(), y(base)), QPointF(box.right(), y(base)));
            label(base, best);
        }
        label(low, ink, view_.best ? std::max(0., row - (y(low) - y(base))) : 0.);
        p.save();
        p.setClipRect(box.adjusted(-2, -2, 2, 2));
        p.setPen(QPen(dots, 3, Qt::SolidLine, Qt::RoundCap));
        for (const auto& r : view_.readings) p.drawPoint(QPointF(x(r.time), y(r.width)));
        p.setPen(QPen(line, 2.5));
        std::optional<QPointF> last;
        for (const auto& r : view_.readings)
        {
            if (!r.median) { last.reset(); continue; }
            const QPointF point(x(r.time), y(*r.median));
            if (last) p.drawLine(*last, point);
            last = point;
        }
        p.restore();
        double right = box.right();
        for (auto it = view_.marks.rbegin(); it != view_.marks.rend(); ++it)
        {
            const double at = x(it->time);
            if (at < box.left()) break;
            p.setPen(QPen(ink, 1, Qt::DashLine));
            p.drawLine(QPointF(at, box.top()), QPointF(at, box.bottom()));
            const QString text = nameOf(it->mark);
            const int w = fontMetrics().horizontalAdvance(text);
            const double left = std::clamp(at - w / 2, box.left(), box.right() - w);
            if (left + w <= right)
            {
                p.drawText(QRectF(left, 2, w, row), Qt::AlignCenter, text);
                right = left - 6;
            }
        }
    }

private:
    FocusMeter::View view_;
    FocusMeter::Time now_{};
};

FocusMeterTab::FocusMeterTab(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    auto label = [this](const char* name, double scale) {
        auto* text = new QLabel(this);
        text->setObjectName(name);
        QFont f = font();
        f.setBold(scale > 1);
        f.setPointSizeF(scale * f.pointSizeF());
        text->setFont(f);
        return text;
    };
    headline_ = label("meterHeadline", 2);
    layout->addWidget(headline_);
    detail_ = label("meterDetail", 1);
    detail_->setWordWrap(true);
    detail_->setMinimumHeight(2 * detail_->fontMetrics().lineSpacing());
    layout->addWidget(detail_);
    auto* numbers = new QHBoxLayout;
    now_ = label("meterNow", 1.7);
    best_ = label("meterBest", 1.7);
    numbers->addWidget(now_);
    numbers->addWidget(best_);
    layout->addLayout(numbers);
    plot_ = new FocusPlot(this);
    layout->addWidget(plot_, 1);
    auto* note = new QLabel("Inside the band, a difference means little: the air alone does that.", this);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QHBoxLayout;
    edge_ = new QPushButton("Moon's edge", this);
    edge_->setObjectName("meterEdge");
    edge_->setToolTip("Clear the readings and measure the bright edge of the Moon or a planet across the whole picture. Requires a mono camera.");
    restart_ = new QPushButton("Start again", this);
    restart_->setObjectName("meterRestart");
    restart_->setToolTip("Clear the graph and Best. Look for an edge on mono frames, then for a star. Camera settings stay as they are.");
    buttons->addWidget(edge_);
    buttons->addStretch();
    buttons->addWidget(restart_);
    layout->addLayout(buttons);
    connect(edge_, &QPushButton::clicked, this, &FocusMeterTab::edgeRequested);
    connect(restart_, &QPushButton::clicked, this, &FocusMeterTab::restartRequested);
}

void FocusMeterTab::showMeter(const FocusMeter::View& view, FocusMeter::Time now, const QString& problem)
{
    const auto [headline, detail] = problem.isEmpty() ? wordsFor(view) : Words{"Not now", problem};
    headline_->setText(headline);
    detail_->setText(detail);
    const auto width = [](std::optional<double> value) {
        return value ? QString::number(*value, 'f', 2) + " px" : QStringLiteral("—");
    };
    now_->setText("Now  " + width(view.now));
    best_->setText("Best  " + width(view.best));
    plot_->showReadings(view, now);
    edge_->setEnabled(problem.isEmpty() && !view.colour);
    restart_->setEnabled(problem.isEmpty());
}
