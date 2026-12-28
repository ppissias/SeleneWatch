#pragma once

#include <atomic>
#include <functional>

// Feature-130: a pass over a large picture, shared between several processor cores.
//
// The rows are divided into neighbouring bands, and each band is worked on by one thread
// of the system's pool. The caller works too, and waits until all bands are done. A band
// writes only what belongs to its rows, and keeps to itself what it counts or finds. The
// caller then puts the bands together from top to bottom, so that the result is the same
// as from one pass.
inline constexpr int kMostRowBands = 8;

// The searches that share the computer's threads. The detection works on the frame that
// the camera waits for; the faint search gives way to it and to the rest of the program.
enum class BandShare { Half, Quarter };

// How many bands are worth it: one for a small picture, which is done sooner by the
// caller alone, and never more than this share of the computer's threads.
[[nodiscard]] int rowBands(int width, int rows, BandShare share);

// Calls work(band, firstRow, endRow) once for each band. The pool's threads take the
// caller's priority meanwhile. What a band throws is thrown again here, when all are done.
void forEachRowBand(int bands, int firstRow, int endRow, const std::function<void(int band, int firstRow, int endRow)>& work);

// For tests: this many bands for every picture, whatever its size and the computer. 0: as described.
inline std::atomic<int> rowBandsForTests{0};
