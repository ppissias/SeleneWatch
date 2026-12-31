#include "timelapse/timelapse_settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>

#include <algorithm>
#include <cmath>
#include <limits>

const char* timelapsePresetName(TimelapsePreset preset)
{
    switch (preset)
    {
    case TimelapsePreset::Moon: return "moon";
    case TimelapsePreset::Planet: return "planet";
    case TimelapsePreset::FixedCamera: return "fixed_camera";
    }
    return "moon";
}

const char* sharpeningPresetName(SharpeningPreset preset)
{
    switch (preset)
    {
    case SharpeningPreset::Off: return "off";
    case SharpeningPreset::Mild: return "mild";
    case SharpeningPreset::Medium: return "medium";
    case SharpeningPreset::Custom: return "custom";
    }
    return "mild";
}

const char* sharpeningMethodName(SharpeningMethod method)
{
    switch (method)
    {
    case SharpeningMethod::UnsharpMask: return "unsharp_mask";
    case SharpeningMethod::Wavelets: return "wavelets";
    case SharpeningMethod::WaveletsAndUsm: return "wavelets_and_usm";
    }
    return "unsharp_mask";
}

const char* waveletScalesName(WaveletScales scales)
{
    return scales == WaveletScales::Linear ? "linear" : "dyadic";
}

const char* waveletNoiseFloorName(WaveletNoiseFloor floor)
{
    return floor == WaveletNoiseFloor::Shared ? "shared_threshold" : "measured";
}

const char* deconvolutionMethodName(DeconvolutionMethod method)
{
    switch (method)
    {
    case DeconvolutionMethod::Off: return "off";
    case DeconvolutionMethod::LucyRichardson: return "lucy_richardson";
    case DeconvolutionMethod::Wiener: return "wiener";
    }
    return "off";
}

const char* psfShapeName(PsfShape shape)
{
    switch (shape)
    {
    case PsfShape::Gaussian: return "gaussian";
    case PsfShape::Moffat: return "moffat";
    case PsfShape::Image: return "image";
    }
    return "gaussian";
}

const char* stretchCurveName(StretchCurve curve)
{
    switch (curve)
    {
    case StretchCurve::Gamma: return "gamma";
    case StretchCurve::Asinh: return "asinh";
    }
    return "gamma";
}

const char* regionMaskModeName(RegionMaskMode mode)
{
    switch (mode)
    {
    case RegionMaskMode::Off: return "off";
    case RegionMaskMode::AutoBrightTarget: return "auto_bright_target";
    case RegionMaskMode::ManualEllipse: return "manual_ellipse";
    case RegionMaskMode::ManualBox: return "manual_box";
    }
    return "off";
}

const char* brightnessLevellingModeName(BrightnessLevellingMode mode)
{
    switch (mode)
    {
    case BrightnessLevellingMode::Off: return "off";
    case BrightnessLevellingMode::Global: return "global";
    case BrightnessLevellingMode::GlobalAndPatchy: return "patchy";
    case BrightnessLevellingMode::PlanetTarget: return "planet_target";
    }
    return "global";
}

const char* qualityFilterModeName(QualityFilterMode mode)
{
    switch (mode)
    {
    case QualityFilterMode::LocalMedian: return "local_median";
    case QualityFilterMode::GlobalMedian: return "global_median";
    case QualityFilterMode::KeepBestPct: return "keep_best_pct";
    case QualityFilterMode::AbsoluteMinimum: return "absolute_minimum";
    }
    return "local_median";
}

bool SharpeningSettings::hasWavelets() const
{
    if (preset == SharpeningPreset::Off || method == SharpeningMethod::UnsharpMask) return false;
    for (int i = 0; i < kWaveletLayers; ++i)
    {
        if (waveletStrength[static_cast<size_t>(i)] > 0.0 || waveletDenoise[static_cast<size_t>(i)] > 0.0)
            return true;
    }
    return false;
}

