#pragma once

#include "ui/occultation_steps.h"

#include <QtWidgets/QDialog>

class QDateTimeEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

// Session → Asteroid occultation… (Feature-144): the steps from the name of the star to its
// recording, beside the main window, which stays usable. It shows a judged state and says
// what was pressed or typed. Closing it ends nothing.
class OccultationDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit OccultationDialog(QWidget* parent = nullptr);
    void setState(const OccultationSteps& state, bool locked, bool lookingUp, const QString& goToProblem);
    // As it was when the window is opened again.
    void setStar(const QString& name);
    // Empty until the observer has typed one.
    [[nodiscard]] std::optional<std::chrono::system_clock::time_point> predicted() const;
    [[nodiscard]] std::chrono::seconds before() const;
    [[nodiscard]] std::chrono::seconds after() const;

signals:
    void lookUpRequested(const QString& name);
    void stopLookUpRequested();
    void starEdited(); // The name in the field is another one now.
    void timeEdited();
    void goToRequested();
    void stepPressed(OccultationSteps::Step step);

private:
    struct Row { QLabel *mark, *text; QPushButton* button; };
    std::array<Row, OccultationSteps::Count> rows_{};
    QLineEdit* star_;
    QDateTimeEdit* time_;
    QSpinBox *before_, *after_;
    QPushButton* goTo_;
    bool timeTyped_{false}, lookingUp_{false};
};

// Asks for the delay that the observer measured. Empty when cancelled; a delay without a
// value means: forget it.
struct TypedDelay { std::optional<CameraDelay> delay; };
[[nodiscard]] std::optional<TypedDelay> askCameraDelay(QWidget* parent, const QString& camera, const QString& settings, const std::optional<CameraDelay>& present);
