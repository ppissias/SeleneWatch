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

// Desktop-only polar alignment planner for one site. MainWindow supplies
// the checklist and handles live requests. Chart edits remain a local draft.
class HorizonDialog final : public QDialog
{
    Q_OBJECT
public:
    HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent = nullptr);
    void useMountPosition(SkyDirection field);
    void setEquipment(QString mount, bool connected, bool live, QString connectDriver = {});
    void updateSolver(std::optional<bool> lastTest);

signals:
    void polarRequested(const PolarPlan& plan);
    void liveSequenceRequested(const PolarPlan& plan);
    void simulatorRequested(const PolarPlan& plan);
    void mountPositionRequested();
    void connectMountRequested();
    void configureSolverRequested();
    void siteRequested();

private:
    void readDraft();
    void preview();
    [[nodiscard]] PolarPlan plan() const;
    void chartClick(SkyDirection point);
    void importEdge();

    ObservingSite site_;
    QLabel *solverStatus_, *mountStatus_, *previewStatus_;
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
    QLabel *time_, *message_, *summary_, *hint_, *spacing_;
    QDialogButtonBox* buttons_;
    QPushButton *manual_, *simulate_, *automatic_, *live_;
};
