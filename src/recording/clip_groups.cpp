#include "recording/clip_groups.h"

#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QStringList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace {

using Clock = std::chrono::system_clock;

// Everything within this long is brief: a few frames at video rates.
constexpr double kBriefSeconds = 0.2;
// A track is at least this long, and its triggers stay on average within the
// larger of kTrackJitter and kTrackTolerance of its length from the line.
constexpr double kMinTrackPixels = 15;
constexpr double kTrackJitter = 3;
constexpr double kTrackTolerance = 0.05;
// At most this share of the triggers may be strays off a track.
constexpr double kStrayShare = 0.2;
// A dominant track may still be found amidst smaller noise triggers when the
// triggers along the line carry at least this share of total pixels and signal.
constexpr double kDominantShare = 0.65;
constexpr size_t kMaxTrackSeeds = 24;
// Positions closer than this are one place.
constexpr double kOnePlacePixels = 10;
// Feature-145, in the sky: every point of a path lies within kTrackJitter of
// one steady motion. A path seen all along may stray more, because an aircraft
// slows down in the picture: by kTrackTolerance of its length, but never more
// than this, to the side, and by this share of its length along it.
constexpr double kMaxPathTolerance = 10;
constexpr double kPathSpeedShare = 0.1;
// The strongest places a path is looked for through, and how many paths one
// clip can have: an aircraft, and a meteor beside it.
constexpr size_t kMaxPathSeeds = 100;
constexpr size_t kMaxPaths = 3;
// A clip that was cut is continued by one that starts this soon after it.
constexpr double kContinuationSeconds = 1;
// A clip joins an event's track when it starts this soon after its last trigger.
constexpr double kMaxTrackGapSeconds = 60;
// Feature-79: a track passes through at least this many separate places, and
// across a gap between clips it keeps its speed within this factor.
constexpr size_t kMinTrackPlaces = 3;
constexpr double kMaxSpeedChange = 2;
// Position along the line against time stays within this share of the
// track's length of a steady motion. An aircraft that halves its speed in
// the frame strays by about 8 %; spots jumping between the horns by far more.
constexpr double kMaxUnsteadyShare = 0.2;
// Feature-85: three spots nearly always pass for a steady motion.
// With fewer frames than this, each step from one frame to the next must also
// fit the speed within this share. What enters or leaves over the limb shows
// only in part, so half its box is allowed as well.
constexpr size_t kFewTrackFrames = 5;
constexpr double kMaxStepChange = 0.25;
// Feature-75: a patch on one frame at least this long, and this many times
// longer than wide, is reported as a streak.
constexpr double kStreakPixels = 10;
constexpr double kStreakElongation = 3;
// Feature-92: triggers on one line across a watch follow each other within
// this long, and lie within kTrackJitter of the steady motion two of them set.
constexpr double kMaxLineGapSeconds = 10;
constexpr size_t kMaxLineTriggers = 5000;

double secondsOf(Clock::duration duration) { return std::chrono::duration<double>(duration).count(); }

bool isPatch(const TriggerPoint& trigger)
{
    return trigger.change == TriggerPoint::Change::Rise || trigger.change == TriggerPoint::Change::Fall;
}

bool isWide(const TriggerPoint& trigger)
{
    return trigger.change == TriggerPoint::Change::WideRise || trigger.change == TriggerPoint::Change::WideFall;
}

// The middle of the patch's box, steadier than its single brightest pixel:
// the middle pixel of the box's first and last.
QPointF centreOf(const TriggerPoint& trigger)
{
    const QPointF sensor = trigger.box.isValid() ? QRectF(trigger.box).center() - QPointF(0.5, 0.5)
                                                 : QPointF(trigger.peak);
    return sensor - trigger.sensorOffset;
}

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

size_t framesOf(const std::vector<const TriggerPoint*>& triggers)
{
    std::set<Clock::rep> times;
    for (const TriggerPoint* trigger : triggers) times.insert(trigger->time.time_since_epoch().count());
    return times.size();
}

double spanOf(const std::vector<const TriggerPoint*>& triggers)
{
    if (triggers.empty()) return 0;
    const auto [first, last] = std::minmax_element(triggers.begin(), triggers.end(),
        [](const TriggerPoint* a, const TriggerPoint* b) { return a->time < b->time; });
    return secondsOf((*last)->time - (*first)->time);
}

QString timeText(double seconds)
{
    if (seconds >= 60)
    {
        const qint64 whole = std::llround(seconds);
        return QString("%1 min %2 s").arg(whole / 60).arg(whole % 60);
    }
    return QString("%1 s").arg(seconds, 0, 'f', seconds < 1 ? 3 : 1);
}

QString pointText(QPointF point)
{
    return QString("(%1, %2)").arg(std::lround(point.x())).arg(std::lround(point.y()));
}

QString speedText(double pixelsPerSecond, std::optional<double> arcsecPerPixel)
{
    QString text = QString("%1 px/s").arg(pixelsPerSecond, 0, 'f', pixelsPerSecond < 10 ? 1 : 0);
    if (arcsecPerPixel) text += QString(" (%1°/s)").arg(pixelsPerSecond * *arcsecPerPixel / 3600, 0, 'f', 2);
    return text;
}

QString twoDigits(double value)
{
    if (!(value > 0)) return "0";
    const int digits = 1 - static_cast<int>(std::floor(std::log10(value)));
    const double step = std::pow(10.0, -digits);
    return QString::number(std::round(value / step) * step, 'f', std::max(0, digits));
}

// A straight track: the triggers lie along one line and advance along it as
// time goes on. The speed may change: an aircraft heading for the horizon
// slows down in the frame.
struct Track
{
    // A point on the line, and the unit direction the triggers went.
    QPointF centre, direction;
    double tolerance{0};
    double duration{0};
    // The first and the last trigger in time.
    QPointF from, to;
    // Which of the triggers given lie on it; strays and wide changes do not.
    std::vector<bool> kept;
    // A group fit allows scatter. An individual trigger must also agree
    // with the fitted position across and along the line at its own time.
    std::vector<bool> matched;
    size_t used{0}, of{0};

    double along(QPointF p) const { const QPointF v = p - centre; return v.x() * direction.x() + v.y() * direction.y(); }
    double offset(QPointF p) const { const QPointF v = p - centre; return std::abs(v.x() * direction.y() - v.y() * direction.x()); }
    // Along the line, from the first trigger to the last.
    double speed() const { return duration > 0 ? (along(to) - along(from)) / duration : 0; }
};

// Whether every step of a short track fits its speed, in px per second along
// the line. Patches on one frame count as one place.
bool stepsFitSpeed(const std::vector<TriggerPoint>& triggers, const std::vector<size_t>& points, const Track& track, double speed)
{
    struct Place { Clock::time_point time; double along{0}, size{0}; int patches{0}; };
    std::vector<Place> places;
    for (const size_t i : points)
    {
        if (places.empty() || places.back().time != triggers[i].time) places.push_back({triggers[i].time});
        Place& place = places.back();
        place.along += track.along(centreOf(triggers[i]));
        place.size = std::max({place.size, double(triggers[i].box.width()), double(triggers[i].box.height())});
        ++place.patches;
    }
    if (places.size() >= kFewTrackFrames) return true;
    for (size_t k = 1; k < places.size(); ++k)
    {
        const Place &from = places[k - 1], &to = places[k];
        const double expected = speed * secondsOf(to.time - from.time);
        const double moved = to.along / to.patches - from.along / from.patches;
        const double allowed = std::max(track.tolerance, kMaxStepChange * std::abs(expected)) + std::max(from.size, to.size) / 2;
        if (std::abs(moved - expected) > allowed) return false;
    }
    return true;
}

