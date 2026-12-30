#pragma once

// Core Lunar Atlas geometry, public-domain IAU/USGS lunar feature catalog,
// aligned clip/burst frame stacker for SkySolver Moon plate solving, and
// frame-to-frame motion/settle/drift tracking. Plain core code with no Qt
// Widgets or Qt Network dependencies.

#include "core/frame.h"

#include <QtCore/QByteArray>
#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QRectF>
#include <QtCore/QString>
#include <QtGui/QImage>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

// Category of a catalogued lunar surface feature for filtering and styling.
enum class LunarFeatureKind
{
    Crater,
    Mare,
    MountainOrValley,
    LandingSite
};

// Solver backend choice shared by Lunar Atlas and Flashes coordinate solving.
enum class LunarAtlasSolverMode
{
    LocalOffline,
    LocalWithSkySolverFallback,
    SkySolverOnline
};

// One public-domain IAU/USGS lunar feature or historic landing site.
struct LunarFeature
{
    const char* name;
    LunarFeatureKind kind;
    double lonDeg;      // Selenographic longitude, degrees East (-180..+180)
    double latDeg;      // Selenographic latitude, degrees North (-90..+90)
    double diameterKm;  // Characteristic diameter or span in km (0 for point landing sites)
    double depthKm;     // Approximate depth in km when notable, else 0
    const char* note;   // Brief observer note (empty when none)
};

// Selenographic latitude and longitude in degrees (North/East positive).
struct SelenographicCoord
{
    double latDeg{0.0};
    double lonDeg{0.0};
};

// The distance along the Moon's surface.
[[nodiscard]] double lunarSurfaceDistanceKm(double lon1Deg, double lat1Deg, double lon2Deg, double lat2Deg);

struct LunarView;
// How wrong a position of this station can be: four of its pixels, and at least
// 4 km. An estimate, not a measurement of this solve. Reports give it, and a
// search for a partner's flash allows for it.
[[nodiscard]] double lunarPositionErrorKm(const LunarView& view);

// Orthographic lunar plate-solve geometry returned by SkySolver /api/v1/solve/moon,
// converted into the native camera frame's pixel coordinates.
struct LunarView
{
    bool valid{false};
    bool solved{false};
    QString verdict;
    QString path;
    QString error;
    double confidence{0.0};
    double runnerUp{0.0};

    // Fitted lunar disk center and radius in native frame pixels (top-left origin).
    double cx{0.0};
    double cy{0.0};
    double radiusPx{0.0};
    double rhoDeg{0.0};
    int parity{1};
    double lon0Deg{0.0};
    double lat0Deg{0.0};
    double scaleKmPerPx{0.0};

    // Sub-solar coordinates and lunar phase metadata when returned by the solver.
    bool hasSun{false};
    double sunLonDeg{0.0};
    double sunLatDeg{0.0};
    QString phaseName;
    double phaseFraction{0.0};
    bool waxing{false};

    // Frame center selenographic position, stretch variant, and date provenance.
    std::optional<SelenographicCoord> frameCenter;
    QString variant;
    // True when solved without a reliable capture UTC: the sub-Earth libration was
    // not computed from a date. It is assumed (0, 0) unless librationFitted.
    bool undatedEstimate{false};
    // True when an undated solve fitted the libration (lon0Deg, lat0Deg) from the image.
    bool librationFitted{false};

