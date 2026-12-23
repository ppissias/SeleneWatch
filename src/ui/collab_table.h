#pragma once

// How the tables of Watch together look, and how their cells are filled.

#include "collab/collab_types.h"
#include "ui/widgets/theme.h"

#include <QtGui/QColor>
#include <QtWidgets/QTableWidget>

// Whole rows, no editing, one line each.
void styleCompactTable(QTableWidget* table);
// Changes the text of a cell only when it is different.
QTableWidgetItem* setCell(QTableWidget* table, int row, int column, const QString& text);
// The colour of a flash by what the group knows about it, as on the map.
[[nodiscard]] QColor tierForeground(CollabEventTier tier, UiTheme theme);
