#include "ui/collab_station_panel.h"

#include "ui/collab_table.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kHistoryRows = 2000;

QGroupBox* section(const QString& title, QSplitter* split)
{
    auto* box = new QGroupBox(title, split);
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);
    return box;
}

QString elapsed(qint64 ms)
{
    const qint64 seconds = std::max<qint64>(0, ms / 1000);
    return seconds < 60 ? QStringLiteral("%1 s").arg(seconds)
                        : QStringLiteral("%1 min %2 s").arg(seconds / 60).arg(seconds % 60);
}

} // namespace

CollabStationPanel::CollabStationPanel(const CollabStationActivity& activity, QWidget* parent)
    : QWidget(parent), activity_(activity)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    auto* split = new QSplitter(Qt::Vertical, this);
    split->setChildrenCollapsible(false);
    layout->addWidget(split);

    auto* highlightBox = section(QStringLiteral("Highlights"), split);
    highlights_ = new QListWidget(highlightBox);
    highlights_->setObjectName(QStringLiteral("collabHighlights"));
    highlights_->setToolTip(QStringLiteral(
        "Flashes that several sites reported, and faint flashes that a station found only because another one "
        "reported them. Click one to select it in Live Events and on the map."));
    highlights_->setWordWrap(true);
    highlightBox->layout()->addWidget(highlights_);

    auto* nowBox = section(QStringLiteral("Now"), split);
    status_ = new QLabel(nowBox);
    status_->setObjectName(QStringLiteral("collabStationStatus"));
    status_->setWordWrap(true);
    nowBox->layout()->addWidget(status_);
    tasks_ = new QTableWidget(0, 3, nowBox);
    tasks_->setObjectName(QStringLiteral("collabTasks"));
    tasks_->setHorizontalHeaderLabels({QStringLiteral("Flash"), QStringLiteral("Doing"), QStringLiteral("Since")});
    tasks_->setToolTip(QStringLiteral(
        "One row for each flash that this station is working on, with its present step. The result stays for 10 seconds."));
    styleCompactTable(tasks_);
    tasks_->setColumnWidth(0, 210);
    tasks_->horizontalHeader()->setStretchLastSection(false);
    tasks_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    tasks_->setColumnWidth(2, 84);
    nowBox->layout()->addWidget(tasks_);

    auto* historyBox = section(QStringLiteral("History"), split);
    auto* bar = new QHBoxLayout;
    bar->addWidget(new QLabel(QStringLiteral("Show"), historyBox));
    filter_ = new QComboBox(historyBox);
    filter_->setObjectName(QStringLiteral("collabHistoryFilter"));
    const auto choice = [this](const QString& text, StationHistoryFilter filter) { filter_->addItem(text, static_cast<int>(filter)); };
    choice(QStringLiteral("All"), StationHistoryFilter::All);
    choice(QStringLiteral("Highlights"), StationHistoryFilter::Highlights);
    choice(QStringLiteral("My flashes"), StationHistoryFilter::OwnFlashes);
    choice(QStringLiteral("Checks"), StationHistoryFilter::Checks);
    choice(QStringLiteral("Clips"), StationHistoryFilter::Clips);
    choice(QStringLiteral("Group"), StationHistoryFilter::Group);
    choice(QStringLiteral("Problems"), StationHistoryFilter::Problems);
    filter_->setToolTip(QStringLiteral(
        "My flashes: this station's notices and reports. Checks: partners' flashes that this station looked for. "
        "Clips: saved or not. Group: what the others did, and the connection. Problems: not sent, not saved, not checked. "
        "The last 2,000 lines are kept; the session log has everything."));
    bar->addWidget(filter_);
    bar->addWidget(makeHelpIcon(filter_, historyBox));
    bar->addStretch();
    static_cast<QVBoxLayout*>(historyBox->layout())->addLayout(bar);
    history_ = new QTableWidget(0, 4, historyBox);
    history_->setObjectName(QStringLiteral("collabHistory"));
    history_->setHorizontalHeaderLabels({QStringLiteral("UTC"), QStringLiteral("Station"), QStringLiteral("What"), QStringLiteral("Result")});
    styleCompactTable(history_);
    history_->setColumnWidth(0, 66);
    history_->setColumnWidth(1, 100);
    history_->setColumnWidth(2, 240);
    historyBox->layout()->addWidget(history_);

    split->setSizes({170, 170, 380});
    split->setStretchFactor(2, 1);

    connect(filter_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        clear();
        addNewLines();
    });
    connect(highlights_, &QListWidget::itemClicked, this, [this](const QListWidgetItem* item) {
        if (const QString id = item->data(Qt::UserRole).toString(); !id.isEmpty()) emit eventChosen(id);
    });
    connect(history_, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (const QString id = history_->item(row, 0)->data(Qt::UserRole).toString(); !id.isEmpty()) emit eventChosen(id);
    });
}

