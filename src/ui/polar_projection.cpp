#include "ui/polar_projection.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
const QString kParagraph = "<p style='margin:0 0 7px 0'>";
const QColor kAzimuth("#fabb64"), kAltitude("#62e0df"), kText("#dfe7ef"), kFrame("#adbac9");

// The part of a line inside a rectangle, as fractions of its length. Empty when it passes by.
std::optional<std::pair<double,double>> inside(QLineF line, QRectF box)
{
    double from = 0, to = 1;
    const std::pair<double,double> sides[]{{-line.dx(),line.x1()-box.left()},{line.dx(),box.right()-line.x1()},
        {-line.dy(),line.y1()-box.top()},{line.dy(),box.bottom()-line.y1()}};
    for (const auto& [step, room] : sides)
    {
        if (step == 0 && room < 0) return {};
        if (step < 0) from = std::max(from,room/step);
        if (step > 0) to = std::min(to,room/step);
    }
    if (from >= to) return {};
    return std::pair{from,to};
}

QString turn(double arcmin, const char* positive, const char* negative, const char* knob, const QString& way)
{
    const int minutes = qRound(std::abs(arcmin));
    return minutes == 0 ? QString("<b>%1 is right.</b>").arg(knob)
        : QString("<b>%1 %2′:</b> %3").arg(arcmin > 0 ? positive : negative).arg(minutes).arg(way);
}
} // namespace

// The picture itself, or the map of the whole way.
class PolarProjection::View final : public QWidget
{
public:
    View(PolarProjection& owner, bool map) : owner_(owner), map_(map) {}

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (map_ || !owner_.path_ || event->button() != Qt::LeftButton || !shown_.contains(event->position())) return;
        owner_.select((event->position()-shown_.center())*(owner_.frame_.width()/shown_.width()));
    }
    void paintEvent(QPaintEvent*) override
    {
        const QRectF& frame = owner_.frame_;
        if (frame.isEmpty()) return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QRectF bounds = frame;
        if (map_ && owner_.path_)
            for (auto point : {owner_.path_->azimuth,owner_.path_->target}) bounds |= QRectF(point,QSizeF(1,1));
        const double edge = map_ ? 8 : 1; // Room for the ring.
        const QRectF room = QRectF(rect()).adjusted(edge,edge,-edge,-edge);
        const double scale = std::min(room.width()/bounds.width(),room.height()/bounds.height());
        const auto place = [&](QPointF point) { return room.center()+(point-bounds.center())*scale; };
        shown_ = QRectF(place(frame.topLeft()),place(frame.bottomRight()));
        if (!map_) painter.drawImage(shown_,owner_.image_);
        painter.setPen(kFrame);
        painter.drawRect(shown_);
        if (!owner_.path_) return;
        const auto& path = *owner_.path_;
        const QRectF limits = map_ ? QRectF(rect()) : shown_;
        painter.setClipRect(limits);
        auto font = painter.font();
        font.setBold(true);
        painter.setFont(font);
        leg(painter,{place(owner_.star_),place(path.azimuth)},limits,kAzimuth,"1");
        leg(painter,{place(path.azimuth),place(path.target)},limits,kAltitude,"2");
        painter.setPen(QPen(Qt::white,map_ ? 1.5 : 2));
        const double star = map_ ? 3 : 7;
        painter.drawEllipse(place(owner_.star_),star,star);
        // As large as the measurement is uncertain, and never too small to see.
        const double ring = std::max(map_ ? 5. : 11.,
            std::max(1.,2*owner_.correction_.modelRms)*60*scale/owner_.shot_.solution.arcsecPerPixel);
        painter.setPen(QPen(kAltitude,map_ ? 2 : 2.5));
        painter.drawEllipse(place(path.target),ring,ring);
    }

private:
    // A line with its number. Where it leaves the picture it has an arrow.
    void leg(QPainter& painter, QLineF line, QRectF limits, QColor colour, const QString& number) const
    {
        if (line.length() < 1) return;
        const auto part = inside(line,limits);
        if (!part) return;
        const QLineF seen(line.pointAt(part->first),line.pointAt(part->second));
        painter.setPen(QPen(colour,map_ ? 2 : 3));
        painter.drawLine(seen);
        if (map_) return;
        const QPointF ahead = line.unitVector().p2()-line.p1();
        const QPointF aside(-ahead.y(),ahead.x());
        if (part->second < 1)
        {
            painter.drawLine(seen.p2(),seen.p2()-ahead*14+aside*8);
            painter.drawLine(seen.p2(),seen.p2()-ahead*14-aside*8);
        }
        if (seen.length() < 36) return;
        QRectF badge(0,0,20,20);
        badge.moveCenter(seen.center());
        painter.setPen(Qt::NoPen);
        painter.setBrush(colour);
        painter.drawEllipse(badge);
        painter.setPen(QColor("#101b2a"));
        painter.drawText(badge,Qt::AlignCenter,number);
        painter.setBrush(Qt::NoBrush);
    }
    PolarProjection& owner_;
    const bool map_;
    QRectF shown_;
};

