#pragma once

#include <QtCore/QString>

#include <optional>

// Feature-144: the delay of a camera that the observer measured, kept for each camera by its
// name. Plain values here; recording/occultation_note.h explains them.
struct SavedCameraDelay
{
    double ms{0}, uncertaintyMs{0};
    QString where, settings, measured;
};
[[nodiscard]] std::optional<SavedCameraDelay> savedCameraDelay(const QString& camera);
// Empty forgets it.
void saveCameraDelay(const QString& camera, const std::optional<SavedCameraDelay>& delay);
