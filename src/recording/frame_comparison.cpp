#include "recording/frame_comparison.h"

#include "core/frame_intensity.h"
#include "recording/metadata_text.h"

#include <QtCore/QDir>
#include <QtCore/QSaveFile>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace {

constexpr int cellWidth = 210, cellHeight = 166, gap = 10;

struct Levels
{
    double low{}, high{1}, difference{1};
};

float percentile(std::vector<float>& values, double share)
{
    const auto at = values.begin() + static_cast<ptrdiff_t>(share * (values.size() - 1));
    std::nth_element(values.begin(), at, values.end());
    return *at;
}

Levels levelsFor(const QRect& crop, const Frame* before, const Frame& trigger, const Frame* after)
{
    std::vector<float> brightness, delta;
    const int stride = std::max(1, std::max(crop.width(), crop.height()) / 64);
    for (int y = crop.top(); y <= crop.bottom(); y += stride)
        for (int x = crop.left(); x <= crop.right(); x += stride)
        {
            const float sample = frameIntensity(trigger, x, y);
            brightness.push_back(sample);
            if (before)
            {
                const float prior = frameIntensity(*before, x, y);
                brightness.push_back(prior);
                delta.push_back(std::abs(sample - prior));
            }
            if (after) brightness.push_back(frameIntensity(*after, x, y));
        }
    return {percentile(brightness, 0.02), percentile(brightness, 0.99),
        delta.empty() ? 1.0 : std::max(1.0f, percentile(delta, 0.98))};
}

QRect triggerBox(const ClipTrigger& trigger, const Frame& frame)
{
    return QRect(trigger.boxX, trigger.boxY, trigger.boxWidth, trigger.boxHeight)
        .intersected(QRect(0, 0, frame.width, frame.height));
}

QRect comparisonCrop(const std::vector<const ClipTrigger*>& triggers, const Frame& frame)
{
    QRect bounds;
    for (const ClipTrigger* trigger : triggers) bounds = bounds.united(triggerBox(*trigger, frame));
    if (bounds.isEmpty()) return {0, 0, frame.width, frame.height};
    const int side = std::max(96, std::max(bounds.width(), bounds.height()) + 40);
    const int width = std::min(side, frame.width), height = std::min(side, frame.height);
    return {std::clamp(bounds.center().x() - width / 2, 0, frame.width - width),
        std::clamp(bounds.center().y() - height / 2, 0, frame.height - height), width, height};
}

bool compatible(const Frame& frame, const Frame& other)
{
    return frame.width == other.width && frame.height == other.height && frame.format == other.format
        && frame.alignment == other.alignment && frame.significantBits == other.significantBits
        && frame.bayer == other.bayer && frame.data.size() == other.data.size();
}

QRect drawCell(QPainter& painter, QRect panel, const Frame& frame, const QRect& crop,
    const Levels& levels, const Frame* subtract = nullptr)
{
    const QSize size = crop.size().scaled(panel.size(), Qt::KeepAspectRatio);
    const QRect shown(panel.topLeft() + QPoint((panel.width() - size.width()) / 2,
        (panel.height() - size.height()) / 2), size);
    QImage image(size, QImage::Format_RGB32);
    if (image.isNull()) return {};
    for (int y = 0; y < size.height(); ++y)
    {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        const int sy = crop.y() + y * crop.height() / size.height();
        for (int x = 0; x < size.width(); ++x)
        {
            const int sx = crop.x() + x * crop.width() / size.width();
            const double value = frameIntensity(frame, sx, sy);
            if (subtract)
            {
                const double change = std::clamp((value - frameIntensity(*subtract, sx, sy)) / levels.difference, -1.0, 1.0);
                const int neutral = static_cast<int>(255 * (1 - std::abs(change)));
                row[x] = qRgb(change <= 0 ? 255 : neutral, neutral, change >= 0 ? 255 : neutral);
            }
            else
            {
                const int gray = static_cast<int>(255 * std::clamp((value - levels.low)
                    / std::max(1.0, levels.high - levels.low), 0.0, 1.0));
                row[x] = qRgb(gray, gray, gray);
            }
        }
    }
    painter.drawImage(shown, image);
    return shown;
}

void drawBox(QPainter& painter, const QRect& shown, const QRect& source, const QRect& box, QColor color)
{
    if (shown.isEmpty() || box.isEmpty()) return;
    const double sx = static_cast<double>(shown.width()) / source.width();
    const double sy = static_cast<double>(shown.height()) / source.height();
    painter.setPen(QPen(color, 1));
    painter.drawRect(QRectF(shown.x() + (box.x() - source.x()) * sx, shown.y() + (box.y() - source.y()) * sy,
        std::max(3.0, box.width() * sx), std::max(3.0, box.height() * sy)));
}

