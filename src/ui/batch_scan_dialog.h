#pragma once

#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtWidgets/QDialog>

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
    [[nodiscard]] QStringList selectedRecordings() const;
    [[nodiscard]] QStringList detectionArguments() const;

    QTemporaryDir scratch_;
    QProcess process_;
    QTimer selectionTimer_;
    Job job_{Job::Idle};
    QByteArray inspection_, diagnostics_, pendingLine_;
    QString inspectedRoot_, runningOutput_, stopPath_;
    bool stopRequested_{false};

    QTabWidget* tabs_{};
    QLineEdit *root_{}, *output_{};
    QTreeWidget* recordings_{};
    QLabel *selection_{}, *status_{};
    QPlainTextEdit* log_{};
    QProgressBar* progress_{};
    QPushButton *start_{}, *stop_{}, *report_{};
    QFormLayout* settingsForm_{};
    QComboBox* watch_{};
    QCheckBox *tune_{}, *capK_{}, *fallbackK_{}, *oneFrame_{}, *stabilize_{}, *filter_{}, *warmup_{},
        *saveClips_{}, *resume_{}, *lunarSolve_{}, *openReport_{};
    QSpinBox *minPixels_{}, *maxPixels_{}, *memory_{}, *reserve_{};
    QDoubleSpinBox *k_{}, *box_{}, *tuneSeconds_{}, *maxK_{}, *reference_{}, *minNoise_{},
        *brightnessCeiling_{}, *darkening_{}, *fps_{}, *history_{}, *post_{}, *maxPost_{};
};