// Checks whether time-sorted patch trigger indices lie along one straight line
// and advance monotonically along it. On failure, sets worst to the index
// inside points with the largest residual or backtrack.
std::optional<Track> fitStraightLine(const std::vector<TriggerPoint>& triggers,
    const std::vector<size_t>& points, size_t of, size_t& worst)
{
    Track track;
    const double n = static_cast<double>(points.size());
    double xm = 0, ym = 0, tm = 0;
    const auto origin = triggers[points.front()].time;
    for (size_t i : points)
    {
        const QPointF c = centreOf(triggers[i]);
        xm += c.x();
        ym += c.y();
        tm += secondsOf(triggers[i].time - origin);
    }
    track.centre = QPointF(xm / n, ym / n);
    tm /= n;
    double sxx = 0, syy = 0, sxy = 0;
    for (size_t i : points)
    {
        const QPointF v = centreOf(triggers[i]) - track.centre;
        sxx += v.x() * v.x();
        syy += v.y() * v.y();
        sxy += v.x() * v.y();
    }
    const double angle = 0.5 * std::atan2(2 * sxy, sxx - syy);
    track.direction = QPointF(std::cos(angle), std::sin(angle));
    // Point the line the way the triggers went.
    double progress = 0;
    for (size_t i : points) progress += track.along(centreOf(triggers[i])) * (secondsOf(triggers[i].time - origin) - tm);
    if (progress < 0) track.direction = -track.direction;

    double low = std::numeric_limits<double>::max(), high = -low, squares = 0;
    for (size_t i : points)
    {
        const QPointF c = centreOf(triggers[i]);
        low = std::min(low, track.along(c));
        high = std::max(high, track.along(c));
        squares += track.offset(c) * track.offset(c);
    }
    const double length = high - low;
    track.tolerance = std::max(kTrackJitter, kTrackTolerance * length);
    // Feature-79: two places seen on three frames (the two horns of a
    // crescent, two stars) are not a track. Count separate places along the line, at
    // least kOnePlacePixels apart, or a third of a shorter track's length.
    std::vector<double> stations;
    for (size_t i : points) stations.push_back(track.along(centreOf(triggers[i])));
    std::sort(stations.begin(), stations.end());
    const double apart = std::min(kOnePlacePixels, length / 3);
    size_t places = stations.empty() ? 0 : 1;
    for (size_t k = 1, last = 0; k < stations.size(); ++k)
        if (stations[k] - stations[last] >= apart) { ++places; last = k; }
    // Feature-79: and it advances steadily in time. Fit position along the
    // line against time and measure how far the triggers stray from it.
    double st = 0, ss = 0, stt = 0, sst = 0;
    for (size_t i : points)
    {
        const double t = secondsOf(triggers[i].time - origin), a = track.along(centreOf(triggers[i]));
        st += t; ss += a; stt += t * t; sst += t * a;
    }
    const double timeSpread = stt - st * st / n;
    const double rate = timeSpread > 0 ? (sst - st * ss / n) / timeSpread : 0;
    double unsteady = 0;
    for (size_t i : points)
    {
        const double t = secondsOf(triggers[i].time - origin);
        const double residual = track.along(centreOf(triggers[i])) - (ss / n + rate * (t - st / n));
        unsteady += residual * residual;
    }
    const bool steady = std::sqrt(unsteady / n) <= std::max(track.tolerance, kMaxUnsteadyShare * length)
        && stepsFitSpeed(triggers, points, track, rate);
    // How far each trigger is off the line, or back from the furthest
    // point reached before it.
    double furthest = -std::numeric_limits<double>::max(), worstScore = -1, back = 0;
    worst = 0;
    for (size_t k = 0; k < points.size(); ++k)
    {
        const QPointF c = centreOf(triggers[points[k]]);
        const double behind = std::max(0.0, furthest - track.along(c));
        back = std::max(back, behind);
        const double score = std::max(track.offset(c), behind);
        if (score > worstScore) { worstScore = score; worst = k; }
        furthest = std::max(furthest, track.along(c));
    }
    if (length >= kMinTrackPixels && places >= kMinTrackPlaces && steady && std::sqrt(squares / n) <= track.tolerance
        && back <= 2 * track.tolerance)
    {
        const QPointF first = centreOf(triggers[points.front()]), last = centreOf(triggers[points.back()]);
        track.from = first;
        track.to = last;
        track.duration = secondsOf(triggers[points.back()].time - origin);
        track.kept.assign(triggers.size(), false);
        track.matched.assign(triggers.size(), false);
        for (size_t i : points)
        {
            track.kept[i] = true;
            const auto c = centreOf(triggers[i]);
            const double t = secondsOf(triggers[i].time - origin);
            const double expected = ss / n + rate * (t - st / n);
            track.matched[i] = track.offset(c) <= track.tolerance
                && std::abs(track.along(c) - expected) <= track.tolerance;
        }
        track.used = points.size();
        track.of = of;
        return track;
    }
    return std::nullopt;
}

// Fits a line through the patch triggers, leaving out the worst one at a
// time, up to kStrayShare of them, until the rest lie along it: on average
// within the tolerance, and never going back by more than twice it. Needs
// three frames. If small stray triggers exceed kStrayShare by count, also
// checks for a dominant straight track carrying at least kDominantShare of
// total detected pixels and pixel*sigma signal.
std::optional<Track> straightTrack(const std::vector<TriggerPoint>& triggers)
{
    std::vector<size_t> allPoints;
    for (size_t i = 0; i < triggers.size(); ++i)
        if (isPatch(triggers[i])) allPoints.push_back(i);
    const size_t of = allPoints.size();
    // In time order, so going back along the line can be seen.
    std::stable_sort(allPoints.begin(), allPoints.end(), [&](size_t a, size_t b) { return triggers[a].time < triggers[b].time; });
    const auto framesIn = [&](const std::vector<size_t>& chosen) {
        std::set<Clock::rep> times;
        for (size_t i : chosen) times.insert(triggers[i].time.time_since_epoch().count());
        return times.size();
    };

    std::vector<size_t> points = allPoints;
    size_t strays = static_cast<size_t>(std::floor(kStrayShare * static_cast<double>(of)));
    while (framesIn(points) >= 3)
    {
        size_t worst = 0;
        if (auto track = fitStraightLine(triggers, points, of, worst)) return track;
        if (strays == 0) break;
        points.erase(points.begin() + static_cast<std::ptrdiff_t>(worst));
        --strays;
    }

    // Dominant-track fallback: a prominent moving object (such as the ISS)
    // accompanied by many small limb/seeing specks. Requires recorded pixel
    // areas so uniform synthetic/unmeasured triggers keep the count rule.
    if (framesIn(allPoints) < 3) return std::nullopt;
    const auto signalOf = [&](size_t i) {
        return static_cast<double>(std::max(0, triggers[i].pixels)) * std::max(1.0, triggers[i].sigma);
    };
    double totalPixels = 0, totalSignal = 0;
    for (size_t i : allPoints)
    {
        totalPixels += static_cast<double>(std::max(0, triggers[i].pixels));
        totalSignal += signalOf(i);
    }
    if (totalPixels <= 0 || totalSignal <= 0) return std::nullopt;

    std::vector<size_t> seeds = allPoints;
    std::stable_sort(seeds.begin(), seeds.end(), [&](size_t a, size_t b) { return signalOf(a) > signalOf(b); });
    if (seeds.size() > kMaxTrackSeeds) seeds.resize(kMaxTrackSeeds);

    std::optional<Track> bestTrack;
    double bestSignal = 0;
    for (size_t a = 0; a < seeds.size(); ++a)
    {
        for (size_t b = a + 1; b < seeds.size(); ++b)
        {
            const size_t ia = seeds[a], ib = seeds[b];
            if (triggers[ia].time == triggers[ib].time) continue;
            const QPointF pa = centreOf(triggers[ia]), pb = centreOf(triggers[ib]);
            const double span = distance(pa, pb);
            if (span < kMinTrackPixels) continue;
            const QPointF u((pb.x() - pa.x()) / span, (pb.y() - pa.y()) / span);
            const double band = std::max(2 * kTrackJitter, 2 * kTrackTolerance * span);
            std::vector<size_t> inliers;
            for (size_t idx : allPoints)
            {
                const QPointF v = centreOf(triggers[idx]) - pa;
                if (std::abs(v.x() * u.y() - v.y() * u.x()) <= band) inliers.push_back(idx);
            }
            while (framesIn(inliers) >= 3)
            {
                size_t worst = 0;
                if (auto track = fitStraightLine(triggers, inliers, of, worst))
                {
                    double keptPixels = 0, keptSignal = 0;
                    for (size_t idx : inliers)
                    {
                        keptPixels += static_cast<double>(std::max(0, triggers[idx].pixels));
                        keptSignal += signalOf(idx);
                    }
                    if (keptPixels >= kDominantShare * totalPixels && keptSignal >= kDominantShare * totalSignal
                        && (!bestTrack || keptSignal > bestSignal || (keptSignal == bestSignal && track->used > bestTrack->used)))
                    {
                        bestTrack = std::move(track);
                        bestSignal = keptSignal;
                    }
                    break;
                }
                inliers.erase(inliers.begin() + static_cast<std::ptrdiff_t>(worst));
            }
        }
    }
    return bestTrack;
}

