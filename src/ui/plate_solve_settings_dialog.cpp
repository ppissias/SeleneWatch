#include "ui/plate_solve_settings_dialog.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>

namespace
{
// Inspect only the ordinary single-line quadDbPath setting. The solver
// handles other YAML forms. A missing match here never prevents a test.
bool watneyDatabase(const QDir& folder)
{
    QFile yaml(folder.filePath("watney-solve-config.yml"));
    if (!yaml.open(QIODevice::ReadOnly)) return false;
    const QRegularExpression setting(
        R"re(^\s*quadDbPath:\s*(?:'([^']+)'|"([^"]+)"|([^#'"]+))\s*(?:#.*)?$)re");
    const auto lines = QString::fromUtf8(yaml.read(65536)).split('\n');
    for (const auto& line : lines)
    {
        const auto match = setting.match(line);
        if (!match.hasMatch()) continue;
        QString path = (match.captured(1) + match.captured(2) + match.captured(3)).trimmed();
        if (path.isEmpty()) return false;
        if (!match.captured(2).isEmpty()) path.replace("\\\\", "\\");
        QDir db(folder.absoluteFilePath(path));
        return !db.entryList({"*.qdbindex"}, QDir::Files, QDir::Unsorted).isEmpty()
            && !db.entryList({"*.qdb"}, QDir::Files, QDir::Unsorted).isEmpty();
    }
    return false;
}

}

SolverInstallation inspectSolver(const QString& path, bool watney)
{
    if (path.isEmpty()) return {false,false,watney ? "Choose watney-solve.exe to use Watney."
                                      : "Choose astap_cli.exe or astap.exe to use ASTAP."};
    QFileInfo file(path);
    if (!file.isAbsolute() || !file.isFile() || !file.isExecutable()) return {false,false,"Executable not found. Check the full path."};
    if (watney)
        return watneyDatabase(file.absoluteDir()) ? SolverInstallation{true,true,"Executable and quad database files found."}
            : SolverInstallation{true,false,"Executable found. Check quadDbPath in watney-solve-config.yml."};
    const QRegularExpression tile(R"(^[a-z]\d\d_\d{4}\.\w+$)", QRegularExpression::CaseInsensitiveOption);
    const auto files = file.absoluteDir().entryList({"???_????.*"}, QDir::Files, QDir::Unsorted);
    for (const QString& name : files)
        if (tile.match(name).hasMatch()) return {true,true,"Executable and " + name.left(3).toUpper() + " star database files found."};
    return {true,false,"Executable found. No star database detected beside it."};
}

namespace
{
QLineEdit* executableRow(QFormLayout* form, const QString& initial, bool watney)
{
    auto* line = new QHBoxLayout;
    auto* edit = new QLineEdit(initial);
    edit->setObjectName(watney ? "watneyExecutable" : "astapExecutable");
    edit->setToolTip(watney
        ? "Choose watney-solve.exe from a trusted local installation. Check the quad database path in "
          "watney-solve-config.yml. Watney needs an estimated field height and a field radius of at least 0.1°."
        : "Choose astap_cli.exe or astap.exe from a trusted local installation. Install a star database suitable "
          "for your field of view. Finding catalogue files does not guarantee a match.");
    edit->setClearButtonEnabled(true);
    auto* browse = new QPushButton("Browse…");
    browse->setToolTip(edit->toolTip());
    line->addWidget(edit);
    line->addWidget(browse);
    form->addRow(watney ? "Watney" : "ASTAP", line);
    auto* status = new QLabel;
    status->setObjectName(watney ? "watneyStatus" : "astapStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    form->addRow("", status);
    auto* delay = new QTimer(edit);
    delay->setSingleShot(true);
    auto check = [=] { status->setText(inspectSolver(edit->text().trimmed(), watney).explanation); };
    QObject::connect(delay, &QTimer::timeout, edit, check);
    QObject::connect(edit, &QLineEdit::textChanged, edit, [=] {
        status->setText("Checking…");
        delay->start(250);
    });
    QObject::connect(browse, &QPushButton::clicked, edit, [=] {
        const auto path = QFileDialog::getOpenFileName(edit, "Choose a trusted local solver",
            edit->text(), "Programs (*.exe);;All files (*)");
        if (!path.isEmpty()) edit->setText(path);
    });
    check();
    return edit;
}
}

PlateSolveSettingsDialog::PlateSolveSettingsDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Configure plate solving");
    setMinimumWidth(560);
    auto* layout = new QVBoxLayout(this);
    const auto saved = savedPlateSolveSettings();
    auto* programs = new QGroupBox("Local solvers");
    auto* form = new QFormLayout(programs);
    layout->addWidget(programs);
    auto* preferred = new QComboBox;
    preferred->setObjectName("preferredSolver");
    preferred->addItems({"ASTAP", "Watney"});
    preferred->setCurrentIndex(saved.useWatney ? 1 : 0);
    preferred->setToolTip("A plate solver matches stars in an image to a catalogue to find where the camera points. "
        "Choose which program to try first. Save keeps both executable paths independently.");
    form->addRow("Preferred solver", preferred);
    auto* astap = executableRow(form, saved.astap, false);
    auto* watney = executableRow(form, saved.watney, true);
    auto* fallback = new QCheckBox("Try the other solver if the preferred solver fails");
    fallback->setObjectName("solverFallback");
    fallback->setChecked(saved.fallback);
    fallback->setToolTip("After a failure or timeout, try the same frame once with the other local solver. "
        "Missing or incompatible solvers are skipped. Cancel stops the test without another attempt.");
    auto addOption = [](QFormLayout* formLayout, QCheckBox* option) {
        auto* row = new QHBoxLayout;
        row->addWidget(option);
        row->addWidget(makeHelpIcon(option));
        row->addStretch();
        formLayout->addRow(row);
    };
    addOption(form, fallback);

    auto* defaults = new QGroupBox("Solving options");
    auto* options = new QFormLayout(defaults);
    layout->addWidget(defaults);
    auto* full = new QCheckBox("Use full resolution in ASTAP for fields under 0.2° high");
    full->setObjectName("narrowFullResolution");
    full->setChecked(saved.fullResolutionForNarrow);
    full->setToolTip("For small star fields, grouping pixels can hide stars needed for a match. "
        "This preserves the input resolution in ASTAP and leaves the camera's binning unchanged.");
    auto* automatic = new QCheckBox("Find exposure automatically");
    automatic->setObjectName("automaticStarExposure");
    automatic->setChecked(saved.automaticExposure);
    automatic->setToolTip("On a supported live camera, try up to six exposure changes to find more stars or reduce saturation. "
        "Gain and crop stay fixed. SeleneWatch requests the original exposure again when the test ends.");
    auto* limit = new QDoubleSpinBox;
    limit->setObjectName("longestTrial");
    limit->setRange(0.01, 30);
    limit->setSuffix(" s");
    limit->setValue(saved.longestSeconds);
    limit->setToolTip("Maximum exposure for automatic trials, within the camera's own limits. "
        "Longer exposures can reveal fainter stars but also increase trailing and settling time.");
    auto* timeout = new QSpinBox;
    timeout->setObjectName("solveTimeout");
    timeout->setRange(1, 600);
    timeout->setSuffix(" s");
    timeout->setValue(saved.timeoutSeconds);
    timeout->setToolTip("How long to wait for each solver. Fallback can take another full timeout. "
        "Allow extra time for the camera to settle and expose.");
    addOption(options, full);
    addOption(options, automatic);
    options->addRow("Longest trial", limit);
    options->addRow("Timeout per solver", timeout);

    auto* note = new QLabel("Test the settings above on a star field in Preview. Only Save keeps changes.");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto* test = new QPushButton("Test plate solving…");
    test->setToolTip("Start idle Preview on focused stars, then test these settings before saving. "
        "Use Advanced in the test window for an approximate position. The test sends no mount commands.");
    test->setObjectName("testPlateSolving");
    buttons->button(QDialogButtonBox::Save)->setDefault(true);
    auto* footer = new QHBoxLayout;
    footer->addWidget(test);
    footer->addWidget(makeHelpIcon(test));
    footer->addStretch();
    footer->addWidget(buttons);
    layout->addLayout(footer);
    installControlHelp(this);
    const auto draft = [=] {
        PlateSolveSettings settings;
        settings.astap = astap->text().trimmed();
        settings.watney = watney->text().trimmed();
        settings.useWatney = preferred->currentIndex() == 1;
        settings.fallback = fallback->isChecked();
        settings.fullResolutionForNarrow = full->isChecked();
        settings.automaticExposure = automatic->isChecked();
        settings.longestSeconds = limit->value();
        settings.timeoutSeconds = timeout->value();
        return settings;
    };
    connect(test, &QPushButton::clicked, this, [this, draft] { emit testRequested(draft()); });
    connect(buttons, &QDialogButtonBox::accepted, this, [this, draft, note] {
        if (savePlateSolveSettings(draft())) accept();
        else note->setText("Could not save plate-solving settings. Check the settings location.");
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
