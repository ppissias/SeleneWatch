#include "ui/polar_projection.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>

PolarProjection::PolarProjection(const PolarPlan& plan, QWidget* parent)
    : QWidget(parent), plan_(plan)
{
    setObjectName("polarProjection");
    setMinimumHeight(120);
    setMaximumHeight(180);
    setCursor(Qt::CrossCursor);
    setToolTip("Click near a star in the solved image. The overview shows its projected motion "
        "if you correct azimuth first, then altitude. The ring shows the model tolerance scale. "
        "Each new solve selects a fresh star near the centre.");
}

void PolarProjection::setField(const PolarCapture& capture, PolarCorrection correction)
{
    image_ = capture.preview;
    stars_ = capture.stars;
    shot_ = *capture.sample;
    correction_ = correction;
    frame_ = QRectF(QPointF(),QSizeF(capture.native));
    frame_.moveCenter({});
    for (auto& point : stars_) point += frame_.topLeft();
    select({});
}

void PolarProjection::select(QPointF near)
{
    path_.reset();
    if (!image_.isNull() && !stars_.empty() && !frame_.isEmpty())
    {
        const auto distance = [near](QPointF p) { return QLineF(p,near).length(); };
        star_ = *std::ranges::min_element(stars_,{},distance);
        path_ = polarPath(plan_,shot_,correction_,star_);
    }
    setVisible(path_.has_value());
    update();
}

void PolarProjection::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !displayed_.contains(event->position())) return;
    select((event->position()-displayed_.center())*(frame_.width()/displayed_.width()));
}

void PolarProjection::paintEvent(QPaintEvent*)
{
    if (!path_) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(),QColor("#101b2a"));
    const QColor az("#fabb64"), alt("#62e0df");
    const double half = width()/2.;
    const double distance = QLineF(star_,path_->target).length()/frame_.width();
    painter.setPen(Qt::white);
    painter.drawText(9,17,"Solved frame · Click a star");
    painter.drawText(int(half)+8,17,QString("Overview · %1 × frame width").arg(distance,0,'f',2));
    painter.setPen(az);
    painter.drawText(9,height()-7,"1  Azimuth");
    painter.setPen(alt);
    painter.drawText(half+8,height()-7,"2  Altitude → target");
    const auto view = [&](QRectF bounds, double origin, bool overview) {
        const QRectF box(origin+12,27,half-24,height()-55);
        const double scale = std::min(box.width()/bounds.width(),box.height()/bounds.height());
        auto map = [&](QPointF point) { return box.center() + (point-bounds.center())*scale; };
        const QRectF image(map(frame_.topLeft()),map(frame_.bottomRight()));
        painter.save();
        if (!overview)
        {
            displayed_ = image;
            painter.drawImage(image,image_);
        }
        painter.setPen(QColor("#adbac9"));
        painter.drawRect(image);
        if (!overview) painter.setClipRect(image);
        auto leg = [&](QPointF from, QPointF to, QColor colour) {
            QLineF line(map(from),map(to));
            if (line.length() < 1) return;
            painter.setPen(QPen(colour,2));
            painter.drawLine(line);
            if (!overview && !image.contains(line.p2()))
            {
                QPointF edge;
                for (auto side : {QLineF(image.topLeft(),image.topRight()),QLineF(image.topRight(),image.bottomRight()),
                         QLineF(image.bottomRight(),image.bottomLeft()),QLineF(image.bottomLeft(),image.topLeft())})
                    if (line.intersects(side,&edge) == QLineF::BoundedIntersection)
                    {
                        const QPointF d = line.unitVector().p2()-line.p1();
                        const QPointF normal(-d.y(),d.x());
                        painter.drawLine(edge,edge-d*9+normal*5);
                        painter.drawLine(edge,edge-d*9-normal*5);
                    }
            }
        };
        leg(star_,path_->azimuth,az);
        leg(path_->azimuth,path_->target,alt);
        painter.setPen(QPen(Qt::white,1.5));
        painter.drawEllipse(map(star_),4,4);
        painter.setPen(QPen(alt,2));
        painter.drawEllipse(map(path_->target),6,6);
        if (!overview)
        {
            const double radius = std::max(1.,2*correction_.modelRms)*60*scale/shot_.solution.arcsecPerPixel;
            painter.setPen(QPen(alt,1,Qt::DashLine));
            painter.drawEllipse(map(path_->target),radius,radius);
        }
        painter.restore();
    };
    view(frame_,0,false);
    QRectF bounds = frame_;
    for (auto point : {path_->azimuth,path_->target}) bounds |= QRectF(point,QSizeF(1,1));
    view(bounds,half,true);
}
