#include "ui/widgets/stack_quality_plot.h"
#include "ui/widgets/theme.h"

#include <QtCore/QLineF>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPolygonF>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

QString qualityText(double value)
{
    return QString::number(value, 'g', 4);
}

} // namespace

StackQualityPlot::StackQualityPlot(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(118);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Quality score of every saved stack in time order. Kept stacks are teal, dropped stacks red, "
        "the best-quality stack is ringed gold and the stack shown in the preview is outlined. With the "
        "absolute minimum filter, drag the horizontal line to choose the threshold.");
}

void StackQualityPlot::setData(const std::vector<double>& qualities, const std::vector<bool>& kept,
    const std::vector<bool>& overridden, int selectedIndex, int bestIndex)
{
    qualities_ = qualities;
    kept_ = kept;
    overridden_ = overridden;
    selected_ = selectedIndex;
    best_ = bestIndex;
    update();
}

void StackQualityPlot::setSelectedIndex(int index)
{
    if (selected_ == index) return;
    selected_ = index;
    update();
}

void StackQualityPlot::setThreshold(double value, bool visible)
{
    if (threshold_ == value && showThreshold_ == visible) return;
    threshold_ = value;
    showThreshold_ = visible;
    update();
}

QRectF StackQualityPlot::plotArea() const
{
    return QRectF(rect()).adjusted(44, 10, -10, -22);
}

std::pair<double, double> StackQualityPlot::dataRange() const
{
    if (qualities_.empty()) return {0.0, 1.0};
    const auto [lo, hi] = std::minmax_element(qualities_.begin(), qualities_.end());
    double low = *lo, high = *hi;
    if (!(high > low))
    {
        const double pad = std::max(1e-6, std::abs(high) * 0.1);
        low = std::max(0.0, low - pad);
        high += pad;
    }
    else
    {
        const double pad = (high - low) * 0.08;
        low = std::max(0.0, low - pad);
        high += pad;
    }
    return {low, high};
}

double StackQualityPlot::yForValue(double value) const
{
    const QRectF plot = plotArea();
    const auto [lo, hi] = dataRange();
    if (!(hi > lo)) return plot.bottom();
    return plot.bottom() - plot.height() * std::clamp((value - lo) / (hi - lo), 0.0, 1.0);
}

double StackQualityPlot::valueAtY(double y) const
{
    const QRectF plot = plotArea();
    const auto [lo, hi] = dataRange();
    if (plot.height() <= 0.0) return lo;
    const double fraction = std::clamp((plot.bottom() - y) / plot.height(), 0.0, 1.0);
    return lo + fraction * (hi - lo);
}

int StackQualityPlot::indexAtX(double x) const
{
    const int n = static_cast<int>(qualities_.size());
    if (n <= 0) return -1;
    if (n == 1) return 0;
    const QRectF plot = plotArea();
    if (plot.width() <= 0.0) return 0;
    return std::clamp(static_cast<int>(std::lround((x - plot.left()) / plot.width() * (n - 1))), 0, n - 1);
}

