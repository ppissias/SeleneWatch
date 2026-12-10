#include "ui/histogram_panel.h"
#include "ui/histogram_plot.h"
#include "display/preview_image.h"
#include "ui/widgets/theme.h"
#include "ui/widgets/elided_label.h"

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
QString sampleRangeText(int minimum, int maximum, const QString& atZero, int maximumCode, const QString& atMaximum)
{
    return QString("Samples %1–%2 ADU · At 0 %3 · At max code (%4) %5")
        .arg(minimum).arg(maximum).arg(atZero).arg(maximumCode).arg(atMaximum);
}
}

HistogramPanel::HistogramPanel(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 6);
    layout->setSpacing(4);
    // Compact single-line readout that shortens gracefully in the right sidebar
    // while keeping full text for tooltips and tests.
    sampleRange_ = new ElidedLabel("Waiting for frames", Qt::ElideRight, this);
    sampleRange_->setObjectName("histogramSampleRange");
    sampleRange_->setTextFormat(Qt::PlainText);
    sampleRange_->setToolTip("Counts use the original samples. The highest code is based on the stream's declared sample range.");
    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    fitRange_ = new QCheckBox("Fit range", this);
    fitRange_->setObjectName("histogramFitRange");
    fitRange_->setToolTip("Zoom the horizontal axis to the smallest and largest samples in the frame.");
    logCounts_ = new QCheckBox("Log counts", this);
    logCounts_->setObjectName("histogramLogCounts");
    logCounts_->setToolTip("Use a logarithmic count scale to reveal bins with fewer samples.");
    logCounts_->setChecked(true);
    controls->addWidget(fitRange_);
    controls->addWidget(logCounts_);
    controls->addStretch(1);
    layout->addWidget(sampleRange_);
    layout->addLayout(controls);
    plot_ = new HistogramPlot(this);
    plot_->setObjectName("histogramPlot");
    layout->addWidget(plot_, 1);

    connect(fitRange_, &QCheckBox::toggled, this, &HistogramPanel::rangeChanged);
    connect(logCounts_, &QCheckBox::toggled, plot_, &HistogramPlot::setLogCounts);
}

// Both plot ranges report endpoint percentages for the native code range.
void HistogramPanel::setFrame(const Frame& frame)
{
    const auto histogram = frameToPreviewHistogram(frame, fitRange());
    if (!histogram.sampleCount)
    {
        clear();
        return;
    }
    plot_->setHistogram(histogram);
    const auto percent = [total = static_cast<double>(histogram.sampleCount)](uint64_t count) {
        const double value = 100.0 * static_cast<double>(count) / total;
        return count > 0 && value < 0.01 ? QString("<0.01%") : QString::number(value, 'f', 2) + '%';
    };
    sampleRange_->setText(sampleRangeText(histogram.observedMinimum, histogram.observedMaximum,
        percent(histogram.zeroCount), histogram.maximumCode, percent(histogram.maximumCodeCount)));
}

void HistogramPanel::clear()
{
    plot_->setHistogram({});
    sampleRange_->setText("Waiting for frames");
}

void HistogramPanel::setOptions(bool fitRange, bool logCounts)
{
    fitRange_->setChecked(fitRange);
    logCounts_->setChecked(logCounts);
}

bool HistogramPanel::fitRange() const { return fitRange_->isChecked(); }
bool HistogramPanel::logCounts() const { return logCounts_->isChecked(); }

QSize HistogramPanel::sizeHint() const
{
    return {320, 140};
}
