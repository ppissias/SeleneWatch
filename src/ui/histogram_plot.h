#pragma once

#include "display/preview_image.h"

#include <QtWidgets/QWidget>

#include <optional>
#include <utility>

// Paints one native-sample histogram snapshot on the GUI thread: the
// Histogram panel's whole frame, and Feature-74's measured area in the
// auto-tune window. An optional band shades an aim, and an optional marker
// draws a line, both in native ADU.
class HistogramPlot final : public QWidget
{
    Q_OBJECT
public:
    explicit HistogramPlot(QWidget* parent = nullptr);
    [[nodiscard]] QSize sizeHint() const override { return {280, 90}; }

    void setHistogram(const PreviewHistogram& histogram);
    [[nodiscard]] const PreviewHistogram& histogram() const { return histogram_; }
    void setLogCounts(bool enabled);
    void setBand(std::optional<std::pair<double, double>> adu);
    void setMarker(std::optional<double> adu);
    void setAxisLabel(const QString& label);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    PreviewHistogram histogram_;
    bool logCounts_{true};
    std::optional<std::pair<double, double>> band_;
    std::optional<double> marker_;
    QString axisLabel_{"Native ADU"};
};
