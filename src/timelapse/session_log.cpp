#include "timelapse/session_log.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>

QString logField(const QString& line, const QString& name)
{
    const QRegularExpression field("(?:^|\\s)" + name + "=(\"[^\"]*\"|\\S+)");
    QString value = field.match(line).captured(1);
    return value.startsWith('"') ? value.mid(1, value.size() - 2) : value;
}

static std::optional<QRect> areaOf(const QString& line)
{
    const QRect area(logField(line, "x").toInt(), logField(line, "y").toInt(),
        logField(line, "width").toInt(), logField(line, "height").toInt());
    return area.isEmpty() ? std::nullopt : std::optional<QRect>(area);
}

std::optional<SessionLog> readSessionLog(const QString& sessionDir)
{
    QFile file(QDir(sessionDir).filePath("timelapse.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return std::nullopt;
    SessionLog log;
    for (const QString& line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts))
    {
        if (line.startsWith("stack: "))
        {
            log.stacks.push_back({line, QFileInfo(logField(line, "file")).fileName(), QFileInfo(logField(line, "raw_ser")).fileName(),
                logField(line, "kept").toInt(), logField(line, "period"), logField(line, "exposure") == "long"});
            continue;
        }
        if (line.startsWith("preset: "))
        {
            const QString name = line.mid(8).trimmed();
            for (const auto preset : {TimelapsePreset::Moon, TimelapsePreset::Planet, TimelapsePreset::FixedCamera})
                if (name == QString(timelapsePresetName(preset))) log.preset = preset;
        }
        else if (line.startsWith("crop_roi: ")) { log.cropKnown = true; log.crop = areaOf(line); }
        else if (line.startsWith("lunar_anchor: ")) log.lunarAnchor = areaOf(line);
        else if (line.startsWith("lock_region: ")) log.lockRegion = areaOf(line);
        log.header.push_back(line);
    }
    return log;
}
