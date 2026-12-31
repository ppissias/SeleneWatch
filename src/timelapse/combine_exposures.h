#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <atomic>
#include <functional>

// Feature-141: joins the two exposures of a planet's time-lapse. The planet, and
// every other place that is burnt out in a long stack, comes from the short
// stacks; the rest, with the faint moons, from the long ones, at the brightness
// of the short ones. The result is a new session folder beside the old one,
// which is only read.
//
// A pair is a short and a long stack of the same period in timelapse.txt. A
// stack without its partner is left out and reported.
struct CombineResult
{
    bool ok{false};
    QString error;
    QString folder;      // the new session folder
    int stacks{0};       // joined pairs
    QStringList leftOut; // "period 7: reason"
};

// Why the exposures of this session cannot be joined, or empty when they can.
[[nodiscard]] QString combineObstacle(const QString& sessionDir);

// May take minutes; not for the window's thread. Cancelling removes the new folder.
[[nodiscard]] CombineResult combineExposures(const QString& sessionDir,
    const std::function<void(int done, int total)>& progress = {}, std::atomic<bool>* cancel = nullptr);