    // Projects a selenographic point into native frame pixels with optional live drift shift.
    [[nodiscard]] inline std::optional<QPointF> project(double lonDeg, double latDeg,
        double shiftDx = 0.0, double shiftDy = 0.0) const
    {
        if (!valid || radiusPx <= 0.0)
            return std::nullopt;
        constexpr double kDeg = 3.14159265358979323846 / 180.0;
        const double lon = lonDeg * kDeg;
        const double lat = latDeg * kDeg;
        const double lon0 = lon0Deg * kDeg;
        const double lat0 = lat0Deg * kDeg;
        const double rho = rhoDeg * kDeg;
        const double xs = parity * std::cos(lat) * std::sin(lon - lon0);
        const double ys = std::cos(lat0) * std::sin(lat) - std::sin(lat0) * std::cos(lat) * std::cos(lon - lon0);
        const double zs = std::sin(lat0) * std::sin(lat) + std::cos(lat0) * std::cos(lat) * std::cos(lon - lon0);
        if (zs < 0.0)
            return std::nullopt;
        return QPointF((cx + shiftDx) + radiusPx * (xs * std::cos(rho) - ys * std::sin(rho)),
            (cy + shiftDy) - radiusPx * (xs * std::sin(rho) + ys * std::cos(rho)));
    }

    // Unprojects a native frame pixel into selenographic coordinates; empty if off the disk.
    [[nodiscard]] std::optional<SelenographicCoord> unproject(double px, double py,
        double shiftDx = 0.0, double shiftDy = 0.0) const;

    // Local solar elevation angle (degrees above local lunar horizon) at (lon, lat).
    [[nodiscard]] std::optional<double> solarElevationDeg(double lonDeg, double latDeg) const;

    // Foreshortening cosine (0 at limb, 1 at sub-Earth point) for crater ellipses.
    [[nodiscard]] double foreshortening(double lonDeg, double latDeg) const;

    // Checks fitted scaleKmPerPx against optional configured optics arcsec/pixel.
    [[nodiscard]] bool scaleConsistentWith(std::optional<double> arcsecPerPixel, QString* noteOut = nullptr) const;

    // True when this solution came from the offline local NASA solver rather than SkySolver.
    [[nodiscard]] bool isLocalSolve() const { return path.startsWith(QStringLiteral("local")); }
    // Short solver label for UI readouts and image captions ("Local offline" or "SkySolver").
    [[nodiscard]] QString solverShortName() const;
    // Full solver attribution for text and JSON sidecars.
    [[nodiscard]] QString solverAttribution() const;
};

// One catalog feature projected into live native frame coordinates for overlay drawing.
struct ProjectedLunarFeature
{
    const LunarFeature* feature{nullptr};
    QPointF position;           // Center in native frame pixels (drift-adjusted)
    double radiusPx{0.0};       // Semi-major radius in frame pixels (0 for landing sites)
    double minorRatio{1.0};     // Semi-minor / semi-major ratio from limb foreshortening
    double ellipseAngleDeg{0.0};// Orientation of the foreshortened ellipse major axis
    double angularDiameterArcsec{0.0};
    std::optional<double> solarElevationDeg;
    bool labelVisible{true};    // True when it passed screen-space collision decluttering
};

// Layer visibility toggles for the live Lunar Atlas overlay.
struct LunarAtlasFilter
{
    bool showCraters{true};
    bool showMaria{true};
    bool showMountainsAndValleys{true};
    bool showLandingSites{true};
    bool showGrid{true};
    bool showCraterRings{true};
    bool showLimb{true};
};

// Complete live overlay payload handed from MainWindow to PreviewWidget.
struct LunarAtlasOverlay
{
    LunarView view;
    double shiftDx{0.0};
    double shiftDy{0.0};
    LunarAtlasFilter filter;
    std::vector<ProjectedLunarFeature> features;
    int hoveredIndex{-1};
    int selectedIndex{-1};
};

// Snapshot of a solved Lunar Atlas view and native-resolution preview frame,
// passed to RecordingWriter so it can export lunar_atlas_overlay.png,
// lunar_atlas.txt, and lunar_atlas.json beside recording.ser on its writer thread.
struct LunarAtlasRecordingSnapshot
{
    QImage baseImage;
    LunarAtlasOverlay overlay;
    std::optional<double> arcsecPerPixel;
    std::optional<std::chrono::system_clock::time_point> capturedAt;
    QString relativeSeconds;
};

