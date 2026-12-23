#pragma once

#include <QtCore/QStringList>

// Feature-100: runs FaintFlashSearch over recordings and prints what it finds
// and how long a frame takes. With --draw it first draws flashes of known
// height and width, on private copies of the frames, and counts how many are
// found. The recordings are only read.
int runFaintProbe(const QStringList& arguments);
