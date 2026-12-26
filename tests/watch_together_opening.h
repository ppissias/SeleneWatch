#pragma once
#include <QtGui/QAction>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QWidget>

// Opens Watch together as an observer does: the entry in the Session menu,
// then Continue in the warning that it is experimental (Feature-117).
inline void openWatchTogether(const QWidget& window)
{
    window.findChild<QAction*>("collabAction")->trigger();
    if (auto* warning = window.findChild<QMessageBox*>("watchTogetherExperimental"))
        warning->defaultButton()->click();
}
