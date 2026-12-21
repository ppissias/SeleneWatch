#include "sky/polar_alignment.h"
#include "core/polar_timing.h"

#include <QtCore/QStringList>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
using namespace std::chrono;
using Time = system_clock::time_point;
constexpr double rad = std::numbers::pi / 180;

// Right-handed J2000 equatorial or local east, north, up components.
// Calculations stay in double precision even for a short arc.
struct Vector
{
    double x, y, z;
    Vector operator+(Vector b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vector operator-(Vector b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vector operator*(double k) const { return {x*k, y*k, z*k}; }
};

double dot(Vector a, Vector b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
Vector cross(Vector a, Vector b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
double length(Vector v) { return std::sqrt(dot(v,v)); }
double separation(Vector a, Vector b) { return std::atan2(length(cross(a,b)), dot(a,b)) / rad; }
double wrap(double degrees) { return std::fmod(degrees + 360, 360); }

Vector rotate(Vector v, Vector axis, double angle)
{
    const double c = std::cos(angle * rad), s = std::sin(angle * rad);
    return v*c + cross(axis,v)*s + axis*(dot(axis,v)*(1-c));
}

Vector local(SkyDirection field)
{
    const double az = field.azimuth * rad, alt = field.altitude * rad;
    return {std::cos(alt)*std::sin(az), std::cos(alt)*std::cos(az), std::sin(alt)};
}

SkyDirection direction(Vector v)
{
    return {wrap(std::atan2(v.x,v.y) / rad), std::atan2(v.z,std::hypot(v.x,v.y)) / rad};
}

// J2000 to mean equator of date (IAU 1976 precession), then rotate
// by local mean sidereal time. UTC approximates UT1. No refraction.
Vector toLocal(Vector v, const PolarPlan& plan, Time utc)
{
    const double days = duration<double>(utc.time_since_epoch()).count()/86400 - 10957.5;
    const double t = days / 36525;
    const double zeta = t*(2306.2181 + t*(0.30188 + t*0.017998))/3600;
    const double theta = t*(2004.3109 - t*(0.42665 + t*0.041833))/3600;
    const double z = t*(2306.2181 + t*(1.09468 + t*0.018203))/3600;
    const double sidereal = 280.46061837 + 360.98564736629*days + plan.longitude
        + t*t*(0.000387933 - t/38710000);
    v = rotate(v, {0,0,1}, zeta);
    v = rotate(v, {0,1,0}, -theta);
    v = rotate(v, {0,0,1}, z - std::fmod(sidereal,360));
    const double c = std::cos(plan.latitude*rad), s = std::sin(plan.latitude*rad);
    return {v.y, v.z*c - v.x*s, v.x*c + v.z*s};
}

Time midpoint(const PolarSample& sample)
{
    return sample.utc - duration_cast<system_clock::duration>(duration<double>(sample.exposureSeconds/2));
}

// The pointing and the positive image-up direction form an orthonormal
// camera basis. A fixed mirror parity cancels between two exposures.
struct Pose
{
    Vector centre, up;
};

Pose pose(const PolarPlan& plan, const PolarSample& sample)
{
    const auto& solution = sample.solution;
    const double a = solution.raDeg*rad, d = solution.decDeg*rad, p = solution.upAngleDeg*rad;
    const Vector centre{std::cos(d)*std::cos(a), std::cos(d)*std::sin(a), std::sin(d)};
    const Vector east{-std::sin(a), std::cos(a), 0};
    const Vector up = cross(centre,east)*std::cos(p) + east*std::sin(p);
    Pose result{toLocal(centre, plan, midpoint(sample)), toLocal(up, plan, midpoint(sample))};
    const auto field = direction(result.centre);
    const double lift = refractionDegrees(field.altitude,plan.air);
    const Vector horizontal = local({field.azimuth+90,0});
    return {rotate(result.centre,horizontal,lift), rotate(result.up,horizontal,lift)};
}

double drift(Time later, Time earlier)
{
    return duration<double>(later-earlier).count()*360/86164.09;
}

// Signed rotation around the north end of the fitted axis, positive west.
double turn(Vector a, Vector b, Vector axis)
{
    return std::atan2(dot(axis,cross(b,a)), dot(a,b)-dot(a,axis)*dot(b,axis)) / rad;
}

bool acrossMeridian(Vector a, Vector b)
{
    return a.x*b.x <= 0;
}

QString checkSpacing(const PolarPlan& plan, Vector a, Vector b, Vector axis, double tracking)
{
    if (acrossMeridian(a,b)) return "The views cross the meridian. Choose a different start or direction.";
    if (separation(a,b) < 5) return "The centres are too close. Use a larger turn or start farther from the pole.";
    const double actual = turn(a,b,axis) - tracking;
    if (actual*plan.step <= 0 || std::abs(actual-plan.step) > std::max(3., std::abs(plan.step)*0.25))
        return "The measured turn does not match the plan. Check the RA direction and step.";
    return {};
}

bool poorFinalView(Vector v)
{
    return std::abs(v.y) < 0.12;
}

// Mechanical motion of the base from one polar-axis direction to another.
// Undo the old azimuth, change altitude around east, then restore azimuth.
Vector adjust(Vector v, Vector before, Vector after)
{
    const auto oldAxis = direction(before), newAxis = direction(after);
    v = rotate(v, {0,0,1}, oldAxis.azimuth);
    v = rotate(v, {1,0,0}, newAxis.altitude - oldAxis.altitude);
    return rotate(v, {0,0,1}, -newAxis.azimuth);
}
} // namespace

std::optional<PolarPath> polarPath(const PolarPlan& plan, const PolarSample& shot,
    const PolarCorrection& correction, QPointF star)
{
    const double sign = plan.latitude > 0 ? 1 : -1;
    const double heading = sign > 0 ? 0 : 180;
    const double altitude = std::abs(plan.latitude)-correction.raise/60;
    const Vector base = local({heading-sign*correction.east/60,altitude});
    const auto camera = pose(plan,shot);
    const double scale = shot.solution.arcsecPerPixel*rad/3600;
    const Vector right = cross(camera.centre,camera.up)*(shot.solution.mirrored ? -1 : 1);
    const Vector ray = camera.centre + right*(star.x()*scale) - camera.up*(star.y()*scale);
    // Inverse camera rotation puts the stationary star back in the
    // original basis. Project onto its tangent plane, preserving parity.
    auto project = [&](Vector axis, QPointF& point) {
        const auto v = adjust(ray,axis,base);
        const double depth = dot(v,camera.centre)*scale;
        if (depth <= 0) return false;
        point = {dot(v,right)/depth,-dot(v,camera.up)/depth};
        return true;
    };
    PolarPath path;
    if (!project(local({heading,altitude}),path.azimuth)
        || !project(local({heading,std::abs(plan.latitude)}),path.target)) return {};
    return path;
}

StarPosition polarHint(const PolarPlan& plan, SkyDirection field, Time at)
{
    // Transpose the same rotation used for the measurements.
    const double apparent = field.altitude;
    for (int i = 0; i < 5; ++i)
        field.altitude = apparent - refractionDegrees(field.altitude,plan.air);
    const Vector v = local(field);
    const double x = dot(v,toLocal({1,0,0},plan,at));
    const double y = dot(v,toLocal({0,1,0},plan,at));
    const double z = dot(v,toLocal({0,0,1},plan,at));
    return {wrap(std::atan2(y,x)/rad), std::atan2(z,std::hypot(x,y))/rad};
}

SkyDirection nextPolarField(const PolarPlan& plan, std::span<const PolarSample> samples, Time at)
{
    if (samples.empty()) return plan.first;
    const auto& shot = samples.back();
    const auto elapsed = duration_cast<seconds>(at - midpoint(shot));
    return trialField(direction(pose(plan,shot).centre), plan.latitude, samples.size() < plan.views() ? plan.step : 0, elapsed);
}

static QString polarFieldProblem(const PolarPlan& plan, SkyDirection field, Time at)
{
    if (sunAltitudeDegrees(plan.latitude,plan.longitude,at) >= 0) return "The Sun is above the horizon. Wait for night.";
    if (field.altitude < 15) return "Choose a view at least 15° above the horizon.";
    return plan.horizon.opening(field.azimuth, plan.horizon.margin).obstruction(field.altitude);
}

QString checkPolarTarget(const PolarPlan& plan, std::span<const PolarSample> samples, Time at)
{
    if (samples.empty()) return checkPolarPlan(plan,at);
    const auto target = nextPolarField(plan,samples,at);
    if (auto issue = polarFieldProblem(plan,target,at); !issue.isEmpty()) return issue;
    if (acrossMeridian(pose(plan,samples.back()).centre,local(target)))
        return "The predicted view crosses the meridian. Return to the plan.";
    if (samples.size()+1 >= plan.views() && poorFinalView(local(target)))
        return "The final view is now too close to due east, due west or overhead. Replan.";
    return {};
}

double polarSensitivity(const PolarPlan& plan)
{
    const double angle = (plan.step + drift(Time{}+plan.interval,Time{}))*(plan.extraChecks ? 2 : 1);
    return 1/(1-std::cos(angle*rad));
}

QString checkPolarPlan(const PolarPlan& plan, Time start)
{
    if (!(plan.air.pressureHpa >= 0 && plan.air.pressureHpa <= 1100
        && plan.air.temperatureC >= -60 && plan.air.temperatureC <= 60))
        return "Check local pressure and temperature.";
    if (!(std::abs(plan.latitude) >= 1 && std::abs(plan.latitude) <= 85 && std::abs(plan.longitude) <= 180))
        return "Check the site. This estimate needs latitude between 1° and 85° north or south.";
    const double halfArc = std::abs(plan.step)*(plan.extraChecks ? 2 : 1);
    if (!(halfArc >= 10 && halfArc <= 45))
        return "Use 10° to 45° for three views or 5° to 22.5° for five.";
    if (plan.interval < 1min || plan.adjustment < 0min || int(plan.views()-1)*plan.interval + plan.adjustment > 30min)
        return "Allow at least one minute per turn and up to 30 minutes total including adjustment.";
    const auto trial = visibilityTrial(plan.latitude, plan.longitude, start, plan.first, plan.step,
        plan.interval, plan.adjustment, plan.extraChecks);
    if (trial.spacing < 5) return "Start farther from the pole or increase the angle between views.";
    for (size_t i = 0; i < trial.fields.size(); ++i)
    {
        const auto issue = polarFieldProblem(plan,trial.fields[i],start + trial.times[i]);
        if (!issue.isEmpty()) return (i == plan.views() ? "After adjustment — " : QString("View %1 — ").arg(i+1)) + issue;
        const Vector v = local(trial.fields[i]);
        if (i && acrossMeridian(local(trial.fields[i-1]),v)) return "Choose views on one side of the meridian.";
        if (i+1 >= plan.views() && poorFinalView(v)) return "Finish farther from due east, due west or overhead.";
    }
    return {};
}

namespace {
QString fieldClearance(const PolarPlan& plan, SkyDirection field, bool transit)
{
    constexpr double radius = 1.0 + 0.1; // pointing allowance plus half a segment
    if (field.altitude < 15+radius || field.altitude >= 90-radius)
        return "Too low or too close to overhead";
    if (transit && plan.horizon.visibilityOnly) return {};
    // A spherical cap spans more azimuth near the zenith. Expand only the
    // azimuth search by halfWidth; keep vertical altitude clearance at radius.
    const double halfWidth = std::asin(std::sin(radius*rad)/std::cos(field.altitude*rad))/rad;
    return plan.horizon.opening(field.azimuth, plan.horizon.margin + halfWidth, plan.horizon.margin + radius)
        .obstruction(field.altitude);
}
} // namespace

SkyDirection poleHomeField(const PolarPlan& plan, double fraction)
{
    const Vector home = local({plan.latitude > 0 ? 0. : 180.,std::abs(plan.latitude)});
    const Vector target = local(plan.first);
    const auto normal = cross(home,target);
    const double size = length(normal);
    if (size < 1e-10) return direction(home);
    return direction(rotate(home,normal*(1/size),fraction*separation(home,target)));
}

double equatorialFieldDistance(StarPosition a, StarPosition b)
{
    const auto directionOf = [](StarPosition star) -> Vector {
        const double ra = star.raDeg * rad, dec = star.decDeg * rad;
        return {std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
    };
    return separation(directionOf(a), directionOf(b));
}

double polarFieldDistance(SkyDirection a, SkyDirection b)
{
    return separation(local(a),local(b));
}

PolarDeparture polarDeparture(const PolarPlan& plan, double hourAngleDeg, Time now, bool homeTracked)
{
    if (!homeTracked && !(std::abs(std::abs(hourAngleDeg)-90) <= 1))
        return {QString("Home hour angle %1° must be within 1° of ±90°.").arg(hourAngleDeg)};
    QStringList errors;
    if (!(plan.first.azimuth >= 0 && plan.first.azimuth <= 360))
        errors << QString("azimuth %1° (allowed 0° to 360°)").arg(plan.first.azimuth);
    if (!(plan.first.altitude >= 15 && plan.first.altitude < 90))
        errors << QString("altitude %1° (at least 15° and below 90°)").arg(plan.first.altitude);
    if (!errors.empty()) return {"View 1 — check "+errors.join(" and ")+". "};
    if (auto issue = checkPolarRoute(plan,now); !issue.isEmpty()) return {issue};
    if (auto issue = checkPolarRoute(plan,now+kPolarDepartureLimit); !issue.isEmpty()) return {issue};
    if (plan.horizon.visibilityOnly)
        if (auto issue = checkPolarArc(plan,plan.first,0,now,kPolarDepartureLimit); !issue.isEmpty())
            return {"View 1 — "+issue};
    const auto target = local(plan.first);
    const auto pole = local({0,plan.latitude});
    const double dec = 90-separation(pole,target);
    const double meridian = target.z*std::cos(plan.latitude*rad)-target.y*std::sin(plan.latitude*rad);
    const double hour = std::atan2(-target.x,meridian)/rad;
    const double step = hour-hourAngleDeg;
    if (!(std::abs(dec) <= 85 && std::abs(step) <= 80 && step*hourAngleDeg <= 0))
        return {"Choose a first field between home and the meridian on the same pier side."};

    // Both axes may move together or in either order. Cover all combinations
    // of their progress plus a minute of tracking. A 0.14° grid puts every
    // point within 0.1° of a sample, inside the fieldClearance allowance.
    if (!plan.horizon.visibilityOnly)
    {
        const auto home = poleHomeField(plan,0);
        if (!fieldClearance(plan,home,true).isEmpty())
            return {"Home route blocked at pole home. Check the travel limits. If the map only describes "
                    "visibility, confirm this under Obstructions."};
    }
    const double lo = std::min(0.,-step), hi = std::max(0.,-step)+drift(now+kPolarDepartureLimit,now);
    const int rows = int(std::ceil(std::abs(std::copysign(90.,plan.latitude)-dec)/0.14));
    const int columns = int(std::ceil((hi-lo)/0.14));
    for (int i = 0; i <= rows; ++i)
    {
        const auto field = poleHomeField(plan,double(i)/rows);
        for (int j = 0; j <= columns; ++j)
        {
            const auto v = trialField(field,plan.latitude,std::lerp(lo,hi,double(j)/columns),0s);
            if (const auto issue = fieldClearance(plan,v,true); !issue.isEmpty())
                return {QString("Home route blocked near azimuth %1°, altitude %2°. %3.")
                    .arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1).arg(issue)};
        }
    }
    return {{},step,dec,homeTracked};
}

QString checkPolarArc(const PolarPlan& plan, SkyDirection from, double step, Time start, seconds duration)
{
    if (!(std::abs(step) <= 45) || duration < 0s || duration > 30min)
        return "Invalid turn or duration.";
    // Between solves is an estimate. Check at least the full permitted
    // turn, even when the observer expects a faster one.
    if (step != 0) duration = std::max(duration, seconds(kPolarTurnLimit));
    // The Sun can climb by at most about 0.26 degrees per minute.
    // Check each minute with an extra degree of twilight clearance.
    for (auto elapsed = 0s; elapsed <= duration; elapsed += 1min)
        if (sunAltitudeDegrees(plan.latitude,plan.longitude,start+elapsed) >= -6)
            return "Wait until the Sun is more than 6° below the horizon.";

    // A visibility-only map still applies while waiting at either endpoint.
    // Include tracking during a delayed turn or a late arrival.
    if (step != 0 && plan.horizon.visibilityOnly)
    {
        for (const double offset : {0.,step})
        {
            const auto view = trialField(from,plan.latitude,offset,0s);
            if (auto issue = checkPolarArc(plan,view,0,start,duration); !issue.isEmpty())
                return (offset == 0 ? "Starting view — " : "Destination — ")+issue;
        }
    }

    // The two rotations share an axis. Cover the whole interval of
    // possible sums even if an eastward turn starts late or ends early.
    const double lo = std::min(0.,step), hi = std::max(0.,step)+drift(start+duration,start);
    const int segments = std::max(1, static_cast<int>(std::ceil((hi-lo)/0.2)));
    const double radius = 1.0 + 0.1; // pointing allowance plus half a segment
    const auto first = local(from);
    for (int i = 0; i <= segments; ++i)
    {
        const auto v = trialField(from,plan.latitude,std::lerp(lo,hi,double(i)/segments),0s);
        const auto centre = local(v);
        QString issue;
        if (acrossMeridian(first,centre) || std::abs(centre.x) <= std::sin(radius*rad))
            issue = "Too close to the meridian";
        else issue = fieldClearance(plan,v,step != 0);
        if (!issue.isEmpty())
            return QString("%1 near azimuth %2°, altitude %3°.").arg(issue)
                .arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1);
    }
    return {};
}

QString checkPolarRoute(const PolarPlan& plan, Time start)
{
    if (const auto issue = checkPolarPlan(plan,start); !issue.isEmpty()) return issue;
    for (int i = 0; i < int(plan.views()); ++i)
    {
        const auto field = trialField(plan.first,plan.latitude,i*plan.step,i*plan.interval);
        const bool finalView = i+1 == int(plan.views());
        const auto issue = checkPolarArc(plan,field,finalView ? 0 : plan.step,start+i*plan.interval,
            finalView ? plan.adjustment : plan.interval);
        if (!issue.isEmpty()) return QString("After view %1 — %2").arg(i+1).arg(issue);
    }
    return {};
}

PolarChoices recommendedPolarViews(PolarPlan plan, Time start, std::optional<double> homeHour)
{
    PolarChoices result;
    if (sunAltitudeDegrees(plan.latitude,plan.longitude,start) >= -6)
        return {{}, "Wait for the Sun to be more than 6° below the horizon or preview a later start."};
    if (int(plan.views()-1)*plan.interval + plan.adjustment > 30min)
        return {{}, "Shorten the plan to 30 minutes including adjustment."};
    const auto home = poleHomeField(plan,0);
    if (!plan.horizon.visibilityOnly && !fieldClearance(plan,home,true).isEmpty())
        return {{}, "Home route blocked. Check the travel limits and the map use under Obstructions."};

    // Rank inexpensive samples first. Only the short list needs the full
    // swept departure check. Never return an unchecked grid point.
    struct Candidate { PolarChoice choice; double hour, score; };
    std::vector<Candidate> ranked;
    for (int az = 0; az < 360; az += 4)
    for (int alt = 18; alt <= 84; alt += 3)
    {
        const SkyDirection first{double(az),double(alt)};
        const auto v = local(first);
        const double hour = std::atan2(-v.x,v.z*std::cos(plan.latitude*rad)-v.y*std::sin(plan.latitude*rad))/rad;
        const double origin = homeHour.value_or(std::copysign(90.,hour));
        if (std::abs(hour-origin) > 80 || (hour-origin)*origin > 0) continue;
        if (!fieldClearance(plan,first,false).isEmpty()) continue;
        for (int half = 45; half >= 10; half -= 1)
        for (int sign : {-1,1})
        {
            const double step = sign*half/(plan.extraChecks ? 2. : 1.);
            const int turns = int(plan.views())-1;
            double clearance = 90, altitude = 90, edge = 90;
            bool valid = true;
            for (int i = 0; i <= turns+1; ++i)
            {
                const int n = std::min(i,turns);
                const auto t = n*plan.interval + (i > turns ? plan.adjustment : 0min);
                const auto field = trialField(first,plan.latitude,n*step,t);
                const auto centre = local(field);
                if (acrossMeridian(v,centre) || (n == turns && poorFinalView(centre)) ||
                    !fieldClearance(plan,field,false).isEmpty())
                {
                    valid = false;
                    break;
                }
                clearance = std::min(clearance,std::asin(std::abs(centre.x))/rad);
                altitude = std::min(altitude,field.altitude);
                for (double margin : {8.,4.,2.})
                    if (edge > margin && !plan.horizon.opening(field.azimuth,plan.horizon.margin+margin)
                            .obstruction(field.altitude).isEmpty()) edge = margin;
            }
            if (!valid || clearance < 2) continue;
            const double spacing = polarFieldDistance(first,trialField(first,plan.latitude,step,plan.interval));
            if (spacing < 5) continue;
            const double score = half + std::min(15.,clearance) + std::min(10.,edge)
                + 0.4*std::min(45.,altitude) + 0.25*spacing - 0.1*std::abs(origin-hour);
            ranked.push_back({{first,step,clearance},origin,score});
        }
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const Candidate& a, const Candidate& b) {
        return a.score > b.score;
    });
    int checked = 0;
    for (const auto& candidate : ranked)
    {
        const auto& choice = candidate.choice;
        if (std::any_of(result.views.begin(),result.views.end(),[&](const PolarChoice& previous) {
            return polarFieldDistance(previous.first,choice.first) < 10 && previous.step*choice.step > 0;
        })) continue;
        plan.first = choice.first;
        plan.step = choice.step;
        const auto departure = polarDeparture(plan,candidate.hour,start);
        if (departure.problem.isEmpty()) result.views.push_back(choice);
        else if (result.problem.isEmpty()) result.problem = departure.problem;
        if (result.views.size() == 6 || ++checked >= 48) break;
    }
    if (!result.views.empty()) result.problem.clear();
    else if (result.problem.isEmpty())
        result.problem = "No suitable sequence found in the observing window on this side of the meridian. "
                         "Check the map or adjust the views manually.";
    return result;
}

std::optional<double> suggestedPolarStep(PolarPlan plan, Time start)
{
    const int preferred = plan.step > 0 ? 1 : -1;
    for (int angle = 45; angle >= 10; --angle)
        for (int sign : {preferred,-preferred})
        {
            plan.step = sign*angle/(plan.extraChecks ? 2. : 1.);
            if (checkPolarRoute(plan,start).isEmpty()) return plan.step;
        }
    return {};
}

PolarReport measurePolar(const PolarPlan& plan, std::span<const PolarSample> samples)
{
    auto fail = [](QString issue) { return PolarReport{issue, {}, {}}; };
    const auto count = plan.views();
    if (samples.empty() || samples.size() > count+1) return fail("Unexpected number of live solves.");
    if (const auto issue = checkPolarPlan(plan,samples[0].utc); !issue.isEmpty()) return fail(issue);
    const Vector pole = local({0,plan.latitude});
    const double hemisphere = plan.latitude > 0 ? 1 : -1;
    std::array<Pose,6> views{};
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const auto& shot = samples[i];
        const auto& s = shot.solution;
        if (!(s.raDeg >= 0 && s.raDeg < 360 && std::abs(s.decDeg) <= 90 && std::isfinite(s.upAngleDeg)
            && std::isfinite(s.arcsecPerPixel) && s.arcsecPerPixel > 0
            && shot.exposureSeconds > 0 && shot.exposureSeconds <= 30))
            return fail("Invalid field, scale or exposure.");
        if (i)
        {
            const auto dt = shot.utc - samples[i-1].utc;
            const auto elapsed = shot.steady - samples[i-1].steady;
            if (dt <= 0s || elapsed <= 0s || shot.utc-samples.front().utc > 30min || abs(dt-elapsed) > 500ms
                || midpoint(shot) <= midpoint(samples[i-1]))
                return fail("Exposure times are inconsistent or too far apart. Check the PC clock and start again.");
            const auto& first = samples[0].solution;
            if (s.mirrored != first.mirrored || std::abs(s.arcsecPerPixel/first.arcsecPerPixel - 1) > 0.02)
                return fail("Camera parity or scale changed. Check the optics and restart.");
        }
        views[i] = pose(plan,shot);
        const auto v = views[i].centre;
        if (auto issue = polarFieldProblem(plan,direction(v),midpoint(shot)); !issue.isEmpty()) return fail(issue);
        if (!i && separation(v,local(plan.first)) > 8) return fail("First view is over 8° from the plan. Check site, time and pointing.");
        if (i && i < count)
        {
            const auto problem = checkSpacing(plan,views[i-1].centre,v,pole,drift(midpoint(shot),midpoint(samples[i-1])));
            if (!problem.isEmpty()) return fail(problem);
        }
        if (i+1 >= count && poorFinalView(v)) return fail("Choose a final view farther from due east, due west or overhead.");
    }
    PolarReport report{{},direction(views[samples.size()-1].centre),{}};
    if (samples.size() < count) return report;