// Feature-145: one place at which something was seen in a sky clip, a trigger
// or a patch the detector passed.
struct Sight
{
    double seconds{0};
    uint64_t frame{0};
    QPointF centre;
    double signal{0};
};

// The steady motion that explains most frames among the sights chosen, in
// time order, or none. Each pair of them sets a motion, which is fitted again
// to all that follow it, so what lies elsewhere never pulls at the path.
std::optional<SkyPath> steadyPath(const std::vector<Sight>& sights, const std::vector<size_t>& chosen)
{
    if (chosen.empty()) return std::nullopt;
    // A blink can come at any moment of an exposure, so along the path the
    // light can be half a frame early or late. At 2 s a frame that is far.
    const Sight &first = sights[chosen.front()], &last = sights[chosen.back()];
    const double halfFrame = last.frame > first.frame
        ? (last.seconds - first.seconds) / static_cast<double>(last.frame - first.frame) / 2 : 0;
    // One seed a place: a star that twinkles all the time takes only one.
    std::vector<size_t> byStrength = chosen, seeds;
    std::stable_sort(byStrength.begin(), byStrength.end(), [&](size_t a, size_t b) { return sights[a].signal > sights[b].signal; });
    for (size_t i : byStrength)
        if (seeds.size() < kMaxPathSeeds && std::none_of(seeds.begin(), seeds.end(),
                [&](size_t s) { return distance(sights[s].centre, sights[i].centre) < kTrackJitter; }))
            seeds.push_back(i);

    std::optional<SkyPath> best;
    double bestSignal = 0;
    for (size_t x = 0; x < seeds.size(); ++x)
        for (size_t y = x + 1; y < seeds.size(); ++y)
        {
            const Sight &a = sights[seeds[x]], &b = sights[seeds[y]];
            if (a.seconds == b.seconds || distance(a.centre, b.centre) < kMinTrackPixels / 2) continue;
            QPointF from = a.centre, velocity = (b.centre - a.centre) / (b.seconds - a.seconds);
            double start = a.seconds, speed = std::hypot(velocity.x(), velocity.y()), length = distance(a.centre, b.centre);
            std::vector<size_t> points;
            size_t frames = 0;
            bool allAlong = true;
            double along = 0, across = 0;
            const auto follows = [&](size_t i, double more) {
                const QPointF off = sights[i].centre - (from + velocity * (sights[i].seconds - start));
                return std::abs(off.x() * velocity.x() + off.y() * velocity.y()) <= (along + more) * speed
                    && std::abs(off.x() * velocity.y() - off.y() * velocity.x()) <= (across + more) * speed;
            };
            bool settled = false;
            for (int pass = 0; pass < 10 && !settled && speed > 0; ++pass)
            {
                // Everything that is where the motion puts the light at that
                // time. The two seeds can be half a frame off as well.
                across = allAlong ? std::clamp(kTrackTolerance * length, kTrackJitter, kMaxPathTolerance) : kTrackJitter;
                along = (allAlong ? std::max(across, kPathSpeedShare * length) : across) + speed * halfFrame * (pass ? 1 : 2);
                std::vector<size_t> next;
                for (size_t i : chosen)
                    if (follows(i, 0)) next.push_back(i);
                settled = next == points;
                points = std::move(next);
                frames = points.empty() ? 0 : 1;
                double gap = 0;
                for (size_t k = 1; k < points.size(); ++k)
                    if (const double step = sights[points[k]].seconds - sights[points[k - 1]].seconds; step > 0)
                    {
                        ++frames;
                        gap = std::max(gap, step);
                    }
                if (frames < kMinTrackPlaces) break;
                // A few frames, or a far star beside a meteor, fit by chance more easily.
                allAlong = frames >= kFewTrackFrames && gap <= (sights[points.back()].seconds - sights[points.front()].seconds) / 2;
                const double n = static_cast<double>(points.size());
                from = {};
                start = 0;
                for (size_t i : points) { from += sights[i].centre / n; start += sights[i].seconds / n; }
                QPointF moved;
                double spread = 0;
                for (size_t i : points)
                {
                    const double t = sights[i].seconds - start;
                    moved += (sights[i].centre - from) * t;
                    spread += t * t;
                }
                velocity = moved / spread;
                speed = std::hypot(velocity.x(), velocity.y());
                length = speed * (sights[points.back()].seconds - sights[points.front()].seconds);
            }
            if (!settled || frames < kMinTrackPlaces || speed <= 0) continue;
            SkyPath path{sights[points.front()].centre, sights[points.back()].centre, speed,
                sights[points.back()].seconds - sights[points.front()].seconds, frames, std::move(points)};
            if (length < kMinTrackPixels) continue;
            // Two stars are two places, however often they twinkle.
            size_t places = 0;
            double reached = 0, signal = 0, weakest = std::numeric_limits<double>::max();
            for (size_t i : path.points)
            {
                const QPointF gone = sights[i].centre - path.from;
                const double at = (gone.x() * velocity.x() + gone.y() * velocity.y()) / speed;
                if (!places || at - reached >= std::min(kOnePlacePixels, length / 4)) { ++places; reached = at; }
                signal += sights[i].signal;
                weakest = std::min(weakest, sights[i].signal);
            }
            if (places < kMinTrackPlaces) continue;
            // Among many scattered spots some always lie on a path by chance,
            // so it has more frames than other places lit up as strongly meanwhile.
            std::vector<QPointF> others;
            for (size_t i : chosen)
            {
                const Sight& s = sights[i];
                if (s.seconds < sights[path.points.front()].seconds || s.seconds > sights[path.points.back()].seconds
                    || s.signal < weakest || follows(i, kOnePlacePixels)
                    || std::any_of(others.begin(), others.end(), [&](QPointF o) { return distance(o, s.centre) < kOnePlacePixels; })) continue;
                others.push_back(s.centre);
                if (others.size() >= frames) break;
            }
            if (others.size() >= frames) continue;
            if (best && (frames < best->frames || (frames == best->frames && signal <= bestSignal))) continue;
            best = std::move(path);
            bestSignal = signal;
        }
    return best;
}