bool SharpeningSettings::hasUsm() const
{
    return preset != SharpeningPreset::Off && method != SharpeningMethod::Wavelets && amount > 0.0;
}

bool SharpeningSettings::hasDeconvolution() const
{
    if (preset == SharpeningPreset::Off || deconvolution == DeconvolutionMethod::Off) return false;
    if (psfShape == PsfShape::Image && psfImagePath.trimmed().isEmpty()) return false;
    return deconvolution == DeconvolutionMethod::Wiener || deconvIterations > 0;
}

bool SharpeningSettings::valid() const
{
    if (!std::isfinite(radius) || radius < 0.3 || radius > 20.0
        || !std::isfinite(amount) || amount < 0.0 || amount > 10.0
        || !std::isfinite(threshold) || threshold < 0.0 || threshold > 0.5
        || !std::isfinite(denoise) || denoise < 0.0 || denoise > 1.0
        || !std::isfinite(haloGuard) || haloGuard < 0.0 || haloGuard > 1.0
        || !std::isfinite(psfSigma) || psfSigma < 0.3 || psfSigma > 10.0
        || !std::isfinite(moffatBeta) || moffatBeta < 1.0 || moffatBeta > 20.0
        || deconvIterations < 0 || deconvIterations > 200
        || !std::isfinite(deconvRegularization) || deconvRegularization < 0.0 || deconvRegularization > 0.2)
        return false;
    for (int i = 0; i < kWaveletLayers; ++i)
    {
        const double st = waveletStrength[static_cast<size_t>(i)];
        const double dn = waveletDenoise[static_cast<size_t>(i)];
        if (!std::isfinite(st) || st < 0.0 || st > 6.0) return false;
        if (!std::isfinite(dn) || dn < 0.0 || dn > 1.0) return false;
    }
    return true;
}

bool VideoToneSettings::valid() const
{
    return std::isfinite(blackLevel) && std::isfinite(whiteLevel)
        && blackLevel >= 0.0 && whiteLevel <= 1.0 && blackLevel < whiteLevel
        && std::isfinite(gamma) && gamma >= 0.2 && gamma <= 4.0
        && std::isfinite(asinhStretch) && asinhStretch >= 0.0 && asinhStretch <= 1000.0
        && std::isfinite(autoMaskThreshold) && autoMaskThreshold >= 0.002 && autoMaskThreshold <= 0.5
        && maskMarginPx >= 0 && maskMarginPx <= 120
        && maskFeatherPx >= 0 && maskFeatherPx <= 120
        && std::isfinite(outerAsinhStretch) && outerAsinhStretch >= 0.0 && outerAsinhStretch <= 1000.0
        && std::isfinite(outerGain) && outerGain >= 0.5 && outerGain <= 50.0
        && std::isfinite(outerBlackOffset) && outerBlackOffset >= 0.0 && outerBlackOffset <= 0.5
        && std::isfinite(outerDenoise) && outerDenoise >= 0.0 && outerDenoise <= 1.0
        && std::isfinite(minQualityRatio) && minQualityRatio >= 0.0 && minQualityRatio <= 0.99
        && std::isfinite(keepBestPercent) && keepBestPercent >= 1.0 && keepBestPercent <= 100.0
        && std::isfinite(minQualityAbsolute) && minQualityAbsolute >= 0.0
        && (!exportCrop || (exportCrop->region.x() >= 0 && exportCrop->region.y() >= 0
            && exportCrop->region.width() >= 2 && exportCrop->region.height() >= 2
            && !exportCrop->displaySize.isEmpty()))
        && fps >= 1 && fps <= 60;
}

