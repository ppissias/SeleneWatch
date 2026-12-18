#include "recording/flash_light_curve.h"

#include <QtCore/QStringList>

#include <algorithm>
#include <cmath>

// The order of every sum below is the order the worksheet page used when it
// worked these numbers out itself, so its CSV files keep the same values.

std::vector<bool> flashGapsBefore(const std::vector<FlashFrameSample>& frames)
{
    std::vector<bool> gaps(frames.size(), false);
    for (size_t i = 1; i < frames.size(); ++i)
    {
        const auto& now = frames[i];
        const auto& before = frames[i - 1];
        gaps[i] = now.frame != before.frame + 1
            || (now.sourceDrops && before.sourceDrops && *now.sourceDrops != *before.sourceDrops);
    }
    return gaps;
}

FlashCurve flashCurve(const FlashCurveInput& input, size_t channel)
{
    FlashCurve curve;
    const auto& frames = input.frames;
    if (std::any_of(frames.begin(), frames.end(), [&](const FlashFrameSample& f) { return f.bands.size() <= channel; }))
        return curve;
    const auto band = [&](size_t i) -> const FlashBandSample& { return frames[i].bands.at(channel); };
    const auto before = [&](size_t i) { return !input.continuation && frames[i].frame < input.baselineBeforeFrame; };
    const auto inBaseline = [&](size_t i) { return before(i) && !band(i).apertureAtCeiling && band(i).netAdu; };

    double sum = 0, varianceSum = 0;
    int count = 0;
    for (size_t i = 0; i < frames.size(); ++i)
        if (inBaseline(i))
        {
            sum += *band(i).netAdu;
            varianceSum += band(i).backgroundSigmaAdu * band(i).backgroundSigmaAdu;
            ++count;
        }
    curve.baselineFrames = count;
    const double baseVariance = count ? varianceSum / (double(count) * count) : 0;
    if (count) curve.baselineAdu = sum / count;
    if (count > 1)
    {
        double squares = 0;
        for (size_t i = 0; i < frames.size(); ++i)
            if (inBaseline(i))
            {
                const double d = *band(i).netAdu - *curve.baselineAdu;
                squares += d * d;
            }
        curve.baselineTemporalRmsAdu = std::sqrt(squares / (count - 1));
    }

    const std::vector<bool> gaps = flashGapsBefore(frames);
    curve.excessAdu.resize(frames.size());
    curve.excessSigmaAdu.resize(frames.size());
    curve.excessSnr.resize(frames.size());
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const FlashBandSample& b = band(i);
        curve.anyApertureAtCeiling = curve.anyApertureAtCeiling || b.apertureAtCeiling;
        curve.anyAnnulusAtCeiling = curve.anyAnnulusAtCeiling || b.annulusAtCeiling;
        curve.containsGap = curve.containsGap || gaps[i];
        if (!b.netAdu || !curve.baselineAdu) continue;
        curve.excessAdu[i] = *b.netAdu - *curve.baselineAdu;
        // A baseline frame's own noise is part of the mean it is compared with.
        const double own = inBaseline(i) ? 2.0 / count : 0.0;
        const double sigma = std::sqrt(std::max(0.0, b.backgroundSigmaAdu * b.backgroundSigmaAdu * (1 - own) + baseVariance));
        curve.excessSigmaAdu[i] = sigma;
        if (sigma > 0) curve.excessSnr[i] = *curve.excessAdu[i] / sigma;
    }

    // The 3σ range around the trigger, never bridging a gap.
    const auto passes = [&](size_t i) {
        return !input.edge && curve.excessSigmaAdu[i] && *curve.excessSigmaAdu[i] > 0 && curve.excessAdu[i]
            && *curve.excessAdu[i] >= 3 * *curve.excessSigmaAdu[i];
    };
    const auto trigger = std::find_if(frames.begin(), frames.end(),
        [&](const FlashFrameSample& f) { return f.frame == input.triggerFrame; });
    if (trigger != frames.end() && passes(size_t(trigger - frames.begin())))
    {
        size_t first = size_t(trigger - frames.begin()), last = first;
        while (first > 0 && !gaps[first] && passes(first - 1)) --first;
        while (last + 1 < frames.size() && !gaps[last + 1] && passes(last + 1)) ++last;
        curve.rangeFirst = first;
        curve.rangeLast = last;
    }

    const bool hasBaseline = curve.baselineAdu.has_value();
    const auto value = [&](size_t i) { return hasBaseline ? curve.excessAdu[i] : band(i).netAdu; };
    const size_t from = curve.rangeFirst.value_or(0);
    const size_t to = curve.rangeLast ? *curve.rangeLast + 1 : frames.size();
    double integrated = 0;
    bool rangeCeiling = false;
    for (size_t i = from; i < to; ++i)
    {
        if (const auto v = value(i); v && (!curve.peak || *v > *value(*curve.peak))) curve.peak = i;
        if (curve.rangeFirst)
        {
            integrated += *curve.excessAdu[i];
            rangeCeiling = rangeCeiling || band(i).apertureAtCeiling;
        }
    }
    if (curve.rangeFirst)
    {
        curve.integratedExcessAdu = integrated;
        curve.rangeApertureAtCeiling = rangeCeiling;
        curve.peakBasis = QStringLiteral("photometric 3-sigma interval");
    }
    else if (curve.peak)
        curve.peakBasis = hasBaseline ? QStringLiteral("full clip (flash_excess_adu)") : QStringLiteral("full clip (net_adu)");
    if (curve.peak && curve.excessAdu[*curve.peak] && curve.baselineTemporalRmsAdu && *curve.baselineTemporalRmsAdu > 0)
        curve.peakTemporalSnr = *curve.excessAdu[*curve.peak] / *curve.baselineTemporalRmsAdu;
    return curve;
}