// The speed of a traced light, fitted to all its points.
double steadySpeed(const std::vector<TracePoint>& points)
{
    const double n = static_cast<double>(points.size());
    double middle = 0, spread = 0;
    QPointF centre, moved;
    for (const TracePoint& p : points)
    {
        middle += secondsOf(p.time - points.front().time) / n;
        centre += p.centre / n;
    }
    for (const TracePoint& p : points)
    {
        const double t = secondsOf(p.time - points.front().time) - middle;
        moved += (p.centre - centre) * t;
        spread += t * t;
    }
    return spread > 0 ? std::hypot(moved.x(), moved.y()) / spread : 0;
}

// The steady path with the most frames first, then what else moves beside it.
std::vector<SkyPath> pathsAmong(const std::vector<Sight>& sights, std::vector<size_t> left)
{
    std::stable_sort(left.begin(), left.end(), [&](size_t a, size_t b) { return sights[a].seconds < sights[b].seconds; });
    std::vector<SkyPath> paths;
    while (paths.size() < kMaxPaths)
    {
        auto path = steadyPath(sights, left);
        if (!path) break;
        std::erase_if(left, [&](size_t i) { return std::find(path->points.begin(), path->points.end(), i) != path->points.end(); });
        paths.push_back(std::move(*path));
    }
    return paths;
}

// "53 triggers on 53 frames over 19.6 s", or "1 trigger".
QString countText(const std::vector<const TriggerPoint*>& triggers, bool darkening)
{
    const QString noun = darkening ? "darkening trigger" : "trigger";
    if (triggers.size() == 1) return "1 " + noun;
    const size_t frames = framesOf(triggers);
    QString text = QString("%1 %2s on %3 %4").arg(triggers.size()).arg(noun).arg(frames).arg(frames == 1 ? "frame" : "frames");
    if (frames > 1) text += " over " + timeText(spanOf(triggers));
    return text;
}

QString patchText(const TriggerPoint& trigger)
{
    QString text = QString(", %1 px").arg(trigger.pixels);
    if (trigger.box.isValid()) text += QString(" in a %1 × %2 box").arg(trigger.box.width()).arg(trigger.box.height());
    return text + " at " + pointText(trigger.peak);
}

QString runText(const ActivityRun& run)
{
    if (run.frames <= 0) return QString("active for %1").arg(timeText(run.seconds));
    if (run.frames == 1) return "active on 1 frame";
    return QString("active on %1 frames over %2").arg(run.frames).arg(timeText(run.seconds));
}

// Feature-75: what the detector followed from one trigger.
struct Followed
{
    std::vector<PatchPoint> track;
    size_t frames{0};
    double seconds{0};
    double movedPixels{0}; // From its first centre to its last.
};

Followed followedFrom(const TriggerPoint& trigger, const std::vector<PatchPoint>& patches)
{
    Followed followed;
    followed.track = followedTrack(patches, trigger.frameIndex, trigger.peak, trigger.track);
    if (followed.track.empty()) return followed;
    std::set<uint64_t> frames;
    for (const PatchPoint& patch : followed.track) frames.insert(patch.frameIndex);
    followed.frames = frames.size();
    followed.seconds = secondsOf(followed.track.back().time - followed.track.front().time);
    followed.movedPixels = distance(followed.track.front().centre, followed.track.back().centre);
    return followed;
}

// The track's patches as triggers, so that the same line fit decides it.
std::vector<TriggerPoint> pointsOf(const std::vector<PatchPoint>& patches)
{
    std::vector<TriggerPoint> points;
    for (const PatchPoint& patch : patches)
    {
        TriggerPoint point;
        point.time = patch.time;
        point.frameIndex = patch.frameIndex;
        point.peak = QPoint(static_cast<int>(std::lround(patch.centre.x())), static_cast<int>(std::lround(patch.centre.y())));
        point.pixels = patch.pixels;
        point.sigma = patch.sigma;
        points.push_back(point);
    }
    return points;
}

QString followedText(const Followed& followed)
{
    if (followed.frames <= 1) return "followed on 1 frame";
    return QString("followed on %1 frames over %2").arg(followed.frames).arg(timeText(followed.seconds));
}

// The patch on the trigger's own frame, when it is a streak.
QString streakText(const TriggerPoint& trigger, const Followed& followed)
{
    if (followed.frames != 1) return {};
    for (const PatchPoint& patch : followed.track)
        if (patch.frameIndex == trigger.frameIndex && patch.peak == trigger.peak
            && patch.length >= kStreakPixels && patch.elongation >= kStreakElongation)
            return QString(", a streak %1 px long on one frame").arg(std::lround(patch.length));
    return {};
}

// Feature-145: a path as a clip's description says it: what the detector
// followed, or a light traced beyond it, which the detector had on only some
// of the frames.
struct ShownPath
{
    SkyPath path;
    size_t traced{0}; // Frames that the detector did not have.

    [[nodiscard]] QString lasting() const
    {
        QString text = QString("on %1 frames over %2 ").arg(path.frames).arg(timeText(path.seconds));
        if (traced) text += QString("(%1 detected, %2 traced) ").arg(path.frames - traced).arg(traced);
        return text;
    }
    [[nodiscard]] QString course(std::optional<double> arcsecPerPixel) const
    {
        // The place of a faint streak on a frame is uncertain by a few pixels,
        // and so is a speed from few frames.
        QString speed = speedText(path.pixelsPerSecond, arcsecPerPixel);
        if (traced && path.frames < kFewTrackFrames)
        {
            speed = "about " + twoDigits(path.pixelsPerSecond) + " px/s";
            if (arcsecPerPixel) speed += " (" + twoDigits(path.pixelsPerSecond * *arcsecPerPixel / 3600) + "°/s)";
        }
        return QString("from %1 to %2 at %3").arg(pointText(path.from), pointText(path.to), speed);
    }
};

// What moved through the clip, the light seen on most frames first. A patch of
// a traced light belongs to that light only.
std::vector<ShownPath> shownPaths(const std::vector<PatchPoint>& patches, const std::vector<StreakTrace>& traces)
{
    std::vector<ShownPath> shown;
    std::vector<const StreakTrace*> followed; // As many as shown.
    std::vector<size_t> left;
    for (const StreakTrace& trace : traces)
    {
        if (trace.points.size() < 2) continue;
        followed.push_back(&trace);
        ShownPath& next = shown.emplace_back();
        SkyPath& path = next.path;
        path.from = trace.points.front().centre;
        path.to = trace.points.back().centre;
        path.seconds = secondsOf(trace.points.back().time - trace.points.front().time);
        path.frames = trace.points.size();
        path.pixelsPerSecond = steadySpeed(trace.points);
        next.traced = static_cast<size_t>(std::count_if(trace.points.begin(), trace.points.end(), [](const TracePoint& p) { return !p.detected; }));
    }
    for (size_t i = 0; i < patches.size(); ++i)
    {
        size_t t = 0;
        while (t < shown.size() && std::none_of(followed[t]->points.begin(), followed[t]->points.end(),
            [&](const TracePoint& p) { return isSameLight(p, patches[i]); })) ++t;
        (t < shown.size() ? shown[t].path.points : left).push_back(i);
    }
    std::vector<PatchPoint> others;
    for (size_t i : left) others.push_back(patches[i]);
    for (SkyPath& path : skyPaths(others))
    {
        for (size_t& point : path.points) point = left[point];
        shown.push_back({std::move(path)});
    }
    std::stable_sort(shown.begin(), shown.end(), [](const ShownPath& l, const ShownPath& r) { return l.path.frames > r.path.frames; });
    return shown;
}

