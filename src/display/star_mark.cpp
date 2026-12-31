#include "display/star_mark.h"

#include <QtGui/QFontMetricsF>
#include <QtGui/QPainter>

#include <algorithm>

void paintStarMark(QPainter& painter, QPointF centre, const StarMarkLook& look, const QRectF& inside)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    QFont font = painter.font();
    font.setPixelSize(std::max(6, static_cast<int>(look.text)));
    font.setBold(true);
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    const QSizeF size(metrics.horizontalAdvance(look.name), metrics.height());
    // To the right of the ring, or to the left where there is no room.
    QPointF at = centre + QPointF(1.5 * look.ring, -size.height() / 2);
    if (at.x() + size.width() > inside.right()) at.setX(centre.x() - 1.5 * look.ring - size.width());
    at.setY(std::clamp(at.y(), inside.top(), std::max(inside.top(), inside.bottom() - size.height())));
    // A dark edge keeps it readable on a bright sky.
    for (const bool edge : {true, false})
    {
        QPen pen(edge ? QColor(0, 0, 0, 190) : look.colour, look.ring / (edge ? 4.0 : 9.0));
        if (!look.identified) pen.setDashPattern(edge ? QList<qreal>{1.4, 1.2} : QList<qreal>{3.2, 2.7});
        painter.setPen(pen);
        painter.drawEllipse(centre, look.ring, look.ring);
        const QPointF shift = edge ? QPointF(1, 1) : QPointF();
        painter.drawText(QRectF(at + shift, size + QSizeF(4, 0)), Qt::AlignLeft | Qt::AlignVCenter, look.name);
    }
    painter.restore();
}
