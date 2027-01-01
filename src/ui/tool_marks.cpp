#include "ui/tool_marks.h"

#include "ui/widgets/theme.h"

#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

namespace {

struct Colours
{
    QColor line, body;
};

Colours colours()
{
    return currentUiTheme() == UiTheme::NightRed ? Colours{"#e45a50", "#ff8176"} : Colours{"#55bfcf", "#ffbc57"};
}

// Draws on a field of 64 x 64.
template <typename Draw> QIcon markOf(const Draw& draw)
{
    QPixmap mark(64, 64);
    mark.fill(Qt::transparent);
    QPainter pen(&mark);
    pen.setRenderHint(QPainter::Antialiasing);
    draw(pen, colours());
    pen.end();
    return QIcon(mark);
}

// The next quarter of something that repeats four times around the middle.
void quarterTurn(QPainter& pen)
{
    pen.translate(32, 32);
    pen.rotate(90);
    pen.translate(-32, -32);
}

} // namespace

// A polar scope reticle with the pole star offset from the centre.
QIcon polarMark()
{
    return markOf([](QPainter& pen, const Colours& c) {
        pen.setPen(QPen(c.line, 5));
        pen.drawEllipse(9, 9, 46, 46);
        for (int i = 0; i < 4; ++i)
        {
            pen.drawLine(32, 0, 32, 21);
            quarterTurn(pen);
        }
        pen.setBrush(c.body);
        pen.setPen(Qt::NoPen);
        pen.drawEllipse(34, 17, 14, 14);
    });
}

// A crescent inside the corners of a camera's field.
QIcon goToMark()
{
    return markOf([](QPainter& pen, const Colours& c) {
        QPainterPath disk, shade;
        disk.addEllipse(15, 15, 34, 34);
        shade.addEllipse(25, 11, 34, 34);
        pen.fillPath(disk.subtracted(shade), c.body);
        pen.setPen(QPen(c.line, 5));
        for (int i = 0; i < 4; ++i)
        {
            pen.drawPolyline(QPolygonF{{4, 18}, {4, 4}, {18, 4}});
            quarterTurn(pen);
        }
    });
}

// An asteroid, an edged rock with a crater, in front of a star.
QIcon occultationMark()
{
    return markOf([](QPainter& pen, const Colours& c) {
        // The star, with four long rays.
        QPainterPath star(QPointF(42, 0));
        star.quadTo(QPointF(44, 20), QPointF(64, 22));
        star.quadTo(QPointF(44, 24), QPointF(42, 44));
        star.quadTo(QPointF(40, 24), QPointF(20, 22));
        star.quadTo(QPointF(40, 20), QPointF(42, 0));
        pen.setPen(QPen(c.line, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        pen.setBrush(c.line);
        pen.drawPath(star);
        QPainterPath rock;
        rock.addPolygon(QPolygonF{{2, 43}, {9, 30}, {22, 26}, {32, 33}, {42, 34}, {49, 46}, {43, 57}, {30, 59}, {19, 63}, {7, 57}});
        rock.closeSubpath();
        // A gap around it, so that the two stay apart when the mark is small.
        pen.setCompositionMode(QPainter::CompositionMode_Clear);
        pen.strokePath(rock, QPen(Qt::black, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        pen.fillPath(rock, Qt::black);
        pen.setCompositionMode(QPainter::CompositionMode_SourceOver);
        pen.fillPath(rock, c.body);
        pen.setPen(Qt::NoPen);
        pen.setBrush(c.body.darker(190));
        pen.drawEllipse(12, 39, 14, 12);
    });
}