// Stretched JPEGs prepared from a still image or aligned lunar frames for plate solving.
struct MoonSolveStack
{
    QByteArray naturalJpegB64; // Linear 0.5-99.8% stretch (ideal for sunlit Moon & bright earthshine)
    QByteArray claheJpegB64;   // Asinh + CLAHE stretch (ideal for dim earthshine)
    QByteArray flatJpegB64;    // Optional Gaussian-glow-flattened fallback for glare-heavy earthshine
    int width{0};
    int height{0};
    int nativeWidth{0};
    int nativeHeight{0};
    int stackedFrames{0};
};

// Live motion/settle/drift tracking state for automatic Lunar Atlas solving.
enum class AtlasTrackState
{
    Idle,
    Moving,
    Settling,
    ReadyToSolve,
    Locked
};

// Result returned by LunarAtlasTracker::onFrame on each sampled preview frame.
struct AtlasTrackUpdate
{
    AtlasTrackState state{AtlasTrackState::Idle};
    double driftDx{0.0};       // Cumulative shift since the solved reference frame (frame px)
    double driftDy{0.0};
    double speedPxPerSec{0.0}; // Effective motion speed (windowed when available, native px/s)
    double correlation{0.0};
    int bufferedFrames{0};
    double steadySeconds{0.0}; // Continuous steady time toward kSettleDurationSec
    bool overlayVisible{false};// True only while locked on terrain matching the active solve
    bool canIdentify{false};   // True once steady enough to identify manually (or while Locked)
    bool shouldAutoSolve{false}; // True once steady for kSettleDurationSec and not yet attempted
};

// Result of matching a newly finished solve reference against the current live frame.
struct AtlasAnchorMatch
{
    bool matched{false};
    double driftDx{0.0};
    double driftDy{0.0};
    double correlation{0.0};
};

// Public-domain IAU/USGS catalog of prominent nearside lunar features and landing sites.
[[nodiscard]] const std::vector<LunarFeature>& lunarCatalog();

// Parses a SkySolver /api/v1/solve/moon JSON response, rescaling view coordinates from
// the submitted solve image size back to the native camera frame size.
[[nodiscard]] LunarView parseSkySolverMoonResponse(const QByteArray& jsonBytes,
    int solveWidth, int solveHeight, int nativeWidth, int nativeHeight, const QString& variant = {});

// Single acceptance decision shared by local solving, SkySolver fallback, and display:
// checks validity, confidence, and runner-up ambiguity before publishing coordinates.
[[nodiscard]] bool isAcceptableLunarSolution(const LunarView& view);

// Measures native-pixel translation (dx, dy) of frame relative to refFrame via immutable
// windowed phase correlation; returns false if dimensions differ or match is unreliable.
[[nodiscard]] bool measureFrameShiftToReference(const Frame& refFrame, const Frame& frame,
    double& dxOut, double& dyOut, double& corrOut);

// The same for two frames of one clip. On a faint, noisy Moon two single frames
// may not match, so the mean of up to 7 frames on each side of them is compared.
// flashes: the places of the clip's flashes. They are left out, because two bright
// flashes at different places would otherwise be taken for the same detail.
[[nodiscard]] bool measureClipShiftToReference(const std::vector<FramePtr>& frames,
    const Frame& refFrame, const Frame& frame, const std::vector<QRect>& flashes,
    double& dxOut, double& dyOut, double& corrOut);

// Builds an aligned mean stack from frames (referenced to refFrame) and encodes
// natural, CLAHE, and optional glare-flattened JPEGs for solving.
// When activeGeneration is supplied, aborts early and returns an empty stack if
// *activeGeneration != expectedGeneration.
[[nodiscard]] MoonSolveStack buildMoonSolveStack(const std::vector<FramePtr>& frames,
    const Frame& refFrame, bool includeGlareFlat = false, int maxSampledFrames = 120,
    const std::atomic<uint64_t>* activeGeneration = nullptr, uint64_t expectedGeneration = 0);

