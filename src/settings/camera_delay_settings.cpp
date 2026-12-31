#include "settings/camera_delay_settings.h"

#include <QtCore/QSettings>
#include <QtCore/QUrl>

namespace {
// A slash in the name of a camera would open another group.
QString groupOf(const QString& camera) { return "cameraDelay/" + QString::fromLatin1(QUrl::toPercentEncoding(camera.trimmed())); }
}

std::optional<SavedCameraDelay> savedCameraDelay(const QString& camera)
{
    QSettings saved;
    saved.beginGroup(groupOf(camera));
    bool ok = false;
    const double ms = saved.value("ms").toDouble(&ok);
    if (camera.trimmed().isEmpty() || !ok) return {};
    return SavedCameraDelay{ms, saved.value("uncertaintyMs").toDouble(), saved.value("where").toString(),
        saved.value("settings").toString(), saved.value("measured").toString()};
}

void saveCameraDelay(const QString& camera, const std::optional<SavedCameraDelay>& delay)
{
    if (camera.trimmed().isEmpty()) return;
    QSettings saved;
    saved.beginGroup(groupOf(camera));
    saved.remove("");
    if (!delay) return;
    saved.setValue("ms", delay->ms);
    saved.setValue("uncertaintyMs", delay->uncertaintyMs);
    saved.setValue("where", delay->where);
    saved.setValue("settings", delay->settings);
    saved.setValue("measured", delay->measured);
}