FlashCurveInput flashCurveInput(const QJsonObject& header, const QJsonArray& frames)
{
    FlashCurveInput input;
    input.triggerFrame = header.value("trigger_frame").toString().toLongLong();
    input.baselineBeforeFrame = header.value("baseline_before_frame").toString().toLongLong();
    input.continuation = header.value("continuation").toBool();
    input.edge = header.value("edge").toBool();
    input.frames.reserve(size_t(frames.size()));
    for (const QJsonValue& value : frames)
    {
        const QJsonObject row = value.toObject();
        FlashFrameSample frame;
        frame.frame = row.value("frame").toString().toLongLong();
        frame.utc = row.value("utc").toString();
        if (row.contains("source_drops")) frame.sourceDrops = row.value("source_drops").toString();
        for (const QJsonValue& b : row.value("bands").toArray())
        {
            const QJsonObject o = b.toObject();
            FlashBandSample sample;
            if (o.value("net_adu").isDouble()) sample.netAdu = o.value("net_adu").toDouble();
            sample.backgroundSigmaAdu = o.value("background_sigma_adu").toDouble();
            sample.apertureAtCeiling = o.value("aperture_at_ceiling").toBool();
            sample.annulusAtCeiling = o.value("annulus_at_ceiling").toBool();
            frame.bands.push_back(sample);
        }
        input.frames.push_back(std::move(frame));
    }
    return input;
}

QStringList flashChannelNames(const FlashCurveInput& input)
{
    if (!input.frames.empty() && input.frames.front().bands.size() == 1) return {QStringLiteral("mono")};
    return {QStringLiteral("R"), QStringLiteral("G"), QStringLiteral("B")};
}

namespace {
QJsonValue number(const std::optional<double>& v) { return v ? QJsonValue(*v) : QJsonValue(); }
QJsonValue index(const std::optional<size_t>& v) { return v ? QJsonValue(qint64(*v)) : QJsonValue(); }

QJsonArray numbers(const std::vector<std::optional<double>>& values)
{
    QJsonArray out;
    for (const auto& v : values) out.append(number(v));
    return out;
}

std::optional<double> numberOf(const QJsonValue& v) { return v.isDouble() ? std::optional<double>(v.toDouble()) : std::nullopt; }
std::optional<size_t> indexOf(const QJsonValue& v)
{
    return v.isDouble() && v.toDouble() >= 0 ? std::optional<size_t>(size_t(v.toInteger())) : std::nullopt;
}
std::vector<std::optional<double>> numbersOf(const QJsonValue& v)
{
    std::vector<std::optional<double>> out;
    for (const QJsonValue& item : v.toArray()) out.push_back(numberOf(item));
    return out;
}
} // namespace

