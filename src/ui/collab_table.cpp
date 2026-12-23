#include "ui/collab_table.h"

#include <QtWidgets/QHeaderView>

QTableWidgetItem* setCell(QTableWidget* table, int row, int column, const QString& text)
{
    QTableWidgetItem* item = table->item(row, column);
    if (!item) table->setItem(row, column, item = new QTableWidgetItem);
    if (item->text() != text) item->setText(text);
    return item;
}

QColor tierForeground(CollabEventTier tier, UiTheme theme)
{
    if (theme == UiTheme::NightRed)
    {
        switch (tier)
        {
        case CollabEventTier::ConfirmedMultiSite: return QColor(255, 125, 90);
        case CollabEventTier::RecoveredSupport:   return QColor(235, 130, 85);
        case CollabEventTier::CoLocatedOnly:      return QColor(210, 100, 65);
        case CollabEventTier::SingleSite:         return QColor(180, 75, 75);
        }
    }
    if (theme == UiTheme::System)
    {
        switch (tier)
        {
        case CollabEventTier::ConfirmedMultiSite: return QColor(10, 128, 72);
        case CollabEventTier::RecoveredSupport:   return QColor(3, 105, 161);
        case CollabEventTier::CoLocatedOnly:      return QColor(180, 83, 9);
        case CollabEventTier::SingleSite:         return QColor(37, 99, 235);
        }
    }
    switch (tier)
    {
    case CollabEventTier::ConfirmedMultiSite: return QColor(52, 211, 153);
    case CollabEventTier::RecoveredSupport:   return QColor(56, 189, 248);
    case CollabEventTier::CoLocatedOnly:      return QColor(251, 191, 36);
    case CollabEventTier::SingleSite:         return QColor(147, 197, 253);
    }
    return QColor(147, 197, 253);
}

void styleCompactTable(QTableWidget* tbl)
{
    tbl->setSelectionBehavior(QAbstractItemView::SelectRows);
    tbl->setSelectionMode(QAbstractItemView::SingleSelection);
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tbl->setAlternatingRowColors(true);
    tbl->verticalHeader()->setVisible(false);
    tbl->verticalHeader()->setDefaultSectionSize(25);
    tbl->horizontalHeader()->setStretchLastSection(true);
    tbl->setShowGrid(false);
}
