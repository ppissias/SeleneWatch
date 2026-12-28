#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtCore/QString>

#include <algorithm>
#include <optional>
#include <vector>

// What the observer chooses for re-aligning the stacks of a time-lapse, and the
// alignment points they place by hand (Feature-96). All positions are pixels of
// the reference stack.

enum class StackRealignMode
{
    Off,
    FeatureBox, // one shift and rotation of the whole picture, from a drawn box
    Tiles       // Multi-point (tile alignment): every part of the picture by itself
};

// One value that travels unchanged from the window to the preview, the export
// and the saved record, so that all three align the same way. A size of 0 means
// the automatic choice.
struct StackAlignment
{
    static constexpr int kMaxPoints = 2000;
    static constexpr int kFewestPoints = 3;

    // How many of the reference's usable points a stack must find again. With
    // fewer it keeps its saved alignment: when most points find nothing, as in a
    // strongly turned or clouded stack, the few that do are often wrong (Feature-138).
    [[nodiscard]] static constexpr int pointsNeeded(int usable) { return std::max(kFewestPoints, (usable + 3) / 4); }

    StackRealignMode mode{StackRealignMode::Off};
    bool allowRotation{true}; // for the feature box; tile alignment always follows rotation
    std::optional<QRect> featureBox;
    // No point's square may touch one of these, a point placed by hand included.
    std::vector<QRect> exclusionZones;
    // Points are never closer together than the spacing and never more than the
    // number: when the spacing gives too many, it is widened evenly until the
    // number fits. With only a number, the spacing follows from it.
    int pointSpacing{0};
    int maxPoints{0};
    int rectangleSize{0};
    // Set once the observer has edited the points; then exactly these are used.
    // Empty after Clear all, which is not the same as automatic points.
    std::optional<std::vector<QPoint>> placedPoints;

    [[nodiscard]] bool operator==(const StackAlignment&) const = default;
    [[nodiscard]] bool usesPoints() const { return mode == StackRealignMode::Tiles; }

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static StackAlignment fromJson(const QJsonObject& object);
};

// What became of one alignment point in one stack.
enum class AlignmentPointState : unsigned char
{
    Used,
    InExclusionZone,
    OutsidePicture,   // its square leaves the picture or its valid area
    TooLittleDetail,  // nothing in the square to hold on to
    NoMatch,          // not found again in this stack
    AgainstNeighbours // moves differently from the points around it
};
[[nodiscard]] QString alignmentPointReason(AlignmentPointState state);

// The square matched around a point.
[[nodiscard]] QRect alignmentSquare(QPoint centre, int side);

// The points placed by hand and the exclusion zones, with undo. Starts with
// automatic points; the first click turns the points shown into placed ones.
class AlignmentPointEditor
{
public:
    [[nodiscard]] const std::optional<std::vector<QPoint>>& placed() const { return now_.placed; }
    [[nodiscard]] const std::vector<QRect>& zones() const { return now_.zones; }
    [[nodiscard]] bool canUndo() const { return !before_.empty(); }
    [[nodiscard]] bool touched() const { return now_.placed.has_value() || !now_.zones.empty(); }

    // Removes the point nearest to p if it is within reach, or else adds one
    // exactly at p. shown are the points on the picture now. False, with the
    // reason, when a point cannot go there.
    bool click(QPoint p, int reach, int side, QSize picture, const std::vector<QPoint>& shown, QString& reason);
    void clearAllPoints();
    void backToAutomatic();
    void addZone(const QRect& zone);
    // Removes the smallest zone that contains p; false when there is none.
    bool removeZoneAt(QPoint p);
    void clearZones();
    void undo();
    // Another session or another reference: nothing placed, nothing to undo.
    void reset(std::optional<std::vector<QPoint>> placed = {}, std::vector<QRect> zones = {});

private:
    struct State
    {
        std::optional<std::vector<QPoint>> placed;
        std::vector<QRect> zones;
    };
    void remember();
    State now_;
    std::vector<State> before_;
};