FlashCurve storedFlashCurve(const QJsonObject& channel)
{
    FlashCurve curve;
    curve.baselineAdu = numberOf(channel.value("baseline_adu"));
    curve.baselineFrames = channel.value("baseline_frames").toInt();
    curve.baselineTemporalRmsAdu = numberOf(channel.value("baseline_temporal_rms_adu"));
    curve.excessAdu = numbersOf(channel.value("flash_excess_adu"));
    curve.excessSigmaAdu = numbersOf(channel.value("excess_sigma_adu"));
    curve.excessSnr = numbersOf(channel.value("excess_snr"));
    const size_t size = curve.excessAdu.size();
    if (curve.excessSigmaAdu.size() != size || curve.excessSnr.size() != size) return {};
    const auto within = [&](std::optional<size_t> i) { return i && *i < size ? i : std::nullopt; };
    curve.rangeFirst = within(indexOf(channel.value("range_first_index")));
    curve.rangeLast = within(indexOf(channel.value("range_last_index")));
    if (!curve.rangeFirst || !curve.rangeLast) curve.rangeFirst = curve.rangeLast = std::nullopt;
    curve.peak = within(indexOf(channel.value("peak_index")));
    curve.peakBasis = channel.value("peak_basis").toString();
    curve.peakTemporalSnr = numberOf(channel.value("peak_temporal_snr"));
    curve.integratedExcessAdu = numberOf(channel.value("integrated_excess_adu"));
    if (channel.value("range_aperture_at_ceiling").isBool()) curve.rangeApertureAtCeiling = channel.value("range_aperture_at_ceiling").toBool();
    curve.anyApertureAtCeiling = channel.value("any_aperture_at_ceiling").toBool();
    curve.anyAnnulusAtCeiling = channel.value("any_annulus_at_ceiling").toBool();
    curve.containsGap = channel.value("clip_contains_gap").toBool();
    return curve;
}

QJsonObject flashPhotometryJson(const FlashCurveInput& input)
{
    QJsonArray gaps;
    for (const bool gap : flashGapsBefore(input.frames)) gaps.append(gap);
    QJsonArray channels;
    const QStringList names = flashChannelNames(input);
    const size_t measured = input.frames.empty() ? 0 : input.frames.front().bands.size();
    for (size_t c = 0; c < std::min<size_t>(measured, size_t(names.size())); ++c)
    {
        const FlashCurve curve = flashCurve(input, c);
        channels.append(QJsonObject{
            {"channel", names[qsizetype(c)]},
            {"baseline_adu", number(curve.baselineAdu)},
            {"baseline_frames", curve.baselineFrames},
            {"baseline_temporal_rms_adu", number(curve.baselineTemporalRmsAdu)},
            {"flash_excess_adu", numbers(curve.excessAdu)},
            {"excess_sigma_adu", numbers(curve.excessSigmaAdu)},
            {"excess_snr", numbers(curve.excessSnr)},
            {"range_first_index", index(curve.rangeFirst)},
            {"range_last_index", index(curve.rangeLast)},
            {"peak_index", index(curve.peak)},
            {"peak_basis", curve.peakBasis},
            {"peak_temporal_snr", number(curve.peakTemporalSnr)},
            {"integrated_excess_adu", number(curve.integratedExcessAdu)},
            {"range_aperture_at_ceiling", curve.rangeApertureAtCeiling ? QJsonValue(*curve.rangeApertureAtCeiling) : QJsonValue()},
            {"any_aperture_at_ceiling", curve.anyApertureAtCeiling},
            {"any_annulus_at_ceiling", curve.anyAnnulusAtCeiling},
            {"clip_contains_gap", curve.containsGap},
        });
    }
    return QJsonObject{{"rule", "contiguous >=3 sigma around trigger (no gap bridging)"},
                       {"gap_before", gaps},
                       {"channels", channels}};
}
