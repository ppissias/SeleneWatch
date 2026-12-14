#pragma once

#include "sky/polar_alignment.h"
#include <QtWidgets/QDialog>

class HorizonChart;
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

// Desktop-only polar alignment assistant for one site: the equipment
// checklist, the sky chart with the planned views, the obstruction editor
// and the start of the automatic run. MainWindow supplies the checklist and
// runs the alignment. Chart edits remain a local draft until saved.
class HorizonDialog final : public QDialog
{
    Q_OBJECT
public:
    HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent = nullptr);
    void useMountPosition(SkyDirection field);
    // mountReady: connected, equatorial, unparked, tracking and not guiding.
    // live: an idle Preview from a live camera that can measure.
    void setEquipment(QString mount, bool connected, bool mountReady, bool live, QString connectDriver = {});
    void updateSolver(std::optional<bool> lastTest);

signals:
    void startRequested(const PolarPlan& plan);
    void mountPositionRequested();
    void connectMountRequested();
    void configureSolverRequested();
    void siteRequested();

private:
    void readDraft();
    void preview();
    void widestTurn();
    [[nodiscard]] QString planKey() const;
    [[nodiscard]] PolarPlan plan() const;
    void chartClick(SkyDirection point);
    void importEdge();

    ObservingSite site_;
    QLabel *solverStatus_, *mountStatus_, *previewStatus_;
    bool solverReady_ = false, mountReady_ = false, cameraReady_ = false;
    QPushButton* useMount_ = nullptr;
    QPushButton* connectMount_;
    HorizonChart* chart_;
    QTabWidget* tabs_;
    QPlainTextEdit *lower_, *upper_, *blocked_;
    QComboBox *boundary_, *turn_;
    QCheckBox* extra_;
    QPushButton* suggest_;
    QDoubleSpinBox *margin_, *azimuth_, *altitude_, *step_;
    QSpinBox *delay_, *interval_, *adjust_, *fromAz_, *toAz_;
    QSpinBox *pressure_, *temperature_;
    QLabel *time_, *message_, *summary_, *bodies_, *hint_, *accuracy_, *turnNote_;
    // The plan inputs the turn explanation describes; it hides on any change.
    QString noted_;
    QDialogButtonBox* buttons_;
    QPushButton* start_ = nullptr;
    QLabel* startReason_;
};
