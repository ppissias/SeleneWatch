#include "detector_observation.h"
#include "capture/event_capture.h"
#include "recording/clip_overview.h"
#include "recording/event_metadata.h"
#include "recording/event_writer.h"
#include "recording/nightly_report.h"
#include "recording/meteor_filter.h"
#include "recording/streak_trace.h"
#include "sky/point_spread.h"
#include "sky/sky_exposure.h"
#include "session/session_end.h"
#include "sky/moon_position.h"
#include "sky/sky_schedule.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtGui/QColor>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <cmath>
#include <functional>
#include <random>
#include <set>

namespace {

using namespace std::chrono;

system_clock::time_point utc(int year, unsigned month, unsigned day, int hour, int minute, int second)
{
    return sys_days{std::chrono::year{year} / std::chrono::month{month} / std::chrono::day{day}}
        + hours{hour} + minutes{minute} + seconds{second};
}

// A 128 x 96 Mono8 frame at 30 fps: a level, noise, and what draw adds.
FramePtr frame(uint64_t index, std::mt19937& random, const std::function<double(int x, int y)>& draw = {}, double level = 100)
{
    auto made = std::make_shared<Frame>();
    made->width = 128; made->height = 96; made->frameIndex = index;
    made->timestamp = system_clock::time_point{} + seconds{1'790'000'000} + microseconds{static_cast<int64_t>(index) * 33'333};
    made->testSource = true;
    std::normal_distribution<double> noise(0, 2);
    for (int y = 0; y < 96; ++y)
        for (int x = 0; x < 128; ++x)
            made->data.push_back(static_cast<uint8_t>(std::clamp(std::lround(level + (draw ? draw(x, y) : 0.0) + noise(random)), 0L, 255L)));
    return made;
}

// A square of side 3 centred near (cx, cy).
bool inSquare(int x, int y, double cx, double cy)
{
    return std::abs(x - cx) <= 1.0 && std::abs(y - cy) <= 1.0;
}

QString groupOf(const std::vector<FramePtr>& frames, OverviewRequest request = {})
{
    const ClipOverview overview = makeClipOverview(frames, request);
    return groupName(overview.description.group) + ": " + overview.description.facts;
}

// Feature-46: a trigger at a time after a start, with a patch around (x, y).
TriggerPoint at(double secondsIn, double x, double y, TriggerPoint::Change change = TriggerPoint::Change::Rise)
{
    TriggerPoint point;
    point.change = change;
    point.time = utc(2026, 11, 20, 22, 11, 58) + duration_cast<system_clock::duration>(duration<double>(secondsIn));
    point.frameIndex = static_cast<uint64_t>(std::lround(secondsIn * 30));
    point.peak = QPoint(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
    point.box = QRect(point.peak.x() - 3, point.peak.y() - 4, 7, 9);
    point.pixels = 40;
    point.sigma = 55;
    return point;
}

// An aircraft's strobe as on 20 November 2026: two blinks 0.2 s apart every
// 1.24 s, along a straight line at about 18 px/s, from `start` seconds in.
std::vector<TriggerPoint> strobe(double start, double end, QPointF from, QPointF velocity)
{
    std::vector<TriggerPoint> triggers;
    for (double t = start; t < end; t += 1.24)
        for (double blink : {0.0, 0.2})
        {
            const QPointF p = from + velocity * (t + blink);
            triggers.push_back(at(t + blink, p.x(), p.y()));
        }
    return triggers;
}

// Feature-75: a patch the detector passed, on frame `frame` of a 30 fps clip
// that starts with at(0, ...): its peak, centre and a 3 x 3 box there.
PatchPoint patchAt(uint32_t track, uint64_t frame, double x, double y)
{
    PatchPoint point;
    point.frameIndex = frame;
    point.time = utc(2026, 11, 20, 22, 11, 58) + duration_cast<system_clock::duration>(duration<double>(static_cast<double>(frame) / 30));
    point.track = track;
    point.peak = QPoint(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
    point.centre = QPointF(x, y);
    point.box = QRect(point.peak.x() - 1, point.peak.y() - 1, 3, 3);
    point.pixels = 9;
    point.sigma = 30;
    point.triggered = true;
    return point;
}

QString textOf(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(file.readAll()) : QString();
}

// Feature-86: every link to another page or file opens in a new tab.
bool everySkyReportLinkOpensInNewTab(const QString& html, QString* problem = nullptr)
{
    static const QRegularExpression tag(QStringLiteral("<a\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression href(QStringLiteral("\\bhref\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"));
    static const QRegularExpression target(QStringLiteral("\\btarget\\s*=\\s*[\"']_blank[\"']"));
    static const QRegularExpression rel(QStringLiteral("\\brel\\s*=\\s*[\"']noopener[\"']"));
    for (auto it = tag.globalMatch(html); it.hasNext();)
    {
        const QString text = it.next().captured(0);
        const auto match = href.match(text);
        if (!match.hasMatch()) continue;
        const QString value = match.captured(2).isEmpty() ? match.captured(3) : match.captured(2);
        if (value.startsWith('#')) continue;
        if (!target.match(text).hasMatch() || !rel.match(text).hasMatch())
        {
            if (problem) *problem = text;
            return false;
        }
    }
    return true;
}

} // namespace

// Feature-15: sky extras.
class SkyExtrasTest : public QObject
{
    Q_OBJECT
private slots:
    void geminidReplay_data();
    void geminidReplay();
    void meteorRetention_data();
    void meteorRetention();
    void aFastPathIsKeptBesideAFixedStar();
    void aFaintStreakIsTracedBeyondTheDetector_data();
    void aFaintStreakIsTracedBeyondTheDetector();
    void aStreakThatNearlyGoesOutIsFollowedOn();
    void onlyWhatMovesIsTraced();
    void tracedLightsKeepTheirNumbers();
    void aTracedStreakReachesTheReport();
    void thePicturesShowWhatMoves();
    void aClipKnowsWhereThePictureStood();
    void tracingStaysWithinTheRamCeiling();
    void theLimbAndStarsGiveTheWidthOfAPoint();
    void theEarthlitLimbGivesTheWidthToo();
    void theSunsAltitudeMatchesPublishedValues();
    void theMoonsAltitudeMatchesJplHorizons();
    void theMoonsDistanceAndSizeAgreeWithHorizons();
    void whatChangedBetweenTwoMoonsHasItsCauses();
    void aSessionEndsAtTheFirstConditionMet();
    void theExposureFollowsTheSky();
    void theSkyLevelLeavesTheMaskOut();
    void eachClipGetsAGroup();
    void clipGroupsComeFromWhatWasMeasured();
    void consecutiveClipsOfOneCrossingAreOneEvent();
    void whatTheDetectorFollowedDecidesTheGroup();
    void aSkyPathIsSteadyWhateverElseTwinkles();
    void aSkyPathHoldsInLongExposures();
    void fewSkyPathsComeAboutByChance();
    void theDetectorFollowsALightIntoTheClipAndTheReport();
    void eventCardLinksToItsEventPage();
    void aPolygonMaskIsFilledSavedAndObeyed();
};

// Done-when 1.
void SkyExtrasTest::theSunsAltitudeMatchesPublishedValues()
{
    // NREL's solar position paper (Reda and Andreas, 2004): Golden, Colorado,
    // 2003-10-17 12:30:30 local time (UTC-7). Topocentric zenith 50.11162
    // degrees, which includes about 0.013 degrees of refraction.
    const double golden = sunAltitudeDegrees(39.742476, -105.1786, utc(2003, 10, 17, 19, 30, 30));
    QVERIFY2(std::abs(golden - (90 - 50.11162 - 0.013)) < 0.1, qPrintable(QString::number(golden)));
    // Athens at the June solstice: the highest the Sun gets is 90 - 37.98 + 23.44.
    double highest = -90;
    for (int minute = 0; minute < 180; ++minute)
        highest = std::max(highest, sunAltitudeDegrees(37.98, 23.73, utc(2026, 6, 21, 9, 0, 0) + minutes{minute}));
    QVERIFY2(std::abs(highest - (90 - 37.98 + 23.44)) < 0.1, qPrintable(QString::number(highest)));
    // Midnight in winter in Athens: far below the horizon.
    QVERIFY(sunAltitudeDegrees(37.98, 23.73, utc(2026, 12, 21, 22, 30, 0)) < -60);

    // The next dusk at -10 degrees after an Athens afternoon, then the dawn after it.
    const auto from = utc(2026, 11, 17, 12, 0, 0);
    const auto dusk = nextSunCrossing(37.98, 23.73, -10, from, Crossing::Setting);
    QVERIFY(dusk && *dusk > from && *dusk < from + hours{12});
    QVERIFY(std::abs(sunAltitudeDegrees(37.98, 23.73, *dusk) + 10) < 0.01);
    QVERIFY(sunAltitudeDegrees(37.98, 23.73, *dusk - minutes{1}) > -10);
    // Feature-32: dawn is the next rising crossing, not the dusk that comes first.
    const auto dawn = nextSunCrossing(37.98, 23.73, -10, from, Crossing::Rising);
    QVERIFY(dawn && *dawn > *dusk && *dawn < *dusk + hours{14});
    QVERIFY(std::abs(sunAltitudeDegrees(37.98, 23.73, *dawn) + 10) < 0.01);
    QVERIFY(sunAltitudeDegrees(37.98, 23.73, *dawn - minutes{1}) < -10);
    // No crossing at the pole in polar night.
    QVERIFY(!nextSunCrossing(89.9, 0, -1, utc(2026, 12, 21, 0, 0, 0), Crossing::Rising));
}

// Feature-32: the Moon's topocentric, airless altitude against JPL Horizons
// (observer tables, quantity 4, fetched on 21 November 2026).
void SkyExtrasTest::theMoonsAltitudeMatchesJplHorizons()
{
    struct Published
    {
        double latitude, longitude;
        system_clock::time_point at;
        double altitude;
    };
    const Published published[] = {
        {37.98, 23.73, utc(2026, 11, 21, 0, 0, 0), 14.694419},
        {37.98, 23.73, utc(2026, 11, 21, 4, 0, 0), -27.751358},
        {37.98, 23.73, utc(2026, 11, 21, 8, 0, 0), -42.093332},
        {37.98, 23.73, utc(2026, 11, 21, 12, 0, 0), -9.787921},
        {37.98, 23.73, utc(2026, 11, 21, 16, 0, 0), 35.959954},
        {37.98, 23.73, utc(2026, 11, 21, 20, 0, 0), 63.326636},
        {37.98, 23.73, utc(2026, 11, 22, 0, 0, 0), 27.561805},
        {51.48, 0, utc(2030, 3, 15, 0, 0, 0), 33.929281},
        {51.48, 0, utc(2030, 3, 15, 4, 0, 0), -1.479085},
        {51.48, 0, utc(2030, 3, 15, 8, 0, 0), -21.672969},
        {51.48, 0, utc(2030, 3, 15, 12, 0, 0), -9.381177},
        {51.48, 0, utc(2030, 3, 15, 16, 0, 0), 23.655964},
        {51.48, 0, utc(2030, 3, 15, 20, 0, 0), 52.126091},
        {51.48, 0, utc(2030, 3, 16, 0, 0, 0), 38.050652},
    };
    for (const Published& p : published)
    {
        const double altitude = moonAltitudeDegrees(p.latitude, p.longitude, p.at);
        QVERIFY2(std::abs(altitude - p.altitude) < 0.02,
            qPrintable(QString("%1 against %2").arg(altitude, 0, 'f', 3).arg(p.altitude, 0, 'f', 3)));
    }
    // Athens on 21 November 2026: up at 20:00 UTC, so it sets below 10 degrees later.
    const auto from = utc(2026, 11, 21, 20, 0, 0);
    const auto sets = nextMoonCrossing(37.98, 23.73, 10, from, Crossing::Setting);
    QVERIFY(sets && *sets > from + hours{4} && *sets < from + hours{12});
    QVERIFY(std::abs(moonAltitudeDegrees(37.98, 23.73, *sets) - 10) < 0.01);
    QVERIFY(moonAltitudeDegrees(37.98, 23.73, *sets - minutes{1}) > 10);
    const auto rises = nextMoonCrossing(37.98, 23.73, 10, from, Crossing::Rising);
    QVERIFY(rises && *rises > *sets);
}

// Feature-99, against JPL Horizons (DE441, airless) for three public
// observatories: both hemispheres and the equator, rising, setting and below
// the horizon, close to perigee (November 2016, January 2023, December 2026) and
// to apogee (February 2024).
void SkyExtrasTest::theMoonsDistanceAndSizeAgreeWithHorizons()
{
    struct Site { const char* name; double latitude, longitude, height; };
    constexpr Site greenwich{"Greenwich", 51.4779, 0.0, 46}, siding{"Siding Spring", -31.2733, 149.0661, 1165},
        quito{"Quito", -0.2, -78.5, 2800};
    struct Published
    {
        Site site;
        std::chrono::system_clock::time_point at;
        double geocentricKm, azimuth, altitude, distanceKm, diameter, northAngle;
    };
    const Published published[] = {
        {greenwich, utc(2016, 11, 14, 11, 0, 0), 356510.7, 348.5850, -25.4231, 359215.7, 1995.268, 344.4873},
        {greenwich, utc(2024, 2, 25, 20, 0, 0), 406286.4, 96.4412, 11.3967, 404978.0, 1769.803, 21.8679},
        {greenwich, utc(2024, 2, 25, 23, 30, 0), 406257.6, 145.7683, 37.7875, 402312.6, 1781.528, 21.9072},
        {greenwich, utc(2026, 12, 24, 5, 0, 0), 356670.9, 275.1780, 30.5405, 353396.4, 2028.124, 0.7415},
        {siding, utc(2016, 11, 14, 11, 0, 0), 356510.7, 48.3209, 29.2310, 353343.6, 2028.428, 344.7766},
        {siding, utc(2024, 2, 25, 20, 0, 0), 406286.4, 284.5731, 11.5766, 404955.4, 1769.901, 21.8233},
        {siding, utc(2026, 6, 14, 5, 0, 0), 357757.4, 309.3008, 8.1013, 356791.3, 2008.826, 350.7807},
        {quito, utc(2023, 1, 21, 21, 0, 0), 356569.2, 240.0641, 32.9276, 353059.9, 2030.057, 346.8215},
        {quito, utc(2026, 1, 1, 23, 0, 0), 360362.8, 60.6076, 14.8612, 358672.8, 1998.289, 356.1765},
        {quito, utc(2026, 12, 24, 5, 0, 0), 356670.9, 11.0647, 61.6357, 351043.1, 2041.721, 1.0493},
    };
    const auto apart = [](double a, double b) { return std::abs(std::remainder(a - b, 360.0)); };
    for (const Published& p : published)
    {
        const GeocentricMoon moon = geocentricMoon(p.at);
        const TopocentricMoon seen = topocentricMoon(moon, p.site.latitude, p.site.longitude, p.site.height);
        const MoonMoment moment = moonMoment(p.at, p.site.latitude, p.site.longitude, p.site.height);
        const QByteArray facts = QString("%1: %2 km, %3 km, altitude %4, azimuth %5, %6 arcsec, north %7").arg(p.site.name)
            .arg(moon.distanceKm, 0, 'f', 1).arg(seen.distanceKm, 0, 'f', 1).arg(seen.direction.altitude, 0, 'f', 4)
            .arg(seen.direction.azimuth, 0, 'f', 4).arg(moment.diameterArcsec, 0, 'f', 3).arg(seen.northAngleDeg, 0, 'f', 3).toUtf8();
        QVERIFY2(std::abs(moon.distanceKm - p.geocentricKm) < 15, facts);
        QVERIFY2(std::abs(seen.distanceKm - p.distanceKm) < 15, facts);
        // The part of the turning Earth alone is much better.
        QVERIFY2(std::abs((seen.distanceKm - moon.distanceKm) - (p.distanceKm - p.geocentricKm)) < 1.5, facts);
        QVERIFY2(std::abs(seen.direction.altitude - p.altitude) < 0.01, facts);
        QVERIFY2(apart(seen.direction.azimuth, p.azimuth) < 0.03, facts);
        QVERIFY2(std::abs(moment.diameterArcsec - p.diameter) < 0.1, facts);
        QVERIFY2(apart(seen.northAngleDeg, p.northAngle) < 0.03, facts);
        QCOMPARE(moment.distanceKm, seen.distanceKm);
        QCOMPARE(moment.flatteningArcsec.has_value(), p.altitude > 0.3);
    }
    // Up at the Moon. Facing east while it rises, north lies up and to the left,
    // and east on the sky lies further left, so up is on the other side of north.
    // While it sets it is the reverse, and on the meridian north is up.
    // The Moon comes to the same direction about 50 minutes later each day, so
    // a search of 24 hours can miss it.
    const auto lean = [&](double azimuthWanted) {
        for (auto at = utc(2026, 12, 24, 0, 0, 0); at < utc(2026, 12, 25, 2, 0, 0); at += minutes{5})
            if (const auto seen = topocentricMoon(geocentricMoon(at), 51.4779, 0); seen.direction.altitude > 0
                && std::abs(seen.direction.azimuth - azimuthWanted) < 2)
                return std::remainder(seen.zenithAngleDeg, 360.0);
        return 999.0;
    };
    QVERIFY(lean(90) < -20 && lean(90) > -60);
    QVERIFY(std::abs(lean(180)) < 3);
    QVERIFY(lean(270) > 20 && lean(270) < 60);
}

// Feature-99: the change of the distance is that of the orbit and that of the
// turning Earth, and the air flattens the disk.
void SkyExtrasTest::whatChangedBetweenTwoMoonsHasItsCauses()
{
    // Rising at Greenwich, from Horizons.
    const MoonMoment from = moonMoment(utc(2024, 2, 25, 20, 0, 0), 51.4779, 0, 46);
    const MoonMoment to = moonMoment(utc(2024, 2, 25, 23, 30, 0), 51.4779, 0, 46);
    const MoonChange change = moonChange(from, to);
    QVERIFY2(std::abs(change.orbitKm - (406257.6 - 406286.4)) < 3, qPrintable(QString::number(change.orbitKm)));
    QVERIFY2(std::abs(change.rotationKm - (402312.6 - 404978.0 - 406257.6 + 406286.4)) < 2, qPrintable(QString::number(change.rotationKm)));
    QCOMPARE(change.distanceKm, change.orbitKm + change.rotationKm);
    QVERIFY(std::abs(change.diameterArcsec - (1781.528 - 1769.803)) < 0.02);
    QVERIFY(std::abs(change.diameterPercent - 0.6625) < 0.002);

    // Bennett's refraction is a formula of its own, from the apparent altitude.
    const auto lifted = [](double altitude) {
        double apparent = altitude;
        for (int i = 0; i < 20; ++i)
            apparent = altitude + 1 / std::tan((apparent + 7.31 / (apparent + 4.4)) * 3.14159265358979 / 180) / 60;
        return (apparent - altitude) * 3600;
    };
    for (const MoonMoment& moment : {from, to})
    {
        const double radius = moment.diameterArcsec / 7200, altitude = moment.direction.altitude;
        const double expected = lifted(altitude - radius) - lifted(altitude + radius);
        QVERIFY2(std::abs(*moment.flatteningArcsec - expected) < 0.03 * expected + 0.02,
            qPrintable(QString("%1 against %2").arg(*moment.flatteningArcsec).arg(expected)));
    }
    QVERIFY(*change.flatteningArcsec < -8);
    // No answer with the lower edge below the horizon.
    const MoonMoment below = moonMoment(utc(2016, 11, 14, 11, 0, 0), 51.4779, 0);
    QVERIFY(!below.flatteningArcsec && !moonChange(below, to).flatteningArcsec);
}

// Feature-32: the end of a session is the first ticked condition met.
void SkyExtrasTest::aSessionEndsAtTheFirstConditionMet()
{
    const QTimeZone zone(2 * 3600); // UTC+2, the observer's clock
    ObservingSite athens;
    athens.latitudeDeg = 37.98;
    athens.longitudeDeg = 23.73;
    const auto start = utc(2026, 11, 21, 18, 0, 0); // 20:00 local

    SessionEndSettings settings;
    QVERIFY(!settings.any(true));
    QVERIFY(!plannedEnd(settings, start, athens, true, zone));

    // The next 04:30 local after the start is tomorrow's, 02:30 UTC.
    settings.atLocalTime = true;
    auto end = plannedEnd(settings, start, athens, true, zone);
    QVERIFY(end && end->cause == EndCause::LocalTime);
    QVERIFY(end->time == utc(2026, 11, 22, 2, 30, 0));
    QCOMPARE(localAndUtc(end->time, zone), QString("04:30 local (02:30 UTC)"));
    // A time later the same evening is today's.
    settings.localTime = QTime(21, 0);
    QVERIFY(plannedEnd(settings, start, athens, true, zone)->time == utc(2026, 11, 21, 19, 0, 0));
    settings.atLocalTime = false;

    settings.afterDuration = true;
    settings.durationMinutes = 6 * 60;
    end = plannedEnd(settings, start, athens, true, zone);
    QVERIFY(end && end->cause == EndCause::Duration && end->time == start + hours{6});
    QCOMPARE(endCauseText(settings, EndCause::Duration), QString("6 h 00 min after the start"));
    settings.afterDuration = false;

    // Dawn: the Sun rising through -10 degrees the next morning.
    settings.atDawn = true;
    end = plannedEnd(settings, start, athens, true, zone);
    QVERIFY(end && end->cause == EndCause::Dawn);
    QVERIFY(end->time > start + hours{8} && end->time < start + hours{14});
    QVERIFY(std::abs(sunAltitudeDegrees(37.98, 23.73, end->time) + 10) < 0.01);
    settings.atDawn = false;

    // The Moon sinking below 10 degrees: only for the Moon.
    settings.moonBelow = true;
    end = plannedEnd(settings, start, athens, true, zone);
    QVERIFY(end && end->cause == EndCause::MoonBelow);
    QVERIFY(std::abs(moonAltitudeDegrees(37.98, 23.73, end->time) - 10) < 0.01);
    QVERIFY(!plannedEnd(settings, start, athens, false, zone));
    QVERIFY(!settings.any(false) && settings.any(true));

    // All of them: the first one met. Without a position, dawn and the Moon do not apply.
    settings.atLocalTime = settings.afterDuration = settings.atDawn = true;
    settings.localTime = QTime(4, 30);
    const auto first = plannedEnd(settings, start, athens, true, zone);
    for (const EndCause cause : {EndCause::LocalTime, EndCause::Duration, EndCause::Dawn, EndCause::MoonBelow})
        QVERIFY(first->time <= *endTime(settings, cause, start, athens, true, zone));
    end = plannedEnd(settings, start, ObservingSite{}, true, zone);
    QVERIFY(end && end->cause == EndCause::Duration);
    QVERIFY(!endTime(settings, EndCause::Dawn, start, ObservingSite{}, true, zone));

    QCOMPARE(durationText(hours{3} + minutes{12}), QString("3 h 12 min"));
    QCOMPARE(durationText(seconds{45}), QString("45 s"));
    QCOMPARE(QString(mountAtEndName(MountAtEnd::StopTracking)), QString("stop_tracking"));
}

// Done-when 2: the rule.
void SkyExtrasTest::theExposureFollowsTheSky()
{
    SkyExposureRule rule;
    rule.minExposureUs = 1000; rule.maxExposureUs = 100'000;
    rule.minGain = 0; rule.maxGain = 300; rule.gainStep = 50;
    const auto t0 = steady_clock::time_point{} + hours{1};
    SkyExposureState state;
    // Within the bounds: nothing, ever.
    QVERIFY(!decideSkyExposure(0.15, 10'000, 0, t0, state, rule));
    QVERIFY(!decideSkyExposure(0.15, 10'000, 0, t0 + minutes{5}, state, rule));
    // Too dark: nothing before 60 s outside, then a longer exposure (at most twice).
    QVERIFY(!decideSkyExposure(0.02, 10'000, 0, t0, state, rule));
    QVERIFY(!decideSkyExposure(0.02, 10'000, 0, t0 + seconds{59}, state, rule));
    auto change = decideSkyExposure(0.02, 10'000, 0, t0 + seconds{61}, state, rule);
    QVERIFY(change);
    QCOMPARE(change->exposureUs, 20'000.0);
    QCOMPARE(change->gain, 0.0);
    // Not again within two minutes of a change, however long it stays dark.
    QVERIFY(!decideSkyExposure(0.02, 20'000, 0, t0 + seconds{62}, state, rule));
    QVERIFY(!decideSkyExposure(0.02, 20'000, 0, t0 + seconds{150}, state, rule));
    // At the longest exposure, the gain goes up instead.
    change = decideSkyExposure(0.02, 100'000, 0, t0 + seconds{250}, state, rule);
    QVERIFY(change);
    QCOMPARE(change->exposureUs, 100'000.0);
    QCOMPARE(change->gain, 50.0);
    // Too bright: the gain comes down first, then the exposure, by the ratio.
    SkyExposureState bright;
    QVERIFY(!decideSkyExposure(0.60, 50'000, 100, t0, bright, rule));
    change = decideSkyExposure(0.60, 50'000, 100, t0 + seconds{61}, bright, rule);
    QVERIFY(change && change->gain == 50 && change->exposureUs == 50'000);
    SkyExposureState noGain;
    QVERIFY(!decideSkyExposure(0.60, 50'000, 0, t0, noGain, rule));
    change = decideSkyExposure(0.60, 50'000, 0, t0 + seconds{61}, noGain, rule);
    QVERIFY(change && change->exposureUs == 25'000 && change->gain == 0);
    QVERIFY(change->reason.find("60.0% of full scale") != std::string::npos);
    // At every limit, nothing is left to change.
    SkyExposureState stuck;
    QVERIFY(!decideSkyExposure(0.01, 100'000, 300, t0, stuck, rule));
    QVERIFY(!decideSkyExposure(0.01, 100'000, 300, t0 + seconds{61}, stuck, rule));
}

void SkyExtrasTest::theSkyLevelLeavesTheMaskOut()
{
    // The top half of the frame is bright ground lights; the sky below is dark.
    std::mt19937 random(51);
    const auto lit = frame(0, random, [](int, int y) { return y < 48 ? 150.0 : 0.0; }, 20);
    QVERIFY(skyLevel(*lit, {}).value_or(0) > 0.3);
    const DetectionMask ground({DetectionMask::rectangle(0, 0, 128, 48)});
    const auto sky = skyLevel(*lit, ground);
    QVERIFY2(sky && std::abs(*sky - 20.0 / 255) < 0.02, qPrintable(QString::number(sky.value_or(-1))));
    // Feature-26 review: a mask over the whole frame leaves no sky to
    // measure, which is not the same as a black sky.
    const DetectionMask everything({DetectionMask::rectangle(0, 0, 128, 96)});
    QVERIFY(!skyLevel(*lit, everything));
}

// Feature-46 (it replaced Feature-15's suggested kind): the overview groups a
// clip from its triggers and the run it follows around the peak.
void SkyExtrasTest::eachClipGetsAGroup()
{
    std::mt19937 random(52);
    std::vector<FramePtr> frames;
    // A one-frame flash.
    for (uint64_t i = 0; i < 60; ++i)
        frames.push_back(frame(i, random, [i](int x, int y) { return i == 40 && inSquare(x, y, 60, 40) ? 80.0 : 0.0; }));
    OverviewRequest flash;
    flash.onsetFrameIndex = 40;
    QVERIFY2(groupOf(frames, flash).startsWith("brief:"), qPrintable(groupOf(frames, flash)));

    // A fast straight streak: 4 px a frame for half a second.
    frames.clear();
    for (uint64_t i = 0; i < 70; ++i)
        frames.push_back(frame(i, random, [i](int x, int y) {
            return i >= 40 && i < 55 && inSquare(x, y, 20 + 4.0 * static_cast<double>(i - 40), 30 + 2.0 * static_cast<double>(i - 40)) ? 90.0 : 0.0;
        }));
    QVERIFY2(groupOf(frames).startsWith("moving:"), qPrintable(groupOf(frames)));

    // A steady light crossing slowly, 0.5 px a frame for 3 s.
    frames.clear();
    for (uint64_t i = 0; i < 130; ++i)
        frames.push_back(frame(i, random, [i](int x, int y) {
            return i >= 35 && i < 125 && inSquare(x, y, 20 + 0.5 * static_cast<double>(i - 35), 50) ? 60.0 : 0.0;
        }));
    QVERIFY2(groupOf(frames).startsWith("moving:"), qPrintable(groupOf(frames)));

    // A dark disk crossing a bright scene.
    frames.clear();
    for (uint64_t i = 0; i < 70; ++i)
        frames.push_back(frame(i, random, [i](int x, int y) {
            const double cx = 10 + 5.0 * (static_cast<double>(i) - 40);
            return i >= 40 && i < 60 && std::hypot(x - cx, y - 48.0) <= 6 ? -150.0 : 0.0;
        }, 200));
    QVERIFY2(groupOf(frames).startsWith("moving:"), qPrintable(groupOf(frames)));

    // A large brightening, whatever else.
    OverviewRequest lightning;
    TriggerPoint wide = at(0, 0, 0, TriggerPoint::Change::WideRise);
    wide.share = 0.12;
    lightning.triggers = {wide};
    QVERIFY2(groupOf(frames, lightning).startsWith("wide: a large brightening over 12% of the frame"), qPrintable(groupOf(frames, lightning)));

    // The triggers win over the run: one blink at a time is a flash on its
    // own, but the clip's blinks along a line are a moving light.
    frames.clear();
    for (uint64_t i = 0; i < 130; ++i)
        frames.push_back(frame(i, random, [i](int x, int y) {
            return i >= 35 && (i - 35) % 37 == 0 && inSquare(x, y, 20 + 0.5 * static_cast<double>(i - 35), 50) ? 150.0 : 0.0;
        }));
    OverviewRequest strobing;
    for (uint64_t i = 35; i < 130; i += 37) strobing.triggers.push_back(at((static_cast<double>(i) - 35) / 30, 20 + 0.5 * (static_cast<double>(i) - 35), 50));
    QVERIFY2(groupOf(frames, strobing).startsWith("moving:"), qPrintable(groupOf(frames, strobing)));
    QVERIFY(groupOf(frames, strobing).contains("along a straight line"));
}

// Feature-46: the groups from triggers as they were on a real night (20-21
// November 2026, a fixed camera at 30 fps), which Feature-15's kinds got wrong.
void SkyExtrasTest::clipGroupsComeFromWhatWasMeasured()
{
    // An aircraft's strobe: 28 triggers in blink pairs along a line, which
    // was "flash", then "seeing" when the line was long.
    std::vector<TriggerPoint> aircraft = strobe(0, 16, QPointF(291, 2), QPointF(-17.5, 5.1));
    ClipDescription d = describeClip(aircraft);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.startsWith(QString("%1 triggers on %1 frames over ").arg(aircraft.size())), qPrintable(d.facts));
    QVERIFY2(d.facts.contains("along a straight line from (291, 2) to"), qPrintable(d.facts));
    QVERIFY(d.facts.contains("strongest 55.0 σ"));

    // A few strays elsewhere in the frame are left out and said so.
    for (double t : {3.0, 7.0, 11.0}) aircraft.push_back(at(t, 900, 700));
    d = describeClip(aircraft);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.contains(QString("(%1 of the %2 triggers)").arg(aircraft.size() - 3).arg(aircraft.size())), qPrintable(d.facts));

    // The meteor at 03:49:57: one trigger, a streak on two frames. It was
    // "flash, a rise in place"; it is brief, with its measured patch.
    TriggerPoint meteor = at(0, 542, 230);
    meteor.box = QRect(539, 226, 6, 11);
    meteor.pixels = 22;
    meteor.sigma = 29.2;
    d = describeClip({meteor}, ActivityRun{2, 0.033, 0});
    QCOMPARE(d.group, ClipGroup::Brief);
    QCOMPARE(d.facts, QString("1 trigger, 22 px in a 6 × 11 box at (542, 230), active on 2 frames over 0.033 s, strongest 29.2 σ"));

    // One trigger whose patch the detector followed as it moved for 13.7 s.
    d = describeClip({at(0, 716, 4)}, ActivityRun{411, 13.7, 480});
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.contains("moved 480 px over 13.7 s"), qPrintable(d.facts));

    // A light flickering in one place for 8 s.
    std::vector<TriggerPoint> flicker;
    for (int i = 0; i < 10; ++i) flicker.push_back(at(0.8 * i, 400 + i % 3, 300 + i % 2));
    d = describeClip(flicker);
    QCOMPARE(d.group, ClipGroup::Other);
    QVERIFY2(d.facts.contains("in one place"), qPrintable(d.facts));

    // Seeing or cloud: triggers spread out, not along a line.
    std::mt19937 random(46);
    std::uniform_real_distribution<double> x(0, 1280), y(0, 960);
    std::vector<TriggerPoint> scattered;
    for (int i = 0; i < 14; ++i) scattered.push_back(at(0.7 * i, x(random), y(random)));
    d = describeClip(scattered);
    QCOMPARE(d.group, ClipGroup::Other);
    QVERIFY2(d.facts.contains("not along a straight line"), qPrintable(d.facts));

    // A nearby light over a large share of the frame, with many patches.
    std::vector<TriggerPoint> light = scattered;
    TriggerPoint wide = at(0.7 * 2, 0, 0, TriggerPoint::Change::WideRise);
    wide.share = 0.035;
    light.push_back(wide);
    d = describeClip(light);
    QCOMPARE(d.group, ClipGroup::Wide);
    QVERIFY2(d.facts.startsWith("a large brightening over 3.5% of the frame; 15 triggers on 14 frames"), qPrintable(d.facts));

    // A shadow crossing the Moon: falls along a line.
    std::vector<TriggerPoint> transit;
    for (int i = 0; i < 6; ++i) transit.push_back(at(0.1 * i, 100 + 12 * i, 200, TriggerPoint::Change::Fall));
    d = describeClip(transit);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.startsWith("6 darkening triggers on 6 frames over 0.500 s"), qPrintable(d.facts));

    // A dominant straight transit (e.g. ISS) accompanied by many smaller limb
    // specks (> 20% by count) still classifies as Moving when the line carries
    // the clear majority of detected pixels and signal.
    std::vector<TriggerPoint> issWithSpecks;
    const int issPixels[5] = {370, 763, 874, 789, 714};
    const double issSigma[5] = {15.0, 69.4, 131.9, 72.3, 63.0};
    for (int i = 0; i < 5; ++i)
    {
        TriggerPoint p = at(0.1 * i, 1226 - 110 * i, 1841 - 270 * i, TriggerPoint::Change::Fall);
        p.pixels = issPixels[i];
        p.sigma = issSigma[i];
        issWithSpecks.push_back(p);
    }
    for (int i = 0; i < 11; ++i)
    {
        TriggerPoint speck = at(0.05 * i, 1800 + (i % 4) * 30, 600 + (i % 5) * 40, TriggerPoint::Change::Fall);
        speck.pixels = 25;
        speck.sigma = 7.0;
        issWithSpecks.push_back(speck);
    }
    d = describeClip(issWithSpecks);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.contains("(5 of the 16 triggers)"), qPrintable(d.facts));

    // Equal-sized scattered triggers with recorded pixel counts must still stay Other.
    std::vector<TriggerPoint> scatteredMeasured = scattered;
    for (TriggerPoint& p : scatteredMeasured) { p.pixels = 25; p.sigma = 10.0; }
    QCOMPARE(describeClip(scatteredMeasured).group, ClipGroup::Other);

    // Two patches on one frame are brief, however far apart.
    d = describeClip({at(0, 681, 153), at(0, 652, 178)});
    QCOMPARE(d.group, ClipGroup::Brief);
    QVERIFY2(d.facts.startsWith("2 triggers on 1 frame, up to 38 px apart"), qPrintable(d.facts));

    // Saved by hand, with nothing measured.
    TriggerPoint manual = at(0, 0, 0, TriggerPoint::Change::Manual);
    QCOMPARE(describeClip({manual}).group, ClipGroup::Other);
    QVERIFY(describeClip({manual}).facts.contains("saved by hand"));

    // Feature-104: found only by the faint search. Beside a live trigger the
    // find changes nothing, wherever it is.
    const TriggerPoint find = at(3, 400, 300, TriggerPoint::Change::Faint), second = at(5, 20, 30, TriggerPoint::Change::Faint);
    d = describeClip({find}, ActivityRun{9, 0.3, 200});
    QCOMPARE(d.group, ClipGroup::Faint);
    QCOMPARE(groupTitle(d.group), QString("Faint search"));
    QCOMPARE(d.facts, QString("a possible faint flash at (400, 300), found only by the faint search"));
    QVERIFY(describeClip({manual, find, second}).facts.startsWith("2 possible faint flashes, at (400, 300), (20, 30)"));
    std::vector<TriggerPoint> withFinds = transit;
    withFinds.insert(withFinds.begin(), find);
    withFinds.push_back(second);
    QCOMPARE(describeClip(withFinds).group, ClipGroup::Moving);
    QCOMPARE(describeClip(withFinds).facts, describeClip(transit).facts);
}

// Feature-46: a long crossing is saved as several clips, which the report
// shows as one event.
void SkyExtrasTest::consecutiveClipsOfOneCrossingAreOneEvent()
{
    // The aircraft of 22:11:58: clips of at most 20 s, then single blinks.
    const QPointF from(1276, 146), velocity(-12, 5.3);
    const auto clipOf = [&](double start, double end) { return ClipSpan{strobe(start, end, from, velocity), false, std::nullopt}; };
    std::vector<ClipSpan> clips = {clipOf(0, 20), clipOf(20.6, 40), clipOf(40.5, 52), ClipSpan{{at(64, 1276 - 12 * 64, 146 + 5.3 * 64)}, false, std::nullopt}};
    // A blink 20 s later but nowhere near the line stays an event of its own,
    // and so does a brief flash 10 s after that.
    clips.push_back(ClipSpan{{at(84, 1000, 100)}, false, std::nullopt});
    clips.push_back(ClipSpan{{at(94, 1010, 110)}, false, std::nullopt});
    auto events = clipsIntoEvents(clips);
    QCOMPARE(events.size(), size_t{3});
    QCOMPARE(events[0], (std::vector<size_t>{0, 1, 2, 3}));
    QCOMPARE(events[1], (std::vector<size_t>{4}));
    QCOMPARE(events[2], (std::vector<size_t>{5}));
    std::vector<ClipDescription> members;
    for (size_t c : events[0]) members.push_back(describeClip(clips[c].triggers));
    QCOMPARE(members.back().group, ClipGroup::Brief);
    const std::vector<ClipSpan> crossing(clips.begin(), clips.begin() + 4);
    const ClipDescription event = describeEvent(crossing, members);
    QCOMPARE(event.group, ClipGroup::Moving);
    QVERIFY2(event.facts.contains("over 1 min 4 s, along a straight line from (1276, 146)"), qPrintable(event.facts));

    // Feature-104: a clip of the faint search between two of them is an event of its own.
    std::vector<ClipSpan> between = clips;
    between.insert(between.begin() + 2, ClipSpan{{at(40.2, 700, 900, TriggerPoint::Change::Faint)}, false, std::nullopt});
    between[0].triggers.push_back(at(3, 30, 40, TriggerPoint::Change::Faint));
    events = clipsIntoEvents(between);
    QCOMPARE(events.size(), size_t{4});
    QCOMPARE(events[0], (std::vector<size_t>{0, 1, 3, 4}));
    QCOMPARE(events[1], (std::vector<size_t>{2}));

    // Activity cut at a clip's limit and taken up at once by the next clip
    // is one event, whatever its shape.
    std::mt19937 random(7);
    std::uniform_real_distribution<double> x(0, 1280), y(0, 960);
    ClipSpan cut, next;
    for (int i = 0; i < 20; ++i) cut.triggers.push_back(at(i, x(random), y(random)));
    cut.cut = true;
    cut.end = at(20, 0, 0).time;
    next.triggers = {at(20.03, x(random), y(random)), at(21, x(random), y(random))};
    events = clipsIntoEvents({cut, next});
    QCOMPARE(events.size(), size_t{1});
    // Not when the first clip ended by itself.
    cut.cut = false;
    QCOMPARE(clipsIntoEvents({cut, next}).size(), size_t{2});

    // Feature-79, on the Moon: a clip on the line, but where the light would
    // have to crawl across the gap at a tenth of its speed, is not the same
    // crossing.
    const auto moon = TrackRules::Moon;
    const ClipSpan early{strobe(0, 10, from, velocity), false, std::nullopt, moon};
    const QPointF beyond = from + velocity * 12;
    const ClipSpan late{{at(40, beyond.x(), beyond.y()), at(40.2, beyond.x() - 2.4, beyond.y() + 1.06)}, false, std::nullopt, moon};
    QCOMPARE(clipsIntoEvents({early, late}).size(), size_t{2});
    const QPointF onTime = from + velocity * 40;
    const ClipSpan steady{{at(40, onTime.x(), onTime.y())}, false, std::nullopt, moon};
    QCOMPARE(clipsIntoEvents({early, steady}).size(), size_t{1});

    // Feature-79, 13 December 2026: on the Moon, triggers at the two horns of
    // a crescent, seconds apart, are two places, not a track, and not one event.
    const ClipSpan hornA{{at(0, 1148, 932), at(0.5, 1149, 931), at(1.0, 1148, 933)}, false, std::nullopt, moon};
    const ClipSpan hornB{{at(37.3, 80, 46), at(37.8, 81, 46)}, false, std::nullopt, moon};
    QCOMPARE(clipsIntoEvents({hornA, hornB}).size(), size_t{2});
    std::vector<TriggerPoint> horns = hornA.triggers;
    horns.insert(horns.end(), hornB.triggers.begin(), hornB.triggers.end());
    QVERIFY(describeClip(horns, {}, {}, moon).group != ClipGroup::Moving);

    // Feature-85, 16 December 2026: three flickers of crater shadows that lie on
    // one line, first at 562 and then at 1395 px/s, are not a track. A steady
    // crossing on as few frames is one, and so is one seen in two parts at once.
    const std::vector<TriggerPoint> flickers{at(0, 220, 324), at(1.136, 831, 134), at(1.203, 915, 93)};
    QVERIFY(describeClip(flickers, {}, {}, moon).group != ClipGroup::Moving);
    QCOMPARE(describeClip(flickers).group, ClipGroup::Other); // Feature-145: nor in the sky.
    const std::vector<TriggerPoint> satellite{at(0, 220, 324), at(0.067, 313, 283), at(0.134, 401, 243)};
    QCOMPARE(describeClip(satellite, {}, {}, moon).group, ClipGroup::Moving);
    const std::vector<TriggerPoint> parts{at(0, 220, 324), at(0.067, 308, 285), at(0.067, 318, 281), at(0.134, 401, 243)};
    QCOMPARE(describeClip(parts, {}, {}, moon).group, ClipGroup::Moving);

    // Feature-145: the sky joins clips by the same rule, so stars that twinkle
    // in two places are not one event and not a moving light.
    const auto sky = [](ClipSpan span) { span.rules = TrackRules::Sky; return span; };
    QCOMPARE(clipsIntoEvents({sky(early), sky(late)}).size(), size_t{2});
    QCOMPARE(clipsIntoEvents({sky(early), sky(steady)}).size(), size_t{1});
    QCOMPARE(clipsIntoEvents({sky(hornA), sky(hornB)}).size(), size_t{2});
    QCOMPARE(describeClip(horns).group, ClipGroup::Other);
}

// Done-when 4.
void SkyExtrasTest::aPolygonMaskIsFilledSavedAndObeyed()
{
    // A rectangle masks exactly its pixels; a triangle about half its box.
    std::vector<uint8_t> pixels(20 * 10, 0);
    DetectionMask({DetectionMask::rectangle(2, 3, 5, 4)}).fill(20, 10, pixels.data());
    QCOMPARE(std::count(pixels.begin(), pixels.end(), uint8_t{1}), 20);
    QCOMPARE(pixels[3 * 20 + 2], uint8_t{1});
    QCOMPARE(pixels[3 * 20 + 7], uint8_t{0});
    const MaskShape triangle{{0, 96}, {128, 96}, {64, 40}};
    const DetectionMask mask({triangle});
    std::vector<uint8_t> big(128 * 96, 0);
    mask.fill(128, 96, big.data());
    const auto inside = std::count(big.begin(), big.end(), uint8_t{1});
    QVERIFY(std::abs(static_cast<double>(inside) - 128 * 56 / 2.0) < 128);

    // Saved and read back, and a rectangle saved before polygons still reads.
    QCOMPARE(mask.text(), std::string("0,96 128,96 64,40"));
    QVERIFY(DetectionMask::fromText(mask.text()) == mask);
    QVERIFY(DetectionMask::fromText("0,400,640,80").shapes().front() == DetectionMask::rectangle(0, 400, 640, 80));
    QVERIFY(DetectionMask::fromText("1,2 3,4").empty());
    QVERIFY(!DetectionMask().with({{0, 0}, {1, 1}}).count());

    // A flash under the triangle does not fire; one above it does.
    DetectionSettings settings;
    settings.mask = mask;
    FlashDetector detector(settings);
    std::mt19937 random(53);
    for (uint64_t i = 0; i < 40; ++i) observe(detector, *frame(i, random));
    QVERIFY(!observe(detector, *frame(40, random, [](int x, int y) { return inSquare(x, y, 64, 80) ? 80.0 : 0.0; })));
    QVERIFY(observe(detector, *frame(41, random, [](int x, int y) { return inSquare(x, y, 64, 20) ? 80.0 : 0.0; })));
}

namespace {

// A mono 16-bit frame (12 bits used) drawn by the integral of a Gaussian of
// this sigma over each pixel, sampled 4 x 4, plus noise.
FramePtr drawnFrame(int width, int height, const std::function<double(double, double)>& value, double noise, uint32_t seed)
{
    auto frame = std::make_shared<Frame>();
    frame->width = width; frame->height = height; frame->format = PixelFormat::Mono16; frame->significantBits = 12;
    frame->data.resize(static_cast<size_t>(width) * height * 2);
    std::mt19937 random(seed);
    std::normal_distribution<double> gauss(0, noise);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            double sum = 0;
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) sum += value(x - 0.375 + 0.25 * i, y - 0.375 + 0.25 * j);
            const auto v = static_cast<uint16_t>(std::clamp(sum / 16 + gauss(random), 0.0, 4095.0));
            const size_t k = 2 * (static_cast<size_t>(y) * width + x);
            frame->data[k] = static_cast<uint8_t>(v & 0xff);
            frame->data[k + 1] = static_cast<uint8_t>(v >> 8);
        }
    return frame;
}

} // namespace

// Feature-110: the dim, earthlit edge, too faint for one frame, beside an
// overexposed crescent.
void SkyExtrasTest::theEarthlitLimbGivesTheWidthToo()
{
    for (const double sigma : {1.3, 2.8})
    {
        // Ground 90 ADU over a sky of 120, noise 40. The sunlit part is far above full scale.
        const auto moon = [sigma](double x, double y) {
            const double r = std::hypot(x - 20, y - 150), edge = 0.5 * (1 + std::erf((260 - r) / (sigma * std::sqrt(2.0))));
            return 120 + 90 * edge + (r < 260 && x < 90 ? 9000 : 0);
        };
        std::vector<FramePtr> frames;
        for (uint32_t i = 0; i < kEarthlitFrames; ++i) frames.push_back(drawnFrame(400, 300, moon, 40, 110 + i));
        QVERIFY(!measureLimbWidth(*frames.front()).fwhmPixels);
        const FrameWidth width = measureEarthlitLimbWidth(frames);
        QVERIFY2(width.fwhmPixels, qPrintable(width.problem));
        QVERIFY2(std::abs(*width.fwhmPixels / (2.3548 * sigma) - 1) < 0.2,
            qPrintable(QString("sigma %1: measured %2 px, drawn %3 px").arg(sigma).arg(*width.fwhmPixels).arg(2.3548 * sigma)));
        for (const QPointF& place : width.places)
            QVERIFY(std::abs(std::hypot(place.x() - 20, place.y() - 150) - 260) < 3 && place.x() > 90);
    }

    // Ground with craters and no sky has no limb, and neither has an empty picture.
    const auto ground = [](double x, double y) {
        double v = 400;
        for (int k = 0; k < 12; ++k)
            if (std::hypot(x - 37 * k + 10, y - 80 - 60 * (k % 4)) < 14 + 3 * (k % 5)) v = 250;
        return v;
    };
    const auto even = [](double, double) { return 200.0; };
    for (const std::function<double(double, double)>& picture : {std::function<double(double, double)>(ground), std::function<double(double, double)>(even)})
    {
        std::vector<FramePtr> frames;
        for (uint32_t i = 0; i < kEarthlitFrames; ++i) frames.push_back(drawnFrame(400, 300, picture, 40, 210 + i));
        const FrameWidth none = measureEarthlitLimbWidth(frames);
        QVERIFY(!none.fwhmPixels && !none.problem.isEmpty());
    }
    QVERIFY(!measureEarthlitLimbWidth({}).fwhmPixels);
}

// Feature-79: the width of a point of light from the Moon's limb and from
// stars, on frames whose blur is known.
void SkyExtrasTest::theLimbAndStarsGiveTheWidthOfAPoint()
{
    for (const double sigma : {0.7, 1.2, 2.0})
    {
        // A disk of radius 400 px centred off the frame, 2000 ADU over a sky of 100.
        const auto limb = [sigma](double x, double y) {
            const double r = std::hypot(x + 250, y - 120);
            return 100 + 2000 * 0.5 * (1 + std::erf((400 - r) / (sigma * std::sqrt(2.0))));
        };
        const FramePtr frame = drawnFrame(320, 240, limb, 4, 7);
        const FrameWidth width = measureLimbWidth(*frame);
        QVERIFY2(width.fwhmPixels, qPrintable(width.problem));
        // Drawing integrates each pixel, which the measurement takes out:
        // it must give the drawn sigma, not sigma with the pixel.
        const double expected = 2.3548 * std::sqrt(sigma * sigma + 1.0 / 12);
        QVERIFY2(std::abs(*width.fwhmPixels - 2.3548 * sigma) < 0.08 * 2.3548 * sigma,
            qPrintable(QString("sigma %1: measured %2 px, drawn %3 px (with the pixel %4), %5 edges")
                .arg(sigma).arg(*width.fwhmPixels).arg(2.3548 * sigma).arg(expected).arg(width.used)));
        QVERIFY(width.used >= 5);
        // A box with no edge in it gives no width, and says why.
        const FrameWidth none = measureLimbWidth(*frame, QRect(220, 150, 80, 80));
        QVERIFY(!none.fwhmPixels && !none.problem.isEmpty());
    }

    // A limb drawn above full scale is saturated, and says so.
    const auto bright = [](double x, double y) {
        return 100 + 9000 * 0.5 * (1 + std::erf((400 - std::hypot(x + 250, y - 120)) / 1.4));
    };
    const FrameWidth saturated = measureLimbWidth(*drawnFrame(320, 240, bright, 4, 8));
    QVERIFY(!saturated.fwhmPixels);
    QVERIFY2(saturated.problem.contains("saturated"), qPrintable(saturated.problem));

    // The night's width is the lower quartile of the frames, from five or more.
    QVERIFY(!summarizeWidths({2, 3, 4, 5}));
    const auto summary = summarizeWidths({3, 2, 4, 2.5, 3.5, 0});
    QVERIFY(summary);
    QCOMPARE(summary->frames, 5);
    QCOMPARE(summary->lowerQuartile, 2.5);
    QCOMPARE(summary->median, 3.0);

    // Issue 2.3: limbBoxProblem validates frame overlap and minimum dimensions.
    QVERIFY(limbBoxProblem(QRect(10, 10, 72, 24), QSize(160, 120)).isEmpty());
    QVERIFY(limbBoxProblem(QRect(10, 10, 24, 72), QSize(160, 120)).isEmpty());
    QVERIFY(limbBoxProblem(QRect(10, 20, 120, 80), QSize(128, 64)).isEmpty()); // clipped to 118 x 44
    QVERIFY(limbBoxProblem(QRect(10, 10, 50, 50), QSize(160, 120)).contains("too small"));
    QVERIFY(limbBoxProblem(QRect(10, 10, 100, 20), QSize(160, 120)).contains("too small"));
    QVERIFY(limbBoxProblem(QRect(400, 400, 120, 80), QSize(128, 64)).contains("outside"));
    QVERIFY(limbBoxProblem(QRect(110, 10, 120, 80), QSize(128, 64)).contains("falls inside"));
}

// Feature-75: with the detector's record of what it followed, that record
// decides Moving and how long the light lasted; the overview's run is only
// reported. A clip saved before Feature-75 has no record and keeps the run.
void SkyExtrasTest::whatTheDetectorFollowedDecidesTheGroup()
{
    const TriggerPoint trigger = at(1.0, 60, 40);
    const auto speedOf = [](const QString& facts) {
        const auto match = QRegularExpression(R"(at (\d+) px/s)").match(facts);
        return match.hasMatch() ? match.captured(1).toDouble() : -1.0;
    };

    // The overview's run grew into activity nearby and moved; the detector
    // saw the light on one frame. Brief, with the run reported beside it on the
    // Moon. In the sky it says nothing about the spot (Feature-145).
    const ActivityRun grown{12, 0.4, 40};
    ClipDescription d = describeClip({trigger}, grown, {}, TrackRules::Moon, std::vector<PatchPoint>{patchAt(1, 30, 60, 40)});
    QCOMPARE(d.group, ClipGroup::Brief);
    QVERIFY2(d.facts.contains("followed on 1 frame; clip-only check saw activity on 12 frames over 0.400 s, moving 40 px"), qPrintable(d.facts));
    d = describeClip({trigger}, grown, {}, TrackRules::Sky, std::vector<PatchPoint>{patchAt(1, 30, 60, 40)});
    QCOMPARE(d.group, ClipGroup::Brief);
    QVERIFY2(d.facts.contains("followed on 1 frame") && !d.facts.contains("clip-only"), qPrintable(d.facts));
    // The same clip saved before Feature-75: the run decides, as before.
    QCOMPARE(describeClip({trigger}, grown).group, ClipGroup::Moving);

    // One trigger, then followed for ten frames at 6 px a frame: Moving at
    // 180 px/s, though there was only the one trigger.
    std::vector<PatchPoint> meteor;
    for (uint64_t f = 30; f < 40; ++f) meteor.push_back(patchAt(2, f, 60 + 6.0 * static_cast<double>(f - 30), 40 + 1.0 * static_cast<double>(f - 30)));
    d = describeClip({trigger}, ActivityRun{1, 0, 0}, {}, TrackRules::Sky, meteor);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.contains("1 trigger, followed on 10 frames over 0.300 s along a straight line from (60, 40) to (114, 49)"), qPrintable(d.facts));
    QVERIFY2(std::abs(speedOf(d.facts) - std::hypot(180.0, 30.0)) <= 0.1 * std::hypot(180.0, 30.0), qPrintable(d.facts));

    // Only the exact triggering patch belongs to this lunar track. Manual
    // saves and independent spots must retain their original indices.
    d = describeClip({at(1, 0, 0, TriggerPoint::Change::Manual), trigger, at(1, 15, 15)}, {}, {}, TrackRules::Moon, meteor);
    QVERIFY(!d.onMovingTrack(0));
    QVERIFY(d.onMovingTrack(1));
    QVERIFY(!d.onMovingTrack(2));

    // This extra point lies exactly on the line, but eight pixels ahead
    // of the light at this instant. The overall fit still accepts the line.
    d = describeClip({at(0, 20, 40), at(1, 40, 40), at(2, 60, 40), at(2, 68, 40),
        at(3, 80, 40), at(4, 100, 40), at(5, 120, 40)}, {}, {}, TrackRules::Moon);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY(d.onMovingTrack(2));
    QVERIFY(!d.onMovingTrack(3));
    QVERIFY(d.onMovingTrack(6));

    // Followed in one place for a second: Other, however short the overview's run.
    std::vector<PatchPoint> steady;
    for (uint64_t f = 30; f < 60; ++f) steady.push_back(patchAt(3, f, 60 + (f % 2), 40));
    d = describeClip({trigger}, ActivityRun{1, 0, 0}, {}, TrackRules::Sky, steady);
    QCOMPARE(d.group, ClipGroup::Other);
    QVERIFY2(d.facts.contains("followed on 30 frames over 0.967 s in one place"), qPrintable(d.facts));

    // On the stabilized Moon the light drifts on the sensor with the Moon
    // and stays in one place on it: the centres decide, not the peaks.
    std::vector<PatchPoint> drifting = steady;
    for (size_t i = 0; i < drifting.size(); ++i) drifting[i].peak += QPoint(2 * static_cast<int>(i), 0);
    drifting.front().peak = trigger.peak;
    QCOMPARE(describeClip({trigger}, {}, {}, TrackRules::Moon, drifting).group, ClipGroup::Other);

    // Three separate firings at a fixed lunar position. Only the sensor moved.
    auto fixed = std::vector<TriggerPoint>{at(0,100,100), at(1,115,100), at(2,130,100)};
    QCOMPARE(describeClip(fixed, {}, {}, TrackRules::Moon).group, ClipGroup::Moving);
    fixed[1].sensorOffset = QPoint(15,0);
    fixed[2].sensorOffset = QPoint(30,0);
    QCOMPARE(describeClip(fixed, {}, {}, TrackRules::Moon).group, ClipGroup::Other);
    QCOMPARE(clipsIntoEvents({{{fixed[0], fixed[1]}}, {{fixed[2]}}}).size(), size_t{2});

    // A split Sky clip starts after its original trigger. An omitted track
    // must not masquerade as a short one.
    auto continued = trigger;
    continued.track = 2;
    continued.continuation = true;
    meteor.erase(meteor.begin());
    QCOMPARE(describeClip({continued}, {}, {}, TrackRules::Sky, meteor).group, ClipGroup::Moving);
    continued.track = 42;
    d = describeClip({continued}, {}, {}, TrackRules::Sky, steady);
    QCOMPARE(d.group, ClipGroup::Other);
    QVERIFY(d.facts.contains("track unavailable"));
    // Another light that moves is still reported, and not as the trigger's.
    d = describeClip({continued}, {}, {}, TrackRules::Sky, meteor);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.contains("(no trigger on it); detector track unavailable"), qPrintable(d.facts));
    QVERIFY(!d.onMovingTrack(0));

    // A line of light on one frame is reported as a streak, a measurement
    // and not a name.
    PatchPoint streak = patchAt(4, 30, 60, 40);
    streak.length = 30.2;
    streak.elongation = 10;
    d = describeClip({trigger}, {}, {}, TrackRules::Sky, std::vector<PatchPoint>{streak});
    QCOMPARE(d.group, ClipGroup::Brief);
    QVERIFY2(d.facts.contains("followed on 1 frame, a streak 30 px long on one frame"), qPrintable(d.facts));
    streak.elongation = 2;
    QVERIFY(!describeClip({trigger}, {}, {}, TrackRules::Sky, std::vector<PatchPoint>{streak}).facts.contains("streak"));

    // A short creep of 3 px is no track, under either rules.
    std::vector<PatchPoint> creep;
    for (uint64_t f = 30; f < 34; ++f) creep.push_back(patchAt(5, f, 60 + static_cast<double>(f - 30), 40));
    for (const TrackRules rules : {TrackRules::Sky, TrackRules::Moon})
    {
        d = describeClip({trigger}, {}, {}, rules, creep);
        QCOMPARE(d.group, ClipGroup::Brief);
        QVERIFY2(d.facts.contains("followed on 4 frames over 0.100 s"), qPrintable(d.facts));
    }

    // No patch at the trigger: the trigger alone, as for a shadow confirmed
    // by its motion.
    d = describeClip({trigger}, {}, {}, TrackRules::Sky, std::vector<PatchPoint>{patchAt(6, 30, 10, 10)});
    QCOMPARE(d.group, ClipGroup::Brief);
}

// Feature-145: the trigger of a patch, as the detector records both.
TriggerPoint triggerOf(const PatchPoint& patch)
{
    TriggerPoint trigger;
    trigger.time = patch.time;
    trigger.frameIndex = patch.frameIndex;
    trigger.peak = patch.peak;
    trigger.box = patch.box;
    trigger.pixels = patch.pixels;
    trigger.sigma = patch.sigma;
    trigger.track = patch.track;
    return trigger;
}

ClipDescription describeSky(const std::vector<PatchPoint>& patches)
{
    std::vector<TriggerPoint> triggers;
    for (const PatchPoint& patch : patches)
        if (patch.triggered) triggers.push_back(triggerOf(patch));
    return describeClip(triggers, {}, {}, TrackRules::Sky, patches);
}

// Feature-145: the clips of 30-31 December 2026 that were described wrongly,
// and what stands beside them.
void SkyExtrasTest::aSkyPathIsSteadyWhateverElseTwinkles()
{
    // A meteor on four frames and as many stars, seconds before and after it.
    std::vector<PatchPoint> meteor;
    for (int i = 0; i < 4; ++i) meteor.push_back(patchAt(static_cast<uint32_t>(10 + i), 100 + static_cast<uint64_t>(i), 1275 - 5 * i, 194 + 17.3 * i));
    std::vector<PatchPoint> withStars{patchAt(1, 0, 828, 486), patchAt(2, 20, 612, 800)};
    withStars.insert(withStars.end(), meteor.begin(), meteor.end());
    withStars.push_back(patchAt(3, 170, 1000, 870));
    withStars.push_back(patchAt(4, 230, 828, 487));
    ClipDescription d = describeSky(withStars);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(d.facts.startsWith("8 triggers on 8 frames over 7.7 s, along a straight line from (1275, 194) to (1260, 246) at 540 px/s (4 of the 8 triggers)")
        || d.facts.contains("followed on 4 frames over 0.100 s along a straight line from (1275, 194) to (1260, 246) at 540 px/s (4 of the 8 triggers)"), qPrintable(d.facts));
    for (size_t i = 0; i < 8; ++i) QCOMPARE(d.onMovingTrack(i), i >= 2 && i < 6);

    // Its track broke into two: still one path.
    std::vector<PatchPoint> broken;
    for (int i = 0; i < 7; ++i) broken.push_back(patchAt(i < 4 ? 1 : 2, static_cast<uint64_t>(i), 423 - 4.7 * i, 8 + 13.5 * i));
    for (int i = 0; i < 7; ++i) broken[static_cast<size_t>(i)].triggered = i == 0 || i == 4;
    d = describeSky(broken);
    QVERIFY2(d.facts.contains("2 triggers on 2 frames over 0.133 s, followed on 7 frames over 0.200 s along a straight line from (423, 8) to (395, 89)"), qPrintable(d.facts));

    // 14-15 December 2026: a meteor with uneven steps of 8, 11 and 8 px.
    const std::vector<PatchPoint> uneven{patchAt(1, 0, 918, 546), patchAt(2, 1, 921.3, 553.1), patchAt(3, 2, 925.8, 563), patchAt(4, 3, 929.1, 570.5)};
    QCOMPARE(describeSky(uneven).group, ClipGroup::Moving);

    // Two stars that twinkle in turn, and one whose place wanders by 9 px.
    QCOMPARE(describeSky({patchAt(1, 0, 963, 796), patchAt(2, 50, 1188, 825), patchAt(3, 90, 1188, 825), patchAt(4, 120, 1188, 825)}).group, ClipGroup::Other);
    QCOMPARE(describeSky({patchAt(1, 0, 1253.6, 740.2), patchAt(2, 150, 1255.4, 734.8), patchAt(3, 250, 1255.6, 733.6), patchAt(4, 400, 1259.5, 732.5)}).group, ClipGroup::Other);

    // 14 December 2026: a meteor in the clip of a blinking aircraft. Both are
    // named, and each keeps its own speed.
    std::vector<PatchPoint> both;
    for (int i = 0; i < 20; ++i) both.push_back(patchAt(static_cast<uint32_t>(100 + i), static_cast<uint64_t>(20 * i), 236 - 8.0 * i, 884 - 2.5 * i));
    for (int i = 0; i < 5; ++i) both.push_back(patchAt(static_cast<uint32_t>(200 + i), 210 + static_cast<uint64_t>(i), 283 - 6.0 * i, 453 + 3.5 * i));
    std::stable_sort(both.begin(), both.end(), [](const PatchPoint& a, const PatchPoint& b) { return a.frameIndex < b.frameIndex; });
    d = describeSky(both);
    QVERIFY2(d.facts.contains("along a straight line from (236, 884) to (84, 837) at 13 px/s (20 of the 25 triggers)"), qPrintable(d.facts));
    QVERIFY2(d.facts.endsWith("; another path on 5 frames over 0.133 s from (283, 453) to (259, 467) at 208 px/s"), qPrintable(d.facts));

    // The aircraft goes on in the next clip. The line of the event is the
    // aircraft's, and it still names the meteor.
    std::vector<PatchPoint> next;
    for (int i = 20; i < 30; ++i) next.push_back(patchAt(static_cast<uint32_t>(100 + i), static_cast<uint64_t>(20 * i), 236 - 8.0 * i, 884 - 2.5 * i));
    std::vector<ClipSpan> clips(2);
    for (const PatchPoint& patch : both) clips[0].triggers.push_back(triggerOf(patch));
    for (const PatchPoint& patch : next) clips[1].triggers.push_back(triggerOf(patch));
    const ClipDescription event = describeEvent(clips, {d, describeSky(next)});
    QCOMPARE(event.group, ClipGroup::Moving);
    QVERIFY2(event.facts.contains("another path on 5 frames over 0.133 s from (283, 453) to (259, 467)"), qPrintable(event.facts));
    QCOMPARE(event.facts.count("another path"), 1);
}

// Feature-145: at two seconds a frame, a blink can come anywhere within a
// frame, and a bright light breaks into pieces along its line.
void SkyExtrasTest::aSkyPathHoldsInLongExposures()
{
    const auto slow = [](uint32_t track, uint64_t frame, double x, double y) {
        PatchPoint point = patchAt(track, frame, x, y);
        point.time = utc(2026, 11, 20, 22, 11, 58) + seconds{2 * frame};
        return point;
    };
    // 40 px/s: 80 px a frame, seen up to 38 px early or late.
    const double early[8] = {0, 38, -30, 12, -38, 25, -8, 30};
    std::vector<PatchPoint> blinks, pieces, slowing;
    for (int i = 0; i < 8; ++i) blinks.push_back(slow(static_cast<uint32_t>(i + 1), static_cast<uint64_t>(i), 60 + 80 * i + early[i], 280 - 16 * i - early[i] / 5));
    ClipDescription d = describeSky(blinks);
    QCOMPARE(d.group, ClipGroup::Moving);
    QVERIFY2(!d.facts.contains("of the 8 triggers") && !d.facts.contains("another path"), qPrintable(d.facts));
    for (int i = 0; i < 6; ++i)
        for (int k = -2; k <= 2; ++k) pieces.push_back(slow(static_cast<uint32_t>(10 * i + k + 3), static_cast<uint64_t>(i), 600 - 100 * i + 18 * k, 80 + 40 * i - 7.2 * k));
    d = describeSky(pieces);
    QVERIFY2(d.facts.startsWith("30 triggers on 6 frames over 10.0 s, along a straight line"), qPrintable(d.facts));
    QVERIFY2(!d.facts.contains("of the 30 triggers") && !d.facts.contains("another path"), qPrintable(d.facts));
    // An aircraft that halves its speed in the picture is one light.
    for (int i = 0; i < 14; ++i)
    {
        const double gone = 900 * (1 - std::exp(-2.0 * i / 40));
        slowing.push_back(slow(static_cast<uint32_t>(i + 1), static_cast<uint64_t>(i), gone, 340 - 0.27 * gone));
    }
    d = describeSky(slowing);
    QVERIFY2(!d.facts.contains("of the 14 triggers") && !d.facts.contains("another path"), qPrintable(d.facts));
}

// Feature-145: among many scattered spots, such as a lit cloud's, some always
// lie on a steady path. Without a limit three of four clips with 50 spots had one.
void SkyExtrasTest::fewSkyPathsComeAboutByChance()
{
    std::mt19937 random(145);
    std::uniform_real_distribution<double> x(0, 1280), y(0, 960);
    std::uniform_int_distribution<int> frame(0, 600);
    int found = 0;
    for (int clip = 0; clip < 200; ++clip)
    {
        std::vector<PatchPoint> spots;
        for (uint32_t i = 1; i <= 50; ++i) spots.push_back(patchAt(i, static_cast<uint64_t>(frame(random)), x(random), y(random)));
        if (!skyPaths(spots).empty()) ++found;
    }
    QVERIFY2(found <= 30, qPrintable(QString::number(found)));
}

// Feature-75 end to end: the detector's patches travel with the frames into
// the clip, are written to event.txt, and the nightly report groups the clip
// from them as it was grouped when saved.
void SkyExtrasTest::theDetectorFollowsALightIntoTheClipAndTheReport()
{
    std::mt19937 random(75);
    DetectionSettings settings;
    settings.oneFrame = true;
    CaptureSettings capture;
    capture.target = Target::Sky;
    capture.historySeconds = 1;
    capture.postSeconds = 1;
    std::vector<EventClip> clips;
    EventCapture events(capture, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, settings);
    // A light crossing at 2 px a frame (60 px/s) for 20 frames. Each patch
    // touches the one before, so the detector triggers once and follows it.
    for (uint64_t i = 0; i < 150; ++i)
        events.onFrame(frame(i, random, [i](int x, int y) {
            return i >= 90 && i < 110 && inSquare(x, y, 20 + 2.0 * static_cast<double>(i - 90), 40) ? 80.0 : 0.0;
        }));
    events.finishPartial();
    QCOMPARE(clips.size(), size_t{1});
    const EventClip& clip = clips.front();
    QCOMPARE(clip.triggers.size(), size_t{1});
    QCOMPARE(clip.triggers.front().triggerFrameIndex, uint64_t{90});
    QVERIFY(clip.patchesRecorded);
    // Only the clip's own frames, each once, and the light under one track.
    std::set<uint64_t> recorded;
    uint32_t track = 0;
    int followed = 0;
    for (const FramePatches& entry : clip.patches)
    {
        QVERIFY(entry.frameIndex >= clip.frames.front()->frameIndex && entry.frameIndex <= clip.frames.back()->frameIndex);
        QVERIFY(recorded.insert(entry.frameIndex).second);
        for (const PatchRecord& patch : entry.patches)
        {
            if (entry.frameIndex == 90 && patch.triggered) track = patch.track;
            if (track && patch.track == track) ++followed;
        }
    }
    QVERIFY(track != 0);
    QCOMPARE(followed, 20);

    QTemporaryDir directory;
    QObject context;
    std::vector<ClipWriteResult> results;
    {
        EventWriter writer(&context, directory.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
        writer.setOutputRoot(directory.path(), true);
        writer.submit(clips.front());
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    }
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    const QString text = textOf(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY2(text.contains("\npatch_records: frames="), qPrintable(text));
    QCOMPARE(text.count(QString(" track=%1 ").arg(track)), qsizetype{20});
    const auto group = QRegularExpression(R"(\ngroup: moving \((.*)\); measured)").match(text);
    QVERIFY2(group.hasMatch(), qPrintable(text));
    const QString facts = group.captured(1);
    QVERIFY2(facts.startsWith("1 trigger, followed on 20 frames over 0.633 s along a straight line from (20, 40) to (58, 40) at 60 px/s"),
        qPrintable(facts));

    QString error;
    const QString report = writeNightlyReport(directory.path(), error);
    QVERIFY2(!report.isEmpty(), qPrintable(error));
    const QString html = textOf(report);
    QVERIFY2(html.contains(facts.section(';', 0, 0)), qPrintable(facts));

    // Without its patch lines, as saved before Feature-75, the report falls
    // back to the overview's run, which also saw this light move.
    QFile file(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    QStringList kept;
    for (const QString& line : text.split('\n'))
        if (!line.startsWith("patch")) kept << line;
    file.write(kept.join('\n').toUtf8());
    file.close();
    QVERIFY(!writeNightlyReport(directory.path(), error).isEmpty());
    QVERIFY(!textOf(report).contains("followed on 20 frames"));
    QVERIFY(!text.contains("spot_label="));

    // The identical sequence recorded in Moon mode is labelled at write
    // time, even though only one frame triggered.
    QTemporaryDir lunar;
    clips.front().captureSettings.target = Target::Moon;
    {
        EventWriter writer(&context, lunar.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
        writer.setFlashSolveEnabled(false);
        writer.setOutputRoot(lunar.path(), true);
        writer.submit(clips.front());
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{2}, 10000);
    }
    QVERIFY2(results[1].notSaved.isEmpty(), qPrintable(results[1].notSaved));
    const auto metadata = textOf(QDir(results[1].folder).filePath("event.txt"));
    QVERIFY(metadata.contains("spot_label=moving_track"));
    QVERIFY(metadata.contains("spot_facts="));
    QVERIFY(!writeNightlyReport(lunar.path(), error).isEmpty());
    QVERIFY(textOf(lunar.path() + "/events/event-0001.html").contains("moving track</b>"));
}

// Feature-88: a compact card in the report, and the event's own page with
// the evidence, every evidence link in a new tab.
void SkyExtrasTest::eventCardLinksToItsEventPage()
{
    QTemporaryDir temp;
    const QString watch = temp.filePath("watch");
    const QString name = "20261120-221200-000";
    const QString clipDir = watch + "/clips/" + name;
    QVERIFY(QDir().mkpath(clipDir));
    {
        QFile metadata(clipDir + "/event.txt");
        QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write("mode: sky\ncomplete: yes\ncontains_test_signal: no\nframe_size: 640x480\n"
            "overview: 00_overview.png active_frames=1 changed_pixels=30\n"
            "trigger: trigger_time=2026-11-20T22:12:00.000Z trigger_frame_index=10 kind=automatic "
            "peak_sigma=25.0 bright_pixel_count=10 peak=(100,80) box=(95,75,10,10)\n"
            "0000 9 2026-11-20T22:11:59.967Z ser_utc_ticks=1\n"
            "0001 10 2026-11-20T22:12:00.000Z ser_utc_ticks=2\n");
    }
    {
        QFile ser(clipDir + "/event.ser");
        QVERIFY(ser.open(QIODevice::WriteOnly));
        ser.write("SER-DATA");
    }
    const auto save = [&](const QString& file, int width, int height) {
        QImage image(width, height, QImage::Format_RGB32);
        image.fill(QColor(30, 40, 50));
        return image.save(clipDir + "/" + file);
    };
    QVERIFY(save("00_overview.png", 640, 600));
    QVERIFY(save("01_baseline.png", 640, 480));
    QVERIFY(save("02_event_peak.png", 640, 480));
    QVERIFY(save("03_diff_annotated.png", 640, 480));
    QVERIFY(save("comparison-10.png", 640, 258));
    {
        QImage gif(160, 120, QImage::Format_RGB32);
        gif.fill(QColor(70, 80, 90));
        // The test writes PNG bytes under the GIF name; the reader detects content.
        QVERIFY(gif.save(clipDir + "/04_event_preview.gif", "PNG"));
    }
    {
        QFile journal(watch + "/candidates.txt");
        QVERIFY(journal.open(QIODevice::WriteOnly));
    }
    QString error;
    QVERIFY2(!writeNightlyReport(watch, error).isEmpty(), qPrintable(error));
    const QString report = textOf(watch + "/report.html");
    QVERIFY(report.contains("<article id='event-0'"));
    QVERIFY(report.contains("<a class='detailsBtn' href=\"events/event-0001.html\" target='_blank' rel='noopener'"));
    QVERIFY(report.contains("src='thumbs/" + name + "__00_overview_card.jpg'"));
    QVERIFY(report.contains("class='gifSrc' data-src='clips/" + name + "/04_event_preview.gif'"));
    QVERIFY(!report.contains("class='thumbs'"));
    QString badLink;
    QVERIFY2(everySkyReportLinkOpensInNewTab(report, &badLink), qPrintable(badLink));

    const QString page = textOf(watch + "/events/event-0001.html");
    QVERIFY(page.contains("<a href=\"../report.html\">← Observing report</a>"));
    QVERIFY(page.contains("<span>Event 1 of 1</span>"));
    QVERIFY(page.contains("class='thumbs'"));
    QVERIFY(page.contains("alt=\"Baseline preview\""));
    // The trigger frame's comparison is shown at full size beside its trigger.
    QVERIFY(page.contains("<div class='fcap'>Frame 10 · 1 trigger</div>"));
    QVERIFY(page.contains("src=\"../clips/" + name + "/comparison-10.png\""));
    QVERIFY(!page.contains("alt=\"Frame 10 preview\""));
    for (const QString& title : {QString("Open SER"), QString("Show in folder"), QString("Clip metadata")})
        QVERIFY2(page.contains(">" + title + "</a>"), qPrintable(title));
    QString evidence = page;
    evidence.remove(QRegularExpression("<nav class='evnav'>.*?</nav>"));
    QVERIFY2(everySkyReportLinkOpensInNewTab(evidence, &badLink), qPrintable(badLink));
    const QFileInfo card(watch + "/thumbs/" + name + "__00_overview_card.jpg");
    QVERIFY(card.isFile() && card.size() > 0 && card.size() < 200000);
    // Pages are derived: one for an event that has gone is removed.
    QVERIFY(QFile(watch + "/events/event-0002.html").open(QIODevice::WriteOnly));
    QVERIFY2(!writeNightlyReport(watch, error).isEmpty(), qPrintable(error));
    QVERIFY(!QFileInfo::exists(watch + "/events/event-0002.html"));
}

void SkyExtrasTest::geminidReplay_data()
{
    QTest::addColumn<QString>("id");
    QTest::addColumn<bool>("keep");
    QTest::addColumn<bool>("video");
    QTest::newRow("long") << QString("20261214-204735-132") << true << false;
    QTest::newRow("one trigger") << QString("20261214-211203-144") << true << false;
    QTest::newRow("short") << QString("20261214-221636-775") << true << false;
    QTest::newRow("two tracks") << QString("20261215-034139-536") << true << false;
    QTest::newRow("faint before and after") << QString("20261214-235610-517") << true << true;
    QTest::newRow("faint continuation") << QString("20261215-034258-127") << true << true;
    QTest::newRow("isolated") << QString("20261214-223438-087") << false << true;
    QTest::newRow("slow") << QString("20261214-194122-588") << false << false;
}

void SkyExtrasTest::geminidReplay()
{
    QFETCH(QString, id);
    QFETCH(bool, keep);
    QFETCH(bool, video);
    const QDir root(QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/sky-20261214"));
    if (!root.exists(id)) QSKIP("Optional local December sky clip");
    const auto result = reviewMeteorClip(root.filePath(id));
    const auto expected = keep ? MeteorReview::Decision::Likely : MeteorReview::Decision::Reject;
    QVERIFY2(result.decision == expected, qPrintable(result.reason));
    QCOMPARE(result.examinedFrames, video);
    QVERIFY(root.exists(id + "/event.ser"));
}

void SkyExtrasTest::meteorRetention_data()
{
    QTest::addColumn<QString>("scenario");
    for (const QString name : {"off", "isolated", "faint", "manual", "test", "gap", "partial",
             "mixed", "noisy", "twinkle", "edge", "unrelated", "continued",
             "faint beside others", "jumps beside others", "faint at the edge", "blinking beside others",
             "aircraft beside others", "lit all the time"})
        QTest::newRow(qPrintable(name)) << name;
}

void SkyExtrasTest::meteorRetention()
{
    QFETCH(QString, scenario);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    std::mt19937 random(80);
    DetectionSettings detection;
    detection.sigma = 12;
    detection.minPixels = 4;
    detection.oneFrame = true;
    CaptureSettings capture;
    capture.target = Target::Sky;
    capture.historySeconds = 0.4;
    capture.postSeconds = 0.4;
    std::vector<EventClip> clips;
    EventCapture events(capture, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, detection);
    const int frames = scenario == "unrelated" || scenario == "continued" ? 160 : 120;
    for (int i = 0; i < frames; ++i)
    {
        auto f = std::make_shared<Frame>();
        f->width = 180;
        f->height = 160;
        f->frameIndex = i + (scenario == "gap" && i > 90 ? 1 : 0);
        f->timestamp = utc(2026, 12, 14, 21, 0, 0) + microseconds{i * 33333};
        f->testSource = scenario == "test";
        std::normal_distribution<double> noise(0, 2);
        for (int y = 0; y < f->height; ++y)
            for (int x = 0; x < f->width; ++x)
            {
                double signal = 0;
                if (scenario == "twinkle" || scenario == "edge" || scenario == "unrelated" || scenario == "continued")
                {
                    // A star that brightens where it stands, a hit beside the edge, a hit far from
                    // a slow light that appears on the next frame, and a slow light alone.
                    if (scenario == "twinkle" && inSquare(x, y, 90, 80)) signal = i == 90 ? 100 : std::abs(i - 90) == 1 ? 12 : 0;
                    if (scenario == "edge" && i == 90 && inSquare(x, y, 20, 80)) signal = 100;
                    if (scenario == "continued" && i >= 90 && i < 102 && inSquare(x, y, 150 + (i - 91) / 4, 140)) signal = 100;
                    if (scenario == "unrelated" && ((i == 90 && inSquare(x, y, 20, 10))
                        || (i > 90 && i < 102 && inSquare(x, y, 150 + (i - 91) / 4, 140)))) signal = 100;
                }
                else if (scenario.contains("beside others") || scenario == "faint at the edge")
                {
                    // A streak that moves by its own length from frame to frame. Most of them share
                    // the clip with a star that flickers in one corner, or with a slow light.
                    const int row = scenario == "faint at the edge" ? 20 : 80;
                    const auto streak = [&](int from) { return x >= from && x < from + 13 && std::abs(y - row) <= 1; };
                    if (i == 90 && streak(84)) signal = 100;
                    if (scenario.startsWith("faint") && i == 91 && streak(99)) signal = 10; // Below the trigger threshold.
                    if (scenario.startsWith("jumps") && i > 90 && i <= 92 && streak(84 + 15 * (i - 90))) signal = 100;
                    // Another shows a steady light all the time, and a second one flashes just after the first.
                    if (scenario.startsWith("aircraft") && ((i == 91 && streak(99)) || (std::abs(x - 90) <= 2 && std::abs(y - 80) <= 1))) signal += 10;
                    // An aircraft's long light flashes and stays where it is. Its glow is longer than the flash.
                    if (scenario.startsWith("blinking") && std::abs(i - 90) == 1 && x >= 74 && x <= 106 && std::abs(y - 80) <= 1) signal = 10;
                    // The slow light beside the jumps is on more frames than they are, so it decides the fitted path.
                    if (scenario.startsWith("jumps") && i >= 94 && i <= 101 && inSquare(x, y, 30 + (i - 94) / 4, 140)) signal = 100;
                    else if (scenario != "faint at the edge" && i >= 94 && i <= 101 && i % 2 == 0 && inSquare(x, y, 30, 140)) signal = 100;
                }
                else if (i == 90 && x >= 84 && x <= 96 && std::abs(y - 80) <= 1) signal = 100;
                if (scenario == "lit all the time" && std::abs(x - 150) <= 6 && std::abs(y - 40) <= 1) signal = 10;
                // Single bright pixels near the hit: the overview counts them, the detector does not.
                if (scenario == "noisy" && (i == 94 || i == 95) && std::abs(x - 90) <= 8 && std::abs(y - 80) <= 8
                    && (x - 90) % 8 == 0 && (y - 80) % 8 == 0) signal = 100;
                if (scenario == "faint" && i == 91 && x >= 99 && x <= 111 && std::abs(y - 80) <= 1)
                    signal = 10; // Below the trigger threshold along the same line.
                if (scenario == "mixed" && i == 94 && inSquare(x, y, 150, 40)) signal = 100;
                f->data.push_back(static_cast<uint8_t>(std::lround(60 + signal + noise(random))));
            }
        events.onFrame(f);
    }
    events.finishPartial();
    QCOMPARE(clips.size(), size_t{1});
    auto& clip = clips.front();
    clip.meteorOnly = scenario != "off";
    if (scenario == "manual") clip.triggers.front().kind = TriggerKind::Manual;
    if (scenario == "partial") clip.endReason = "source stopped";
    if (scenario == "continued")
    {
        // The clip before this one ended with the trigger's frame.
        clip.frames.erase(clip.frames.begin(), clip.frames.begin() + clip.framesBefore + 1);
        clip.framesBefore = 0;
        clip.triggers.front().continuesPreviousClip = true;
        clip.continuesClipTriggeredAt = clip.triggers.front().triggerTime - seconds{20};
        std::erase_if(clip.patches, [&](const auto& patch) { return patch.frameIndex < clip.frames.front()->frameIndex; });
    }
    if (scenario == "lit all the time")
    {
        // What the detector passed is put on a light that is there on every frame.
        const auto move = [](auto& seen) { seen.peakX += 60; seen.boxX += 60; seen.peakY -= 40; seen.boxY -= 40; };
        for (ClipTrigger& trigger : clip.triggers) move(trigger);
        for (FramePatches& entry : clip.patches)
            for (PatchRecord& patch : entry.patches)
            {
                move(patch);
                patch.centreX += 60;
                patch.centreY -= 40;
            }
    }
    if (scenario == "faint") QCOMPARE(clip.triggers.size(), size_t{1});
    QObject context;
    std::vector<ClipWriteResult> results;
    QString report;
    {
        EventWriter writer(&context, tmp.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
        writer.setOutputRoot(tmp.path(), true);
        writer.submit(std::move(clip));
        writer.finishReport(tmp.path(), [&](QString path, QString) { report = path; });
        QTRY_VERIFY_WITH_TIMEOUT(!report.isEmpty(), 10000);
    }
    QCOMPARE(results.size(), size_t{1});
    QVERIFY(!results.front().folder.isEmpty());
    const QDir dir(results.front().folder);
    QVERIFY(textOf(dir.filePath("event.txt")).contains("complete: yes"));
    QVERIFY(textOf(tmp.filePath("candidates.txt")).contains("clip=clips/"));
    const auto note = textOf(dir.filePath("meteor.txt"));
    // Everything that was checked and shows no fast track is removed, with its reason in the report.
    const QMap<QString, QString> removed{{"isolated", "Isolated single-frame hit"}, {"noisy", "Isolated single-frame hit"},
        {"mixed", "No fast motion found"}, {"unrelated", "No fast motion found"}, {"continued", "No fast motion found"},
        {"twinkle", "Possible adjacent signal"}, {"edge", "Single hit at the edge of the picture"},
        {"blinking beside others", "No fast motion found"}, {"aircraft beside others", "No fast motion found"},
        {"lit all the time", "Light that was there three frames away"}};
    QVERIFY2(dir.exists("event.ser") != removed.contains(scenario), qPrintable(note));
    if (removed.contains(scenario))
    {
        QVERIFY2(note.contains("decision: Reject\nreason: " + removed.value(scenario)), qPrintable(note));
        QVERIFY(textOf(report).contains(removed.value(scenario)));
        QVERIFY(dir.exists("00_overview.png"));
    }
    else if (scenario.startsWith("faint") || scenario.startsWith("jumps")) QVERIFY2(note.contains("decision: Likely meteor"), qPrintable(note));
    else if (scenario == "off" || scenario == "manual" || scenario == "test") QVERIFY(!dir.exists("meteor.txt"));
    else QVERIFY2(note.contains("decision: Review"), qPrintable(note));
}

// Feature-145, from the second review: a compact meteor whose track breaks on
// every frame, and a star that is lit on the same frames. The order of the two
// in the record decided whether the video was kept.
void SkyExtrasTest::aFastPathIsKeptBesideAFixedStar()
{
    const auto review = [](const QList<int>& steps, const QList<bool>& starFirst) {
        QTemporaryDir dir;
        QString triggers, patches, frames;
        const auto line = [](int index, int track, int x, int y, int pixels) {
            return QString("frame_index=%1 after_s=%2 track=%3 peak=(%4,%5) centre=(%4.00,%5.00) box=(%6,%7,5,5) pixels=%8 "
                "peak_sigma=8.00 length_px=5.0 elongation=1.00 triggered=yes\n").arg(index).arg((index - 10) * 0.033, 0, 'f', 6)
                .arg(track).arg(x).arg(y).arg(x - 2).arg(y - 2).arg(pixels);
        };
        for (int i = 0; i < steps.size(); ++i)
        {
            const int index = 10 + steps[i], x = 100 + 15 * steps[i];
            const QString meteor = "patch: " + line(index, 10 + i, x, 100, 20), star = "patch: " + line(index, 1, 800, 400, 4);
            patches += starFirst[i] ? star + meteor : meteor + star;
            triggers += QString("trigger: trigger_frame_index=%1 bright_pixel_count=20 peak_sigma=8 peak=(%2,100) box=(%3,98,5,5) "
                "kind=automatic patch_track=%4 trigger_time=%5\n").arg(index).arg(x).arg(x - 2).arg(10 + i)
                .arg(QDateTime(QDate(2026, 12, 31), QTime(1, 0), QTimeZone::UTC).addMSecs(33 * steps[i]).toString(Qt::ISODateWithMs));
        }
        for (int i = 0; i < 30; ++i)
            frames += QString("%1 %2 2026-12-31T01:00:00.%3Z\n").arg(i, 4, 10, QChar('0')).arg(i).arg(i, 3, 10, QChar('0'));
        const auto write = [&](const QString& name, const QString& text) {
            QFile file(dir.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) == text.toUtf8().size();
        };
        // The pictures are never opened when the record alone decides.
        if (!write("event.ser", "not a video") || !write("event.txt", QString("mode: sky\nframe_size: 1280x960\ncontains_test_signal: no\n"
                "triggers: %1\n%2patch_records: frames=%1 patches=%3 omitted=0; test\n%4frames_before: 10\nframes_after: 19\n"
                "collection_end: post-event interval complete\n%5complete: yes\n")
                .arg(steps.size()).arg(triggers).arg(2 * steps.size()).arg(patches, frames)))
            return MeteorReview{};
        return reviewMeteorClip(dir.path());
    };
    for (const QList<bool>& order : {QList<bool>{false, false, false}, QList<bool>{false, true, false}, QList<bool>{true, true, true}})
    {
        const MeteorReview kept = review({0, 1, 2}, order);
        QVERIFY2(kept.decision == MeteorReview::Decision::Likely, qPrintable(kept.reason));
        QCOMPARE(kept.reason, QString("Fast motion on successive frames"));
    }
    // One of its frames is missing from the record: two successive ones are left.
    QCOMPARE(review({0, 1, 3}, {false, false, false}).decision, MeteorReview::Decision::Likely);
    // Never on two successive frames: that could be a blinking aircraft.
    QVERIFY(review({0, 2, 4}, {false, false, false}).decision != MeteorReview::Decision::Likely);
}

namespace {

// A sky with noise and a streak that moves by its own length from frame to
// frame: brightness gives its light on frame i, in ADU over noise of 2.
struct DrawnSky
{
    PixelFormat format{PixelFormat::Mono8};
    int frames{120};
    double seconds{1.0 / 30};
    std::function<double(int frame, int x, int y)> light;
    std::function<QPoint(int frame)> offset{[](int) { return QPoint(); }};
};

constexpr int kSkyWidth = 200, kSkyHeight = 120;

std::vector<FramePtr> framesOf(const DrawnSky& sky, const MemoryBudget& budget = {})
{
    std::mt19937 random(145);
    std::normal_distribution<double> noise(0, 2);
    std::vector<FramePtr> frames;
    for (int i = 0; i < sky.frames; ++i)
    {
        auto f = std::make_shared<Frame>(budget);
        f->width = kSkyWidth;
        f->height = kSkyHeight;
        f->format = sky.format;
        f->significantBits = sky.format == PixelFormat::Mono16 ? 12 : 8;
        f->frameIndex = static_cast<uint64_t>(i);
        f->timestamp = utc(2027, 1, 1, 1, 0, 0) + duration_cast<system_clock::duration>(duration<double>(i * sky.seconds));
        const QPoint offset = sky.offset(i);
        for (int y = 0; y < kSkyHeight; ++y)
            for (int x = 0; x < kSkyWidth; ++x)
            {
                const auto value = std::lround(60 + sky.light(i, x - offset.x(), y - offset.y()) + noise(random));
                if (sky.format == PixelFormat::RGB888) f->data.insert(f->data.end(), 3, static_cast<uint8_t>(value));
                else if (sky.format == PixelFormat::Mono16)
                {
                    f->data.push_back(static_cast<uint8_t>((value * 4) & 0xFF));
                    f->data.push_back(static_cast<uint8_t>((value * 4) >> 8));
                }
                else f->data.push_back(static_cast<uint8_t>(value));
            }
        frames.push_back(f);
    }
    return frames;
}

// Ten pixels long and two wide, with its middle at x = 40 on frame 50 and 9 pixels further on each frame.
bool inStreak(int i, int x, int y, double row = 60) { return std::abs(x - (40 + 9.0 * (i - 50))) <= 5 && (y == row || y == row + 1); }

PatchPoint seenAt(const FramePtr& frame, double x, double y, uint32_t track)
{
    PatchPoint patch;
    patch.frameIndex = frame->frameIndex;
    patch.time = frame->timestamp;
    patch.track = track;
    patch.centre = {x, y};
    patch.peak = patch.centre.toPoint();
    patch.box = QRect(patch.peak.x() - 2, patch.peak.y(), 5, 2);
    patch.pixels = 8;
    patch.sigma = 7;
    patch.length = 5;
    patch.elongation = 2.5;
    patch.triggered = true;
    return patch;
}

} // namespace

void SkyExtrasTest::aFaintStreakIsTracedBeyondTheDetector_data()
{
    QTest::addColumn<int>("format");
    QTest::newRow("mono, 8 bits") << static_cast<int>(PixelFormat::Mono8);
    QTest::newRow("mono, 12 bits") << static_cast<int>(PixelFormat::Mono16);
    QTest::newRow("colour") << static_cast<int>(PixelFormat::RGB888);
}

// Feature-145, Part 2: a streak is on ten frames, and the detector had one of them.
void SkyExtrasTest::aFaintStreakIsTracedBeyondTheDetector()
{
    QFETCH(int, format);
    DrawnSky sky{static_cast<PixelFormat>(format)};
    sky.light = [](int i, int x, int y) { return i >= 50 && i < 60 && inStreak(i, x, y) ? i == 54 ? 14.0 : 8.0 : 0.0; };
    std::vector<FramePtr> frames = framesOf(sky);
    StreakTraceRequest request;
    request.patches = {seenAt(frames[54], 76, 60.5, 1)};
    const auto checked = [](const StreakTraces& found) {
        QCOMPARE(found.paths.size(), size_t{1});
        const auto& points = found.paths.front().points;
        QCOMPARE(points.size(), size_t{10});
        QCOMPARE(points.front().frameIndex, uint64_t{50});
        for (const TracePoint& p : points)
        {
            QCOMPARE(p.detected, p.frameIndex == 54);
            QVERIFY(std::abs(p.centre.x() - (40 + 9.0 * (static_cast<double>(p.frameIndex) - 50))) < 1.5 && std::abs(p.centre.y() - 60.5) < 0.6);
        }
    };
    checked(traceStreaks(frames, request));

    // The detector followed it on three frames, under two numbers, with a hole between them.
    request.patches = {seenAt(frames[53], 67, 60.5, 1), seenAt(frames[54], 76, 60.5, 2), seenAt(frames[56], 94, 60.5, 2)};
    const StreakTraces longer = traceStreaks(frames, request);
    QCOMPARE(longer.paths.size(), size_t{1});
    QCOMPARE(longer.paths.front().points.size(), size_t{10});
    QCOMPARE(std::count_if(longer.paths.front().points.begin(), longer.paths.front().points.end(), [](const TracePoint& p) { return p.detected; }), 3);

    // Stars that drift take the picture along, also during the streak. The places of the path stay with the stars.
    sky.offset = [](int i) { return QPoint(i / 20, 10 + i / 4); };
    frames = framesOf(sky);
    request.patches = {seenAt(frames[54], 76, 60.5, 1)};
    for (int i = 0; i < sky.frames; ++i) request.offsets[static_cast<uint64_t>(i)] = sky.offset(i);
    const StreakTraces drifting = traceStreaks(frames, request);
    checked(drifting);
    if (QTest::currentTestFailed()) return;
    for (const TracePoint& p : drifting.paths.front().points)
        QCOMPARE(p.place, p.centre.toPoint() + sky.offset(static_cast<int>(p.frameIndex)));
}

void SkyExtrasTest::onlyWhatMovesIsTraced()
{
    const auto pathsIn = [](const DrawnSky& sky, std::vector<PatchPoint> patches, StreakTraceRequest request = {}) {
        request.patches = std::move(patches);
        return traceStreaks(framesOf(sky), request);
    };
    const auto at = [](int i, double x, double y, uint32_t track = 1) {
        auto f = std::make_shared<Frame>();
        f->frameIndex = static_cast<uint64_t>(i);
        f->timestamp = utc(2027, 1, 1, 1, 0, 0) + duration_cast<system_clock::duration>(duration<double>(i / 30.0));
        return seenAt(f, x, y, track);
    };
    // A particle on one frame, beside a star that twinkles on the frames before and after.
    DrawnSky sky;
    sky.light = [](int i, int x, int y) {
        if (i == 54 && inStreak(54, x, y)) return 30.0;
        return std::abs(x - 92) <= 1 && std::abs(y - 60) <= 1 && i >= 45 && i % 2 ? 20.0 : 0.0;
    };
    QVERIFY(pathsIn(sky, {at(54, 76, 60.5), at(55, 92, 60, 2)}).paths.empty());
    // Noise alone, whatever the detector saw.
    sky.light = [](int, int, int) { return 0.0; };
    QVERIFY(pathsIn(sky, {at(54, 76, 60.5)}).paths.empty());

    // A light that is on three frames and then on none.
    const auto streak = [](int begin, int end) {
        return [=](int i, int x, int y) { return i >= begin && i <= end && inStreak(i, x, y) ? i == 54 ? 14.0 : 8.0 : 0.0; };
    };
    sky.light = streak(53, 55);
    QCOMPARE(pathsIn(sky, {at(54, 76, 60.5)}).paths.size(), size_t{1});
    // Two frames are no path. The meteor filter checks such a pair by itself.
    sky.light = streak(54, 55);
    QVERIFY(pathsIn(sky, {at(54, 76, 60.5)}).paths.empty());

    // The mask hides part of the path, as it does from the detector, and so does a bright light with its margin.
    sky.light = streak(50, 59);
    StreakTraceRequest masked;
    masked.mask = DetectionMask({DetectionMask::rectangle(90, 0, 110, kSkyHeight)});
    const StreakTraces outside = pathsIn(sky, {at(54, 76, 60.5)}, masked);
    QCOMPARE(outside.paths.size(), size_t{1});
    QCOMPARE(outside.paths.front().points.back().frameIndex, uint64_t{55});
    sky.light = [&](int i, int x, int y) { return streak(50, 59)(i, x, y) + (x >= 110 && y >= 70 ? 150 : 0); };
    StreakTraceRequest bright;
    bright.ignoreAboveShare = 0.7;
    bright.ignoreMarginPixels = 12;
    const StreakTraces beside = pathsIn(sky, {at(54, 76, 60.5)}, bright);
    QCOMPARE(beside.paths.size(), size_t{1});
    QCOMPARE(beside.paths.front().points.back().frameIndex, uint64_t{56});

    // A gap in the frames ends the path, and with slow frames nothing is looked for.
    sky.light = streak(50, 59);
    std::vector<FramePtr> frames = framesOf(sky);
    frames.erase(frames.begin() + 57);
    StreakTraceRequest request;
    request.patches = {at(54, 76, 60.5)};
    const StreakTraces cut = traceStreaks(frames, request);
    QCOMPARE(cut.paths.size(), size_t{1});
    QCOMPARE(cut.paths.front().points.back().frameIndex, uint64_t{56});
    sky.seconds = 1;
    const StreakTraces slow = pathsIn(sky, {at(54, 76, 60.5)});
    QVERIFY(slow.paths.empty());
    QCOMPARE(slow.notLookedFor, QString("the frames are more than 0.2 s apart"));
    // A clip of a few frames has no sky to compare with.
    sky.seconds = 1.0 / 30;
    sky.frames = 12;
    sky.light = [](int i, int x, int y) { return inStreak(i + 48, x, y) ? 14.0 : 0.0; };
    QVERIFY(pathsIn(sky, {at(6, 76, 60.5)}).paths.empty());

    // Not every spot of a clip that twinkles everywhere is tried, and that is counted.
    sky.frames = 120;
    sky.light = [](int, int, int) { return 0.0; };
    std::vector<PatchPoint> many;
    for (int i = 0; i < 40; ++i) many.push_back(at(20 + 2 * (i % 7), 10 + 17 * (i % 11), 10 + 23 * (i % 5), static_cast<uint32_t>(i + 1)));
    const StreakTraces busy = pathsIn(sky, many);
    QCOMPARE(busy.tried, 32);
    QCOMPARE(busy.leftOut, 8);
}

// Two streaks on the same frames, and a light that the detector had in two pieces.
void SkyExtrasTest::tracedLightsKeepTheirNumbers()
{
    DrawnSky sky;
    sky.light = [](int i, int x, int y) {
        const bool first = i >= 50 && i < 60 && inStreak(i, x, y, 30);
        const bool second = i >= 52 && i < 58 && inStreak(112 - i, x, y, 80); // The other way.
        return first || second ? i == 54 ? 14.0 : 8.0 : 0.0;
    };
    const auto frames = framesOf(sky);
    StreakTraceRequest request;
    request.patches = {seenAt(frames[54], 74, 30.5, 1), seenAt(frames[54], 79, 30.5, 2), seenAt(frames[54], 112, 80.5, 3)};
    const StreakTraces found = traceStreaks(frames, request);
    QCOMPARE(found.paths.size(), size_t{2});
    for (const StreakTrace& trace : found.paths)
    {
        QSet<uint64_t> once;
        for (const TracePoint& p : trace.points) once.insert(p.frameIndex);
        QCOMPARE(once.size(), static_cast<qsizetype>(trace.points.size()));
        QCOMPARE(std::count_if(trace.points.begin(), trace.points.end(), [](const TracePoint& p) { return p.detected; }), 1);
    }
    TriggerPoint trigger = at(0, 74, 30);
    trigger.time = frames[54]->timestamp;
    trigger.frameIndex = 54;
    trigger.peak = request.patches.front().peak;
    const ClipDescription both = describeClip({trigger}, {}, {}, TrackRules::Sky, request.patches, found.paths);
    QCOMPARE(both.group, ClipGroup::Moving);
    QVERIFY2(both.facts.startsWith("1 trigger, followed on 10 frames over 0.300 s (1 detected, 9 traced) along a straight line from (")
        && both.facts.contains("; another path on 6 frames over 0.167 s (1 detected, 5 traced) from ("), qPrintable(both.facts));
    QVERIFY(both.onMovingTrack(0));
    // A damaged file can hold a path of one frame. It changes nothing.
    std::vector<StreakTrace> damaged = found.paths;
    damaged.insert(damaged.begin(), StreakTrace{{damaged.front().points.back()}});
    QCOMPARE(describeClip({trigger}, {}, {}, TrackRules::Sky, request.patches, damaged).facts, both.facts);

    // A path of a few faint frames has no exact speed.
    StreakTrace three = found.paths.front();
    three.points = {three.points.begin() + 3, three.points.begin() + 6};
    for (int i = 0; i < 3; ++i) three.points[static_cast<size_t>(i)].centre = QPointF(67 + 9 * i, 30.5);
    const ClipDescription few = describeClip({trigger}, {}, 100, TrackRules::Sky, request.patches, {three});
    QVERIFY2(few.facts.contains("(1 detected, 2 traced)") && few.facts.contains(" at about 270 px/s (7.5°/s)"), qPrintable(few.facts));
}

// The night of 1 January 2027: a slow meteor was too faint on every one of three frames and
// went on after them. Where no light is left on them, the path ends before them.
void SkyExtrasTest::aStreakThatNearlyGoesOutIsFollowedOn()
{
    for (const double left : {2.0, 0.0})
    {
        DrawnSky sky;
        sky.light = [left](int i, int x, int y) {
            if (i < 50 || i > 64 || !inStreak(i, x, y)) return 0.0;
            return i >= 55 && i <= 57 ? left : i == 54 ? 14.0 : 8.0;
        };
        const std::vector<FramePtr> frames = framesOf(sky);
        StreakTraceRequest request;
        request.patches = {seenAt(frames[54], 76, 60.5, 1)};
        const StreakTraces found = traceStreaks(frames, request);
        QCOMPARE(found.paths.size(), size_t{1});
        const auto& points = found.paths.front().points;
        QCOMPARE(points.front().frameIndex, uint64_t{50});
        QCOMPARE(points.back().frameIndex, left > 0 ? uint64_t{64} : uint64_t{54});
    }
}

// From the detector to event.txt, the pictures, the meteor filter and the report.
void SkyExtrasTest::aTracedStreakReachesTheReport()
{
    DrawnSky sky;
    sky.light = [](int i, int x, int y) {
        // On one frame bright enough for the detector, then too faint.
        return i >= 52 && i < 60 && inStreak(i, x, y) ? i == 54 ? 40.0 : 7.0 : 0.0;
    };
    std::vector<FramePtr> frames = framesOf(sky);
    DetectionSettings detection;
    detection.sigma = 6;
    detection.minPixels = 4;
    detection.oneFrame = true;
    CaptureSettings capture;
    capture.target = Target::Sky;
    capture.historySeconds = 1.5;
    capture.postSeconds = 1.5;
    QMap<bool, QString> traces, groups;
    for (const bool video : {true, false})
    {
        // Without its video, the clip of a recording names the frames there.
        capture.recordingClipVideo = video;
        std::vector<EventClip> clips;
        EventCapture events(capture, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, detection);
        for (const FramePtr& f : frames)
        {
            auto played = std::make_shared<Frame>(*f);
            played->replayed = true;
            events.onFrame(played);
        }
        events.finishPartial();
        QCOMPARE(clips.size(), size_t{1});
        QCOMPARE(clips.front().triggers.size(), size_t{1});
        QCOMPARE(clips.front().triggers.front().triggerFrameIndex, uint64_t{54});
        clips.front().meteorOnly = video;
        QTemporaryDir root;
        QObject context;
        std::vector<ClipWriteResult> results;
        QString report;
        {
            EventWriter writer(&context, root.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
            writer.setOutputRoot(root.path(), true);
            writer.submit(std::move(clips.front()));
            writer.finishReport(root.path(), [&](QString path, QString) { report = path; });
            QTRY_VERIFY_WITH_TIMEOUT(!report.isEmpty(), 10000);
        }
        QCOMPARE(results.size(), size_t{1});
        const QDir dir(results.front().folder);
        QCOMPARE(dir.exists("event.ser"), video);
        const QString text = textOf(dir.filePath("event.txt"));
        QVERIFY2(text.contains("\nstreak_traces: paths=1 tried=1 left_out=0;"), qPrintable(text));
        QCOMPARE(text.count("\nstreak_trace: path=1 "), qsizetype{8});
        QCOMPARE(text.count(" detected=no\n"), qsizetype{7});
        for (const QString& line : text.split('\n')) if (line.startsWith("streak_trace: ")) traces[video] += line + "\n";
        const auto group = QRegularExpression(R"(\ngroup: moving \((.*)\); measured)").match(text);
        QVERIFY2(group.hasMatch(), qPrintable(text));
        groups[video] = group.captured(1);
        QVERIFY2(groups[video].startsWith("1 trigger, followed on 8 frames over 0.233 s (1 detected, 7 traced) along a straight line from (58, "),
            qPrintable(groups[video]));
        // The strip shows the whole path, from its first faint frame to its last.
        const ClipOverview overview = [&] {
            const auto clip = EventMetadata::inspect(dir, ".", "event.txt");
            OverviewRequest request;
            request.triggers = EventMetadata::spanOf(clip).triggers;
            request.peakFrameIndex = 54;
            request.peakPoint = request.triggers.front().peak;
            request.patches = EventMetadata::patchesOf(clip, EventMetadata::spanOf(clip));
            request.traces = EventMetadata::tracesOf(clip, EventMetadata::spanOf(clip));
            return makeClipOverview(frames, request);
        }();
        QVERIFY(overview.stripFrames == (std::vector<uint64_t>{51, 52, 54, 59, 60}));
        QVERIFY(std::abs(overview.stripCentres[1].x() - 58) <= 2 && std::abs(overview.stripCentres[3].x() - 121) <= 2);
        // The report is made from the files alone and says the same.
        QVERIFY(textOf(report).contains(groups[video].toHtmlEscaped()));
        const QDir pages(root.filePath("events"));
        QCOMPARE(pages.entryList({"event-*.html"}).size(), qsizetype{1});
        QVERIFY(textOf(pages.filePath("event-0001.html")).contains("too faint for the detector"));
        if (video) QVERIFY2(textOf(dir.filePath("meteor.txt")).contains("decision: Likely meteor\nreason: Fast streak traced through the clip"),
            qPrintable(textOf(dir.filePath("meteor.txt"))));
    }
    QCOMPARE(traces[false], traces[true]);
    QCOMPARE(groups[false], groups[true]);
}

// The same night: a particle hit the sensor a second after a meteor and was brighter.
// The pictures, the numbers and the text are about the meteor.
void SkyExtrasTest::thePicturesShowWhatMoves()
{
    for (const bool hit : {true, false})
    {
        DrawnSky sky;
        sky.light = [hit](int i, int x, int y) {
            if (hit && i == 84 && std::abs(x - 30) <= 1 && std::abs(y - 20) <= 1) return 150.0;
            return i >= 52 && i < 60 && inStreak(i, x, y) ? i == 54 ? 40.0 : 7.0 : 0.0;
        };
        DetectionSettings detection;
        detection.sigma = 6;
        detection.minPixels = 4;
        detection.oneFrame = true;
        CaptureSettings capture;
        capture.target = Target::Sky;
        capture.historySeconds = 1.5;
        capture.postSeconds = 1.5;
        std::vector<EventClip> clips;
        EventCapture events(capture, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, detection);
        for (const FramePtr& f : framesOf(sky)) events.onFrame(f);
        events.finishPartial();
        QCOMPARE(clips.size(), size_t{1});
        QCOMPARE(clips.front().triggers.size(), hit ? size_t{2} : size_t{1});
        QCOMPARE(clips.front().peak.frameIndex, hit ? uint64_t{84} : uint64_t{54});
        const double meteor = clips.front().triggers.front().peakSigma;
        QTemporaryDir root;
        QObject context;
        std::vector<ClipWriteResult> results;
        {
            EventWriter writer(&context, root.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
            writer.submit(std::move(clips.front()));
            QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
        }
        const QDir dir(results.front().folder);
        const QString text = textOf(dir.filePath("event.txt"));
        QVERIFY2(text.contains("\npeak_preview_frame_index: 54\n"), qPrintable(text));
        QCOMPARE(text.contains("\npeak_preview_role: strongest patch of the light that moves"), hit);
        QCOMPARE(text.contains("\npeak_preview_role: selected automatic passing patch"), !hit);
        QVERIFY2(QRegularExpression(QString(R"(\ngroup: moving \(.*strongest %1 σ\); measured)").arg(meteor, 0, 'f', 1)).match(text).hasMatch(),
            qPrintable(text));
        // The light in the difference is where the streak was.
        const auto at = QRegularExpression(R"(\npeak_patch: pixels=\d+ peak=\((\d+),(\d+)\))").match(text);
        QVERIFY2(at.hasMatch() && std::abs(at.captured(1).toInt() - 76) <= 6 && std::abs(at.captured(2).toInt() - 60) <= 2, qPrintable(text));
        const auto rise = QRegularExpression(R"(\npeak_delta_adu: (\S+))").match(text);
        QVERIFY2(rise.hasMatch() && rise.captured(1).toDouble() > 30, qPrintable(text));
        QVERIFY(dir.exists("02_event_peak.png") && dir.exists("03_diff_annotated.png"));
    }
}

// While SeleneWatch compensates star drift, the detector knows how far the
// picture had moved on each frame, also on those without a trigger.
void SkyExtrasTest::aClipKnowsWhereThePictureStood()
{
    DrawnSky sky;
    sky.light = [](int i, int x, int y) { return i >= 52 && i < 60 && inStreak(i, x, y) ? i == 54 ? 40.0 : 7.0 : 0.0; };
    sky.offset = [](int i) { return QPoint(i / 20, 10 + i / 4); };
    DetectionSettings detection;
    detection.sigma = 6;
    detection.minPixels = 4;
    detection.oneFrame = true;
    CaptureSettings capture;
    capture.target = Target::Sky;
    capture.historySeconds = 1.5;
    capture.postSeconds = 1.5;
    std::vector<EventClip> clips;
    EventCapture events(capture, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, detection);
    for (const FramePtr& f : framesOf(sky))
    {
        const QPoint moved = sky.offset(static_cast<int>(f->frameIndex));
        FrameShift shift;
        shift.mode = ShiftMode::Integer;
        shift.state = StabilizationState::Locked;
        shift.method = StabilizationMethod::StarField;
        shift.dx = moved.x();
        shift.dy = moved.y();
        events.onFrame(f, {}, shift);
    }
    events.finishPartial();
    QCOMPARE(clips.size(), size_t{1});
    const EventClip& clip = clips.front();
    QCOMPARE(clip.offsets.size(), clip.frames.size());
    for (size_t i = 0; i < clip.offsets.size(); ++i)
    {
        QCOMPARE(clip.offsets[i].frameIndex, clip.frames[i]->frameIndex);
        QCOMPARE(QPoint(clip.offsets[i].x, clip.offsets[i].y), sky.offset(static_cast<int>(clip.offsets[i].frameIndex)));
    }
    QTemporaryDir root;
    QObject context;
    std::vector<ClipWriteResult> results;
    {
        EventWriter writer(&context, root.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
        writer.submit(std::move(clips.front()));
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    }
    const auto saved = EventMetadata::inspect(QDir(results.front().folder), ".", "event.txt");
    const auto traces = EventMetadata::tracesOf(saved, EventMetadata::spanOf(saved));
    QCOMPARE(traces.size(), size_t{1});
    QCOMPARE(traces.front().points.size(), size_t{8});
    for (const TracePoint& p : traces.front().points)
    {
        QVERIFY(std::abs(p.centre.y() - 60.5) < 1);
        QCOMPARE(p.place, p.centre.toPoint() + sky.offset(static_cast<int>(p.frameIndex)));
    }
}

// Feature-146: the frames come first. Without room the light is not traced, and event.txt says so.
void SkyExtrasTest::tracingStaysWithinTheRamCeiling()
{
    DrawnSky sky;
    sky.light = [](int i, int x, int y) { return i >= 52 && i < 60 && inStreak(i, x, y) ? i == 54 ? 40.0 : 7.0 : 0.0; };
    MemoryBudget memory(64 * 1024 * 1024);
    const auto frames = framesOf(sky, memory);
    const size_t held = memory.usage().used;
    StreakTraceRequest request;
    request.patches = {seenAt(frames[54], 76, 60.5, 1)};
    request.mask = DetectionMask({DetectionMask::rectangle(0, 100, kSkyWidth, 20)});
    QCOMPARE(traceStreaks(frames, request).paths.size(), size_t{1});
    // The mask and the pieces were charged, and nothing is left of them.
    QVERIFY(memory.usage().peak >= held + size_t{kSkyWidth} * kSkyHeight);
    QCOMPARE(memory.usage().used, held);

    QVERIFY(memory.setLimit(held));
    QVERIFY_THROWS_EXCEPTION(MemoryLimitError, (void)traceStreaks(frames, request));
    QVERIFY(memory.usage().refused > 0);
    QCOMPARE(memory.usage().used, held);

    EventClip clip;
    clip.frames = frames;
    clip.captureSettings.target = Target::Sky;
    ClipTrigger trigger;
    trigger.onsetFrameIndex = trigger.triggerFrameIndex = 54;
    trigger.triggerTime = frames[54]->timestamp;
    trigger.peakX = 76;
    trigger.peakY = 60;
    trigger.settings.mask = request.mask;
    clip.triggers.push_back(trigger);
    PatchRecord patch;
    patch.track = 1;
    patch.peakX = 76;
    patch.peakY = 60;
    patch.centreX = 76;
    patch.centreY = 60.5f;
    patch.pixels = 8;
    patch.peakSigma = 7;
    clip.patches.push_back({54, {patch}});
    clip.patchesRecorded = true;
    QTemporaryDir root;
    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 256 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
    writer.submit(std::move(clip));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    const QDir folder(results.front().folder);
    const QString note = textOf(folder.filePath("event.txt"));
    QVERIFY2(note.contains("streak_traces: not looked for; the RAM ceiling left no room for it\n") && note.contains("complete: yes"), qPrintable(note));
    QVERIFY(QFileInfo::exists(folder.filePath("event.ser")));
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    SkyExtrasTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "sky_extras_tests.moc"
