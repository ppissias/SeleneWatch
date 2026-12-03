#pragma once

#include "capture/event_clip.h"

#include <QtCore/QString>

class QDir;

// Feature-64: the writer renders a review image for each automatic trigger
// frame present in a saved clip, using only the immutable clip frames.
[[nodiscard]] QString writeFrameComparisons(const QDir& folder, const EventClip& clip);
