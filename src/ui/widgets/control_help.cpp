#include "ui/widgets/control_help.h"

#include <QtCore/QEvent>
#include <QtCore/QPointer>
#include <QtGui/QHelpEvent>
#include <QtGui/QTextDocument>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QWhatsThis>
#include <QtWidgets/QWidget>

namespace {

constexpr char kHasHelpLink[] = "selenewatchHelpLink";

// Application-level event filter that intercepts QEvent::ToolTip and displays
// word-wrapped multi-line text for long plain-text tooltips while leaving
// QWidget::toolTip() and QWidget::whatsThis() unchanged.
class ToolTipWrapFilter final : public QObject
{
public:
    explicit ToolTipWrapFilter(QObject* parent) : QObject(parent) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() != QEvent::ToolTip) return false;
        auto* helpEvent = static_cast<QHelpEvent*>(event);
        auto* target = qobject_cast<QWidget*>(watched);
        if (!target) return false;

        auto showIfWrapped = [helpEvent](const QString& tip, QWidget* owner, int duration = -1) {
            if (tip.isEmpty() || Qt::mightBeRichText(tip)) return false;
            const QString wrapped = wrapToolTipText(tip);
            if (wrapped == tip) return false;
            QToolTip::showText(helpEvent->globalPos(), wrapped, owner, QRect(), duration);
            helpEvent->accept();
            return true;
        };

        if (auto* view = qobject_cast<QAbstractItemView*>(target->parentWidget());
            view && view->viewport() == target)
        {
            const QModelIndex idx = view->indexAt(helpEvent->pos());
            if (idx.isValid())
            {
                const QString itemTip = idx.data(Qt::ToolTipRole).toString();
                if (!itemTip.isEmpty()) return showIfWrapped(itemTip, target);
            }
        }

        if (auto* menu = qobject_cast<QMenu*>(target); menu && menu->toolTipsVisible())
        {
            if (QAction* act = menu->actionAt(helpEvent->pos()); act && !act->toolTip().isEmpty())
                return showIfWrapped(act->toolTip(), menu);
        }

        if (auto* tabs = qobject_cast<QTabBar*>(target))
        {
            const int idx = tabs->tabAt(helpEvent->pos());
            if (idx >= 0)
            {
                const QString tabTip = tabs->tabToolTip(idx);
                if (!tabTip.isEmpty()) return showIfWrapped(tabTip, tabs);
            }
        }

        for (QWidget* w = target; w; w = w->parentWidget())
        {
            const QString tip = w->toolTip();
            if (!tip.isEmpty()) return showIfWrapped(tip, w, w->toolTipDuration());
            if (w->isWindow()) break;
        }
        return false;
    }
};

// The widget whose tool tip explains a form row's field: the field itself,
// or for a row of several widgets (a slider beside its box), the first one
// with a tool tip.
QWidget* explainedControl(QLayoutItem* field)
{
    if (!field) return nullptr;
    if (QWidget* widget = field->widget())
    {
        if (!widget->toolTip().isEmpty()) return widget;
        for (QWidget* child : widget->findChildren<QWidget*>())
            if (!child->toolTip().isEmpty()) return child;
        return nullptr;
    }
    if (QLayout* layout = field->layout())
        for (int i = 0; i < layout->count(); ++i)
            if (QWidget* explained = explainedControl(layout->itemAt(i))) return explained;
    return nullptr;
}

} // namespace

QString wrapToolTipText(const QString& text, int maxLineLength)
{
    if (text.isEmpty() || maxLineLength <= 0 || Qt::mightBeRichText(text)) return text;

    const QStringList paragraphs = text.split('\n');
    QStringList out;
    out.reserve(paragraphs.size());
    for (const QString& paragraph : paragraphs)
    {
        if (paragraph.size() <= maxLineLength)
        {
            out.push_back(paragraph);
            continue;
        }
        const QStringList words = paragraph.split(' ', Qt::SkipEmptyParts);
        if (words.isEmpty())
        {
            out.push_back(paragraph);
            continue;
        }
        QString line;
        for (const QString& word : words)
        {
            if (line.isEmpty())
            {
                line = word;
            }
            else if (line.size() + 1 + word.size() <= maxLineLength)
            {
                line += ' ';
                line += word;
            }
            else
            {
                out.push_back(line);
                line = word;
            }
        }
        if (!line.isEmpty()) out.push_back(line);
    }
    return out.join('\n');
}

QObject* installToolTipWrapping(QObject* owner)
{
    if (!owner || !qApp) return nullptr;
    auto* filter = new ToolTipWrapFilter(owner);
    qApp->installEventFilter(filter);
    return filter;
}

void addHelpLink(QLabel* label, QWidget* control)
{
    if (!label || !control || control->toolTip().isEmpty() || label->property(kHasHelpLink).toBool()) return;
    if (label->text().isEmpty()) return;
    label->setProperty(kHasHelpLink, true);
    const QString name = label->textFormat() == Qt::RichText ? label->text() : label->text().toHtmlEscaped();
    label->setTextFormat(Qt::RichText);
    // Segoe UI has no ⓘ; Segoe UI Symbol, part of every Windows, has.
    label->setText(QString("%1 <a href=\"help\" style=\"text-decoration:none; font-family:'Segoe UI Symbol'\">ⓘ</a>").arg(name));
    label->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    label->setOpenExternalLinks(false);
    QObject::connect(label, &QLabel::linkActivated, label, [label, explained = QPointer<QWidget>(control)] {
        if (explained) QWhatsThis::showText(label->mapToGlobal(QPoint(0, label->height())), explained->toolTip(), label);
    });
}

QLabel* makeHelpIcon(QWidget* control, QWidget* parent)
{
    auto* icon = new QLabel(parent ? parent : (control ? control->parentWidget() : nullptr));
    icon->setProperty(kHasHelpLink, true);
    icon->setTextFormat(Qt::RichText);
    icon->setText(QStringLiteral("<a href=\"help\" style=\"text-decoration:none; font-family:'Segoe UI Symbol'\">ⓘ</a>"));
    icon->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    icon->setOpenExternalLinks(false);
    icon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    QObject::connect(icon, &QLabel::linkActivated, icon, [icon, explained = QPointer<QWidget>(control)] {
        if (explained && !explained->toolTip().isEmpty())
            QWhatsThis::showText(icon->mapToGlobal(QPoint(0, icon->height())), explained->toolTip(), icon);
    });
    return icon;
}

void installControlHelp(QWidget* root)
{
    if (!root) return;
    for (QWidget* widget : root->findChildren<QWidget*>())
        if (!widget->toolTip().isEmpty() && widget->whatsThis().isEmpty()) widget->setWhatsThis(widget->toolTip());

    for (QFormLayout* form : root->findChildren<QFormLayout*>())
        for (int row = 0; row < form->rowCount(); ++row)
            if (auto* label = qobject_cast<QLabel*>(form->itemAt(row, QFormLayout::LabelRole)
                    ? form->itemAt(row, QFormLayout::LabelRole)->widget() : nullptr))
                addHelpLink(label, explainedControl(form->itemAt(row, QFormLayout::FieldRole)));

    for (QLabel* label : root->findChildren<QLabel*>())
        if (label->buddy()) addHelpLink(label, label->buddy());
}
