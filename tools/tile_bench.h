#pragma once

#include <QtCore/QStringList>

// Feature-96: measures tile alignment on real files, read-only.
// tile-stacks SESSION OUT.txt [REFERENCE]: how much the stacks of a recorded
// time-lapse still shake, on places kept out of the fit.
// tile-burst RECORDING OUT_DIR [FRAMES [KEEP%]]: the fine detail of one burst
// stacked with today's single shift and with tiles, from the same frames.
int runTileBench(const QStringList& args);