// Feature-75: the overview's run, reported beside what the detector followed.
QString overviewText(const std::optional<ActivityRun>& run)
{
    if (!run) return {};
    QString text = QString("; clip-only check saw activity on %1 %2").arg(run->frames).arg(run->frames == 1 ? "frame" : "frames");
    if (run->frames > 1) text += " over " + timeText(run->seconds);
    if (run->movedPixels > 0) text += QString(", moving %1 px").arg(std::lround(run->movedPixels));
    return text;
}

// The run alone: a manual save, or a picture made without triggers.
ClipDescription describeRun(const std::optional<ActivityRun>& run, bool manual, std::optional<double> arcsecPerPixel)
{
    const QString prefix = manual ? "saved by hand; " : QString();
    if (!run) return {ClipGroup::Other, manual ? "saved by hand, with no automatic trigger" : "no trigger was recorded"};
    if (run->movedPixels > 0)
        return {ClipGroup::Moving, prefix + QString("the activity around the peak moved %1 px over %2 at %3")
            .arg(std::lround(run->movedPixels)).arg(timeText(run->seconds))
            .arg(speedText(run->seconds > 0 ? run->movedPixels / run->seconds : 0, arcsecPerPixel))};
    if (run->seconds <= kBriefSeconds) return {ClipGroup::Brief, prefix + runText(*run) + " in one place"};
    return {ClipGroup::Other, prefix + QString("activity in one place for %1").arg(timeText(run->seconds))};
}

} // namespace

QString groupName(ClipGroup group)
{
    switch (group)
    {
    case ClipGroup::Brief: return "brief";
    case ClipGroup::Moving: return "moving";
    case ClipGroup::Wide: return "wide";
    case ClipGroup::Faint: return "faint";
    case ClipGroup::Other: break;
    }
    return "other";
}

QString groupTitle(ClipGroup group)
{
    if (group == ClipGroup::Faint) return "Faint search";
    QString name = groupName(group);
    name[0] = name[0].toUpper();
    return name;
}

std::vector<PatchPoint> followedTrack(const std::vector<PatchPoint>& patches, uint64_t frameIndex, QPoint peak,
    uint32_t trackId)
{
    // Older clips and the overview identify a patch by its sensor peak.
    if (!trackId)
    {
        const auto at = std::find_if(patches.begin(), patches.end(), [&](const PatchPoint& patch) {
            return patch.frameIndex == frameIndex && patch.peak == peak;
        });
        if (at == patches.end() || !at->track) return {};
        trackId = at->track;
    }
    std::vector<PatchPoint> track;
    std::copy_if(patches.begin(), patches.end(), std::back_inserter(track),
        [&](const PatchPoint& patch) { return patch.track == trackId; });
    std::stable_sort(track.begin(), track.end(),
        [](const PatchPoint& a, const PatchPoint& b) { return a.frameIndex < b.frameIndex; });
    return track;
}

bool isSameLight(const TracePoint& traced, const PatchPoint& patch)
{
    return traced.frameIndex == patch.frameIndex
        && distance(traced.centre, patch.centre) <= std::max(traced.length, patch.length) / 2 + kTrackJitter;
}

std::vector<SkyPath> skyPaths(const std::vector<TriggerPoint>& triggers)
{
    std::vector<Sight> sights;
    std::vector<size_t> spots;
    for (const TriggerPoint& trigger : triggers)
    {
        if (isPatch(trigger)) spots.push_back(sights.size());
        sights.push_back({secondsOf(trigger.time - triggers.front().time), trigger.frameIndex, centreOf(trigger),
            std::max(1, trigger.pixels) * std::max(1.0, trigger.sigma)});
    }
    return pathsAmong(sights, std::move(spots));
}

std::vector<SkyPath> skyPaths(const std::vector<PatchPoint>& patches)
{
    std::vector<Sight> sights;
    std::vector<size_t> all;
    for (const PatchPoint& patch : patches)
    {
        all.push_back(sights.size());
        sights.push_back({secondsOf(patch.time - patches.front().time), patch.frameIndex, patch.centre,
            std::max(1, patch.pixels) * std::max(1.0, patch.sigma)});
    }
    return pathsAmong(sights, std::move(all));
}