// Prepares one still image with the same stretches as the burst stacker. The
// solver dimensions are bounded while native dimensions anchor the overlay.
[[nodiscard]] MoonSolveStack buildMoonSolveImage(const QImage& image);

// Streaming float accumulator for building a deep aligned lunar solve stack
// (e.g. 90-150 earthshine frames) using at most ~10 MB RAM instead of holding raw
// FramePtr buffers in memory. Frames are reduced to the size limit of the solver,
// so large sensors cost no more memory or preparation time. Uses externally measured sub-pixel drift shifts
// (from FrameStabilizer / FeatureLock) relative to the first added frame.
class LunarFloatStacker
{
public:
    explicit LunarFloatStacker(int maxFrames = 120);

    void reset(int maxFrames = 120);
    // Aligns and accumulates one incoming frame shifted by (shiftDx, shiftDy)
    // relative to the stabilizer origin. Returns false once full or on layout mismatch.
    bool addFrame(const Frame& frame, double shiftDx, double shiftDy);

    [[nodiscard]] int count() const { return count_; }
    [[nodiscard]] int targetFrames() const { return maxFrames_; }
    [[nodiscard]] bool isFull() const { return count_ >= maxFrames_; }
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] std::chrono::system_clock::time_point referenceUtc() const { return refUtc_; }
    [[nodiscard]] bool referenceTimestampKnown() const { return refTimeKnown_; }
    [[nodiscard]] double baseShiftDx() const { return baseDx_; }
    [[nodiscard]] double baseShiftDy() const { return baseDy_; }

    // Encodes the accumulated float mean into natural, CLAHE, and glare-flattened
    // dark-side JPEGs ready for LocalLunarSolver::solve().
    [[nodiscard]] MoonSolveStack finalize(bool includeGlareFlat = true) const;

private:
    int maxFrames_{120};
    int count_{0};
    int width_{0};
    int height_{0};
    int nativeWidth_{0};
    int nativeHeight_{0};
    double baseDx_{0.0};
    double baseDy_{0.0};
    std::chrono::system_clock::time_point refUtc_{};
    bool refTimeKnown_{false};
    std::vector<float> sum_;
    std::vector<uint16_t> weights_;
};

// Reads one TIFF raster through the shipped OpenCV codec, preserving dimensions
// and 8- or 16-bit samples in a Qt image. Reports an error on unsupported TIFFs.
[[nodiscard]] QImage readLunarAtlasTiff(const QString& path, QString& error);

// Makes a native-size display stretch and prepares a separate solve from
// linear mono or planar RGB floats. Undefined samples are treated as black.
[[nodiscard]] QImage prepareLunarAtlasFloatImage(std::span<const float> samples, QSize size,
    int channels, MoonSolveStack& solve);

// Projects catalog features visible inside the frame, applies scale-aware filtering
// and label decluttering, and returns them ordered by visual priority.
[[nodiscard]] std::vector<ProjectedLunarFeature> projectVisibleLunarFeatures(
    const LunarView& view, int frameWidth, int frameHeight,
    const LunarAtlasFilter& filter, double shiftDx = 0.0, double shiftDy = 0.0,
    int maxLabels = 45);

// Finds the index of catalog feature in a projected feature list by stable
// catalog pointer identity, or -1 if that feature is not currently projected.
[[nodiscard]] inline int findProjectedLunarFeatureIndex(
    const std::vector<ProjectedLunarFeature>& features, const LunarFeature* feature)
{
    if (!feature)
        return -1;
    for (int i = 0; i < static_cast<int>(features.size()); ++i)
    {
        if (features[static_cast<size_t>(i)].feature == feature)
            return i;
    }
    return -1;
}

