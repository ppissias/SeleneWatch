#pragma once

#include "settings/plate_solve_settings.h"
#include <QtWidgets/QDialog>

// Edits a draft. A test gets its own copy and only Save persists the draft.
class PlateSolveSettingsDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit PlateSolveSettingsDialog(QWidget* parent);

signals:
    void testRequested(const PlateSolveSettings& settings);
};