namespace {

// Feature-145: a sky clip in which something moves steadily, or none. count
// and remark stand before and after what moves. The sigma at the end is that
// of the moving light, not of something brighter beside it. With the
// detector's record every patch counts, also when the light's track broke into
// several.
std::optional<ClipDescription> describePaths(const std::vector<TriggerPoint>& triggers,
    const std::optional<std::vector<PatchPoint>>& patchRecords, const std::vector<StreakTrace>& traces,
    std::optional<double> arcsecPerPixel, const QString& count, const QString& remark)
{
    std::vector<ShownPath> paths;
    if (patchRecords) paths = shownPaths(*patchRecords, traces);
    else
        for (SkyPath& path : skyPaths(triggers)) paths.push_back({std::move(path)});
    if (paths.empty()) return std::nullopt;
    const SkyPath& path = paths.front().path;
    ClipDescription moving{ClipGroup::Moving, count + ", ", std::vector<bool>(triggers.size(), false)};
    std::vector<const TriggerPoint*> onPath;
    double strongest = 0;
    for (const size_t point : path.points)
    {
        if (patchRecords)
        {
            const PatchPoint& patch = (*patchRecords)[point];
            if (!moving.movingPeak || patch.sigma > moving.movingPeak->sigma) moving.movingPeak = patch;
        }
        for (size_t i = 0; i < triggers.size(); ++i)
        {
            if (moving.movingTriggers[i] || !isPatch(triggers[i])) continue;
            if (patchRecords)
            {
                // The trigger of a clip that goes on from another is in the clip before.
                const PatchPoint& patch = (*patchRecords)[point];
                if (triggers[i].continuation ? patch.track != triggers[i].track
                        : patch.frameIndex != triggers[i].frameIndex || patch.peak != triggers[i].peak) continue;
            }
            else if (point != i) continue;
            moving.movingTriggers[i] = true;
            onPath.push_back(&triggers[i]);
            strongest = std::max(strongest, triggers[i].sigma);
        }
    }
    if (onPath.empty() && moving.movingPeak) strongest = moving.movingPeak->sigma;
    const auto of = static_cast<size_t>(std::count_if(triggers.begin(), triggers.end(), isPatch));
    if (path.frames > framesOf(onPath)) moving.facts += "followed " + paths.front().lasting();
    moving.facts += "along a straight line " + paths.front().course(arcsecPerPixel);
    if (onPath.empty()) moving.facts += " (no trigger on it)";
    else if (onPath.size() < of) moving.facts += QString(" (%1 of the %2 triggers)").arg(onPath.size()).arg(of);
    moving.facts += remark;
    if (strongest > 0) moving.facts += QString(", strongest %1 σ").arg(strongest, 0, 'f', 1);
    const auto longest = std::max_element(paths.begin(), paths.end(),
        [](const ShownPath& l, const ShownPath& r) { return l.path.seconds < r.path.seconds; });
    for (auto other = paths.begin(); other != paths.end(); ++other)
    {
        const QString text = "; another path " + other->lasting() + other->course(arcsecPerPixel);
        if (other != paths.begin()) moving.facts += text;
        if (other != longest) moving.otherPaths += text;
    }
    return moving;
}

// Feature-148: what the search for faint meteors measured of one light.
QString streakFindText(const TriggerPoint& find, std::optional<double> arcsecPerPixel)
{
    const SkyPath& path = find.path;
    return QString("a faint light on %1 searched pictures over %2, from %3 to %4 at %5, %6 σ in three pictures together")
        .arg(path.frames).arg(timeText(path.seconds), pointText(path.from), pointText(path.to), speedText(path.pixelsPerSecond, arcsecPerPixel))
        .arg(find.sigma, 0, 'f', 1);
}

// The clip without the finds of the search for faint meteors.
ClipDescription describeDetected(const std::vector<TriggerPoint>& triggers, const std::optional<ActivityRun>& run,
    std::optional<double> arcsecPerPixel, TrackRules rules, const std::optional<std::vector<PatchPoint>>& patchRecords,
    const std::vector<StreakTrace>& traces)
{
    std::vector<const TriggerPoint*> automatic, patches, finds;
    bool manual = false, wideRise = false, wideFall = false, allFalls = true;
    double share = 0, strongest = 0;
    for (const TriggerPoint& trigger : triggers)
    {
        if (trigger.change == TriggerPoint::Change::Manual) { manual = true; continue; }
        if (trigger.change == TriggerPoint::Change::Faint) { finds.push_back(&trigger); continue; }
        automatic.push_back(&trigger);
        if (isWide(trigger))
        {
            wideRise = wideRise || trigger.change == TriggerPoint::Change::WideRise;
            wideFall = wideFall || trigger.change == TriggerPoint::Change::WideFall;
            share = std::max(share, trigger.share);
            continue;
        }
        patches.push_back(&trigger);
        allFalls = allFalls && trigger.change == TriggerPoint::Change::Fall;
        strongest = std::max(strongest, trigger.sigma);
    }
    if (automatic.empty() && !finds.empty())
    {
        QStringList places;
        for (const TriggerPoint* find : finds) places << pointText(find->peak);
        return {ClipGroup::Faint, (finds.size() == 1 ? QString("a possible faint flash at ") : QString("%1 possible faint flashes, at ").arg(finds.size()))
            + places.join(", ") + ", found only by the faint search"};
    }
    const QString strongestText = strongest > 0 ? QString(", strongest %1 σ").arg(strongest, 0, 'f', 1) : QString();
    const bool darkening = !patches.empty() && allFalls;

    if (wideRise || wideFall)
    {
        const QString what = wideRise && wideFall ? "a large brightening and darkening"
            : wideRise ? "a large brightening" : "a large darkening";
        const QString percent = QString::number(100 * share, 'f', share < 0.1 ? 1 : 0);
        return {ClipGroup::Wide, QString("%1 over %2% of the frame; %3%4").arg(what, percent, countText(automatic, false), strongestText)};
    }
    if (patches.empty()) return describeRun(run, manual, arcsecPerPixel);

    const QString count = countText(patches, darkening);
    std::optional<ClipDescription> crossing;
    if (const auto track = rules == TrackRules::Moon ? straightTrack(triggers) : std::nullopt)
    {
        QString text = QString("%1, along a straight line from %2 to %3 at %4")
            .arg(count, pointText(track->from), pointText(track->to), speedText(track->speed(), arcsecPerPixel));
        if (track->used < track->of) text += QString(" (%1 of the %2 triggers)").arg(track->used).arg(track->of);
        crossing = ClipDescription{ClipGroup::Moving, text + strongestText, track->matched};
        if (!patchRecords) return *crossing;
        // A stray can belong to a different light followed by the detector.
    }

    // Feature-75: what the detector followed from each trigger decides
    // whether the light moved and how long it lasted. Without that record
    // (a clip saved before it) the overview's run decides, as before.
    std::vector<Followed> followed;
    bool missingTrack = false;
    if (patchRecords)
        for (const TriggerPoint* trigger : patches)
        {
            followed.push_back(followedFrom(*trigger, *patchRecords));
            if ((trigger->track || trigger->continuation) && !followed.back().frames) missingTrack = true;
        }
    const QString unavailable = missingTrack ? "; detector track unavailable" : QString();
    if (rules == TrackRules::Sky)
        if (auto moving = describePaths(triggers, patchRecords, traces, arcsecPerPixel, count, unavailable)) return *moving;
    const Followed* longest = nullptr;
    for (const Followed& f : followed)
        if (!longest || f.seconds > longest->seconds) longest = &f;
    const bool sameRun = longest && run && run->frames == longest->frames && run->movedPixels == 0;
    const QString movingOpinion = unavailable + (patchRecords ? overviewText(run) : QString());
    // In a noisy sky the overview's run is active nearly all the time and says
    // nothing about the spot (Feature-145).
    const QString opinion = unavailable
        + (patchRecords && !sameRun && rules == TrackRules::Moon ? overviewText(run) : QString());
    if (patchRecords && rules == TrackRules::Moon)
    {
        std::optional<Track> best;
        const Followed* moved = nullptr;
        std::vector<bool> matches = crossing ? crossing->movingTriggers : std::vector<bool>(triggers.size(), false);
        for (size_t i = 0; i < followed.size(); ++i)
        {
            const Followed& f = followed[i];
            if (f.frames < 3) continue;
            const auto& trigger = *patches[i];
            const size_t index = static_cast<size_t>(&trigger - triggers.data());
            if (matches[index]) continue;
            auto track = straightTrack(pointsOf(f.track));
            if (!track) continue;
            // A detector chain can split. Require the exact triggering
            // patch to be an inlier, even when another branch moves.
            for (size_t j = 0; j < track->matched.size(); ++j)
                if (track->matched[j] && f.track[j].frameIndex == trigger.frameIndex && f.track[j].peak == trigger.peak)
                    matches[index] = true;
            if (!best || std::abs(track->along(track->to) - track->along(track->from))
                    > std::abs(best->along(best->to) - best->along(best->from)))
            { best = std::move(track); moved = &f; }
        }
        if (crossing)
        {
            crossing->movingTriggers = std::move(matches);
            return *crossing;
        }
        if (best)
            return {ClipGroup::Moving, QString("%1, %2 along a straight line from %3 to %4 at %5")
                .arg(count, followedText(*moved), pointText(best->from), pointText(best->to),
                    speedText(best->speed(), arcsecPerPixel)) + movingOpinion + strongestText, std::move(matches)};
    }
    else if (!patchRecords && patches.size() < 3 && run && run->movedPixels > 0)
        return {ClipGroup::Moving, count + "; " + describeRun(run, false, arcsecPerPixel).facts + strongestText};

    const auto strongestTrigger = [&]() -> size_t {
        size_t at = 0;
        for (size_t i = 1; i < patches.size(); ++i)
            if (patches[i]->sigma > patches[at]->sigma) at = i;
        return at;
    };
    const double span = spanOf(patches);
    const bool briefRun = patchRecords ? (!longest || longest->seconds <= kBriefSeconds)
        : (!run || (run->seconds <= kBriefSeconds && run->movedPixels <= 0));
    if (span <= kBriefSeconds && briefRun && !missingTrack)
    {
        QString text = count;
        if (patches.size() == 1) text += patchText(*patches.front());
        else
        {
            double apart = 0;
            for (const TriggerPoint* a : patches)
                for (const TriggerPoint* b : patches) apart = std::max(apart, distance(centreOf(*a), centreOf(*b)));
            text += apart < kOnePlacePixels ? QString(" in one place") : QString(", up to %1 px apart").arg(std::lround(apart));
        }
        if (patchRecords)
        {
            if (longest && longest->frames > 0) text += ", " + followedText(*longest);
            const size_t at = strongestTrigger();
            text += streakText(*patches[at], followed[at]);
            text += opinion;
        }
        else if (run) text += ", " + runText(*run);
        return {ClipGroup::Brief, text + strongestText};
    }

    QString text = count;
    if (patches.size() == 1)
    {
        text += patchText(*patches.front());
        if (patchRecords)
        {
            if (longest && longest->frames > 0)
            {
                text += ", " + followedText(*longest);
                text += longest->movedPixels < kOnePlacePixels ? QString(" in one place")
                    : QString(", ending %1 px from where it started").arg(std::lround(longest->movedPixels));
            }
            text += opinion;
        }
        else if (run) text += QString(", active in one place for %1").arg(timeText(run->seconds));
    }
    else
    {
        double left = std::numeric_limits<double>::max(), top = left, right = -left, bottom = -left;
        for (const TriggerPoint* p : patches)
        {
            const QPointF c = centreOf(*p);
            left = std::min(left, c.x()); right = std::max(right, c.x());
            top = std::min(top, c.y()); bottom = std::max(bottom, c.y());
        }
        if (right - left < kOnePlacePixels && bottom - top < kOnePlacePixels) text += " in one place";
        else
        {
            text += QString(", spread over %1 × %2 px").arg(std::lround(right - left)).arg(std::lround(bottom - top));
            if (framesOf(patches) >= 3) text += ", not along a straight line";
        }
        if (longest && longest->frames > 1) text += "; the longest " + followedText(*longest);
        text += opinion;
    }
    return {ClipGroup::Other, text + strongestText};
}

} // namespace

