#pragma once

#include "ui/focus_run.h"

#include <QtWidgets/QWidget>

class FocusBar;
class QLabel;
class QPushButton;

// Measure → Focus (Feature-147): what the observer reads from some steps away while turning
// the lens. It only shows a state and says which button was pressed.
class FocusTab final : public QWidget
{
    Q_OBJECT
public:
    explicit FocusTab(QWidget* parent = nullptr);

    struct State
    {
        QString problem;      // Why it cannot be used now. Empty when it can.
        bool active{false};
        bool cameraBusy{false};
        FocusRun::View run;
        double exposure{0};   // In seconds; 0 when not known.
        std::optional<double> own; // The observer's, when it is another one.
    };
    void setState(const State& state);

signals:
    void findRequested();
    void doneRequested();

private:
    QPushButton *find_, *done_;
    QLabel *advice_, *detail_, *reading_, *exposure_, *picture_;
    FocusBar* bar_;
};
