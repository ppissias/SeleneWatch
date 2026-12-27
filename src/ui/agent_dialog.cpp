#include "ui/agent_dialog.h"

#include "ui/live_agent.h"

#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QVBoxLayout>

namespace {

QLabel* paragraph(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    return label;
}

void showCopied(QPushButton* button, const QString& usual)
{
    button->setText("Copied");
    QTimer::singleShot(2000, button, [button, usual] { button->setText(usual); });
}

} // namespace

AgentDialog::AgentDialog(LiveAgent& agent, QWidget* parent)
    : QDialog(parent)
    , agent_(agent)
{
    setObjectName("agentDialog");
    setWindowTitle("Ask my agent (experimental)");
    resize(760, 680);
    auto* column = new QVBoxLayout(this);
    column->addWidget(paragraph("For an AI agent of your own that can run commands on this computer, such as Claude Code, Codex or "
        "Gemini CLI. Copy a text, paste it into the agent, and change it first if you like.", this));

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName("agentTabs");
    const auto page = [&](const QString& title, const QString& what, const QString& button, const char* name) {
        auto* tab = new QWidget(tabs);
        auto* rows = new QVBoxLayout(tab);
        rows->addWidget(paragraph(what, tab));
        auto* text = new QPlainTextEdit(tab);
        text->setObjectName(QString(name) + "Text");
        rows->addWidget(text, 1);
        auto* copy = new QPushButton(button, tab);
        copy->setObjectName(QString(name) + "Copy");
        rows->addWidget(copy, 0, Qt::AlignLeft);
        tabs->addTab(tab, title);
        return std::pair{text, copy};
    };
    const auto [setup, copySetupButton] = page("Set up this watch",
        "The agent looks through the camera, sets exposure, guiding, stabilization, mask and detection for the mode that is chosen at the "
        "top of the window, and tries them. You start the watch yourself. An agent in the cloud sends the live pictures to its provider.",
        "Copy prompt and let the agent in", "agentSetup");
    const auto [question, copyQuestionButton] = page("Ask a question",
        "About a report, a clip, your recordings or SeleneWatch itself. The text tells the agent where everything is. It gives no access "
        "to the camera.", "Copy prompt", "agentQuestion");
    setup_ = setup;
    question_ = question;
    column->addWidget(tabs, 1);

    auto* line = new QHBoxLayout;
    state_ = paragraph({}, this);
    state_->setObjectName("agentState");
    stop_ = new QPushButton("Stop agent", this);
    stop_->setObjectName("agentStop");
    line->addWidget(state_, 1);
    line->addWidget(stop_);
    column->addLayout(line);
    changes_ = new QTableWidget(0, 4, this);
    changes_->setObjectName("agentChanges");
    changes_->setHorizontalHeaderLabels({"Time", "What the agent changed", "Before", "Now"});
    changes_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    changes_->verticalHeader()->hide();
    changes_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    changes_->setSelectionMode(QAbstractItemView::NoSelection);
    changes_->setMaximumHeight(170);
    column->addWidget(changes_);

    connect(copySetupButton, &QPushButton::clicked, this, &AgentDialog::copySetup);
    connect(copyQuestionButton, &QPushButton::clicked, this, [this, button = copyQuestionButton] {
        QGuiApplication::clipboard()->setText(question_->toPlainText());
        showCopied(button, "Copy prompt");
    });
    connect(stop_, &QPushButton::clicked, this, [this] { agent_.close("The observer pressed Stop agent."); });
    connect(&agent_, &LiveAgent::changed, this, &AgentDialog::showState);
    refreshPrompts();
    showState();
}

void AgentDialog::refreshPrompts()
{
    const auto renew = [](QPlainTextEdit* edit, QString& made, const QString& now) {
        if (edit->toPlainText() == made || made.isEmpty()) edit->setPlainText(now);
        made = now;
    };
    renew(setup_, setupAsMade_, agent_.setupPrompt());
    renew(question_, questionAsMade_, agent_.questionPrompt());
}

void AgentDialog::copySetup()
{
    if (!agent_.isOpen())
    {
        QString error;
        if (!agent_.open(error))
        {
            state_->setText("The agent cannot be let in: " + error);
            return;
        }
    }
    // The code belongs only into the copied text: the one shown can be on a screenshot.
    QString text = setup_->toPlainText();
    text.replace(LiveAgent::kCodePlace, agent_.code());
    QGuiApplication::clipboard()->setText(text);
    showCopied(findChild<QPushButton*>("agentSetupCopy"), "Copy prompt and let the agent in");
    showState();
}

void AgentDialog::showState()
{
    stop_->setVisible(agent_.isOpen());
    state_->setText(!agent_.isOpen() ? (agent_.changes().empty() ? "No agent has access."
              : "The agent's access has ended. Its settings stay until you change them.")
        : agent_.connected() ? "Agent connected. Last step: " + agent_.lastStep()
                             : "The way in is open. Waiting for the agent. It closes with Stop agent or with the program.");
    changes_->setVisible(!agent_.changes().empty());
    changes_->setRowCount(static_cast<int>(agent_.changes().size()));
    int row = 0;
    for (const LiveAgent::Change& change : agent_.changes())
    {
        const QStringList cells{change.at.toString("HH:mm:ss"), change.what, change.before, change.after};
        for (int i = 0; i < 4; ++i)
        {
            auto* item = new QTableWidgetItem(cells[i]);
            item->setToolTip(cells[i]);
            changes_->setItem(row, i, item);
        }
        ++row;
    }
    changes_->scrollToBottom();
}