ClipDescription describeClip(const std::vector<TriggerPoint>& triggers, const std::optional<ActivityRun>& run,
    std::optional<double> arcsecPerPixel, TrackRules rules, const std::optional<std::vector<PatchPoint>>& patchRecords,
    const std::vector<StreakTrace>& traces)
{
    std::vector<TriggerPoint> detected;
    QStringList finds;
    for (const TriggerPoint& trigger : triggers)
    {
        if (trigger.change == TriggerPoint::Change::Streak) finds << streakFindText(trigger, arcsecPerPixel);
        else detected.push_back(trigger);
    }
    if (finds.isEmpty()) return describeDetected(triggers, run, arcsecPerPixel, rules, patchRecords, traces);
    if (detected.empty())
        return {ClipGroup::Moving, "found only by the search for faint meteors: " + finds.join("; "), std::vector<bool>(triggers.size(), true)};

    // The same light may be in both. The places say so, and neither measurement is left out.
    ClipDescription clip = describeDetected(detected, run, arcsecPerPixel, rules, patchRecords, traces);
    if (clip.group != ClipGroup::Wide) clip.group = ClipGroup::Moving;
    clip.facts += "; the search for faint meteors saw " + finds.join("; ");
    std::vector<bool> moving;
    size_t next = 0;
    for (const TriggerPoint& trigger : triggers)
        moving.push_back(trigger.change == TriggerPoint::Change::Streak || clip.onMovingTrack(next++));
    clip.movingTriggers = std::move(moving);
    return clip;
}

std::vector<std::vector<size_t>> clipsIntoEvents(const std::vector<ClipSpan>& clips)
{
    std::vector<std::vector<size_t>> events;
    // The event that the next clip may continue, and its triggers.
    size_t last = 0;
    std::vector<TriggerPoint> current;
    const auto earliest = [](const std::vector<TriggerPoint>& triggers) {
        return std::min_element(triggers.begin(), triggers.end(),
            [](const TriggerPoint& a, const TriggerPoint& b) { return a.time < b.time; })->time;
    };
    const auto latest = [](const std::vector<TriggerPoint>& triggers) {
        return std::max_element(triggers.begin(), triggers.end(),
            [](const TriggerPoint& a, const TriggerPoint& b) { return a.time < b.time; })->time;
    };
    // The finds of the faint searches do not decide which clips belong together,
    // and a clip with nothing else stands between two others without parting them.
    std::vector<ClipSpan> spans = clips;
    for (ClipSpan& span : spans)
        std::erase_if(span.triggers, [](const TriggerPoint& t) {
            return t.change == TriggerPoint::Change::Faint || t.change == TriggerPoint::Change::Streak;
        });
    for (size_t i = 0; i < spans.size(); ++i)
    {
        const ClipSpan& clip = spans[i];
        if (clip.triggers.empty() && !clips[i].triggers.empty())
        {
            events.push_back({i});
            continue;
        }
        bool join = false;
        if (!events.empty() && !clip.triggers.empty() && !current.empty())
        {
            const auto start = earliest(clip.triggers);
            const ClipSpan& previous = spans[events[last].back()];
            const double sinceLast = secondsOf(start - latest(current));
            if (previous.cut && previous.end && std::abs(secondsOf(start - *previous.end)) <= kContinuationSeconds)
                join = true;
            // Feature-79: only an event that is a track by itself takes up a
            // later clip; single spots elsewhere are not joined into one.
            else if (sinceLast >= 0 && sinceLast <= kMaxTrackGapSeconds
                && std::any_of(clip.triggers.begin(), clip.triggers.end(), isPatch) && straightTrack(current))
            {
                // One line through both, which leaves out no trigger that
                // the event or the clip keeps on a line of its own.
                std::vector<TriggerPoint> both = current;
                both.insert(both.end(), clip.triggers.begin(), clip.triggers.end());
                if (const auto track = straightTrack(both))
                {
                    const auto strays = [](const std::vector<TriggerPoint>& triggers) {
                        const auto own = straightTrack(triggers);
                        return own ? own->of - own->used : size_t{0};
                    };
                    size_t eventLeft = 0, clipLeft = 0;
                    // Feature-79: across the gap, from the event's last trigger on the line to the clip's first,
                    // the light keeps the speed of the whole track.
                    std::optional<size_t> before, after;
                    for (size_t t = 0; t < both.size(); ++t)
                    {
                        if (!isPatch(both[t]) || !track->kept[t]) continue;
                        if (t < current.size()) { if (!before || both[t].time > both[*before].time) before = t; }
                        else if (!after || both[t].time < both[*after].time) after = t;
                    }
                    for (size_t t = 0; t < both.size(); ++t)
                        if (isPatch(both[t]) && !track->kept[t]) ++(t < current.size() ? eventLeft : clipLeft);
                    bool steady = before && after;
                    if (steady)
                    {
                        const double gap = secondsOf(both[*after].time - both[*before].time);
                        const double across = gap > 0
                            ? (track->along(centreOf(both[*after])) - track->along(centreOf(both[*before]))) / gap : 0;
                        const double speed = track->speed();
                        steady = speed > 0 && across > 0 && across <= kMaxSpeedChange * speed
                            && across * kMaxSpeedChange >= speed;
                    }
                    join = steady && eventLeft <= strays(current) && clipLeft <= strays(clip.triggers);
                }
            }
        }
        if (join)
        {
            events[last].push_back(i);
            current.insert(current.end(), clip.triggers.begin(), clip.triggers.end());
        }
        else
        {
            last = events.size();
            events.push_back({i});
            current = clip.triggers;
        }
    }
    return events;
}

