#include "recording/moon_report.h"

#include "recording/metadata_text.h"

#include <QtCore/QLocale>
#include <QtCore/QTextStream>

#include <cmath>

namespace MoonReport {

namespace {

QString plain(double value, int decimals)
{
    return QString::number(value, 'f', decimals).replace('-', QChar(0x2212));
}

// 388,964
QString kilometres(double km)
{
    return QLocale(QLocale::English).toString(qRound64(km));
}

QString signedKilometres(double km)
{
    const qint64 whole = qRound64(km);
    return (whole < 0 ? QString(QChar(0x2212)) : whole > 0 ? QString("+") : QString())
        + QLocale(QLocale::English).toString(std::abs(whole)) + " km";
}

// One line of the table; the last two are left out for a single moment.
struct Row
{
    QString name, start, end, change;
};

void writeRow(QTextStream& out, const Row& row, bool single)
{
    out << "<tr><th>" << row.name.toHtmlEscaped() << "</th><td>" << row.start.toHtmlEscaped() << "</td>";
    if (!single) out << "<td>" << row.end.toHtmlEscaped() << "</td><td>" << row.change.toHtmlEscaped() << "</td>";
    out << "</tr>";
}

QString clockTime(const MoonMoment& moment)
{
    return utcDateTime(moment.utc).toString("HH:mm:ss");
}

} // namespace

double Period::minutes() const
{
    return std::chrono::duration<double, std::ratio<60>>(to.utc - from.utc).count();
}

Period period(std::chrono::system_clock::time_point from, std::chrono::system_clock::time_point to,
    double latitudeDeg, double longitudeDeg, double heightM)
{
    return {moonMoment(from, latitudeDeg, longitudeDeg, heightM), moonMoment(to, latitudeDeg, longitudeDeg, heightM)};
}

QString signedNumber(double value, int decimals)
{
    const QString text = plain(value, decimals);
    // "−0.0" and "+0.0" say nothing.
    if (QString::number(value, 'f', decimals).toDouble() == 0) return QString::number(0.0, 'f', decimals);
    return value > 0 ? "+" + text : text;
}

void write(QTextStream& out, const Period& period, std::optional<double> arcsecPerPixel, const QString& scaleFrom)
{
    const MoonMoment &a = period.from, &b = period.to;
    const MoonChange change = moonChange(a, b);
    const bool single = period.isShort();
    out << "<p class='hint'>Calculated from the site and the time, not measured in the pictures.</p>";
    out << "<table class='kv figures'><thead><tr><th></th><td>" << clockTime(a) << " UTC</td>";
    if (!single) out << "<td>" << clockTime(b) << " UTC</td><td>Change</td>";
    out << "</tr></thead><tbody>";
    const auto row = [&](const QString& name, const QString& start, const QString& end, const QString& difference = {}) {
        writeRow(out, {name, start, end, difference}, single);
    };
    row("Height above the horizon", plain(a.direction.altitude, 1) + "°", plain(b.direction.altitude, 1) + "°",
        signedNumber(b.direction.altitude - a.direction.altitude, 1) + "°");
    row("Direction, from north through east", plain(a.direction.azimuth, 0) + "°", plain(b.direction.azimuth, 0) + "°");
    row("Distance from the site", kilometres(a.distanceKm) + " km", kilometres(b.distanceKm) + " km", signedKilometres(change.distanceKm));
    if (!single)
    {
        row("of this, from the turning Earth", {}, {}, signedKilometres(change.rotationKm));
        row("of this, from the Moon's orbit", {}, {}, signedKilometres(change.orbitKm));
    }
    row("Width of the whole disk", plain(a.diameterArcsec, 1) + "″", plain(b.diameterArcsec, 1) + "″",
        signedNumber(change.diameterArcsec, 1) + "″ (" + signedNumber(change.diameterPercent, 2) + " %)");
    const auto flat = [](const MoonMoment& m) { return m.flatteningArcsec ? plain(*m.flatteningArcsec, 1) + "″" : QString("not known"); };
    row("Pressed flat by the air, top to bottom", flat(a), flat(b),
        change.flatteningArcsec ? signedNumber(*change.flatteningArcsec, 1) + "″" : QString());
    if (arcsecPerPixel && *arcsecPerPixel > 0)
    {
        const auto pixels = [&](double arcsec) { return arcsec / *arcsecPerPixel; };
        row("Width in pixels", plain(pixels(a.diameterArcsec), 1), plain(pixels(b.diameterArcsec), 1),
            signedNumber(pixels(change.diameterArcsec), 1));
        if (a.flatteningArcsec && b.flatteningArcsec)
            row("Height in pixels, top to bottom", plain(pixels(a.diameterArcsec - *a.flatteningArcsec), 1),
                plain(pixels(b.diameterArcsec - *b.flatteningArcsec), 1),
                signedNumber(pixels(change.diameterArcsec - *change.flatteningArcsec), 1));
    }
    out << "</tbody></table>";

    out << "<p>";
    if (single)
        out << "These " << std::max(1, static_cast<int>(std::lround(period.minutes()))) << " minutes were too short for a change worth showing.";
    else
    {
        const auto towards = [](double km) { return km > 0 ? " km away from the Moon" : " km towards the Moon"; };
        const auto orbit = [](double km) { return km > 0 ? " km further away" : " km closer"; };
        out << "The turning Earth carried the site " << kilometres(std::abs(change.rotationKm)) << towards(change.rotationKm)
            << ", and the Moon's orbit took the Moon " << kilometres(std::abs(change.orbitKm)) << orbit(change.orbitKm)
            << ". Together the disk became " << plain(std::abs(change.diameterPercent), 2) << " % "
            << (change.diameterPercent < 0 ? "smaller" : "larger") << ".";
        if (change.flatteningArcsec && std::abs(*change.flatteningArcsec) >= 0.1)
            out << " The air lifts the lower edge of the disk more than the upper one, and more so near the horizon: it pressed the disk "
                << plain(std::abs(*change.flatteningArcsec), 1) << "″ " << (*change.flatteningArcsec > 0 ? "flatter" : "less flat") << " at the end.";
    }
    out << "</p><p class='hint'>The whole disk is meant, also when the picture shows only a part of it. The effect of the air is that of standard "
           "air (1010 hPa, 10 °C).";
    if (arcsecPerPixel && *arcsecPerPixel > 0)
        out << " Pixels with " << plain(*arcsecPerPixel, 3) << "″ per pixel, " << scaleFrom.toHtmlEscaped() << ".";
    out << "</p>";
}

} // namespace MoonReport
