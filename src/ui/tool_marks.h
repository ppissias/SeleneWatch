#pragma once

#include <QtGui/QIcon>

// The marks of the tools in the bar at the top that have one: what moves the telescope, and the
// occultation. They are drawn in the colours of the present theme, so they are made again when
// it changes.
[[nodiscard]] QIcon polarMark();
[[nodiscard]] QIcon goToMark();
[[nodiscard]] QIcon occultationMark();
