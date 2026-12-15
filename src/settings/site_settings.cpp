#include "settings/site_settings.h"

#include <QtCore/QSettings>

#include <algorithm>

namespace {

constexpr char kPresetsGroup[] = "site/presets";

// Reads ObservingSite fields from the current QSettings group, mapping the
// site label to siteNameKey ("name" for active site/, "site" for presets).
ObservingSite readSiteFields(const QSettings& saved, const QString& siteNameKey)
{
    ObservingSite site;
    site.observer = saved.value(QStringLiteral("observer")).toString().toStdString();
    site.site = saved.value(siteNameKey).toString().toStdString();
    if (saved.contains(QStringLiteral("latitude")) && saved.contains(QStringLiteral("longitude")))
    {
        site.latitudeDeg = saved.value(QStringLiteral("latitude")).toDouble();
        site.longitudeDeg = saved.value(QStringLiteral("longitude")).toDouble();
        site.heightM = saved.value(QStringLiteral("height"), 0).toDouble();
    }
    site.telescope = saved.value(QStringLiteral("telescope")).toString().toStdString();
    site.apertureMm = saved.value(QStringLiteral("aperture"), 0).toDouble();
    site.focalLengthMm = saved.value(QStringLiteral("focalLength"), 0).toDouble();
    site.pixelSizeUm = saved.value(QStringLiteral("pixelSize"), 0).toDouble();
    return site;
}

void writeSiteFields(QSettings& saved, const ObservingSite& site, const QString& siteNameKey)
{
    saved.setValue(QStringLiteral("observer"), QString::fromStdString(site.observer));
    saved.setValue(siteNameKey, QString::fromStdString(site.site));
    if (site.hasPosition())
    {
        saved.setValue(QStringLiteral("latitude"), *site.latitudeDeg);
        saved.setValue(QStringLiteral("longitude"), *site.longitudeDeg);
        saved.setValue(QStringLiteral("height"), site.heightM.value_or(0));
    }
    else
    {
        saved.remove(QStringLiteral("latitude"));
        saved.remove(QStringLiteral("longitude"));
        saved.remove(QStringLiteral("height"));
    }
    saved.setValue(QStringLiteral("telescope"), QString::fromStdString(site.telescope));
    saved.setValue(QStringLiteral("aperture"), site.apertureMm);
    saved.setValue(QStringLiteral("focalLength"), site.focalLengthMm);
    saved.setValue(QStringLiteral("pixelSize"), site.pixelSizeUm);
}

// A QSettings group name for a preset: letters, digits, '-' and '_' only.
QString presetKeyFor(const QString& name)
{
    QString key;
    for (const QChar ch : name.trimmed())
        key.append(ch.isLetterOrNumber() || ch == '-' || ch == '_' ? ch : QChar('_'));
    return key.isEmpty() ? QStringLiteral("preset") : key.left(48);
}

} // namespace

ObservingSite savedObservingSite()
{
    QSettings saved;
    saved.beginGroup(QStringLiteral("site"));
    const ObservingSite site = readSiteFields(saved, QStringLiteral("name"));
    saved.endGroup();
    return site;
}

void saveObservingSite(const ObservingSite& site)
{
    QSettings saved;
    saved.beginGroup(QStringLiteral("site"));
    writeSiteFields(saved, site, QStringLiteral("name"));
    saved.endGroup();
    saved.sync();
}

ClockCheckSettings savedClockCheckSettings()
{
    const QSettings saved;
    ClockCheckSettings settings;
    settings.ntpEnabled = saved.value(QStringLiteral("time/ntp"), false).toBool();
    settings.ntpServer = saved.value(QStringLiteral("time/ntpServer"), QStringLiteral("pool.ntp.org")).toString();
    return settings;
}

void saveClockCheckSettings(const ClockCheckSettings& settings)
{
    QSettings saved;
    saved.setValue(QStringLiteral("time/ntp"), settings.ntpEnabled);
    saved.setValue(QStringLiteral("time/ntpServer"), settings.ntpServer);
    saved.sync();
}

std::vector<SitePreset> loadSitePresets()
{
    QSettings saved;
    saved.beginGroup(kPresetsGroup);
    std::vector<SitePreset> presets;
    for (const QString& key : saved.childGroups())
    {
        saved.beginGroup(key);
        SitePreset preset;
        preset.name = saved.value(QStringLiteral("name"), key).toString();
        preset.site = readSiteFields(saved, QStringLiteral("site"));
        presets.push_back(std::move(preset));
        saved.endGroup();
    }
    saved.endGroup();
    std::sort(presets.begin(), presets.end(), [](const SitePreset& a, const SitePreset& b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return presets;
}

void saveSitePreset(const SitePreset& preset)
{
    QSettings saved;
    saved.beginGroup(kPresetsGroup);
    const QString key = presetKeyFor(preset.name);
    saved.remove(key);
    saved.beginGroup(key);
    saved.setValue(QStringLiteral("name"), preset.name.trimmed());
    writeSiteFields(saved, preset.site, QStringLiteral("site"));
    saved.endGroup();
    saved.endGroup();
    saved.sync();
}

void removeSitePreset(const QString& name)
{
    QSettings saved;
    saved.beginGroup(kPresetsGroup);
    saved.remove(presetKeyFor(name));
    saved.endGroup();
    saved.sync();
}