bool TimelapseSettings::valid() const
{
    if (!std::isfinite(intervalSeconds) || intervalSeconds < 0.2 || intervalSeconds > 86400.0) return false;
    if (!std::isfinite(captureWindowSeconds) || captureWindowSeconds < 0.1 || captureWindowSeconds > intervalSeconds) return false;
    if (!std::isfinite(keepPercent) || keepPercent < 1.0 || keepPercent > 100.0) return false;
    if (maxFramesPerPeriod < 1 || maxFramesPerPeriod > kMaxFramesCap) return false;
    if (stopKind == StopConditionKind::StackCount && targetStacks < 1) return false;
    if (preset == TimelapsePreset::FixedCamera && watchTransits) return false;
    if (preset != TimelapsePreset::Moon && alignTiles) return false;
    if (!std::isfinite(longExposureSeconds) || longExposureSeconds < 0) return false;
    if (twoExposures())
    {
        if (preset != TimelapsePreset::Planet || watchTransits || saveRawSer) return false;
        if (longExposureSeconds > kMaxLongExposureSeconds + 1e-9) return false;
        if (!std::isfinite(longWindowSeconds) || longWindowSeconds < 0.1 || longWindowSeconds > 3600.0) return false;
        if (intervalSeconds < shortestInterval() - 1e-6) return false;
    }
    return true;
}

double TimelapseSettings::shortestInterval() const
{
    return twoExposures() ? captureWindowSeconds + longWindowSeconds + 2 * exposureChangeSeconds() : captureWindowSeconds;
}

BurstSlot burstSlot(const TimelapseSettings& s, int number)
{
    BurstSlot slot;
    slot.longExposure = s.twoExposures() && number % 2 == 1;
    slot.period = s.twoExposures() ? number / 2 : number;
    slot.start = slot.period * s.intervalSeconds;
    if (slot.longExposure) slot.start += s.captureWindowSeconds + s.exposureChangeSeconds();
    slot.end = slot.start + (slot.longExposure ? s.longWindowSeconds : s.captureWindowSeconds);
    return slot;
}

int burstSlotDue(const TimelapseSettings& s, double seconds)
{
    const int period = static_cast<int>(std::floor(seconds / s.intervalSeconds + 1e-9));
    if (!s.twoExposures()) return period;
    return 2 * period + (seconds >= burstSlot(s, 2 * period + 1).start - 1e-9 ? 1 : 0);
}

SharpeningSettings sharpeningForPreset(SharpeningPreset preset)
{
    SharpeningSettings s;
    s.preset = preset;
    switch (preset)
    {
    case SharpeningPreset::Off:
        s.amount = 0.0;
        s.denoise = 0.0;
        s.profileName = "Off";
        break;
    case SharpeningPreset::Mild:
        s.radius = 1.4;
        s.amount = 0.6;
        s.threshold = 0.004;
        s.denoise = 0.0;
        s.profileName = "Mild";
        break;
    case SharpeningPreset::Medium:
        s.radius = 1.8;
        s.amount = 1.2;
        s.threshold = 0.004;
        s.denoise = 0.1;
        s.profileName = "Medium";
        break;
    case SharpeningPreset::Custom:
        s.profileName = "Custom";
        break;
    }
    return s;
}

TimelapseSettings defaultTimelapseSettings(TimelapsePreset preset)
{
    TimelapseSettings s;
    s.preset = preset;
    if (preset == TimelapsePreset::Planet)
    {
        s.keepPercent = 15.0;
        s.maxFramesPerPeriod = 200;
    }
    else if (preset == TimelapsePreset::FixedCamera)
    {
        s.intervalSeconds = 5.0;
        s.captureWindowSeconds = 1.0;
        s.keepPercent = 100.0;
        s.maxFramesPerPeriod = 1;
    }
    return s;
}

VideoToneSettings defaultTimelapseTone(TimelapsePreset preset)
{
    VideoToneSettings tone;
    if (preset == TimelapsePreset::Planet)
    {
        tone.brightnessMode = BrightnessLevellingMode::PlanetTarget;
        tone.removePlanetGlow = true;
    }
    else if (preset == TimelapsePreset::FixedCamera)
    {
        tone.autoStretch = false;
        tone.neutralizeBackground = false;
        tone.brightnessMode = BrightnessLevellingMode::Off;
        tone.cropToOverlap = false;
    }
    return tone;
}

