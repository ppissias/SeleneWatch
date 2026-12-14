#include "ui/polar_visuals.h"

#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>
#include <numbers>

QColor polarStageColour(PolarStage stage)
{
    switch (stage)
    {
    case PolarStage::Moving: return QColor("#2f6fbf");
    case PolarStage::Imaging: return QColor("#b8741a");
    case PolarStage::Solving: return QColor("#7b4fb8");
    case PolarStage::Measuring: return QColor("#1f8a80");
    case PolarStage::Adjust: return QColor("#2e8540");
    case PolarStage::Attention: return QColor("#c0392b");
    case PolarStage::Waiting: break;
    }
    return QColor("#5b6675");
}

QLabel* makePolarBanner(const char* objectName)
{
    auto* banner = new QLabel;
    banner->setObjectName(objectName);
    banner->setTextFormat(Qt::PlainText);
    banner->setWordWrap(true);
    banner->setMinimumHeight(46);
    auto font = banner->font();
    font.setPointSizeF(font.pointSizeF()*1.45);
    font.setBold(true);
    banner->setFont(font);
    return banner;
}

void showPolarStage(QLabel* banner, PolarStage stage, const QString& text)
{
    banner->setText(text);
    banner->setStyleSheet(QString("QLabel { background: %1; color: white; border-radius: 6px; padding: 8px 12px; }")
        .arg(polarStageColour(stage).name()));
    banner->setProperty("stage",int(stage));
}

QString polarProgressText(int views, int current, bool fromHome)
{
    QStringList names{"Home"};
    for (int i = 1; i <= views; ++i) names << QString("View %1").arg(i);
    names << "Adjust";
    QStringList parts;
    for (int i = 0; i < int(names.size()); ++i)
    {
        if (i == 0 && !fromHome)
            parts << "<span style='color:#8a94a3'><s>Home</s></span>";
        else if (i < current)
            parts << QString("<span style='color:%1'>✓ %2</span>").arg(polarStageColour(PolarStage::Adjust).name(),names[i]);
        else if (i == current)
            parts << QString("<b>▶ %1</b>").arg(names[i]);
        else
            parts << QString("<span style='color:#8a94a3'>%1</span>").arg(names[i]);
    }
    return parts.join("&nbsp;&nbsp;→&nbsp;&nbsp;");
}

PoleHomePicture::PoleHomePicture(double latitude, QWidget* parent) : QWidget(parent), latitude_(latitude)
{
    setObjectName("poleHomePicture");
    setFixedSize(170,130);
    setToolTip(QString("Pole home seen from the side. The polar axis rises %1° toward the %2 celestial pole. "
        "The counterweight bar hangs down and the telescope points along the polar axis.")
        .arg(std::abs(latitude_),0,'f',0).arg(latitude_ >= 0 ? "north" : "south"));
}

void PoleHomePicture::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    drawPoleHome(painter,rect(),latitude_,palette());
}

void drawPoleHome(QPainter& painter, const QRectF& area, double latitude, const QPalette& palette)
{
    // Designed on a 170 × 130 canvas and scaled to the area.
    constexpr double width = 170, height = 130;
    painter.save();
    painter.translate(area.topLeft());
    const double scale = std::min(area.width()/width,area.height()/height);
    painter.translate((area.width()-width*scale)/2,(area.height()-height*scale)/2);
    painter.scale(scale,scale);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto ink = palette.color(QPalette::WindowText);
    const double angle = std::clamp(std::abs(latitude),5.,85.)*std::numbers::pi/180;
    // Screen y points down. u runs up the polar axis toward the pole;
    // d is the perpendicular that hangs below it (the counterweight bar).
    const QPointF u(std::cos(angle),-std::sin(angle)), d(std::sin(angle),std::cos(angle));
    const double ground = height-12;
    const QPointF pivot(60,ground-36);
    const auto head = pivot+u*20, saddle = head-d*12;
    painter.setPen(QPen(ink,1.5));
    painter.drawLine(QPointF(4,ground),QPointF(width-4,ground));
    for (double foot : {38.,60.,82.}) painter.drawLine(pivot+QPointF(0,4),QPointF(foot,ground));
    painter.setPen(QPen(ink,7,Qt::SolidLine,Qt::RoundCap));
    painter.drawLine(pivot-u*8,head);
    painter.setPen(QPen(ink,2.5));
    painter.drawLine(saddle,head+d*30);
    painter.setBrush(palette.color(QPalette::Mid));
    painter.drawEllipse(head+d*30,7,7);
    const double reach = std::min((width-12-saddle.x())/u.x(),(saddle.y()-12)/-u.y());
    const auto pole = saddle+u*reach;
    painter.setPen(QPen(ink,1,Qt::DashLine));
    painter.drawLine(saddle+u*40,pole);
    painter.save();
    painter.translate(saddle);
    painter.rotate(-angle*180/std::numbers::pi);
    painter.setPen(QPen(ink,1.5));
    painter.setBrush(palette.color(QPalette::Button));
    painter.drawRoundedRect(QRectF(-30,-7,70,14),3,3);
    painter.restore();
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#e6b422"));
    painter.drawEllipse(pole,4,4);
    painter.setPen(ink);
    painter.drawText(QRectF(pole.x()-60,pole.y()-6,54,14),Qt::AlignRight|Qt::AlignVCenter,"Pole");
    painter.drawText(QRectF(width-30,ground-16,26,14),Qt::AlignRight,latitude >= 0 ? "N" : "S");
    painter.restore();
}
