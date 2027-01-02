#pragma once

#include <QtCore/QStringList>

// Feature-148: runs FaintStreakSearch over recordings and prints what it finds, how
// many finds that makes in an hour in which a meteor could have been found, and how long a
// frame takes. Used to choose the limit before the search becomes a part of a watch.
// The recordings are only read.
int runStreakProbe(const QStringList& arguments);