QImage render(const Frame* before, const Frame& trigger, const Frame* after,
    const std::vector<const ClipTrigger*>& triggers)
{
    QImage result(5 * cellWidth + 6 * gap, cellHeight + 92, QImage::Format_RGB32);
    if (result.isNull()) return {};
    result.fill(QColor(21, 26, 32));
    QPainter painter(&result);
    painter.setPen(Qt::white);
    const QString time = trigger.timestampKnown ? utcText(trigger.timestamp).chopped(1) + " UTC"
        : "Capture UTC unknown · " + sourceOffsetText(trigger.timestamp) + " s from source start"
            + (trigger.fallbackTiming ? " (estimated)" : "");
    const bool faintOnly = !triggers.empty() && std::all_of(triggers.begin(), triggers.end(),
        [](const ClipTrigger* t) { return t->kind == TriggerKind::Faint || t->kind == TriggerKind::Streak; });
    const QString heading = faintOnly ? QStringLiteral("Faint search frame %1") : QStringLiteral("Trigger frame %1");
    painter.drawText(gap, 18, heading.arg(trigger.frameIndex) + QString("   %1   •   the same crop and brightness levels across frames").arg(time));
    const QRect full(0, 0, trigger.width, trigger.height);
    const QRect crop = comparisonCrop(triggers, trigger);
    const Levels levels = levelsFor(crop, before, trigger, after);
    const Levels overviewLevels = levelsFor(full, nullptr, trigger, nullptr);
    const std::array<const Frame*, 5> frames{&trigger, before, &trigger, after, before ? &trigger : nullptr};
    const std::array<QString, 5> titles{"Full frame", "Previous frame",
        faintOnly ? QStringLiteral("Faint search frame") : QStringLiteral("Trigger frame"),
        "Following frame", "Signed difference"};
    for (int i = 0; i < 5; ++i)
    {
        const QRect panel(gap + i * (cellWidth + gap), 42, cellWidth, cellHeight);
        painter.setPen(Qt::white);
        painter.drawText(panel.x(), panel.top() - 6, titles[i]);
        const Frame* frame = frames[i];
        if (!frame)
        {
            painter.setPen(QColor(180, 193, 205));
            painter.drawText(panel, Qt::AlignCenter, i == 4 ? "Previous frame unavailable" : "Adjacent frame unavailable");
            continue;
        }
        const QRect& source = i == 0 ? full : crop;
        const QRect shown = drawCell(painter, panel, *frame, source, i == 0 ? overviewLevels : levels,
            i == 4 ? before : nullptr);
        if (i == 0) drawBox(painter, shown, full, crop, QColor(152, 203, 255));
        if (i == 0 || i == 2 || i == 4)
            for (const ClipTrigger* item : triggers)
                drawBox(painter, shown, source, triggerBox(*item, trigger),
                    item->freshReference || item->limbMotion || item->groundMotion ? QColor(255, 195, 91) : QColor(89, 226, 151));
        painter.setPen(QColor(204, 216, 226));
        painter.drawText(panel.x(), panel.bottom() + 16, i == 4
            ? QString("Red darker · blue brighter")
            : QString("Frame %1").arg(frame->frameIndex));
    }
    const QString note = before
        ? QString("Difference is %1 minus previous frame   •   scale ±%2 ADU")
            .arg(faintOnly ? QStringLiteral("faint search frame") : QStringLiteral("trigger"))
            .arg(levels.difference, 0, 'g', 4)
        : QString("The previous source frame is unavailable for a signed difference.");
    painter.setPen(QColor(204, 216, 226));
    painter.drawText(gap, result.height() - 9, note + "   •   Orange boxes indicate flagged candidates");
    return result;
}

} // namespace

QString writeFrameComparisons(const QDir& folder, const EventClip& clip)
{
    std::map<uint64_t, std::vector<const ClipTrigger*>> byFrame;
    for (const ClipTrigger& trigger : clip.triggers)
        if (trigger.kind != TriggerKind::Manual) byFrame[trigger.triggerFrameIndex].push_back(&trigger);
    int saved = 0, missed = 0;
    for (const auto& [index, triggers] : byFrame)
    {
        const auto position = std::lower_bound(clip.frames.begin(), clip.frames.end(), index,
            [](const FramePtr& frame, uint64_t value) { return frame->frameIndex < value; });
        if (position == clip.frames.end() || (*position)->frameIndex != index) { ++missed; continue; }
        const Frame& trigger = **position;
        const Frame* before = position == clip.frames.begin() ? nullptr : (position - 1)->get();
        const Frame* after = position + 1 == clip.frames.end() ? nullptr : (position + 1)->get();
        if (before && (before->frameIndex + 1 != index || !compatible(*before, trigger))) before = nullptr;
        if (after && (after->frameIndex != index + 1 || !compatible(*after, trigger))) after = nullptr;
        const QImage comparison = render(before, trigger, after, triggers);
        QSaveFile file(folder.filePath(QString("comparison-%1.png").arg(index)));
        if (!comparison.isNull() && file.open(QIODevice::WriteOnly) && comparison.save(&file, "PNG") && file.commit()) ++saved;
        else ++missed;
    }
    return byFrame.empty() ? QString() : QString("%1 written, %2 unavailable").arg(saved).arg(missed);
}