PolarProjection::PolarProjection(const PolarPlan& plan, QWidget* parent)
    : QWidget(parent), plan_(plan)
{
    setObjectName("polarProjection");
    setMinimumHeight(330);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    auto* row = new QHBoxLayout(this);
    row->setSpacing(14);
    picture_ = new View(*this,false);
    picture_->setObjectName("polarPicture");
    picture_->setMinimumSize(380,280);
    picture_->setCursor(Qt::CrossCursor);
    picture_->setToolTip("The last solved picture. It stands still until the next solve, which chooses a new star near the middle. "
        "Click another star to see its way. The ring is as large as the measurement is uncertain.");
    row->addWidget(picture_,1);
    auto* column = new QVBoxLayout;
    row->addLayout(column);
    const auto label = [&](const char* name) {
        auto* text = new QLabel;
        text->setObjectName(name);
        text->setTextFormat(Qt::RichText);
        text->setWordWrap(true);
        text->setFixedWidth(270);
        text->setStyleSheet(QString("color:%1;").arg(kText.name()));
        return text;
    };
    meaning_ = label("polarMeaning");
    meaning_->setAlignment(Qt::AlignTop);
    column->addWidget(meaning_,1);
    whole_ = label("polarWhole");
    column->addWidget(whole_);
    map_ = new View(*this,true);
    map_->setObjectName("polarMap");
    map_->setFixedSize(270,80);
    column->addWidget(map_);
}

void PolarProjection::setField(const PolarCapture& capture, PolarCorrection correction, bool directions)
{
    image_ = capture.preview;
    stars_ = capture.stars;
    shot_ = *capture.sample;
    correction_ = correction;
    frame_ = QRectF(QPointF(),QSizeF(capture.native));
    frame_.moveCenter({});
    for (auto& point : stars_) point += frame_.topLeft();
    setVisible(!image_.isNull() && !frame_.isEmpty());
    if (directions) select({});
    else hideDirections();
}

void PolarProjection::hideDirections()
{
    path_.reset();
    explain();
}

void PolarProjection::select(QPointF near)
{
    path_.reset();
    if (!stars_.empty())
    {
        const auto distance = [near](QPointF p) { return QLineF(p,near).length(); };
        star_ = *std::ranges::min_element(stars_,{},distance);
        path_ = polarPath(plan_,shot_,correction_,star_);
    }
    explain();
}

void PolarProjection::explain()
{
    const auto numbered = [](const QColor& colour, int number, const QString& text) {
        return kParagraph+QString("<b style='color:%1'>%2</b>&nbsp; %3</p>").arg(colour.name()).arg(number).arg(text);
    };
    meaning_->setText(!path_ ? QString("The way of the stars appears with the next good solve.")
        : kParagraph+"<b>The way of a star while you turn the knobs</b></p>"
        +kParagraph+"The white circle marks a star. You need not click anything; a click chooses another star.</p>"
        +numbered(kAzimuth,1,turn(correction_.east,"Turn east","Turn west","Azimuth","the stars move along the orange line."))
        +numbered(kAltitude,2,turn(correction_.raise,"Raise","Lower","Altitude","they move along the blue line."))
        +kParagraph+"When the star is in the blue ring, the mount is aligned.</p>");
    const double pictures = path_ ? QLineF(star_,path_->target).length()/frame_.width() : 0;
    whole_->setText(!path_ ? QString() : pictures < 0.95 ? QString("The same way as a small map:")
        : QString("An arrow at the edge: the way goes on outside. All of it, %1 pictures long:").arg(pictures,0,'f',1));
    map_->setVisible(path_.has_value());
    picture_->update();
    map_->update();
}

void PolarProjection::paintEvent(QPaintEvent*)
{
    QPainter(this).fillRect(rect(),QColor("#101b2a"));
}
