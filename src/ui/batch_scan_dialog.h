#pragma once

#include "recording/batch_summary.h"

#include <QtCore/QHash>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtWidgets/QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTreeWidget;

// Selects and configures one offline batch. All recording reads and detection
// run in the bundled CLI child process, separate from the live session.
class BatchScanDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BatchScanDialog(const QString& outputRoot, QWidget* parent = nullptr);
    ~BatchScanDialog() override;
    void reject() override;

private:
    // At most one child runs at a time. Stop requests are honored between files.
    enum class Job { Idle, Inspect, Scan };
    // Quick selection presets for re-running all or part of the recording list.
    enum class SelectionPreset { All, None, WithCandidates, Errors };

    QWidget* recordingPage();
    QWidget* detectionPage();
    QWidget* outputPage(const QString& outputRoot);
    void applyWatchDefaults();
    void updateControls();
    void inspect();
    void startScan();
    void requestStop();
    void launch(Job job, const QStringList& arguments);
    void readOutput();
    void finish(Job job, int code, const QString& error = {});
    void showRecordings();
    void applyBatchSummary(const QString& summaryPath);
    void selectPreset(SelectionPreset preset);
    [[nodiscard]] QString makeFreshOutputFolder() const;
    [[nodiscard]] QStringList selectedRecordings() const;
    [[nodiscard]] QStringList detectionArguments() const;

    QTemporaryDir scratch_;
    QProcess process_;
    QTimer selectionTimer_;
    Job job_{Job::Idle};
    QByteArray inspection_, diagnostics_, pendingLine_;
    QString outputRoot_, autoOutputPath_, inspectedRoot_, runningOutput_, stopPath_;
    int runningWatch_{-1}, measuredKWatch_{-1};
    QHash<QString, BatchKRow> measuredKs_;
    bool stopRequested_{false};

    QTabWidget* tabs_{};
    QLineEdit *root_{}, *output_{}, *mask_{};
    QTreeWidget* recordings_{};
    QLabel *selection_{}, *status_{};
    QPlainTextEdit* log_{};
    QProgressBar* progress_{};
    QPushButton *start_{}, *stop_{}, *report_{},
        *selectAll_{}, *selectNone_{}, *selectCandidates_{}, *selectErrors_{};
    QFormLayout* settingsForm_{};
    std::vector<QLabel*> flashTexts_; // What each check for flashes is for.
    QComboBox* watch_{};
    QCheckBox *tune_{}, *tunePatch_{}, *reuseK_{}, *oneFrame_{}, *enhanced_{}, *enhancedShadows_{}, *stabilize_{}, *filter_{}, *warmup_{},
        *faintSearch_{}, *saveClips_{}, *clipVideo_{}, *resume_{}, *lunarSolve_{}, *openReport_{};
    QSpinBox *minPixels_{}, *maxPixels_{}, *memory_{}, *reserve_{};
    QDoubleSpinBox *k_{}, *box_{}, *tuneSeconds_{}, *reference_{}, *minNoise_{},
        *brightnessCeiling_{}, *ceilingMargin_{}, *flashScore_{}, *pointWidth_{}, *darkening_{}, *fps_{}, *history_{}, *post_{}, *maxPost_{};
};
