#pragma once

#include "sky/focus_meter.h"

#include <QtWidgets/QWidget>

class QLabel;
class QPushButton;
class FocusPlot;

// Feature-149. Shows the telescope meter's readings in native pixels. The window owns
// the measurement and decides when this tab is available.
class FocusMeterTab final : public QWidget
{
    Q_OBJECT
public:
    explicit FocusMeterTab(QWidget* parent = nullptr);
    void showMeter(const FocusMeter::View& view, FocusMeter::Time now, const QString& problem);

signals:
    void edgeRequested();
    void restartRequested();

private:
    QLabel *headline_, *detail_, *now_, *best_;
    FocusPlot* plot_;
    QPushButton *edge_, *restart_;
};
