#pragma once

#include "core/memory_budget.h"
#include <QtCore/QString>

// A measured fast track is a candidate, not an identification. Review is
// the default whenever the evidence is insufficient to discard a recording.
struct MeteorReview
{
    enum class Decision { Review, Likely, Reject };
    Decision decision{Decision::Review};
    QString reason;
    bool examinedFrames{false};
    [[nodiscard]] QString label() const;
};

// Read-only. The folder contains one completed event.txt and event.ser.
[[nodiscard]] MeteorReview reviewMeteorClip(const QString& folder, MemoryBudget budget = {});

// Read-only scan of a watch. Writes a new standalone HTML gallery outside
// the session, with links to the original evidence.
[[nodiscard]] bool writeMeteorReview(const QString& session, const QString& report, QString& error);
