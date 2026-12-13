#pragma once

#include "sky/polar_alignment.h"
#include <QtWidgets/QDialog>

class HorizonChart;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

// Desktop-only modal editor for one saved site. The preview uses a draft,
// the PC clock and hypothetical fields. It has no mount or camera access.
class HorizonDialog final : public QDialog
{
    Q_OBJECT
public:
    HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent = nullptr);

signals:
    void polarRequested(const PolarPlan& plan);

private:
    void readDraft();
    void preview();
    void chartClick(SkyDirection point);
    void importEdge();

    ObservingSite site_;
    HorizonChart* chart_;
    QTabWidget* tabs_;
    QPlainTextEdit *lower_, *upper_, *blocked_;
    QComboBox *boundary_, *turn_;
    QDoubleSpinBox *margin_, *azimuth_, *altitude_, *step_;
    QSpinBox *delay_, *interval_, *adjust_, *fromAz_, *toAz_;
    QLabel *time_, *message_, *summary_, *hint_, *spacing_;
    QDialogButtonBox* buttons_;
    QPushButton* manual_;
};
