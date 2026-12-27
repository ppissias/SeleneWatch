#pragma once

#include <QtWidgets/QDialog>

class LiveAgent;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

// Feature-119, experimental: Ask my agent. Two texts for the observer's own AI agent,
// to read, change and copy: one to set up this watch, one to ask a question. Copying
// the first opens the way in to the window (LiveAgent); the window then lists what the
// agent changed, and Stop agent ends it.
class AgentDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit AgentDialog(LiveAgent& agent, QWidget* parent = nullptr);
    // Both texts as they are now, unless the observer has changed them.
    void refreshPrompts();

private:
    void copySetup();
    void showState();

    LiveAgent& agent_;
    QPlainTextEdit* setup_;
    QPlainTextEdit* question_;
    QString setupAsMade_, questionAsMade_;
    QLabel* state_;
    QPushButton* stop_;
    QTableWidget* changes_;
};
