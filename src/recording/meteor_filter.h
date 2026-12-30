#pragma once

#include "core/memory_budget.h"
#include <QtCore/QString>

// A measured fast track is a candidate, not an identification. Reject means
// that the clip was checked and shows no fast track. Review means that it could
// not be checked: a gap, an early end, a wide brightening or unreadable data.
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
