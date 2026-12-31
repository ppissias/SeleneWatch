#pragma once

#include "ui/flash_ready.h"

// How a step of a list of preparations is marked: its sign, and the colour of the sign in the
// present theme. Used by Get ready and by the window of an occultation.
[[nodiscard]] QString readySign(ReadyStep::Mark mark);
[[nodiscard]] QString readyColour(ReadyStep::Mark mark);