void CollabStationPanel::refresh(const QString& status, UiTheme theme)
{
    if (theme_ != theme) clear(); // The colours of the lines belong to the theme.
    theme_ = theme;
    if (status_->text() != status) status_->setText(status);
    refreshHighlights();
    refreshTasks();
    addNewLines();
}

void CollabStationPanel::clear()
{
    history_->setRowCount(0);
    linesShown_ = 0;
}

void CollabStationPanel::refreshHighlights()
{
    const QList<StationHighlight> found = activity_.highlights();
    const int rows = std::max<int>(1, static_cast<int>(found.size()));
    while (highlights_->count() > rows) delete highlights_->takeItem(highlights_->count() - 1);
    while (highlights_->count() < rows) highlights_->addItem(QString{});
    for (int row = 0; row < rows; ++row)
    {
        QListWidgetItem* item = highlights_->item(row);
        QString text = QStringLiteral("None yet");
        if (!found.isEmpty())
        {
            const StationHighlight& highlight = found[row];
            text = QStringLiteral("EV-%1 · %2").arg(highlight.eventId, highlight.headline);
            if (!highlight.details.isEmpty()) text += QStringLiteral(" · ") + highlight.details;
            item->setForeground(tierForeground(
                highlight.confirmed ? CollabEventTier::ConfirmedMultiSite : CollabEventTier::RecoveredSupport, theme_));
        }
        else item->setForeground(palette().placeholderText());
        item->setData(Qt::UserRole, found.isEmpty() ? QString{} : found[row].eventId);
        if (item->text() != text) item->setText(text);
    }
}

void CollabStationPanel::refreshTasks()
{
    const QList<StationTask> tasks = activity_.tasks();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    tasks_->setRowCount(static_cast<int>(tasks.size()));
    for (int row = 0; row < tasks.size(); ++row)
    {
        const StationTask& task = tasks[row];
        setCell(tasks_, row, 0, task.flash);
        QTableWidgetItem* step = setCell(tasks_, row, 1, task.step);
        QFont font = step->font();
        font.setBold(task.finished);
        step->setFont(font);
        setCell(tasks_, row, 2, task.finished ? QStringLiteral("Done") : elapsed(now - task.sinceMs));
    }
}

void CollabStationPanel::addNewLines()
{
    const QList<StationHistoryLine>& lines = activity_.history();
    const qint64 fresh = std::min<qint64>(activity_.linesAdded() - linesShown_, lines.size());
    linesShown_ = activity_.linesAdded();
    if (fresh <= 0) return;
    // New lines come in above. What the observer is reading stays in place.
    QScrollBar* scroll = history_->verticalScrollBar();
    const int before = history_->rowCount();
    const bool reading = scroll->value() > 0;
    for (qsizetype i = lines.size() - fresh; i < lines.size(); ++i)
        if (lines[i].matches(static_cast<StationHistoryFilter>(filter_->currentData().toInt()))) showLine(lines[i]);
    if (reading) scroll->setValue(scroll->value() + history_->rowCount() - before);
    if (history_->rowCount() > kHistoryRows) history_->setRowCount(kHistoryRows);
}

void CollabStationPanel::showLine(const StationHistoryLine& line)
{
    history_->insertRow(0);
    setCell(history_, 0, 0, QDateTime::fromMSecsSinceEpoch(line.utcMs, QTimeZone::UTC).toString(QStringLiteral("HH:mm:ss")))
        ->setData(Qt::UserRole, line.eventId);
    setCell(history_, 0, 1, line.station);
    QTableWidgetItem* what = setCell(history_, 0, 2, line.what);
    QTableWidgetItem* result = setCell(history_, 0, 3, line.result);
    result->setToolTip(line.result); // Can be longer than the column.
    if (line.problem) result->setForeground(tierForeground(CollabEventTier::CoLocatedOnly, theme_));
    if (line.category != StationHistoryFilter::Highlights) return;
    QFont bold = what->font();
    bold.setBold(true);
    what->setFont(bold);
    what->setForeground(tierForeground(CollabEventTier::ConfirmedMultiSite, theme_));
}
