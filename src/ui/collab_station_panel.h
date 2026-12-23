#pragma once

#include "collab/collab_station_activity.h"
#include "ui/widgets/theme.h"

#include <QtWidgets/QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QTableWidget;

// The My Station tab of Watch together (Feature-98): the highlights of the
// night, what this station is doing now, and the history of the group watch.
// It only shows what CollabStationActivity holds.
class CollabStationPanel : public QWidget
{
    Q_OBJECT
public:
    // The activity must outlive the panel.
    explicit CollabStationPanel(const CollabStationActivity& activity, QWidget* parent = nullptr);

    // The status says whether the station can check partners' flashes, or why not.
    void refresh(const QString& status, UiTheme theme);
    // The activity was cleared for a new group.
    void clear();

signals:
    void eventChosen(const QString& eventId);

private:
    void refreshHighlights();
    void refreshTasks();
    void addNewLines();
    void showLine(const StationHistoryLine& line);

    const CollabStationActivity& activity_;
    UiTheme theme_{UiTheme::Dark};
    QListWidget* highlights_{nullptr};
    QLabel* status_{nullptr};
    QTableWidget* tasks_{nullptr};
    QComboBox* filter_{nullptr};
    QTableWidget* history_{nullptr};
    qint64 linesShown_{0}; // Of all lines ever added, also those that the filter hides.
};