QString sanitizeProfileName(const QString& name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar ch : name.trimmed())
    {
        if (ch.isLetterOrNumber() || ch == '_' || ch == '-')
            out.append(ch);
        else if (ch.isSpace())
            out.append('_');
    }
    while (out.contains("__")) out.replace("__", "_");
    if (out.isEmpty()) out = "profile";
    return out.left(40);
}

namespace {

QJsonObject toJson(const SharpeningSettings& s)
{
    QJsonObject obj;
    obj["preset"] = sharpeningPresetName(s.preset);
    obj["method"] = sharpeningMethodName(s.method);
    obj["profileName"] = s.profileName;
    obj["radius"] = s.radius;
    obj["amount"] = s.amount;
    obj["threshold"] = s.threshold;
    obj["denoise"] = s.denoise;
    QJsonArray wStr, wDen;
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        wStr.append(s.waveletStrength[static_cast<size_t>(i)]);
        wDen.append(s.waveletDenoise[static_cast<size_t>(i)]);
    }
    obj["waveletStrength"] = wStr;
    obj["waveletDenoise"] = wDen;
    obj["waveletScales"] = waveletScalesName(s.waveletScales);
    obj["waveletNoiseFloor"] = waveletNoiseFloorName(s.waveletNoiseFloor);
    obj["luminanceOnly"] = s.luminanceOnly;
    obj["haloGuard"] = s.haloGuard;
    QJsonObject deconv;
    deconv["method"] = deconvolutionMethodName(s.deconvolution);
    deconv["psf"] = psfShapeName(s.psfShape);
    deconv["psfSigma"] = s.psfSigma;
    deconv["moffatBeta"] = s.moffatBeta;
    if (!s.psfImagePath.isEmpty()) deconv["psfImage"] = s.psfImagePath;
    deconv["iterations"] = s.deconvIterations;
    deconv["regularization"] = s.deconvRegularization;
    deconv["deringing"] = s.deconvDeringing;
    obj["deconvolution"] = deconv;
    obj["sharpenRegionOnly"] = s.sharpenRegionOnly;
    return obj;
}

QJsonObject toJson(const VideoToneSettings& v)
{
    QJsonObject obj;
    obj["autoStretch"] = v.autoStretch;
    obj["neutralizeBackground"] = v.neutralizeBackground;
    obj["blackLevel"] = v.blackLevel;
    obj["whiteLevel"] = v.whiteLevel;
    obj["stretchCurve"] = stretchCurveName(v.stretchCurve);
    obj["gamma"] = v.gamma;
    obj["asinhStretch"] = v.asinhStretch;
    obj["regionMaskMode"] = regionMaskModeName(v.regionMaskMode);
    obj["autoMaskThreshold"] = v.autoMaskThreshold;
    obj["maskMarginPx"] = v.maskMarginPx;
    obj["maskFeatherPx"] = v.maskFeatherPx;
    if (v.manualRegion && v.manualRegion->isValid() && !v.manualRegion->isEmpty())
    {
        QJsonObject mr;
        mr["x"] = v.manualRegion->x();
        mr["y"] = v.manualRegion->y();
        mr["width"] = v.manualRegion->width();
        mr["height"] = v.manualRegion->height();
        obj["manualRegion"] = mr;
    }
    obj["outerAsinhStretch"] = v.outerAsinhStretch;
    obj["outerGain"] = v.outerGain;
    obj["outerBlackOffset"] = v.outerBlackOffset;
    obj["outerDenoise"] = v.outerDenoise;
    obj["removePlanetGlow"] = v.removePlanetGlow;
    obj["brightnessLevelling"] = (v.brightnessMode != BrightnessLevellingMode::Off);
    obj["brightnessMode"] = brightnessLevellingModeName(v.brightnessMode);
    obj["qualityFilterMode"] = qualityFilterModeName(v.qualityFilterMode);
    obj["minQualityRatio"] = v.minQualityRatio;
    obj["keepBestPercent"] = v.keepBestPercent;
    obj["minQualityAbsolute"] = v.minQualityAbsolute;
    obj["cropToOverlap"] = v.cropToOverlap;
    if (v.exportCrop)
    {
        const QRect& crop = v.exportCrop->region;
        obj["exportCrop"] = QJsonObject{{"x", crop.x()}, {"y", crop.y()},
            {"width", crop.width()}, {"height", crop.height()},
            {"displayWidth", v.exportCrop->displaySize.width()}, {"displayHeight", v.exportCrop->displaySize.height()}};
    }
    obj["exportNearest"] = v.exportNearest;
    obj["cropGifOnly"] = v.cropGifOnly;
    obj["fps"] = v.fps;
    obj["writeMp4"] = v.writeMp4;
    switch (v.mp4Quality)
    {
    case Mp4Quality::Medium: obj["mp4Quality"] = "medium"; break;
    case Mp4Quality::High: obj["mp4Quality"] = "high"; break;
    case Mp4Quality::VeryHigh: obj["mp4Quality"] = "very_high"; break;
    }
    obj["writeGif"] = v.writeGif;
    obj["writeSer"] = v.writeSer;
    obj["stretchSer"] = v.stretchSer;
    return obj;
}