// Finds the closest projected feature near framePos (in native frame pixels), or -1.
[[nodiscard]] inline int hitTestLunarFeature(const std::vector<ProjectedLunarFeature>& features,
    QPointF framePos, double maxDistancePx = 28.0)
{
    int best = -1;
    double bestScore = maxDistancePx;
    for (int i = 0; i < static_cast<int>(features.size()); ++i)
    {
        const auto& p = features[static_cast<size_t>(i)];
        if (!p.feature) continue;
        const double dist = std::hypot(framePos.x() - p.position.x(), framePos.y() - p.position.y());
        // Allow clicking anywhere inside a labeled crater's visible rim or near its center.
        const double hitRadius = p.feature->kind == LunarFeatureKind::Crater
            ? std::clamp(p.radiusPx, 12.0, 48.0)
            : maxDistancePx;
        if (dist <= std::max(maxDistancePx, hitRadius))
        {
            const double effective = dist - (p.labelVisible ? 6.0 : 0.0);
            if (effective < bestScore)
            {
                bestScore = effective;
                best = i;
            }
        }
    }
    return best;
}

// One neighboring catalog feature relative to a queried lunar position.
struct NearbyLunarFeature
{
    const LunarFeature* feature{nullptr};
    double distanceKm{0.0};
    double bearingDeg{0.0}; // 0=North, 90=East, 180=South, 270=West
    QString compass;        // 8-wind direction label (e.g. "NE", "SW")
};

// Finds up to maxCount nearest catalog features to (lonDeg, latDeg), excluding exclude.
[[nodiscard]] std::vector<NearbyLunarFeature> nearestLunarFeatures(
    double lonDeg, double latDeg, const LunarFeature* exclude = nullptr, int maxCount = 3);

// Latitude, longitude and the nearest crater with a name, as reports say it:
// "2.73° N, 6.86° E, 41 km from Triesnecker". The distance is to the crater's centre.
[[nodiscard]] QString lunarPlaceText(const SelenographicCoord& coord);

// Solar lighting, estimated shadow cast, and terminator timing for a lunar location.
struct LunarFeatureSolarInfo
{
    bool hasSun{false};
    double sunAltitudeDeg{0.0};
    double sunAzimuthDeg{0.0};             // Direction toward the Sun (0=N, 90=E)
    QString sunCompass;                    // Direction toward the Sun (e.g. "E")
    QString shadowCompass;                 // Direction shadows fall (opposite sunCompass)
    std::optional<double> shadowLengthKm;  // Estimated shadow length from depth/relief
    double sunriseAgeDays{0.0};            // Mean lunar age (0..29.53 d) when morning terminator crosses lon
    double sunsetAgeDays{0.0};             // Mean lunar age (0..29.53 d) when evening terminator crosses lon
};

// Computes lighting, shadow length/direction, and sunrise/sunset terminator ages.
[[nodiscard]] LunarFeatureSolarInfo computeLunarFeatureSolarInfo(
    const LunarView& view, double lonDeg, double latDeg, double reliefOrDepthKm = 0.0);

// Local NASA LRO/LOLA topography and close-up reference image sampled around a
// selenographic position for the Lunar Atlas feature inspector.
struct LunarFeatureSurfaceData
{
    bool valid{false};
    double centerElevationKm{0.0}; // Elevation at center relative to 1737.4 km mean lunar sphere
    double minElevationKm{0.0};    // Minimum elevation within the feature footprint
    double maxElevationKm{0.0};    // Maximum elevation within the feature footprint
    double reliefKm{0.0};          // maxElevationKm - minElevationKm
    double centerSlopeDeg{0.0};    // Local surface slope in degrees at center
    double profileSpanKm{0.0};     // West-to-East cross-section span in km
    std::vector<double> profileKm; // Sampled W->E elevation profile (km relative to mean sphere)
    bool usedLiveSun{false};       // True when shaded using the solved view's live Sun vector
    QImage referenceImage;         // North-up shaded NASA LRO/LOLA close-up image
};

// Formats selenographic coordinates as e.g. "14.55° S, 39.16° E".
[[nodiscard]] QString formatSelenographicCoord(const SelenographicCoord& coord);

// Human-readable label for a LunarFeatureKind.
[[nodiscard]] QString lunarFeatureKindName(LunarFeatureKind kind);

