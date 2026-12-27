#include "ui/polar_guide_dialog.h"
#include "ui/polar_visuals.h"

#include <QtCore/QTimer>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <array>
#include <cmath>
#include <numbers>

namespace {

struct GuideStep
{
    const char* heading;
    const char* text;
};

// The method is plate solving at three right ascension positions. It does
// not time star drift.
constexpr std::array<GuideStep,PolarGuideDialog::kSteps> kGuide{{
    {"1 · Start at home",
     "Set the counterweight bar hanging straight down with the telescope pointing at the %1 celestial pole. "
     "Rough alignment by eye is enough: up to 15° off. SeleneWatch checks this position before the first move, and you approve it."},
    {"2 · Turn in RA only, to views 1, 2 and 3",
     "The mount moves from home to view 1. It then turns only the right ascension (RA) axis, by the same angle each "
     "time, to views 2 and 3. Declination stays fixed, so the three views lie on a circle around the mount's axis. "
     "The numbers are the numbered circles on the sky chart."},
    {"3 · At each view: settle, take an image, plate-solve",
     "The mount settles, the camera takes an image, and the plate solver matches its stars with a catalogue on your PC. "
     "That gives the exact sky position of the image centre. You approve each slew, and STOP is always available."},
    {"4 · The circle's centre is the mount's axis",
     "The three solved centres lie on a circle. Its centre is where the mount's polar axis points. The celestial pole "
     "is beside it: the gap between them is the polar alignment error, split into altitude (up or down) and azimuth "
     "(left or right)."},
    {"5 · Turn the knobs until it says Within goal",
     "No more slews. Turn the altitude and azimuth knobs on the mount base, one at a time. SeleneWatch keeps taking "
     "and solving images, so the gap and the numbers shrink as you turn. Stop when the window shows Within goal in green. "
     "If the mount is more than 5° off, there is a step before this one: after view 2 the window tells you how to turn the "
     "whole tripod. Then you measure again."},
}};

QPointF along(QPointF centre, double radius, double degrees)
{
    const double a = degrees*std::numbers::pi/180;
    return centre+QPointF(std::cos(a),std::sin(a))*radius;
}

} // namespace

// Draws one step on a 560 × 300 design canvas scaled to the widget. phase
// runs from 0 to 1 while playing; 1 shows the finished picture.
class PolarGuidePicture final : public QWidget
{
public:
    explicit PolarGuidePicture(bool north) : north_(north)
    {
        setObjectName("polarGuidePicture");
        setMinimumSize(560,300);
    }
    int step = 0;
    double phase = 1;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),QColor("#101a28"));
        const double scale = std::min(width()/560.,height()/300.);
        p.translate((width()-560*scale)/2,(height()-300*scale)/2);
        p.scale(scale,scale);
        p.setPen(QColor("#caddf1"));
        if (step == 0) return home(p);
        compass(p);
        if (step == 1) return turns(p);
        if (step == 2) return solve(p);
        if (step == 3) return axis(p);
        adjust(p);
    }