SharpeningSettings sharpeningFromJson(const QJsonObject& obj)
{
    SharpeningSettings s;
    const QString preset = obj["preset"].toString("mild");
    if (preset == "off") s.preset = SharpeningPreset::Off;
    else if (preset == "medium") s.preset = SharpeningPreset::Medium;
    else if (preset == "custom") s.preset = SharpeningPreset::Custom;
    else s.preset = SharpeningPreset::Mild;
    const QString method = obj["method"].toString("unsharp_mask");
    if (method == "wavelets") s.method = SharpeningMethod::Wavelets;
    else if (method == "wavelets_and_usm") s.method = SharpeningMethod::WaveletsAndUsm;
    else s.method = SharpeningMethod::UnsharpMask;
    s.profileName = obj["profileName"].toString(s.profileName);
    s.radius = obj["radius"].toDouble(s.radius);
    s.amount = obj["amount"].toDouble(s.amount);
    s.threshold = obj["threshold"].toDouble(s.threshold);
    s.denoise = obj["denoise"].toDouble(s.denoise);
    if (obj.contains("waveletStrength") && obj["waveletStrength"].isArray())
    {
        const QJsonArray arr = obj["waveletStrength"].toArray();
        for (int i = 0; i < std::min<int>(SharpeningSettings::kWaveletLayers, static_cast<int>(arr.size())); ++i)
            s.waveletStrength[static_cast<size_t>(i)] = arr[i].toDouble(0.0);
    }
    if (obj.contains("waveletDenoise") && obj["waveletDenoise"].isArray())
    {
        const QJsonArray arr = obj["waveletDenoise"].toArray();
        for (int i = 0; i < std::min<int>(SharpeningSettings::kWaveletLayers, static_cast<int>(arr.size())); ++i)
            s.waveletDenoise[static_cast<size_t>(i)] = arr[i].toDouble(0.0);
    }
    // A profile saved before Feature-84 has none of the keys below. Its missing
    // values are those that reproduce its earlier output: the wavelets used the
    // shared Noise threshold, colour was sharpened per channel, and there was
    // no halo guard or deconvolution.
    s.waveletScales = obj["waveletScales"].toString() == "linear" ? WaveletScales::Linear : WaveletScales::Dyadic;
    s.waveletNoiseFloor = obj["waveletNoiseFloor"].toString("shared_threshold") == "measured"
        ? WaveletNoiseFloor::Measured : WaveletNoiseFloor::Shared;
    s.luminanceOnly = obj["luminanceOnly"].toBool(false);
    s.haloGuard = obj["haloGuard"].toDouble(0.0);
    const QJsonObject deconv = obj["deconvolution"].toObject();
    const QString deconvMethod = deconv["method"].toString("off");
    s.deconvolution = deconvMethod == "lucy_richardson" ? DeconvolutionMethod::LucyRichardson
        : deconvMethod == "wiener" ? DeconvolutionMethod::Wiener : DeconvolutionMethod::Off;
    const QString psf = deconv["psf"].toString("gaussian");
    s.psfShape = psf == "moffat" ? PsfShape::Moffat : psf == "image" ? PsfShape::Image : PsfShape::Gaussian;
    s.psfSigma = deconv["psfSigma"].toDouble(s.psfSigma);
    s.moffatBeta = deconv["moffatBeta"].toDouble(s.moffatBeta);
    s.psfImagePath = deconv["psfImage"].toString();
    s.deconvIterations = deconv["iterations"].toInt(s.deconvIterations);
    s.deconvRegularization = deconv["regularization"].toDouble(s.deconvRegularization);
    s.deconvDeringing = deconv["deringing"].toBool(s.deconvDeringing);
    s.sharpenRegionOnly = obj["sharpenRegionOnly"].toBool(false);
    return s.valid() ? s : SharpeningSettings{};
}