// Renders a native-resolution annotated PNG canvas from baseImage and overlay
// using the shared Lunar Atlas painter, plus an optional caption bar below the frame.
[[nodiscard]] QImage renderLunarAtlasOverlayImage(const QImage& baseImage,
    const LunarAtlasOverlay& overlay, const QString& caption = {});

// Formats a plain-text Lunar Atlas report (key: value header + aligned feature table)
// listing every catalogued lunar feature visible inside the recorded frame.
[[nodiscard]] QString formatLunarAtlasText(const LunarAtlasRecordingSnapshot& snapshot,
    const QString& softwareVersion, const QString& recordingFolderName, const QString& capturedUtc);

// Formats a machine-readable JSON Lunar Atlas report matching formatLunarAtlasText.
[[nodiscard]] QByteArray formatLunarAtlasJson(const LunarAtlasRecordingSnapshot& snapshot,
    const QString& softwareVersion, const QString& recordingFolderName, const QString& capturedUtc);

// Tracks frame-to-frame motion, detects when a telescope slew has settled,
// buffers a recent aligned burst for SkySolver, and measures live drift relative
// to the solved reference frame so overlays stay locked to the Moon.
class LunarAtlasTracker
{
public:
    static constexpr size_t kMaxBufferedFrames = 24;
    static constexpr size_t kMinManualIdentifyFrames = 4;    // Minimum steady frames to allow manual Identify Moon
    static constexpr double kMoveSpeedPxPerSec = 38.0;       // Sustained slew floor to reset an active settle (native px/s)
    static constexpr double kSteadySpeedPxPerSec = 22.0;     // Windowed net speed floor to start/progress settling (native px/s)
    static constexpr double kMaxSeeingJumpPxPerSec = 60.0;   // Instantaneous step spike excluded from steady stack buffer
    static constexpr double kSettleDurationSec = 2.5;        // Required steady seconds before ReadyToSolve / auto-identify
    static constexpr double kMaxAxisDriftFraction = 0.30;    // Sustained displacement limit per axis (30% of W or H)
    static constexpr double kReacquireAxisDriftFraction = 0.25; // Hysteresis inside 30% when recovering original lock
    static constexpr int kConfirmSlewSamples = 3;            // Consecutive bad/out-of-bounds samples to confirm a slew
    static constexpr int kConfirmMotionSamples = 3;          // Consecutive moving samples required to reset settle timer
    static constexpr int kReacquireSamples = 2;              // Consecutive credible anchor matches to restore lock

    LunarAtlasTracker();
    ~LunarAtlasTracker();

    // Resets buffer, anchor, and tracking state (e.g. on Stop or source change).
    void reset();

    // Processes an incoming frame sampled from the live stream; returns updated
    // motion/settle state and live drift relative to the anchored solve frame.
    [[nodiscard]] AtlasTrackUpdate onFrame(const FramePtr& frame,
        std::chrono::steady_clock::time_point now);

    // Returns a snapshot of the recent buffered frames (and anchor reference)
    // for off-thread stacking and plate solving.
    [[nodiscard]] std::vector<FramePtr> bufferedFrames() const;

    // Anchors drift tracking to the reference frame used for a successful solve.
    // When currentLiveFrame is provided, correlates the solve reference against it
    // immediately so the first drawn overlay reflects any drift during the solve
    // (or refuses to lock if the telescope slewed away while solving).
    AtlasAnchorMatch anchorToSolvedFrame(const FramePtr& solvedRefFrame,
        const FramePtr& currentLiveFrame = {});

    // Marks the current settled view as already attempted by auto-identify so
    // a failing static scene (e.g. clouds or glare) is not retried until the
    // telescope actually moves and settles again.
    void markAutoSolveAttempted();

    [[nodiscard]] AtlasTrackState state() const { return state_; }
    [[nodiscard]] bool canIdentify() const { return canIdentify_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    AtlasTrackState state_{AtlasTrackState::Idle};
    bool canIdentify_{false};
};
