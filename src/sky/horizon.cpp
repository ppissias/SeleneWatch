#include "sky/horizon.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSettings>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

double wrap(double a)
{
    const double r = std::fmod(a, 360);
    return r < 0 ? r + 360 : r;
}

double boundary(const Horizon::Profile& points, double az, double fallback)
{
    if (points.empty()) return fallback;
    if (points.size() == 1) return points.begin()->second;
    const auto next = points.upper_bound(az);
    const auto left = next == points.begin() ? std::prev(points.end()) : std::prev(next);
    const auto right = next == points.end() ? points.begin() : next;
    return std::lerp(left->second, right->second, wrap(az - left->first) / wrap(right->first - left->first));
}

// A linear segment reaches its extreme at an endpoint. Check both edges
// and every vertex inside the azimuth margin, including narrow peaks across
// north. Leave an absent edge unobstructed instead of inventing a ceiling or
// floor from the padding.
double limit(const Horizon::Profile& points, double az, double azPadding, double altPadding, bool lower)
{
    const double fallback = lower ? 0 : 90;
    if (points.empty()) return fallback;
    const auto combine = [lower](double a, double b) { return lower ? std::max(a, b) : std::min(a, b); };
    double result = boundary(points, wrap(az - azPadding), fallback);
    if (azPadding > 0)
    {
        result = combine(result, boundary(points, wrap(az + azPadding), fallback));
        for (double offset : {-360., 0., 360.})
        {
            auto it = points.lower_bound(az + offset - azPadding);
            for (; it != points.end() && it->first <= az + offset + azPadding; ++it)
                result = combine(result, it->second);
        }
    }
    return result + (lower ? altPadding : -altPadding);
}

QString key(const ObservingSite& site)
{
    // Match SiteDialog's precision and keep punctuation out of registry keys.
    const QJsonArray identity{QString::fromStdString(site.site).trimmed(),
        QString::number(*site.latitudeDeg, 'f', 5), QString::number(*site.longitudeDeg, 'f', 5),
        QString::number(site.heightM.value_or(0), 'f', 0)};
    const auto bytes = QJsonDocument(identity).toJson(QJsonDocument::Compact);
    return "site/horizons/" + QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

QString pairText(double a, double b)
{
    return QString::number(a, 'g', 15) + " " + QString::number(b, 'g', 15) + "\n";
}

} // namespace

SkyOpening Horizon::opening(double az, double azPadding, double altPadding) const
{
    az = wrap(az);
    const auto inside = [=](BlockedSector sector) {
        const double span = sector.end < sector.start ? sector.end + 360 - sector.start : sector.end - sector.start;
        return wrap(az - sector.start) <= span + azPadding || wrap(sector.start - az) <= azPadding;
    };
    const bool limited = fromAz != 0 || toAz != 360;
    const bool blocked = (limited && (fromAz == toAz || inside({double(toAz), double(fromAz)})))
        || std::any_of(sectors.begin(), sectors.end(), inside);
    return {limit(lower, az, azPadding, altPadding, true), limit(upper, az, azPadding, altPadding, false), blocked};
}

QString SkyOpening::obstruction(double altitude) const
{
    if (altitude < 0) return "Below horizon";
    if (blocked) return "Blocked sector";
    if (lower >= upper) return "No opening";
    if (altitude <= lower) return QString("Needs > %1°").arg(lower, 0, 'f', 1);
    if (altitude >= upper) return QString("Needs < %1°").arg(upper, 0, 'f', 1);
    return {};
}

QString Horizon::pairs(const Profile& profile)
{
    QString text;
    for (auto [az, alt] : profile) text += pairText(az, alt);
    return text;
}

QString Horizon::sectorPairs() const
{
    QString text;
    for (auto sector : sectors) text += pairText(sector.start, sector.end);
    return text;
}

bool validHorizonSite(const ObservingSite& site)
{
    return site.hasPosition() && std::abs(*site.latitudeDeg) <= 90 && std::abs(*site.longitudeDeg) <= 180
        && std::isfinite(site.heightM.value_or(0));
}

static std::optional<Horizon> parsePairs(QString lower, QString upper, QString sectors,
    double margin, QString& error, bool importing)
{
    error.clear();
    if (!(margin >= 0 && margin <= 30))
    {
        error = "Margin must be between 0 and 30°.";
        return {};
    }
    Horizon draft;
    draft.margin = margin;
    auto read = [&](QString text, QString name, Horizon::Profile* profile) {
        int line = 0, count = 0;
        for (const auto& raw : text.split('\n'))
        {
            ++line;
            const auto row = raw.section('#', 0, 0).simplified();
            if (row.isEmpty()) continue;
            const auto fields = row.split(' ');
            bool okA, okB;
            const double a = fields.value(0).toDouble(&okA);
            const double b = fields.value(1).toDouble(&okB);
            const QString where = QString("%1 line %2 — ").arg(name).arg(line);
            if (fields.size() != 2 || !okA || !okB || !(a >= 0 && a <= 360)
                || !(b >= 0 && b <= (profile ? 90 : 360)))
            {
                error = where + (profile ? "Enter azimuth 0–360 and altitude 0–90."
                                         : "Enter two azimuths from 0 to 360.");
                return false;
            }
            if (++count > 4096)
            {
                error = where + "Up to 4,096 pairs per list.";
                return false;
            }
            if (profile)
            {
                const auto [it, added] = profile->emplace(wrap(a), b);
                if (!added && it->second != b)
                {
                    error = where + "Conflicting heights at the same azimuth. 360° is 0°.";
                    return false;
                }
            }
            else
            {
                if (a == b || (a == 360 && b == 0))
                {
                    error = where + "Choose different endpoints or use 0 360 for all directions.";
                    return false;
                }
                draft.sectors.push_back({a, b});
            }
        }
        if (importing && profile == &draft.lower && count < 2)
        {
            error = "Import needs at least two azimuth and altitude pairs.";
            return false;
        }
        return true;
    };
    if (!read(lower, importing ? "File" : "Lower", &draft.lower) || !read(upper, "Upper", &draft.upper)
        || !read(sectors, "Blocked", nullptr)) return {};
    return draft;
}

