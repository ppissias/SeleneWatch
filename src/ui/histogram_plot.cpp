#include "ui/histogram_plot.h"
#include "ui/widgets/theme.h"

#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>

HistogramPlot::HistogramPlot(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(82);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void HistogramPlot::setHistogram(const PreviewHistogram& histogram)
{
    histogram_ = histogram;
    update();
}

void HistogramPlot::setLogCounts(bool enabled)
{
    logCounts_ = enabled;
    update();
}

void HistogramPlot::setBand(std::optional<std::pair<double, double>> adu)
{
    band_ = adu;
    update();
}

void HistogramPlot::setMarker(std::optional<double> adu)
{
    marker_ = adu;
    update();
}

void HistogramPlot::setAxisLabel(const QString& label)
{
    axisLabel_ = label;
    update();
}

void HistogramPlot::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool nightRed = currentUiTheme() == UiTheme::NightRed;
    painter.fillRect(rect(), nightRed ? QColor("#0b0202") : QColor("#151c27"));
    const auto& histogram = histogram_;
    if (!histogram.sampleCount || histogram.binCount <= 0) return;

    const int labelHeight = painter.fontMetrics().height();
    const QRectF plot = QRectF(rect()).adjusted(8, 7, -8, -labelHeight - 7);
    if (plot.isEmpty()) return;
    const double span = std::max(1, histogram.rangeMaximum - histogram.rangeMinimum);
    const auto xOf = [&](double adu) {
        return plot.left() + plot.width() * std::clamp((adu - histogram.rangeMinimum) / span, 0.0, 1.0);
    };
    if (band_)
    {
        const QColor band = nightRed ? QColor(120, 30, 30, 90) : QColor(120, 200, 120, 55);
        painter.fillRect(QRectF(QPointF(xOf(band_->first), plot.top()), QPointF(xOf(band_->second), plot.bottom())), band);
    }
    painter.setPen(nightRed ? QColor("#4d1414") : QColor("#354657"));
    for (double fraction : {0.0, 0.5, 1.0})
    {
        const double y = plot.top() + fraction * plot.height();
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }
    const uint64_t maximum = *std::max_element(histogram.bins.begin(), histogram.bins.begin() + histogram.binCount);
    const auto scale = [this](uint64_t count) {
        const double value = static_cast<double>(count);
        return logCounts_ ? std::log1p(value) : value;
    };
    const double top = scale(maximum);
    const double step = plot.width() / histogram.binCount;
    const QColor barColor = nightRed ? QColor("#cc2e2e") : QColor("#65d5bd");
    for (int i = 0; i < histogram.binCount; ++i)
    {
        const uint64_t count = histogram.bins[static_cast<size_t>(i)];
        if (count == 0) continue;
        const double h = std::max(1.0, plot.height() * scale(count) / top);
        painter.fillRect(QRectF(plot.left() + i * step, plot.bottom() - h, std::max(1.0, step), h), barColor);
    }
    if (marker_)
    {
        painter.setPen(QPen(nightRed ? QColor("#ff7070") : QColor("#ffd166"), 1.5));
        const double x = xOf(*marker_);
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    painter.setPen(nightRed ? QColor("#e65555") : QColor("#dbe4ed"));
    const QRectF labels(plot.left(), plot.bottom() + 2, plot.width(), labelHeight);
    painter.drawText(labels, Qt::AlignLeft, QString::number(histogram.rangeMinimum));
    if (histogram.rangeMaximum != histogram.rangeMinimum)
        painter.drawText(labels, Qt::AlignRight, QString::number(histogram.rangeMaximum));
    painter.drawText(labels, Qt::AlignHCenter, axisLabel_);
}
