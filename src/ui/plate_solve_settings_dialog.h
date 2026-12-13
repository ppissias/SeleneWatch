#pragma once

#include "settings/plate_solve_settings.h"
#include <QtWidgets/QDialog>

// Local file checks only. A successful solve is a separate observation.
struct SolverInstallation
{
    bool executable;
    bool database;
    QString explanation;
};
[[nodiscard]] SolverInstallation inspectSolver(const QString& path, bool watney);

// Edits a draft. A test gets its own copy and only Save persists the draft.
class PlateSolveSettingsDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit PlateSolveSettingsDialog(QWidget* parent);

signals:
    void testRequested(const PlateSolveSettings& settings);
};
