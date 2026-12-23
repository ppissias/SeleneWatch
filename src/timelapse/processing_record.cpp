#include "timelapse/processing_record.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>

#include <algorithm>
#include <cmath>

namespace {

constexpr const char* kFileName = "processing.json";

QJsonObject shakeToJson(const ShakeMeasurement& s)
{
    return {{"places", s.places}, {"beforePx", s.before}, {"afterPx", s.after}};
}

ShakeMeasurement shakeFromJson(const QJsonObject& o)
{
    return {o["places"].toInt(), o["beforePx"].toDouble(), o["afterPx"].toDouble()};
}

double median(std::vector<double> v)
{
    const auto middle = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
    std::nth_element(v.begin(), middle, v.end());
    return *middle;
}

// Mean square distance of a line of positions from its own running median.
double meanSquareShake(const std::vector<QPointF>& line)
{
    double sum = 0;
    for (size_t i = 0; i < line.size(); ++i)
    {
        std::vector<double> x, y;
        for (size_t k = i < 2 ? 0 : i - 2; k < std::min(line.size(), i + 3); ++k)
        {
            x.push_back(line[k].x());
            y.push_back(line[k].y());
        }
        const double dx = line[i].x() - median(x), dy = line[i].y() - median(y);
        sum += dx * dx + dy * dy;
    }
    return sum / static_cast<double>(line.size());
}

} // namespace

ShakeMeasurement measureShake(const std::vector<std::vector<ShakeSample>>& stacks, const QRect& within)
{
    struct Line { std::vector<QPointF> before, after; };
    std::map<std::pair<int, int>, Line> lines;
    for (const auto& stack : stacks)
        for (const ShakeSample& s : stack)
        {
            if (!within.isEmpty() && !within.contains(s.place)) continue;
            Line& line = lines[{s.place.x(), s.place.y()}];
            line.before.push_back(s.before);
            line.after.push_back(s.after);
        }
    ShakeMeasurement out;
    double before = 0, after = 0;
    for (const auto& [place, line] : lines)
    {
        if (line.before.size() < 5 || line.before.size() * 5 < stacks.size() * 4) continue;
        before += meanSquareShake(line.before);
        after += meanSquareShake(line.after);
        ++out.places;
    }
    if (out.places > 0)
    {
        out.before = std::sqrt(before / out.places);
        out.after = std::sqrt(after / out.places);
    }
    return out;
}

QRect ProcessingRecord::commonArea(const std::vector<QString>& files) const
{
    std::optional<QRect> common;
    for (const QString& file : files)
    {
        const auto found = std::find_if(stacks.begin(), stacks.end(), [&](const ProcessedStack& s) { return s.file == file; });
        if (found == stacks.end() || found->valid.isEmpty()) return {};
        common = common ? common->intersected(found->valid) : found->valid;
    }
    return common.value_or(QRect{});
}

int ProcessingRecord::notAligned() const
{
    return static_cast<int>(std::count_if(stacks.begin(), stacks.end(), [](const ProcessedStack& s) { return s.keptSavedAlignment; }));
}

bool saveProcessingRecord(const QString& folder, const ProcessingRecord& record, QString& error)
{
    QJsonObject byHand;
    for (const auto& [file, keep] : record.chosenByHand) byHand[file] = keep;
    QJsonArray stacks;
    for (const ProcessedStack& s : record.stacks)
        stacks.append(QJsonObject{{"file", s.file}, {"kept", s.kept},
            {"valid", QJsonArray{s.valid.x(), s.valid.y(), s.valid.width(), s.valid.height()}},
            {"pointsUsed", s.pointsUsed}, {"points", s.points}, {"keptSavedAlignment", s.keptSavedAlignment}});
    const QJsonObject root{{"version", 1}, {"software", record.software}, {"alignment", record.alignment.toJson()},
        {"referenceFile", record.referenceFile}, {"chosenByHand", byHand}, {"stacks", stacks},
        {"shake", shakeToJson(record.shake)}, {"cropShake", shakeToJson(record.cropShake)}};
    QSaveFile file(QDir(folder).filePath(kFileName));
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson()) < 0 || !file.commit())
    {
        error = QString("Could not write %1: %2").arg(file.fileName(), file.errorString());
        return false;
    }
    return true;
}

std::optional<ProcessingRecord> loadProcessingRecord(const QString& folder)
{
    QFile file(QDir(folder).filePath(kFileName));
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) return std::nullopt;
    const QJsonObject root = document.object();
    ProcessingRecord out;
    out.software = root["software"].toString();
    out.alignment = StackAlignment::fromJson(root["alignment"].toObject());
    out.referenceFile = root["referenceFile"].toString();
    const QJsonObject byHand = root["chosenByHand"].toObject();
    for (auto it = byHand.begin(); it != byHand.end(); ++it) out.chosenByHand[it.key()] = it.value().toBool();
    for (const QJsonValue& v : root["stacks"].toArray())
    {
        const QJsonObject o = v.toObject();
        const QJsonArray r = o["valid"].toArray();
        out.stacks.push_back({o["file"].toString(), o["kept"].toBool(),
            r.size() == 4 ? QRect(r[0].toInt(), r[1].toInt(), r[2].toInt(), r[3].toInt()) : QRect{},
            o["pointsUsed"].toInt(), o["points"].toInt(), o["keptSavedAlignment"].toBool()});
    }
    out.shake = shakeFromJson(root["shake"].toObject());
    out.cropShake = shakeFromJson(root["cropShake"].toObject());
    return out;
}
