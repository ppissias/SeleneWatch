#include "ui/widgets/clip_timeline.h"
#include "ui/widgets/theme.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPolygonF>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kHandleRadius = 6.0;
constexpr double kHandleHitPx = 10.0;
constexpr double kCurrentTriangleHalfWidth = 4.0;
constexpr double kCurrentTriangleHeight = 6.0;
constexpr double kCurrentTriangleHitPx = 7.0;
} // namespace

ClipTimeline::ClipTimeline(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(38);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Drag the two handles to set the GIF start and end frames. Click or drag on the bar to seek.");
}

QRectF ClipTimeline::timelineRect() const
{
    return QRectF(rect()).adjusted(12, 6, -12, -6);
}

void ClipTimeline::setFrameCount(int count)
{
    const int clamped = std::max(0, count);
    const bool wasEmpty = frameCount_ <= 0;
    frameCount_ = clamped;
    if (frameCount_ <= 0)
    {
        current_ = 0;
        rangeFirst_ = 0;
        rangeLast_ = -1;
    }
    else if (wasEmpty)
    {
        current_ = 0;
        rangeFirst_ = 0;
        rangeLast_ = frameCount_ - 1;
    }
    else
    {
        current_ = std::clamp(current_, 0, frameCount_ - 1);
        rangeFirst_ = std::clamp(rangeFirst_, 0, frameCount_ - 1);
        rangeLast_ = std::clamp(rangeLast_, rangeFirst_, frameCount_ - 1);
    }
    update();
}

void ClipTimeline::setCurrent(int frame)
{
    if (frameCount_ <= 0) return;
    const int clamped = std::clamp(frame, 0, frameCount_ - 1);
    if (current_ == clamped) return;
    current_ = clamped;
    update();
    emit currentChanged(current_);
}

void ClipTimeline::setRange(int first, int last)
{
    if (frameCount_ <= 0) return;
    int a = std::clamp(first, 0, frameCount_ - 1);
    int b = std::clamp(last, 0, frameCount_ - 1);
    if (a > b) std::swap(a, b);
    if (a == rangeFirst_ && b == rangeLast_) return;
    rangeFirst_ = a;
    rangeLast_ = b;
    update();
    emit rangeChanged(rangeFirst_, rangeLast_);
}

double ClipTimeline::xForFrame(int frame) const
{
    const QRectF track = timelineRect();
    if (frameCount_ <= 1) return track.center().x();
    return track.left() + track.width() * std::clamp(frame, 0, frameCount_ - 1)
        / static_cast<double>(frameCount_ - 1);
}

int ClipTimeline::frameAtX(double x) const
{
    if (frameCount_ <= 1) return 0;
    const QRectF track = timelineRect();
    if (track.width() <= 0.0) return 0;
    const double fraction = std::clamp((x - track.left()) / track.width(), 0.0, 1.0);
    return std::clamp(static_cast<int>(std::lround(fraction * (frameCount_ - 1))), 0, frameCount_ - 1);
}

void ClipTimeline::dragTo(double x)
{
    if (frameCount_ <= 0) return;
    const int frame = frameAtX(x);
    if (drag_ == Drag::Current)
    {
        setCurrent(frame);
    }
    else if (drag_ == Drag::Start)
    {
        const int first = std::min(frame, rangeLast_);
        if (first != rangeFirst_)
        {
            rangeFirst_ = first;
            update();
            emit rangeChanged(rangeFirst_, rangeLast_);
        }
    }
    else if (drag_ == Drag::End)
    {
        const int last = std::max(frame, rangeFirst_);
        if (last != rangeLast_)
        {
            rangeLast_ = last;
            update();
            emit rangeChanged(rangeFirst_, rangeLast_);
        }
    }
}

void ClipTimeline::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || frameCount_ <= 0)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    const QRectF track = timelineRect();
    if (!QRectF(rect()).contains(event->position())) return;
    const double x = event->position().x();
    const double y = event->position().y();
    const double currentX = xForFrame(current_);
    // Clicking directly on the current-frame triangle selects the playback marker
    // even when a range handle is at the same frame.
    if (std::abs(x - currentX) <= kCurrentTriangleHitPx
        && y <= track.top() + kCurrentTriangleHeight + 0.5)
    {
        drag_ = Drag::Current;
        return;
    }
    const double startX = xForFrame(rangeFirst_);
    const double endX = xForFrame(rangeLast_);
    const double startDist = std::abs(x - startX);
    const double endDist = std::abs(x - endX);
    if (std::min(startDist, endDist) <= kHandleHitPx && std::abs(y - track.center().y()) <= 16.0)
    {
        if (rangeFirst_ == rangeLast_)
            drag_ = x >= startX ? Drag::End : Drag::Start;
        else
            drag_ = startDist <= endDist ? Drag::Start : Drag::End;
        return;
    }
    drag_ = Drag::Current;
    dragTo(x);
}

void ClipTimeline::mouseMoveEvent(QMouseEvent* event)
{
    if (drag_ != Drag::None)
    {
        dragTo(event->position().x());
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ClipTimeline::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) drag_ = Drag::None;
    QWidget::mouseReleaseEvent(event);
}

void ClipTimeline::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool nightRed = currentUiTheme() == UiTheme::NightRed;
    const QColor background = nightRed ? QColor("#0b0202") : QColor("#151c27");
    const QColor trackColour = nightRed ? QColor("#4d1414") : QColor("#354657");
    const QColor accent = nightRed ? QColor("#ff7070") : QColor("#86e0c4");
    const QColor handleColour = nightRed ? QColor("#e65555") : QColor("#ffd166");
    const QColor currentColour = nightRed ? QColor("#e65555") : QColor("#dbe4ed");
    const QColor text = nightRed ? QColor("#e65555") : QColor("#afc3ca");
    painter.fillRect(rect(), background);
    const QRectF track = timelineRect();
    if (frameCount_ <= 0 || track.width() <= 0.0)
    {
        painter.setPen(text);
        painter.drawText(rect(), Qt::AlignCenter, "No frames");
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double centreY = track.center().y();
    painter.setPen(Qt::NoPen);
    painter.setBrush(trackColour);
    painter.drawRoundedRect(QRectF(track.left(), centreY - 3.0, track.width(), 6.0), 3.0, 3.0);
    const double startX = xForFrame(rangeFirst_);
    const double endX = xForFrame(rangeLast_);
    if (rangeLast_ >= rangeFirst_)
    {
        QColor fill = accent;
        fill.setAlpha(120);
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(std::min(startX, endX), centreY - 3.0,
            std::max(2.0, std::abs(endX - startX)), 6.0), 3.0, 3.0);
    }
    const double currentX = xForFrame(current_);
    painter.setPen(QPen(currentColour, 1.5));
    painter.drawLine(QPointF(currentX, track.top()), QPointF(currentX, track.bottom()));
    painter.setBrush(currentColour);
    const QPolygonF marker({QPointF(currentX - kCurrentTriangleHalfWidth, track.top()),
        QPointF(currentX + kCurrentTriangleHalfWidth, track.top()),
        QPointF(currentX, track.top() + kCurrentTriangleHeight)});
    painter.drawPolygon(marker);
    painter.setPen(QPen(background, 1.5));
    painter.setBrush(accent);
    painter.drawEllipse(QPointF(startX, centreY), kHandleRadius, kHandleRadius);
    painter.setBrush(handleColour);
    painter.drawEllipse(QPointF(endX, centreY), kHandleRadius, kHandleRadius);
    painter.setRenderHint(QPainter::Antialiasing, false);
}
