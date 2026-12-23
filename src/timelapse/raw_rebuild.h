#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <atomic>
#include <functional>

// Feature-96: makes the stacks of a session again from its raw recordings
// (raw/*.ser), with or without tile alignment inside each burst, and writes them
// to a new session folder beside the old one. Every saved frame is used: they are
// the ones the capture kept. The old folder is only read.
//
// What a stack belongs to comes from the session's timelapse.txt alone. A stack
// whose recording is missing, incomplete or not named there is left out and
// reported; nothing is guessed.
struct RawRebuildResult
{
    bool ok{false};
    QString error;
    QString folder;      // the new session folder
    int stacks{0};       // rebuilt
    int withTiles{0};    // of them, really stacked with tiles
    QStringList leftOut; // "0007_….fits: reason"
};

// Why this session cannot be rebuilt, or empty when it can.
[[nodiscard]] QString rawRebuildObstacle(const QString& sessionDir);
// True when the session is one of the Moon, the only target with tiles.
[[nodiscard]] bool rawRebuildOffersTiles(const QString& sessionDir);

// May take minutes; not for the window's thread. Cancelling removes the new folder.
[[nodiscard]] RawRebuildResult rebuildStacksFromRaw(const QString& sessionDir, bool tiles,
    const std::function<void(int done, int total)>& progress = {}, std::atomic<bool>* cancel = nullptr);