    // Fixed declination traces a small circle. Its chord plane is normal
    // to the RA axis. Resolve the sign toward the north celestial pole.
    const Vector a = views[0].centre, b = views[count/2].centre, c = views[count-1].centre;
    Vector axis = cross(b-a,c-a);
    const double area = length(axis);
    if (area < 0.001) return fail("The measured arc is too short or flat. Increase the RA step.");
    axis = axis*((dot(axis,pole) < 0 ? -1 : 1)/area);
    if (separation(axis,pole) > 5) return fail("Check rough polar alignment and fixed declination. Axis is over 5° from the pole.");
    // Held-out measurements must trace the same small circle. Do not
    // tighten the model RMS just because two additional centres agree.
    for (size_t i = 1; plan.extraChecks && i < count; i += 2)
        if (std::abs(separation(views[i].centre,axis)-separation(a,axis))*3600 > 10)
            return fail("Check views differ from the fitted arc by over 10″. Check declination or flexure and start over.");
    // A transverse centre error tilts the chord plane about the opposite
    // chord. Project that error onto the normal and divide by triangle height.
    auto sensitivity = [&](Vector point, Vector opposite) {
        return length(cross(point,axis))*length(opposite)/area;
    };
    const double middle = sensitivity(b,c-a);
    double rms = std::hypot(sensitivity(a,c-b),middle,sensitivity(c,b-a))/60;
    // Check the whole baseline too. Small slips can pass each half separately.
    for (size_t i = 1; i < count; ++i)
    for (size_t j = 0; j < i; ++j)
    {
        const auto& previous = views[j];
        const auto& current = views[i];
        const double rotation = turn(previous.centre,current.centre,axis);
        if (separation(rotate(previous.up,axis,-rotation),current.up) > 0.15)
            return fail("Image rotation does not fit an RA-only turn. Check declination, camera rotation and pier side.");
    }
    if (samples.size() > count)
    {
        const auto& before = views[count-1];
        const auto& after = views[count];
        const double spin = -drift(midpoint(samples[count]),midpoint(samples[count-1]));
        // Invert adjust() from the two centre coordinates alone. In the
        // base frame altitude rotation preserves x, then azimuth preserves z.
        // Stay on the same side of the singularity at y = 0.
        const auto old = direction(axis*hemisphere);
        const Vector v = rotate(rotate(c,axis,spin),{0,0,1},old.azimuth);
        const double z = after.centre.z;
        const double yy = 1-v.x*v.x-z*z;
        if (poorFinalView(v) || yy < 0.12*0.12)
            return fail("Cannot separate altitude and azimuth here. Repeat with a different final view.");
        const double y = std::copysign(std::sqrt(yy),v.y);
        const double tilt = std::atan2(v.y*z-v.z*y,v.y*y+v.z*z)/rad;
        const double az = direction(after.centre).azimuth - std::atan2(v.x,y)/rad;
        const Vector updated = local({az,old.altitude+tilt})*hemisphere;
        // Allow for two centre measurements amplified by the inverse
        // geometry. This is a conservative scale, not a confidence interval.
        rms = std::hypot(rms,2/(60*std::min(std::abs(y),std::abs(v.y))));
        const auto expected = [&](Vector v) {
            return adjust(rotate(v,axis,spin),axis*hemisphere,updated*hemisphere);
        };
        if (acrossMeridian(c,after.centre) || separation(updated,pole) > 5
            || separation(expected(c),after.centre) > 0.15 || separation(expected(before.up),after.up) > 0.15)
            return fail("Motion is inconsistent with tracking and base adjustment. Repeat all measurements.");
        axis = updated;
    }
    const auto visible = direction(axis*hemisphere);
    const double eastOffset = hemisphere * std::remainder(visible.azimuth - (hemisphere > 0 ? 0 : 180),360);
    report.correction = PolarCorrection{60*separation(axis,pole), 60*(std::abs(plan.latitude)-visible.altitude),
        -60*eastOffset,rms,middle};
    return report;
}
