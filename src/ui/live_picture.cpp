#include "ui/live_picture.h"

#include "detection/detection_result.h"
#include "display/preview_image.h"

#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kLongestSide = 1540;
constexpr int kLeft = 52, kTop = 26;

int sampleAt(const Frame& frame, size_t index)
{
    if (frame.format != PixelFormat::Mono16) return frame.data[index];
    const int word = frame.data[2 * index] | frame.data[2 * index + 1] << 8;
    return (word >> frameBitShift(frame)) & frameMaxCode(frame);
}

// The levels at the shares low and high of the region's sorted samples below limit.
std::pair<double, double> levels(const Frame& frame, const QRect& region, double limit, double low, double high)
{
    const int channels = frame.format == PixelFormat::RGB888 ? 3 : 1;
    const double maxCode = frameMaxCode(frame);
    const int step = std::max(1, static_cast<int>(std::sqrt(region.width() * double(region.height()) / 200000)));
    std::vector<int> values;
    for (int y = region.top(); y <= region.bottom(); y += step)
        for (int x = region.left(); x <= region.right(); x += step)
            if (const int value = sampleAt(frame, (static_cast<size_t>(y) * frame.width + x) * channels); value < limit * maxCode)
                values.push_back(value);
    if (values.size() < 100) return {0, 1};
    const auto at = [&](double share) {
        const auto place = values.begin() + static_cast<ptrdiff_t>(share * double(values.size() - 1));
        std::nth_element(values.begin(), place, values.end());
        return *place / maxCode;
    };
    const double black = at(low), white = at(high);
    return {black, std::max(white, black + 2 / maxCode)};
}

double tickStep(double span)
{
    for (const int step : {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000})
        if (span / step <= 14) return step;
    return 2000;
}

} // namespace

FramePtr meanFrame(const std::vector<FramePtr>& frames)
{
    if (frames.empty()) return {};
    const Frame& last = *frames.back();
    if (frames.size() == 1 || last.format == PixelFormat::RGB888) return frames.back();
    const size_t pixels = static_cast<size_t>(last.width) * last.height;
    std::vector<uint32_t> sum(pixels, 0);
    for (const FramePtr& frame : frames)
        for (size_t i = 0; i < pixels; ++i) sum[i] += static_cast<uint32_t>(sampleAt(*frame, i));
    auto mean = std::make_shared<Frame>();
    static_cast<FrameInfo&>(*mean) = last;
    mean->format = PixelFormat::Mono16;
    mean->significantBits = 16;
    mean->alignment = BitAlignment::Low;
    mean->data.resize(pixels * 2);
    const double scale = 65535.0 / frameMaxCode(last) / double(frames.size());
    for (size_t i = 0; i < pixels; ++i)
    {
        const auto word = static_cast<uint16_t>(std::lround(sum[i] * scale));
        mean->data[2 * i] = static_cast<uint8_t>(word & 0xFF);
        mean->data[2 * i + 1] = static_cast<uint8_t>(word >> 8);
    }
    return mean;
}

LivePicture drawLivePicture(const Frame& frame, const LivePictureRequest& request)
{
    LivePicture out;
    const QRect whole(0, 0, frame.width, frame.height);
    out.region = request.region.isEmpty() ? whole : request.region.intersected(whole);
    if (request.stretch == LivePictureRequest::Stretch::Ground)
        std::tie(out.black, out.white) = levels(frame, out.region, 0.4, 0.005, 0.99);
    else if (request.stretch == LivePictureRequest::Stretch::Sunlit)
        out.white = levels(frame, out.region, 2, 0, 0.9995).second;
    DisplaySettings display;
    display.mode = DisplayMode::Window;
    display.black = out.black;
    display.white = std::min(1.0, out.white);
    QImage picture = frameToPreviewImage(frame, display).copy(out.region);

    if (request.showExcluded && request.excluded && request.excluded->width == frame.width && request.excluded->height == frame.height)
    {
        picture = picture.convertToFormat(QImage::Format_RGB32);
        size_t excluded = 0;
        for (int y = 0; y < picture.height(); ++y)
        {
            auto* row = reinterpret_cast<QRgb*>(picture.scanLine(y));
            const float* map = request.excluded->values.data()
                + static_cast<size_t>(y + out.region.y()) * frame.width + out.region.x();
            for (int x = 0; x < picture.width(); ++x)
            {
                if (map[x] < 0.75F) continue;
                ++excluded;
                if ((x + y) % 8 < 2) row[x] = qRgb((qRed(row[x]) + 2 * 255) / 3, qGreen(row[x]) / 2, qBlue(row[x]) / 2);
            }
        }
        out.excludedShare = double(excluded) / (double(picture.width()) * picture.height());
    }

    // Small regions are enlarged by whole numbers, so that single pixels can be seen.
    const int longest = std::max(out.region.width(), out.region.height());
    const int enlarge = std::clamp(960 / longest, 1, 8);
    out.pixelsPerFramePixel = longest > kLongestSide ? double(kLongestSide) / longest : enlarge;
    const QSize size(std::max(1, static_cast<int>(std::lround(out.region.width() * out.pixelsPerFramePixel))),
        std::max(1, static_cast<int>(std::lround(out.region.height() * out.pixelsPerFramePixel))));
    picture = picture.scaled(size, Qt::IgnoreAspectRatio, enlarge > 1 ? Qt::FastTransformation : Qt::SmoothTransformation);

    out.image = QImage(size.width() + kLeft + 8, size.height() + kTop + 8, QImage::Format_RGB32);
    out.image.fill(QColor(24, 26, 30));
    QPainter painter(&out.image);
    QFont font = painter.font();
    font.setPixelSize(13);
    painter.setFont(font);
    painter.drawImage(kLeft, kTop, picture);
    const double scale = out.pixelsPerFramePixel;
    const auto place = [&](double x, double y) {
        return QPointF(kLeft + (x - out.region.x()) * scale, kTop + (y - out.region.y()) * scale);
    };
    const auto step = static_cast<int>(tickStep(longest));
    for (int x = (out.region.x() + step - 1) / step * step; x <= out.region.right(); x += step)
    {
        const double at = place(x, 0).x();
        painter.setPen(QColor(255, 255, 255, 45));
        painter.drawLine(QPointF(at, kTop), QPointF(at, kTop + size.height()));
        painter.setPen(QColor(220, 224, 230));
        painter.drawText(QRectF(at - 30, 2, 60, kTop - 6), Qt::AlignCenter, QString::number(x));
    }
    for (int y = (out.region.y() + step - 1) / step * step; y <= out.region.bottom(); y += step)
    {
        const double at = place(0, y).y();
        painter.setPen(QColor(255, 255, 255, 45));
        painter.drawLine(QPointF(kLeft, at), QPointF(kLeft + size.width(), at));
        painter.setPen(QColor(220, 224, 230));
        painter.drawText(QRectF(0, at - 10, kLeft - 6, 20), Qt::AlignRight | Qt::AlignVCenter, QString::number(y));
    }
    painter.setClipRect(QRect(QPoint(kLeft, kTop), size));
    painter.setRenderHint(QPainter::Antialiasing);
    if (request.lock)
    {
        painter.setPen(QPen(QColor(80, 220, 120), 2));
        painter.drawRect(QRectF(place(request.lock->x(), request.lock->y()),
            QSizeF(request.lock->width() * scale, request.lock->height() * scale)));
    }
    painter.setPen(QPen(QColor(255, 210, 70), 2));
    for (const QPoint& trigger : request.triggers) painter.drawEllipse(place(trigger.x() + 0.5, trigger.y() + 0.5), 14, 14);
    return out;
}
