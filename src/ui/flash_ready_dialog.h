#pragma once

#include "ui/flash_ready.h"

#include <QtWidgets/QDialog>

class QLabel;
class QPushButton;

// Get ready (Feature-131): the preparations of a flash watch in their order, beside the main
// window, which stays usable. It shows a judged state and says which button was pressed.
class FlashReadyDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit FlashReadyDialog(QWidget* parent = nullptr);
    void setState(const FlashReadiness& state);

signals:
    void stepPressed(FlashReadiness::Step step);

private:
    // The widgets of one step.
    struct Row
    {
        QLabel* mark;
        QLabel* need;
        QLabel* text;
        QPushButton* button;
    };
    std::array<Row, FlashReadiness::Count> rows_{};
    QLabel* summary_;
    QLabel* clock_;
    QLabel* frames_;
};