ClipDescription describeEvent(const std::vector<ClipSpan>& clips, const std::vector<ClipDescription>& members,
    std::optional<double> arcsecPerPixel)
{
    if (members.size() == 1) return members.front();
    std::vector<TriggerPoint> all;
    for (const ClipSpan& clip : clips) all.insert(all.end(), clip.triggers.begin(), clip.triggers.end());
    // Over several clips an aircraft changes its speed in the picture, so the
    // line that joined them describes them, in the sky too (Feature-145).
    ClipDescription event = describeClip(all, {}, arcsecPerPixel, TrackRules::Moon);
    for (const ClipDescription& member : members) event.facts += member.otherPaths;
    const auto any = [&members](ClipGroup group) {
        return std::any_of(members.begin(), members.end(), [group](const ClipDescription& m) { return m.group == group; });
    };
    // Each clip moved, but not along one line together: still a moving light.
    if ((event.group == ClipGroup::Other || event.group == ClipGroup::Brief) && any(ClipGroup::Moving))
        event.group = ClipGroup::Moving;
    else if (event.group == ClipGroup::Brief && any(ClipGroup::Other))
        event.group = ClipGroup::Other;
    return event;
}

std::vector<TriggerLine> triggerLines(const std::vector<TriggerPoint>& triggers, const std::vector<PatchPoint>& patches,
    std::optional<double> arcsecPerPixel)
{
    std::vector<size_t> order;
    for (size_t i = 0; i < triggers.size(); ++i)
        if (triggers[i].change == TriggerPoint::Change::Rise) order.push_back(i);
    if (order.size() < kMinTrackPlaces || order.size() > kMaxLineTriggers) return {};
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return triggers[a].time < triggers[b].time; });
    const auto apart = [&](size_t a, size_t b) { return secondsOf(triggers[b].time - triggers[a].time); };

    // Every pair of triggers up to kMaxLineGapSeconds apart sets a steady
    // motion; the line goes out from them while the next trigger along it
    // follows within that gap. The same lunar rules as a clip's track decide.
    struct Found
    {
        std::vector<size_t> members;
        double offset{0};
        Track track;
    };
    std::vector<Found> found;
    std::set<std::vector<size_t>> seen;
    for (size_t x = 0; x < order.size(); ++x)
        for (size_t y = x + 1; y < order.size(); ++y)
        {
            const size_t a = order[x], b = order[y];
            const double dt = apart(a, b);
            if (dt > kMaxLineGapSeconds) break;
            const QPointF pa = centreOf(triggers[a]), pb = centreOf(triggers[b]);
            if (dt <= 0 || distance(pa, pb) < 2 * kTrackJitter) continue;
            const QPointF velocity = (pb - pa) / dt;
            const auto fits = [&](size_t c) { return distance(centreOf(triggers[c]), pa + velocity * apart(a, c)) <= kTrackJitter; };
            size_t first = x, last = y;
            for (size_t z = y + 1; z < order.size() && apart(order[last], order[z]) <= kMaxLineGapSeconds; ++z)
                if (fits(order[z])) last = z;
            for (size_t z = x; z-- > 0 && apart(order[z], order[first]) <= kMaxLineGapSeconds;)
                if (fits(order[z])) first = z;
            std::vector<size_t> members;
            for (size_t z = first; z <= last; ++z)
                if (fits(order[z])) members.push_back(order[z]);
            if (members.size() < kMinTrackPlaces || !seen.insert(members).second) continue;
            size_t worst = 0;
            auto track = fitStraightLine(triggers, members, members.size(), worst);
            if (!track || !std::all_of(members.begin(), members.end(), [&](size_t m) { return track->matched[m]; })) continue;
            double offset = 0;
            for (size_t m : members) offset += track->offset(centreOf(triggers[m])) / static_cast<double>(members.size());
            found.push_back({std::move(members), offset, std::move(*track)});
        }
    // The longest lines first, then the closest fits; a trigger joins one line.
    std::stable_sort(found.begin(), found.end(), [](const Found& l, const Found& r) {
        return l.members.size() != r.members.size() ? l.members.size() > r.members.size() : l.offset < r.offset;
    });
    std::vector<bool> used(triggers.size(), false);
    std::vector<TriggerLine> lines;
    for (const Found& f : found)
    {
        const std::vector<size_t>& m = f.members;
        if (std::any_of(m.begin(), m.end(), [&](size_t i) { return used[i]; })) continue;
        for (size_t i : m) used[i] = true;
        std::vector<double> gaps;
        for (size_t k = 1; k < m.size(); ++k)
            if (const double gap = apart(m[k - 1], m[k]); gap > 0) gaps.push_back(gap);
        const auto [shortest, longest] = std::minmax_element(gaps.begin(), gaps.end());
        double mean = 0;
        for (double gap : gaps) mean += gap / static_cast<double>(gaps.size());
        const QString spacing = *longest - *shortest <= 0.1 * *longest ? timeText(mean)
            : timeText(*shortest) + " to " + timeText(*longest);
        // Where the steady motion puts the light at a time, from the start.
        double tm = 0, xm = 0, ym = 0;
        const double n = static_cast<double>(m.size());
        for (size_t i : m)
        {
            tm += apart(m.front(), i) / n;
            xm += centreOf(triggers[i]).x() / n;
            ym += centreOf(triggers[i]).y() / n;
        }
        double tt = 0, tx = 0, ty = 0;
        for (size_t i : m)
        {
            const double t = apart(m.front(), i) - tm;
            tt += t * t; tx += t * (centreOf(triggers[i]).x() - xm); ty += t * (centreOf(triggers[i]).y() - ym);
        }
        const QPointF velocity = tt > 0 ? QPointF(tx / tt, ty / tt) : QPointF();
        // Frames the detector passed light on the line between them.
        const double span = apart(m.front(), m.back());
        std::set<Clock::rep> between;
        for (const PatchPoint& patch : patches)
        {
            const double t = secondsOf(patch.time - triggers[m.front()].time);
            if (t <= 0 || t >= span) continue;
            if (std::any_of(m.begin(), m.end(), [&](size_t i) { return triggers[i].time == patch.time; })) continue;
            if (distance(patch.centre, QPointF(xm, ym) + velocity * (t - tm)) <= kTrackJitter)
                between.insert(patch.time.time_since_epoch().count());
        }
        QString facts = QString("%1 triggers on one straight line from %2 to %3 at %4, %5 apart, over %6")
            .arg(m.size()).arg(pointText(f.track.from), pointText(f.track.to), speedText(f.track.speed(), arcsecPerPixel),
                spacing, timeText(span));
        facts += between.empty() ? QString("; the detector saw nothing on the line in the recorded frames between them")
                                 : QString("; the detector also saw light on the line on %1 recorded %2 between them")
                                       .arg(between.size()).arg(between.size() == 1 ? "frame" : "frames");
        lines.push_back({m, facts});
    }
    std::sort(lines.begin(), lines.end(), [&](const TriggerLine& l, const TriggerLine& r) {
        return triggers[l.members.front()].time < triggers[r.members.front()].time;
    });
    return lines;
}
