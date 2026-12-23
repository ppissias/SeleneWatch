#pragma once

#include "timelapse/alignment_points.h"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QString>

#include <map>
#include <optional>
#include <vector>

// How much places on the Moon shake from stack to stack, in px: the RMS distance
// of a place from its own median over five neighbouring stacks, so that slow
// changes of the picture do not count. Measured at points that took no part in
// the correction they are judged by.
struct ShakeMeasurement
{
    int places{0}; // too few to say below kFewestPlaces
    double before{0};
    double after{0};
    static constexpr int kFewestPlaces = 3;
    [[nodiscard]] bool known() const { return places >= kFewestPlaces; }
};

// One place in one stack: how far it was off before and after the correction.
struct ShakeSample
{
    QPoint place;
    QPointF before;
    QPointF after;
};

// stacks: the samples of each kept stack, in time order. within limits the
// places to one area, such as the exported crop. Places missing from more than
// one stack in five are left out.
[[nodiscard]] ShakeMeasurement measureShake(const std::vector<std::vector<ShakeSample>>& stacks, const QRect& within = {});

// What Process time-lapse did to one stack.
struct ProcessedStack
{
    QString file;
    bool kept{true};      // in the video
    QRect valid;          // no black or made-up border inside it
    int pointsUsed{0};
    int points{0};
    bool keptSavedAlignment{false}; // too few usable points
};

// processing.json in a processed folder: the choices and results that reopening
// the folder needs. Without the hand-made choices a stack the observer had
// dropped came back into a rebuilt video, with a black edge.
struct ProcessingRecord
{
    QString software;
    StackAlignment alignment;
    QString referenceFile;
    std::map<QString, bool> chosenByHand; // file name to keep (true) or drop
    std::vector<ProcessedStack> stacks;
    ShakeMeasurement shake;
    ShakeMeasurement cropShake;

    // The area valid in every stack of these names. Empty when a stack has no
    // known area or when nothing is common to all of them.
    [[nodiscard]] QRect commonArea(const std::vector<QString>& files) const;
    [[nodiscard]] int notAligned() const;
};

bool saveProcessingRecord(const QString& folder, const ProcessingRecord& record, QString& error);
// Nothing when the folder has none, as before Feature-96, or it cannot be read.
[[nodiscard]] std::optional<ProcessingRecord> loadProcessingRecord(const QString& folder);