std::optional<Horizon> parseHorizon(QString lower, QString upper, QString sectors, double margin, QString& error)
{
    return parsePairs(lower, upper, sectors, margin, error, false);
}

std::optional<Horizon::Profile> importHorizonEdge(QString text, QString& error)
{
    auto parsed = parsePairs(text, {}, {}, 0, error, true);
    if (!parsed) return {};
    return std::move(parsed->lower);
}

std::optional<Horizon> loadHorizon(const ObservingSite& site, QString& error)
{
    error.clear();
    if (!validHorizonSite(site))
    {
        error = "Set the position in Settings → Site and instrument first.";
        return {};
    }
    const QSettings saved;
    const auto value = saved.value(key(site));
    if (!value.isValid()) return Horizon{};
    const auto data = QJsonDocument::fromJson(value.toByteArray()).array();
    // Older versions stored a seventh value: whether the telescope may move through hidden sky.
    const int from = data.size() == 4 ? 0 : data.at(4).toInt(-1);
    const int to = data.size() == 4 ? 360 : data.at(5).toInt(-1);
    if ((data.size() != 4 && data.size() != 6 && data.size() != 7) || !data[0].isString() || !data[1].isString() || !data[2].isString()
        || from < 0 || from > 359 || to < 1 || to > 360 || from == to)
    {
        error = "Cannot read this site's saved horizon.";
        return {};
    }
    auto horizon = parseHorizon(data[0].toString(), data[1].toString(), data[2].toString(), data[3].toDouble(-1), error);
    if (!horizon) return {};
    horizon->fromAz = from;
    horizon->toAz = to;
    return horizon;
}

bool saveHorizon(const ObservingSite& site, const Horizon& horizon)
{
    if (!validHorizonSite(site) || horizon.fromAz == horizon.toAz) return false;
    const QJsonArray data{Horizon::pairs(horizon.lower), Horizon::pairs(horizon.upper),
        horizon.sectorPairs(), horizon.margin, horizon.fromAz, horizon.toAz};
    QSettings saved;
    saved.setValue(key(site), QJsonDocument(data).toJson(QJsonDocument::Compact));
    saved.sync();
    return saved.status() == QSettings::NoError;
}

SkyDirection trialField(SkyDirection first, double latitudeDeg, double turnDeg, std::chrono::seconds elapsed)
{
    constexpr double rad = std::numbers::pi / 180;
    const double az = first.azimuth * rad, alt = first.altitude * rad;
    const double s = std::sin(latitudeDeg * rad), c = std::cos(latitudeDeg * rad);
    const double east = std::sin(az) * std::cos(alt), north = std::cos(az) * std::cos(alt), up = std::sin(alt);
    // Resolve into the pole and the equatorial plane, advance hour angle,
    // then project back to east, north and up. One sidereal day in seconds.
    const double pole = north * c + up * s, meridian = up * c - north * s;
    const double angle = (turnDeg + elapsed.count() * 360.0 / 86164.09) * rad;
    const double e = east * std::cos(angle) - meridian * std::sin(angle);
    const double m = meridian * std::cos(angle) + east * std::sin(angle);
    return {wrap(std::atan2(e, pole * c - m * s) / rad), std::asin(std::clamp(pole * s + m * c, -1., 1.)) / rad};
}

VisibilityTrial visibilityTrial(double latitude, double longitude, std::chrono::system_clock::time_point start,
    SkyDirection first, double step, std::chrono::minutes interval, std::chrono::minutes adjustment, bool extraChecks)
{
    using namespace std::chrono;
    VisibilityTrial result;
    result.sun = sunDirection(latitude, longitude, start);
    result.moon = moonDirection(latitude, longitude, start);
    const int turns = extraChecks ? 4 : 2;
    result.times.push_back(0min);
    result.fields.push_back(first);
    for (int i = 1; i <= turns; ++i)
    {
        result.times.push_back(interval*i);
        result.fields.push_back(trialField(first,latitude,step*i,interval*i));
    }
    result.times.push_back(turns*interval+adjustment);
    result.fields.push_back(trialField(first,latitude,step*turns,result.times.back()));
    result.daylight = std::any_of(result.times.begin(), result.times.end(), [&](minutes elapsed) {
        return sunAltitudeDegrees(latitude, longitude, start + elapsed) >= 0;
    });
    const auto second = result.fields[1];
    constexpr double rad = std::numbers::pi / 180;
    const double dot = std::sin(first.altitude * rad) * std::sin(second.altitude * rad)
        + std::cos(first.altitude * rad) * std::cos(second.altitude * rad)
            * std::cos((first.azimuth - second.azimuth) * rad);
    result.spacing = std::acos(std::clamp(dot, -1., 1.)) / rad;
    return result;
}