void StackQualityPlot::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool nightRed = currentUiTheme() == UiTheme::NightRed;
    const QColor background = nightRed ? QColor("#0b0202") : QColor("#151c27");
    const QColor text = nightRed ? QColor("#e65555") : QColor("#dbe4ed");
    const QColor grid = nightRed ? QColor("#4d1414") : QColor("#354657");
    const QColor keptColour = nightRed ? QColor("#cc2e2e") : QColor("#3fb8a0");
    const QColor droppedColour = nightRed ? QColor("#9a3333") : QColor("#d9534f");
    const QColor bestColour = nightRed ? QColor("#ff7070") : QColor("#ffd166");
    painter.fillRect(rect(), background);
    const QRectF plot = plotArea();
    if (qualities_.empty() || plot.width() <= 0 || plot.height() <= 0)
    {
        painter.setPen(text);
        painter.drawText(rect(), Qt::AlignCenter, "No stacks loaded");
        return;
    }
    const int n = static_cast<int>(qualities_.size());
    const auto xOf = [&](int index) {
        return n > 1 ? plot.left() + plot.width() * index / (n - 1) : plot.center().x();
    };
    auto yOf = [&](double value) { return yForValue(value); };

    painter.setPen(grid);
    for (double fraction : {0.0, 0.5, 1.0})
    {
        const double y = plot.top() + fraction * plot.height();
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }
    const auto [lo, hi] = dataRange();
    const int lineHeight = painter.fontMetrics().height();
    painter.setPen(text);
    painter.drawText(QRectF(0, plot.top() - lineHeight / 2.0, 40, lineHeight),
        Qt::AlignRight | Qt::AlignVCenter, qualityText(hi));
    painter.drawText(QRectF(0, plot.bottom() - lineHeight / 2.0, 40, lineHeight),
        Qt::AlignRight | Qt::AlignVCenter, qualityText(lo));
    painter.drawText(QRectF(plot.left(), plot.bottom() + 2, plot.width() / 2.0, lineHeight), Qt::AlignLeft, "Stack 1");
    painter.drawText(QRectF(plot.center().x(), plot.bottom() + 2, plot.width() / 2.0, lineHeight),
        Qt::AlignRight, QString("Stack %1").arg(n));
    (void)lo;

    if (showThreshold_)
    {
        const QColor thresholdColour = nightRed ? QColor("#ff7070") : QColor("#ff9f43");
        const double y = std::clamp(yOf(threshold_), plot.top(), plot.bottom());
        painter.setPen(QPen(thresholdColour, 1.5, Qt::DashLine));
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        int excluded = 0;
        for (int i = 0; i < n; ++i)
            if (i >= static_cast<int>(kept_.size()) || !kept_[static_cast<size_t>(i)]) ++excluded;
        const QString label = QString("Q ≥ %1 · %2 of %3 excluded").arg(qualityText(threshold_)).arg(excluded).arg(n);
        const QRectF pill(plot.right() - painter.fontMetrics().horizontalAdvance(label) - 10, plot.top() + 3,
            painter.fontMetrics().horizontalAdvance(label) + 8, lineHeight + 2);
        painter.fillRect(pill, background);
        painter.setPen(thresholdColour);
        painter.drawText(pill, Qt::AlignCenter, label);
    }

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(grid, 1.0));
    QPainterPath path;
    for (int i = 0; i < n; ++i)
    {
        const QPointF point(xOf(i), yOf(qualities_[static_cast<size_t>(i)]));
        if (i == 0) path.moveTo(point);
        else path.lineTo(point);
    }
    painter.drawPath(path);

    for (int i = 0; i < n; ++i)
    {
        const QPointF point(xOf(i), yOf(qualities_[static_cast<size_t>(i)]));
        const bool kept = i >= static_cast<int>(kept_.size()) || kept_[static_cast<size_t>(i)];
        const QColor colour = kept ? keptColour : droppedColour;
        const bool overridden = i < static_cast<int>(overridden_.size()) && overridden_[static_cast<size_t>(i)];
        if (i == best_)
        {
            painter.setPen(QPen(bestColour, 2.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(point, 6.0, 6.0);
        }
        if (i == selected_)
        {
            painter.setPen(QPen(text, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRectF(point.x() - 5.0, point.y() - 5.0, 10.0, 10.0));
        }
        if (overridden)
        {
            painter.setPen(QPen(text, 1.0));
            painter.setBrush(colour);
            const QPolygonF diamond({point + QPointF(0, -5.5), point + QPointF(5.5, 0),
                point + QPointF(0, 5.5), point + QPointF(-5.5, 0)});
            painter.drawPolygon(diamond);
        }
        else
        {
            painter.setPen(QPen(colour, 1.5));
            painter.setBrush(kept ? QBrush(colour) : QBrush(background));
            painter.drawEllipse(point, 3.2, 3.2);
        }
    }
    painter.setRenderHint(QPainter::Antialiasing, false);
}

void StackQualityPlot::dragThresholdTo(double y)
{
    if (qualities_.empty()) return;
    // Allow the line to reach the padded edges of the graph so it can keep
    // every stack (bottom) or drop every stack (top).
    const auto [low, high] = dataRange();
    const double value = std::clamp(valueAtY(y), low, high);
    threshold_ = value;
    update();
    emit thresholdDragged(value);
}

void StackQualityPlot::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    const QRectF plot = plotArea();
    if (showThreshold_ && plot.contains(event->position())
        && std::abs(event->position().y() - yForValue(threshold_)) <= 10.0)
    {
        draggingThreshold_ = true;
        dragThresholdTo(event->position().y());
        return;
    }
    pressedIndex_ = indexAtX(event->position().x());
    pressPosition_ = event->position();
}

void StackQualityPlot::mouseMoveEvent(QMouseEvent* event)
{
    if (draggingThreshold_ && event->buttons().testFlag(Qt::LeftButton))
        dragThresholdTo(event->position().y());
}

void StackQualityPlot::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    if (draggingThreshold_)
    {
        draggingThreshold_ = false;
        return;
    }
    if (pressedIndex_ && pressPosition_
        && QLineF(*pressPosition_, event->position()).length() <= 6.0)
        emit stackClicked(*pressedIndex_);
    pressedIndex_.reset();
    pressPosition_.reset();
}
