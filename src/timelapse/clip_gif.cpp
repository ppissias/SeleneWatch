#include "timelapse/clip_gif.h"

#include "core/stream_info.h"
#include "recording/ffmpeg_video.h"
#include "recording/ser_reader.h"
#include "timelapse/stack_processor.h"

#include <QtCore/QFileInfo>
#include <QtGui/QImageReader>

#include <algorithm>
#include <filesystem>

bool exportSerClipGif(const QString& serPath, const QString& outputPath,
    const ClipGifExportOptions& options, ClipGifExportResult& result,
    std::function<void(int done, int total)> progress, std::atomic<bool>* cancel)
{
    result = {};
    result.path = outputPath;
    if (serPath.isEmpty() || !QFileInfo::exists(serPath))
    {
        result.error = "The SER recording was not found.";
        return false;
    }
    if (outputPath.isEmpty())
    {
        result.error = "No GIF output path was given.";
        return false;
    }
    if (QFileInfo(outputPath).absoluteFilePath().compare(QFileInfo(serPath).absoluteFilePath(),
            Qt::CaseInsensitive) == 0)
    {
        result.error = "The GIF output cannot replace the source SER recording.";
        return false;
    }
    if (QFileInfo(serPath).suffix().compare(QStringLiteral("ser"), Qt::CaseInsensitive) != 0)
    {
        result.error = "The GIF exporter reads only SER recordings.";
        return false;
    }
    const std::filesystem::path nativePath(QFileInfo(serPath).absoluteFilePath().toStdWString());
    SerReader reader;
    std::string readError;
    if (!reader.open(nativePath, 30.0, readError))
    {
        result.error = QString::fromStdString(readError);
        return false;
    }
    const int frameCount = reader.frameCount();
    if (frameCount <= 0)
    {
        result.error = "The SER recording has no frames.";
        return false;
    }
    const int last = options.endFrame < 0 ? frameCount - 1 : options.endFrame;
    if (options.startFrame < 0 || options.startFrame >= frameCount || last < options.startFrame || last >= frameCount)
    {
        result.error = "The selected frame range is outside the recording.";
        return false;
    }
    const int total = last - options.startFrame + 1;

    const bool cropped = options.crop && options.crop->isValid() && !options.crop->isEmpty();
    QRect crop;
    QSize outputSize;
    int srcW = 0;
    int srcH = 0;
    Frame frame;
    frame.data.resize(reader.frameBytes());
    if (!reader.readFrame(0, frame, readError))
    {
        result.error = QString::fromStdString(readError);
        return false;
    }
    const QSize nativeSize(frame.width, frame.height);
    if (nativeSize.isEmpty())
    {
        result.error = "The SER recording has no frame size.";
        return false;
    }
    if (cropped)
    {
        crop = (*options.crop).intersected(QRect(QPoint(0, 0), nativeSize));
        if (crop.width() < 1 || crop.height() < 1)
        {
            result.error = "The GIF crop is outside the recording.";
            return false;
        }
        outputSize = options.outputSize;
        if (!outputSize.isValid() || outputSize.isEmpty())
            outputSize = crop.size();
        if (outputSize.width() < 1 || outputSize.height() < 1)
        {
            result.error = "The GIF crop has no usable output size.";
            return false;
        }
        srcW = outputSize.width();
        srcH = outputSize.height();
    }
    else
    {
        srcW = nativeSize.width();
        srcH = nativeSize.height();
    }

    if (progress) progress(0, total);
    int produced = 0;
    const auto produceFrame = [&](int index, QString& error) -> QImage {
        if (!reader.readFrame(options.startFrame + index, frame, readError))
        {
            error = QString::fromStdString(readError);
            return {};
        }
        const QImage image = toneMapFrameToImage(frame, options.tone,
            cropped ? crop : QRect{}, cropped ? outputSize : QSize{});
        if (image.isNull())
        {
            error = QString("Frame %1 could not be tone-mapped.").arg(options.startFrame + index + 1);
            return {};
        }
        ++produced;
        if (progress) progress(produced, total);
        return image;
    };
    const int safeFps = std::clamp(options.fps, 1, 60);
    if (!encodeStreamWithFfmpeg(total, produceFrame, srcW, srcH, {}, outputPath,
            safeFps, result.error, cancel, cropped))
        return false;

    result.ok = true;
    result.frames = total;
    result.size = cropped ? outputSize : nativeSize;
    const QImageReader written(outputPath);
    if (written.canRead() && !written.size().isEmpty()) result.size = written.size();
    return true;
}