private:
    // Facing the pole, west is on the left in the north and on the right in the south.
    double west() const { return north_ ? -1 : 1; }
    QPointF axisPoint() const { return {300,165}; }
    QPointF polePoint() const { return axisPoint()+QPointF(40*west(),-28); }
    QPointF view(int i) const { return along(axisPoint(),110,(north_ ? 200 : -20)+i*40*(north_ ? 1 : -1)); }
    static QColor field() { return QColor("#78e4d6"); }

    void compass(QPainter& p) const
    {
        p.setPen(QColor("#8a9bb0"));
        p.drawText(QRectF(8,140,30,20),Qt::AlignLeft,north_ ? "W" : "E");
        p.drawText(QRectF(522,140,30,20),Qt::AlignRight,north_ ? "E" : "W");
        p.drawText(QRectF(8,276,544,20),Qt::AlignCenter,
            QString("Looking at the sky toward the %1 celestial pole").arg(north_ ? "north" : "south"));
    }

    void pole(QPainter& p, QPointF at) const
    {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ffcf66"));
        QPainterPath star;
        for (int i = 0; i < 10; ++i)
        {
            const auto point = along(at,i % 2 ? 3.5 : 9,-90+i*36);
            i ? star.lineTo(point) : star.moveTo(point);
        }
        star.closeSubpath();
        p.drawPath(star);
        p.setPen(QColor("#ffcf66"));
        p.drawText(QRectF(at.x()-70,at.y()-30,140,18),Qt::AlignCenter,"Celestial pole");
    }

    void frame(QPainter& p, QPointF at, QString label, QColor colour, bool filled = true) const
    {
        const QRectF box(at.x()-15,at.y()-11,30,22);
        p.setPen(QPen(colour,2));
        p.setBrush(filled ? QBrush(QColor(colour.red(),colour.green(),colour.blue(),70)) : QBrush(Qt::NoBrush));
        p.drawRoundedRect(box,4,4);
        p.setPen(QColor("#ffffff"));
        p.drawText(box,Qt::AlignCenter,label);
    }

    void circle(QPainter& p, double portion, Qt::PenStyle style) const
    {
        p.setPen(QPen(QColor("#5f87b3"),1.5,style));
        p.setBrush(Qt::NoBrush);
        const QRectF box(axisPoint()-QPointF(110,110),QSizeF(220,220));
        p.drawArc(box,0,int(-portion*360*16));
    }

    void home(QPainter& p) const
    {
        QPalette light = palette();
        light.setColor(QPalette::WindowText,QColor("#caddf1"));
        light.setColor(QPalette::Button,QColor("#2a3a50"));
        light.setColor(QPalette::Mid,QColor("#7d8fa6"));
        drawPoleHome(p,QRectF(10,30,270,210),north_ ? 45 : -45,light);
        p.setPen(QColor("#caddf1"));
        p.drawText(QRectF(10,250,270,20),Qt::AlignCenter,"Side view: counterweight down, tube along the axis");
        p.setPen(QPen(QColor("#5f87b3"),1,Qt::DashLine));
        p.drawLine(QPointF(290,30),QPointF(290,270));
        const QPointF centre(425,150);
        pole(p,centre+QPointF(0,-4));
        frame(p,centre+QPointF(6,6),"",QColor("#d5def0"),false);
        p.setPen(QColor("#caddf1"));
        p.drawText(QRectF(300,200,250,40),Qt::AlignCenter|Qt::TextWordWrap,
            "Sky view: the telescope starts near the pole");
    }

    void turns(QPainter& p) const
    {
        circle(p,1,Qt::DashLine);
        frame(p,axisPoint(),"",QColor("#d5def0"),false);
        p.setPen(QColor("#d5def0"));
        p.drawText(QRectF(axisPoint().x()-40,axisPoint().y()+14,80,18),Qt::AlignCenter,"Home");
        p.setPen(QPen(QColor("#d5def0"),1.2,Qt::DashLine));
        p.drawLine(axisPoint(),view(0));
        for (int i = 0; i < 3; ++i) frame(p,view(i),QString::number(i+1),field());
        // The RA turns follow the circle from view 1 to view 3.
        p.setPen(QPen(field(),3));
        p.setBrush(Qt::NoBrush);
        const QRectF box(axisPoint()-QPointF(110,110),QSizeF(220,220));
        p.drawArc(box,(north_ ? -200 : 20)*16,(north_ ? -80 : 80)*16);
        p.setPen(QColor("#caddf1"));
        const auto mid = along(axisPoint(),142,(north_ ? 240 : -60));
        p.drawText(QRectF(mid.x()-55,mid.y()-10,110,20),Qt::AlignCenter,"RA turns");
        // The moving frame: home to view 1, then two equal RA turns.
        QPointF at;
        if (phase < 1/3.) at = axisPoint()+(view(0)-axisPoint())*(phase*3);
        else
        {
            const double turn = std::min(1.,(phase-1/3.)*1.5);
            at = along(axisPoint(),110,(north_ ? 200 : -20)+turn*80*(north_ ? 1 : -1));
        }
        if (phase < 1) frame(p,at,"",QColor("#ffffff"),false);
        p.drawText(QRectF(330,20,220,60),Qt::AlignRight|Qt::TextWordWrap,"Declination stays fixed:\nthe views share one circle");
    }

    void solve(QPainter& p) const
    {
        const QRectF image(40,40,270,200);
        p.setPen(QPen(field(),2));
        p.setBrush(QColor("#0a121d"));
        p.drawRect(image);
        static constexpr std::array<std::array<int,3>,16> stars{{
            {62,58,2},{110,180,3},{150,90,2},{220,70,4},{260,200,2},{90,120,2},{190,150,3},{280,110,2},
            {75,215,2},{235,225,3},{170,60,2},{130,140,2},{290,60,3},{205,195,2},{60,170,2},{250,150,2}}};
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ffffff"));
        for (const auto& s : stars) p.drawEllipse(QPointF(s[0]+10,s[1]),s[2],s[2]);
        p.setPen(QPen(QColor("#ffcf66"),1));
        const auto centre = image.center();
        p.drawLine(centre-QPointF(10,0),centre+QPointF(10,0));
        p.drawLine(centre-QPointF(0,10),centre+QPointF(0,10));
        const std::array<std::pair<PolarStage,const char*>,3> chips{{
            {PolarStage::Moving,"Settle"},{PolarStage::Imaging,"Take image"},{PolarStage::Solving,"Plate solve"}}};
        for (int i = 0; i < 3; ++i)
        {
            const bool done = phase >= (i+1)/3.;
            const bool active = !done && phase >= i/3.;
            const QRectF chip(345,55+i*55,170,40);
            auto colour = polarStageColour(chips[i].first);
            if (!done && !active) colour = colour.darker(220);
            p.setPen(Qt::NoPen);
            p.setBrush(colour);
            p.drawRoundedRect(chip,6,6);
            p.setPen(Qt::white);
            p.drawText(chip,Qt::AlignCenter,QString(done ? "✓  " : active ? "▶  " : "")+chips[i].second);
        }
        p.setPen(QColor("#caddf1"));
        if (phase >= 1)
            p.drawText(QRectF(40,244,500,22),Qt::AlignLeft,"Solved: the exact sky position of the centre (+)");
    }

    void axis(QPainter& p) const
    {
        circle(p,std::clamp(phase*1.4,0.,1.),Qt::SolidLine);
        for (int i = 0; i < 3; ++i)
        {
            p.setPen(Qt::NoPen);
            p.setBrush(field());
            p.drawEllipse(view(i),6,6);
            p.setPen(field());
            p.drawText(QRectF(view(i).x()-40,view(i).y()+8,80,18),Qt::AlignCenter,QString("Solve %1").arg(i+1));
        }
        if (phase < 0.7) return;
        cross(p,axisPoint(),"Mount axis");
        pole(p,polePoint());
        gap(p,axisPoint());
    }

    void cross(QPainter& p, QPointF at, QString label) const
    {
        p.setPen(QPen(QColor("#94caff"),2.5));
        p.drawLine(at-QPointF(8,8),at+QPointF(8,8));
        p.drawLine(at-QPointF(8,-8),at+QPointF(8,-8));
        p.drawText(QRectF(at.x()-60,at.y()+12,120,18),Qt::AlignCenter,label);
    }

    void gap(QPainter& p, QPointF from) const
    {
        const auto to = polePoint();
        if (std::hypot(to.x()-from.x(),to.y()-from.y()) < 4) return;
        p.setPen(QPen(polarStageColour(PolarStage::Attention).lighter(130),2.5));
        p.drawLine(from,to);
        p.setPen(QPen(QColor("#caddf1"),1,Qt::DotLine));
        p.drawLine(from,QPointF(from.x(),to.y()));
        p.drawLine(QPointF(from.x(),to.y()),to);
        p.setPen(QColor("#ff948f"));
        // Label beside the gap, on the side away from the dotted components.
        const QPointF gapLine(to.x()-from.x(),to.y()-from.y());
        QPointF normal(gapLine.y(),-gapLine.x());
        normal /= std::hypot(normal.x(),normal.y());
        const auto middle = (from+to)/2;
        const QPointF corner(from.x()-middle.x(),to.y()-middle.y());
        if (normal.x()*corner.x()+normal.y()*corner.y() > 0) normal = -normal;
        const auto label = middle+normal*14;
        const bool left = normal.x() < 0;
        p.drawText(QRectF(left ? label.x()-100 : label.x(),label.y()-2,100,18),
            (left ? Qt::AlignRight : Qt::AlignLeft)|Qt::AlignTop,"Polar error");
    }

    void adjust(QPainter& p) const
    {
        circle(p,1,Qt::DotLine);
        const double done = std::clamp(phase*1.15,0.,1.);
        const auto at = axisPoint()+(polePoint()-axisPoint())*(done*0.93);
        pole(p,polePoint());
        cross(p,at,"Mount axis");
        gap(p,at);
        const QRectF box(345,195,190,46);
        const bool within = done >= 0.9;
        p.setPen(Qt::NoPen);
        p.setBrush(polarStageColour(within ? PolarStage::Adjust : PolarStage::Measuring));
        p.drawRoundedRect(box,6,6);
        p.setPen(Qt::white);
        const int raise = qRound(27*(1-done*0.93)), turn = qRound(42*(1-done*0.93));
        p.drawText(box,Qt::AlignCenter,within ? "✓  Within goal"
            : QString("Raise %1′ · Turn west %2′").arg(raise).arg(turn));
        p.setPen(QColor("#caddf1"));
        p.drawText(QRectF(345,30,200,90),Qt::AlignLeft|Qt::TextWordWrap,
            "Altitude knob: up or down\nAzimuth knobs: left or right\nThe gap shrinks with each fresh solve");
    }

    bool north_;
};

