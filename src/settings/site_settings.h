#pragma once

#include "core/observing_site.h"

#include <QtCore/QString>

#include <vector>

// Single owner for persisted observing site, named site presets, and NTP clock
// check settings in QSettings (Design-7). Preserves every existing key:
// active site under site/* (site/name for the site label), presets under
// site/presets/<key>/* (site for the site label, name for the preset label),
// and NTP under time/ntp and time/ntpServer.

// Saved NTP clock-comparison settings (Settings -> Site and instrument).
struct ClockCheckSettings
{
    bool ntpEnabled{false};
    QString ntpServer{QStringLiteral("pool.ntp.org")};
    bool operator==(const ClockCheckSettings&) const = default;
};

// A named observing-site and instrument configuration saved by the observer.
struct SitePreset
{
    QString name;
    ObservingSite site;
};

[[nodiscard]] ObservingSite savedObservingSite();
void saveObservingSite(const ObservingSite& site);

[[nodiscard]] ClockCheckSettings savedClockCheckSettings();
void saveClockCheckSettings(const ClockCheckSettings& settings);

[[nodiscard]] std::vector<SitePreset> loadSitePresets();
void saveSitePreset(const SitePreset& preset);
void removeSitePreset(const QString& name);
