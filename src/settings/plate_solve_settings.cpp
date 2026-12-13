#include "settings/plate_solve_settings.h"

#include <QtCore/QFileInfo>
#include <QtCore/QSettings>

PlateSolveSettings savedPlateSolveSettings()
{
    QSettings saved;
    saved.beginGroup("plateSolve");
    PlateSolveSettings settings;
    // Keep the original three keys. An explicitly cleared path stays empty.
    settings.astap = saved.value("astap").toString();
    if (!saved.contains("astap"))
    {
        const auto root = qEnvironmentVariable("ProgramFiles");
        for (const auto& name : {"/astap/astap_cli.exe", "/astap/astap.exe"})
            if (!root.isEmpty() && QFileInfo(root + name).isFile()) { settings.astap = root + name; break; }
    }
    settings.watney = saved.value("watney").toString();
    settings.useWatney = saved.value("useWatney", settings.useWatney).toBool();
    settings.fallback = saved.value("fallback", settings.fallback).toBool();
    settings.fullResolutionForNarrow = saved.value("fullResolutionForNarrow", settings.fullResolutionForNarrow).toBool();
    settings.automaticExposure = saved.value("automaticExposure", settings.automaticExposure).toBool();
    const double limit = saved.value("longestSeconds").toDouble();
    if (limit >= 0.01 && limit <= 30) settings.longestSeconds = limit;
    const int timeout = saved.value("timeoutSeconds").toInt();
    if (timeout >= 1 && timeout <= 600) settings.timeoutSeconds = timeout;
    return settings;
}

bool savePlateSolveSettings(const PlateSolveSettings& settings)
{
    QSettings saved;
    saved.beginGroup("plateSolve");
    saved.setValue("astap", settings.astap);
    saved.setValue("watney", settings.watney);
    saved.setValue("useWatney", settings.useWatney);
    saved.setValue("fallback", settings.fallback);
    saved.setValue("fullResolutionForNarrow", settings.fullResolutionForNarrow);
    saved.setValue("automaticExposure", settings.automaticExposure);
    saved.setValue("longestSeconds", settings.longestSeconds);
    saved.setValue("timeoutSeconds", settings.timeoutSeconds);
    saved.sync();
    return saved.status() == QSettings::NoError;
}