PolarGuideDialog::PolarGuideDialog(double latitude, QWidget* parent) : QDialog(parent), north_(latitude >= 0)
{
    setObjectName("polarGuide");
    setWindowTitle("How polar alignment works");
    auto* layout = new QVBoxLayout(this);
    heading_ = new QLabel;
    heading_->setObjectName("polarGuideHeading");
    auto font = heading_->font();
    font.setPointSizeF(font.pointSizeF()*1.35);
    font.setBold(true);
    heading_->setFont(font);
    layout->addWidget(heading_);
    picture_ = new PolarGuidePicture(north_);
    layout->addWidget(picture_,1);
    text_ = new QLabel;
    text_->setObjectName("polarGuideText");
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::PlainText);
    text_->setMinimumHeight(text_->fontMetrics().lineSpacing()*3);
    layout->addWidget(text_);
    auto* method = new QLabel("SeleneWatch measures the axis by plate solving star fields at three RA positions. "
        "It does not time star drift, and the pole itself may be hidden.");
    method->setWordWrap(true);
    method->setStyleSheet("color: palette(mid);");
    layout->addWidget(method);
    auto* buttons = new QHBoxLayout;
    counter_ = new QLabel;
    counter_->setObjectName("polarGuideCounter");
    back_ = new QPushButton("◀  Back");
    back_->setObjectName("polarGuideBack");
    play_ = new QPushButton;
    play_->setObjectName("polarGuidePlay");
    next_ = new QPushButton("Next  ▶");
    next_->setObjectName("polarGuideNext");
    auto* close = new QPushButton("Close");
    buttons->addWidget(counter_);
    buttons->addStretch();
    for (auto* button : {back_,play_,next_,close})
    {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    layout->addLayout(buttons);
    timer_ = new QTimer(this);
    timer_->setInterval(40);
    connect(timer_,&QTimer::timeout,this,&PolarGuideDialog::tick);
    connect(back_,&QPushButton::clicked,this,[this] { timer_->stop(); showStep(step_-1); });
    connect(next_,&QPushButton::clicked,this,[this] { timer_->stop(); showStep(step_+1); });
    connect(play_,&QPushButton::clicked,this,[this] {
        if (timer_->isActive()) timer_->stop();
        else
        {
            if (step_ == kSteps-1 && picture_->phase >= 1) step_ = 0;
            timer_->start();
            hold_ = 0;
            picture_->phase = 0;
        }
        showStep(step_);
    });
    connect(close,&QPushButton::clicked,this,&QDialog::accept);
    resize(640,560);
    showStep(0);
}

void PolarGuideDialog::showStep(int step)
{
    step_ = std::clamp(step,0,kSteps-1);
    if (!timer_->isActive()) picture_->phase = 1;
    picture_->step = step_;
    picture_->update();
    heading_->setText(kGuide[step_].heading);
    const QString text = kGuide[step_].text;
    text_->setText(text.contains("%1") ? text.arg(north_ ? "north" : "south") : text);
    counter_->setText(QString("Step %1 of %2").arg(step_+1).arg(kSteps));
    back_->setEnabled(step_ > 0);
    next_->setEnabled(step_ < kSteps-1);
    play_->setText(timer_->isActive() ? "❚❚  Pause" : "▶  Play");
}

void PolarGuideDialog::tick()
{
    if (picture_->phase < 1)
    {
        picture_->phase = std::min(1.,picture_->phase+0.0125);
        picture_->update();
        return;
    }
    // Hold the finished picture for a second, then move on.
    if (++hold_ < 25) return;
    hold_ = 0;
    if (step_ == kSteps-1)
    {
        timer_->stop();
        return showStep(step_);
    }
    picture_->phase = 0;
    showStep(step_+1);
}
