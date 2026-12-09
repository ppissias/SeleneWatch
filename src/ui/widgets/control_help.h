#pragma once

#include <QtCore/QString>

class QLabel;
class QObject;
class QWidget;

// Feature-24: one help text per control. A control's tool tip is its help;
// it is also its "What's This?" text (Help → What's This?, Shift+F1), and the
// label that names the control gets a small ⓘ that shows it on a click.

// For every control under root: copies its tool tip to What's This, and adds
// the ⓘ to the label that names it (a form row's label, or a label whose
// buddy it is). Safe to call again after rows are added.
void installControlHelp(QWidget* root);

// Wraps long plain-text tooltip paragraphs at word boundaries so Qt's QToolTip
// displays neat multi-line bubbles instead of wide single-line banners. Rich
// text and existing explicit line breaks are preserved.
[[nodiscard]] QString wrapToolTipText(const QString& text, int maxLineLength = 58);

// Installs an application-level QEvent::ToolTip filter owned by owner that
// wraps long plain-text tooltips on display without altering QWidget::toolTip()
// or What's This? text. Returns the installed filter (also deleted with owner).
QObject* installToolTipWrapping(QObject* owner);

// Adds the ⓘ to the label, showing the control's current tool tip when
// clicked. Does nothing when the control has no tool tip or the label
// already has one.
void addHelpLink(QLabel* label, QWidget* control);

// Creates a compact clickable ⓘ label beside a standalone control (such as a
// push button or checkbox) that shows the control's current tool tip when
// clicked.
QLabel* makeHelpIcon(QWidget* control, QWidget* parent = nullptr);
