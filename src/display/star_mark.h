#pragma once

#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QString>
#include <QtGui/QColor>

class QPainter;

// Feature-144: the mark of the chosen star, in the preview and in the saved picture alike: a
// ring that leaves the star free, and its name. Dashed when the place is only calculated.
struct StarMarkLook
{
    QString name;
    bool identified{false};
    QColor colour{0x65, 0xe5, 0xff};
    double ring{16};  // Radius in units of the painter.
    double text{11};  // Height of the letters, in pixels of the painter.
};
// inside: where the name has to fit.
void paintStarMark(QPainter& painter, QPointF centre, const StarMarkLook& look, const QRectF& inside);
