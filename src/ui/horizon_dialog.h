#pragma once

#include "sky/polar_alignment.h"
#include "mounts/mount.h"
#include <future>
#include <QtWidgets/QDialog>

class Guider;
class CollapsibleSection;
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
    // simulated: practice with a telescope simulator and drawn stars (Feature-124).
    HorizonDialog(const ObservingSite& site, const QString& clockRecord, QWidget* parent = nullptr, Guider* guider = nullptr,
        bool simulated = false);
    // mountReady: connected, equatorial, unparked, tracking and not guiding.
    // live: an idle Preview from a live camera that can measure.
    void setEquipment(QString mount, bool connected, bool mountReady, bool live, QString connectDriver = {});
    // Practice only: why the simulator could not be prepared, in the driver's words. Empty after a success.
    void setPrepareProblem(const QString& problem) { prepareIssue_ = problem; }
    void updateSolver(std::optional<bool> lastTest);

signals:
    void startRequested(const PolarPlan& plan, std::optional<MountPointing> verifiedHome = {});
    void connectMountRequested();
    void configureSolverRequested();
    // Practice only: bring the telescope simulator to where a run starts.
    void prepareSimulatorRequested();
    void siteRequested();
    // The observer chose to replace the saved site's latitude and longitude
    // with the mount's ASCOM values. Nothing is sent to the mount.
    void siteFromMountRequested(double latitude, double longitude);

private:
    void readDraft();
    void preview();
    void widestTurn();
    void schedulePlan();
    void pollPlan();
    void checkChoice();
    void editViews();
    void updateChecklist();
    [[nodiscard]] QString planKey() const;
    [[nodiscard]] QString returnToPoleHome() const;
    [[nodiscard]] PolarPlan plan() const;
    void chartClick(SkyDirection point);
    void importEdge();

    ObservingSite site_;
    QLabel *solverStatus_, *mountStatus_, *previewStatus_;
    QLabel *homeStatus_, *siteStatus_, *viewsStatus_;
    bool solverReady_ = false, mountReady_ = false, cameraReady_ = false;
    Guider* guider_;
    const bool simulated_;
    bool preparing_ = false; // The simulator was sent to pole home a moment ago.
    QPushButton* prepare_ = nullptr;
    QString prepareIssue_;
    QTimer* debounce_ = nullptr;
    CollapsibleSection* manual_;
    QPushButton* recommend_;
    QLabel* recommendation_;
    QWidget* siteActions_ = nullptr;
    QPushButton *copySite_ = nullptr, *useMountSite_ = nullptr;
    std::future<PolarChoices> search_;
    std::future<MountPointing> reading_;
    std::optional<MountPointing> home_;
    std::optional<MountPointing> mountReading_;
    PolarChoices choices_;
    size_t index_ = 0;
    bool automatic_ = true, checking_ = false, running_ = false, homeTracked_ = false;
    QString planIssue_, siteIssue_, homeIssue_, skipped_;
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
