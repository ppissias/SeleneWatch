#include "timelapse/alignment_points.h"

#include <QtCore/QJsonArray>

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace {

constexpr size_t kUndoSteps = 200;

QJsonArray rectToJson(const QRect& r) { return {r.x(), r.y(), r.width(), r.height()}; }

std::optional<QRect> rectFromJson(const QJsonValue& value)
{
    const QJsonArray a = value.toArray();
    if (a.size() != 4) return std::nullopt;
    const QRect r(a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt());
    return r.isEmpty() ? std::nullopt : std::optional<QRect>(r);
}

struct ModeName { StackRealignMode mode; const char* name; };
constexpr ModeName kModes[] = {{StackRealignMode::Off, "off"}, {StackRealignMode::FeatureBox, "feature_box"},
    {StackRealignMode::AutoMultiPoint, "whole_image"}, {StackRealignMode::Tiles, "tiles"}};

} // namespace

QJsonObject StackAlignment::toJson() const
{
    QJsonObject out;
    for (const ModeName& m : kModes) if (m.mode == mode) out["mode"] = m.name;
    out["allowRotation"] = allowRotation;
    if (featureBox) out["featureBox"] = rectToJson(*featureBox);
    QJsonArray zones;
    for (const QRect& z : exclusionZones) zones.append(rectToJson(z));
    out["exclusionZones"] = zones;
    out["pointSpacing"] = pointSpacing;
    out["maxPoints"] = maxPoints;
    out["rectangleSize"] = rectangleSize;
    if (placedPoints)
    {
        QJsonArray points;
        for (const QPoint& p : *placedPoints) points.append(QJsonArray{p.x(), p.y()});
        out["placedPoints"] = points;
    }
    return out;
}

StackAlignment StackAlignment::fromJson(const QJsonObject& object)
{
    StackAlignment out;
    const QString name = object["mode"].toString();
    for (const ModeName& m : kModes) if (name == m.name) out.mode = m.mode;
    out.allowRotation = object["allowRotation"].toBool(true);
    out.featureBox = rectFromJson(object["featureBox"]);
    for (const QJsonValue& z : object["exclusionZones"].toArray())
        if (const auto r = rectFromJson(z)) out.exclusionZones.push_back(*r);
    out.pointSpacing = std::clamp(object["pointSpacing"].toInt(), 0, 2000);
    out.maxPoints = std::clamp(object["maxPoints"].toInt(), 0, kMaxPoints);
    out.rectangleSize = std::clamp(object["rectangleSize"].toInt(), 0, 256);
    if (object.contains("placedPoints"))
    {
        out.placedPoints.emplace();
        for (const QJsonValue& v : object["placedPoints"].toArray())
        {
            const QJsonArray p = v.toArray();
            if (p.size() == 2 && out.placedPoints->size() < static_cast<size_t>(kMaxPoints))
                out.placedPoints->emplace_back(p[0].toInt(), p[1].toInt());
        }
    }
    return out;
}

QString alignmentPointReason(AlignmentPointState state)
{
    switch (state)
    {
    case AlignmentPointState::Used: return "Used";
    case AlignmentPointState::InExclusionZone: return "Not used: its square touches an exclusion zone";
    case AlignmentPointState::OutsidePicture: return "Not used: its square reaches beyond the picture";
    case AlignmentPointState::TooLittleDetail: return "Not used: too little detail in its square";
    case AlignmentPointState::NoMatch: return "Not used: not found in this stack";
    case AlignmentPointState::AgainstNeighbours: return "Not used: moves differently from the points around it";
    }
    return {};
}

QRect alignmentSquare(QPoint centre, int side)
{
    return QRect(centre.x() - side / 2, centre.y() - side / 2, side, side);
}

void AlignmentPointEditor::remember()
{
    before_.push_back(now_);
    if (before_.size() > kUndoSteps) before_.erase(before_.begin());
}

bool AlignmentPointEditor::click(QPoint p, int reach, int side, QSize picture,
    const std::vector<QPoint>& shown, QString& reason)
{
    std::vector<QPoint> points = now_.placed ? *now_.placed : shown;
    const auto distance = [p](QPoint q) { return std::max(std::abs(q.x() - p.x()), std::abs(q.y() - p.y())); };
    const auto nearest = std::min_element(points.begin(), points.end(),
        [&](QPoint a, QPoint b) { return distance(a) < distance(b); });
    if (nearest != points.end() && distance(*nearest) <= reach)
        points.erase(nearest);
    else
    {
        const QRect square = alignmentSquare(p, side);
        if (!QRect(QPoint(0, 0), picture).contains(square)) reason = "The point's square would reach beyond the picture.";
        else if (std::any_of(now_.zones.begin(), now_.zones.end(), [&](const QRect& z) { return z.intersects(square); }))
            reason = "The point's square would touch an exclusion zone.";
        else if (points.size() >= static_cast<size_t>(StackAlignment::kMaxPoints))
            reason = QString("There are already %1 points.").arg(StackAlignment::kMaxPoints);
        else reason.clear();
        if (!reason.isEmpty()) return false;
        points.push_back(p);
    }
    remember();
    now_.placed = std::move(points);
    return true;
}

void AlignmentPointEditor::clearAllPoints()
{
    remember();
    now_.placed.emplace();
}

void AlignmentPointEditor::backToAutomatic()
{
    if (!now_.placed) return;
    remember();
    now_.placed.reset();
}

void AlignmentPointEditor::addZone(const QRect& zone)
{
    remember();
    now_.zones.push_back(zone);
}

bool AlignmentPointEditor::removeZoneAt(QPoint p)
{
    auto smallest = now_.zones.end();
    for (auto z = now_.zones.begin(); z != now_.zones.end(); ++z)
        if (z->contains(p) && (smallest == now_.zones.end()
                || z->width() * z->height() < smallest->width() * smallest->height()))
            smallest = z;
    if (smallest == now_.zones.end()) return false;
    const auto index = smallest - now_.zones.begin();
    remember();
    now_.zones.erase(now_.zones.begin() + index);
    return true;
}

void AlignmentPointEditor::clearZones()
{
    if (now_.zones.empty()) return;
    remember();
    now_.zones.clear();
}

void AlignmentPointEditor::undo()
{
    if (before_.empty()) return;
    now_ = std::move(before_.back());
    before_.pop_back();
}

void AlignmentPointEditor::reset(std::optional<std::vector<QPoint>> placed, std::vector<QRect> zones)
{
    now_ = {std::move(placed), std::move(zones)};
    before_.clear();
}
