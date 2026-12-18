#pragma once

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <cstddef>
#include <optional>
#include <vector>

// The light curve of a flash worksheet and its headline numbers, from the
// per-frame aperture measurements. One implementation: the worksheet writer
// stores the results in each worksheet, the worksheet page only shows them,
// and the report reads them, or works them out the same way for a worksheet
// saved before they were stored.

// One sensor channel of one frame, as the worksheet measured it.
struct FlashBandSample
{
    std::optional<double> netAdu;
    double backgroundSigmaAdu{0};
    bool apertureAtCeiling{false};
    bool annulusAtCeiling{false};
};

// One frame: its source frame number, time, the source's count of dropped
// frames when it gives one, and one sample per sensor channel.
struct FlashFrameSample
{
    qint64 frame{0};
    QString utc;
    std::optional<QString> sourceDrops;
    std::vector<FlashBandSample> bands;
};

// A worksheet's frames with the trigger and the baseline they are measured against.
struct FlashCurveInput
{
    std::vector<FlashFrameSample> frames;
    qint64 triggerFrame{0};
    // Frames before this one, outside a continuation clip, form the baseline.
    qint64 baselineBeforeFrame{0};
    bool continuation{false};
    // The aperture or annulus meets the image edge: no photometric range.
    bool edge{false};
};

// One channel's curve. The vectors are indexed like the input frames; a
// value is missing when the frame or the baseline has no measurement.
struct FlashCurve
{
    std::optional<double> baselineAdu;
    int baselineFrames{0};
    std::optional<double> baselineTemporalRmsAdu;
    std::vector<std::optional<double>> excessAdu;
    std::vector<std::optional<double>> excessSigmaAdu;
    std::vector<std::optional<double>> excessSnr;
    // The contiguous run of frames at 3σ or more around the trigger, never
    // across a frame gap. Missing when the trigger frame itself is below 3σ.
    std::optional<size_t> rangeFirst;
    std::optional<size_t> rangeLast;
    // The brightest frame in that run, or in the whole clip without one.
    std::optional<size_t> peak;
    QString peakBasis;
    std::optional<double> peakTemporalSnr;
    std::optional<double> integratedExcessAdu;
    std::optional<bool> rangeApertureAtCeiling;
    bool anyApertureAtCeiling{false};
    bool anyAnnulusAtCeiling{false};
    bool containsGap{false};
};

// Whether each frame follows a gap: a missing frame number, or a change in
// the source's count of dropped frames.
[[nodiscard]] std::vector<bool> flashGapsBefore(const std::vector<FlashFrameSample>& frames);

[[nodiscard]] FlashCurve flashCurve(const FlashCurveInput& input, size_t channel);

// The worksheet's data header (without frames) and its frame rows, as written.
[[nodiscard]] FlashCurveInput flashCurveInput(const QJsonObject& header, const QJsonArray& frames);

// The stored results for every channel: {"rule", "gap_before", "channels": [...]}.
[[nodiscard]] QJsonObject flashPhotometryJson(const FlashCurveInput& input);

// One channel as flashPhotometryJson stored it.
[[nodiscard]] FlashCurve storedFlashCurve(const QJsonObject& channel);

// The channel names the worksheet offers: "mono", or "R", "G" and "B".
[[nodiscard]] QStringList flashChannelNames(const FlashCurveInput& input);