VideoToneSettings videoFromJson(const QJsonObject& obj)
{
    VideoToneSettings v;
    v.autoStretch = obj["autoStretch"].toBool(v.autoStretch);
    v.neutralizeBackground = obj["neutralizeBackground"].toBool(v.neutralizeBackground);
    v.blackLevel = obj["blackLevel"].toDouble(v.blackLevel);
    v.whiteLevel = obj["whiteLevel"].toDouble(v.whiteLevel);
    const QString curve = obj["stretchCurve"].toString("gamma");
    v.stretchCurve = (curve == "asinh") ? StretchCurve::Asinh : StretchCurve::Gamma;
    v.gamma = obj["gamma"].toDouble(v.gamma);
    v.asinhStretch = obj["asinhStretch"].toDouble(v.asinhStretch);
    const QString maskMode = obj["regionMaskMode"].toString("off");
    if (maskMode == "auto_bright_target") v.regionMaskMode = RegionMaskMode::AutoBrightTarget;
    else if (maskMode == "manual_ellipse") v.regionMaskMode = RegionMaskMode::ManualEllipse;
    else if (maskMode == "manual_box") v.regionMaskMode = RegionMaskMode::ManualBox;
    else v.regionMaskMode = RegionMaskMode::Off;
    v.autoMaskThreshold = obj["autoMaskThreshold"].toDouble(v.autoMaskThreshold);
    v.maskMarginPx = obj["maskMarginPx"].toInt(v.maskMarginPx);
    v.maskFeatherPx = obj["maskFeatherPx"].toInt(v.maskFeatherPx);
    if (obj.contains("manualRegion") && obj["manualRegion"].isObject())
    {
        const QJsonObject mr = obj["manualRegion"].toObject();
        const int x = mr["x"].toInt(-1);
        const int y = mr["y"].toInt(-1);
        const int w = mr["width"].toInt(0);
        const int h = mr["height"].toInt(0);
        if (x >= 0 && y >= 0 && w >= 2 && h >= 2)
            v.manualRegion = QRect(x, y, w, h);
    }
    v.outerAsinhStretch = obj["outerAsinhStretch"].toDouble(v.outerAsinhStretch);
    v.outerGain = obj["outerGain"].toDouble(v.outerGain);
    v.outerBlackOffset = obj["outerBlackOffset"].toDouble(v.outerBlackOffset);
    v.outerDenoise = obj["outerDenoise"].toDouble(v.outerDenoise);
    // A profile from before Feature-141 that uses a region keeps its picture.
    v.removePlanetGlow = obj["removePlanetGlow"].toBool(v.regionMaskMode == RegionMaskMode::Off);
    if (obj.contains("brightnessMode") && obj["brightnessMode"].isString())
    {
        const QString mode = obj["brightnessMode"].toString();
        if (mode == "off") v.brightnessMode = BrightnessLevellingMode::Off;
        else if (mode == "patchy") v.brightnessMode = BrightnessLevellingMode::GlobalAndPatchy;
        else if (mode == "planet_target") v.brightnessMode = BrightnessLevellingMode::PlanetTarget;
        else v.brightnessMode = BrightnessLevellingMode::Global;
    }
    else
    {
        v.brightnessMode = obj["brightnessLevelling"].toBool(true)
            ? BrightnessLevellingMode::Global
            : BrightnessLevellingMode::Off;
    }
    v.minQualityRatio = obj["minQualityRatio"].toDouble(v.minQualityRatio);
    v.keepBestPercent = obj["keepBestPercent"].toDouble(v.keepBestPercent);
    v.minQualityAbsolute = obj["minQualityAbsolute"].toDouble(v.minQualityAbsolute);
    if (obj.contains("qualityFilterMode") && obj["qualityFilterMode"].isString())
    {
        const QString mode = obj["qualityFilterMode"].toString();
        if (mode == "global_median") v.qualityFilterMode = QualityFilterMode::GlobalMedian;
        else if (mode == "keep_best_pct") v.qualityFilterMode = QualityFilterMode::KeepBestPct;
        else if (mode == "absolute_minimum") v.qualityFilterMode = QualityFilterMode::AbsoluteMinimum;
        else v.qualityFilterMode = QualityFilterMode::LocalMedian;
    }
    else if (v.minQualityRatio > 0.0)
    {
        // Legacy profiles without qualityFilterMode used global session median.
        v.qualityFilterMode = QualityFilterMode::GlobalMedian;
    }
    v.cropToOverlap = obj["cropToOverlap"].toBool(v.cropToOverlap);
    const QJsonObject crop = obj["exportCrop"].toObject();
    const int cropX = crop["x"].toInt(-1);
    const int cropY = crop["y"].toInt(-1);
    const int cropW = crop["width"].toInt();
    const int cropH = crop["height"].toInt();
    if (cropX >= 0 && cropY >= 0 && cropW >= 2 && cropH >= 2
        && cropX <= std::numeric_limits<int>::max() - cropW && cropY <= std::numeric_limits<int>::max() - cropH)
    {
        QSize displaySize(crop["displayWidth"].toInt(), crop["displayHeight"].toInt());
        if (displaySize.isEmpty())
        {
            // Profiles saved before crops captured the preview zoom stored a scale or a fit width.
            const double scale = std::clamp(obj["exportScale"].toDouble(1.0), 1.0, 4.0);
            const int fitWidth = std::clamp(obj["exportWidth"].toInt(), 0, VideoToneSettings::kMaxCroppedExportSide);
            const double factor = fitWidth >= 2 ? static_cast<double>(fitWidth) / cropW : scale;
            const auto scaled = [factor](int pixels) {
                return static_cast<int>(std::clamp(std::round(pixels * factor), 1.0,
                    static_cast<double>(std::numeric_limits<int>::max())));
            };
            displaySize = QSize(scaled(cropW), scaled(cropH));
        }
        v.exportCrop = TimelapseExportCrop{QRect(cropX, cropY, cropW, cropH), displaySize};
    }
    v.exportNearest = obj["exportNearest"].toBool(v.exportNearest);
    v.cropGifOnly = obj["cropGifOnly"].toBool(v.cropGifOnly);
    v.fps = obj["fps"].toInt(v.fps);
    v.writeMp4 = obj["writeMp4"].toBool(v.writeMp4);
    const QString quality = obj["mp4Quality"].toString();
    if (quality == "high") v.mp4Quality = Mp4Quality::High;
    if (quality == "very_high") v.mp4Quality = Mp4Quality::VeryHigh;
    v.writeGif = obj["writeGif"].toBool(v.writeGif);
    v.writeSer = obj["writeSer"].toBool(v.writeSer);
    v.stretchSer = obj["stretchSer"].toBool(v.stretchSer);
    return v.valid() ? v : VideoToneSettings{};
}

} // namespace

