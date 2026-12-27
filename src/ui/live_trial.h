#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QString>

#include <optional>
#include <vector>

// Feature-119: a test flash that a trial drew into the live picture.
struct TrialFlash
{
    QPoint place;
    double timesNoise{0}; // Its brightest pixel over the noise of the ground there.
};

// What a finished trial found, read from the files of its watch folder like the
// nightly report: every trigger, the places with more than one, the finds of the
// faint search, and which check found which test flash. No name, place or serial
// number is taken from the files. Reads small text files only; for a worker thread.
[[nodiscard]] QJsonObject readTrial(const QString& folder, const std::vector<TrialFlash>& flashes);

// Saves two pictures of the stack that a trial of a time-lapse made, for judging by eye:
// all of it, and a part at double size, around the given place or in the middle. For a
// worker thread.
[[nodiscard]] QJsonObject drawTrialStack(const QString& folder, const std::optional<QRect>& around);