bool saveProfileJson(const QString& path, const SharpeningSettings& sharpening,
    const VideoToneSettings& video, QString& error,
    const std::optional<QRect>& commonOverlap)
{
    QJsonObject root;
    root["version"] = 1;
    root["sharpening"] = toJson(sharpening);
    root["video"] = toJson(video);
    if (commonOverlap && commonOverlap->isValid() && !commonOverlap->isEmpty())
    {
        QJsonObject ov;
        ov["x"] = commonOverlap->x();
        ov["y"] = commonOverlap->y();
        ov["width"] = commonOverlap->width();
        ov["height"] = commonOverlap->height();
        root["commonOverlap"] = ov;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        error = QString("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.flush())
    {
        error = QString("Could not flush %1").arg(path);
        return false;
    }
    if (!file.commit())
    {
        error = QString("Could not save %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

bool loadProfileJson(const QString& path, SharpeningSettings& sharpening,
    VideoToneSettings& video, QString& error,
    std::optional<QRect>* outCommonOverlap)
{
    if (outCommonOverlap) outCommonOverlap->reset();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not open %1: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        error = QString("Invalid profile JSON in %1: %2").arg(path, parseError.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.contains("sharpening") && root["sharpening"].isObject())
        sharpening = sharpeningFromJson(root["sharpening"].toObject());
    if (root.contains("video") && root["video"].isObject())
        video = videoFromJson(root["video"].toObject());
    if (outCommonOverlap && root.contains("commonOverlap") && root["commonOverlap"].isObject())
    {
        const QJsonObject ov = root["commonOverlap"].toObject();
        const int x = ov["x"].toInt(-1);
        const int y = ov["y"].toInt(-1);
        const int w = ov["width"].toInt(0);
        const int h = ov["height"].toInt(0);
        if (x >= 0 && y >= 0 && w >= 2 && h >= 2)
            *outCommonOverlap = QRect(x, y, w, h);
    }
    return true;
}

std::vector<SavedSharpeningProfile> loadSavedSharpeningProfiles()
{
    std::vector<SavedSharpeningProfile> list;
    QSettings saved;
    saved.beginGroup("timelapse/profiles");
    for (const QString& key : saved.childGroups())
    {
        saved.beginGroup(key);
        const QJsonDocument doc = QJsonDocument::fromJson(saved.value("json").toByteArray());
        if (doc.isObject())
        {
            const QJsonObject obj = doc.object();
            SavedSharpeningProfile p;
            p.name = obj["name"].toString(key);
            p.sharpening = sharpeningFromJson(obj["sharpening"].toObject());
            p.video = videoFromJson(obj["video"].toObject());
            // Older named profiles may still carry a crop from another session.
            p.video.exportCrop.reset();
            list.push_back(std::move(p));
        }
        saved.endGroup();
    }
    saved.endGroup();
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

void saveNamedSharpeningProfile(const SavedSharpeningProfile& profile)
{
    if (profile.name.trimmed().isEmpty()) return;
    QJsonObject obj;
    obj["name"] = profile.name.trimmed();
    obj["sharpening"] = toJson(profile.sharpening);
    VideoToneSettings tone = profile.video;
    tone.exportCrop.reset();
    obj["video"] = toJson(tone);
    QSettings saved;
    saved.beginGroup("timelapse/profiles");
    saved.beginGroup(sanitizeProfileName(profile.name));
    saved.setValue("json", QJsonDocument(obj).toJson(QJsonDocument::Compact));
    saved.endGroup();
    saved.endGroup();
}

void removeNamedSharpeningProfile(const QString& name)
{
    QSettings saved;
    saved.beginGroup("timelapse/profiles");
    saved.remove(sanitizeProfileName(name));
    saved.endGroup();
}
