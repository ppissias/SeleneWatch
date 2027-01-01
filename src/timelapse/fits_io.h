#pragma once

#include <QtCore/QRect>
#include <QtCore/QString>

#include <chrono>
#include <optional>
#include <cstdint>
#include <string>
#include <vector>

// FITS header metadata written beside each 32-bit float time-lapse stack
// (observation timestamps, camera/site provenance, alignment shift/rotation,
// and stacking quality).
struct FitsMetadata
{
    std::chrono::system_clock::time_point dateObs{};
    std::chrono::system_clock::time_point dateAvg{};
    std::chrono::system_clock::time_point dateEnd{};
    std::optional<double> sourceRelativeSeconds; // Start of an undated capture window, in source seconds.
    double exptimeSeconds{0};
    double gain{0};
    bool hasGain{false};
    std::string camera;
    std::string telescope;
    std::string observer;
    std::string siteName;
    std::string targetPreset;
    uint64_t framesCaptured{0};
    uint64_t framesKept{0};
    double qualityScore{0};
    double shiftX{0};
    double shiftY{0};
    double rotationDeg{0};
    // The rectangle without black or made-up borders. Unknown in stacks saved
    // before Feature-96, which have only their shift and rotation.
    std::optional<QRect> validArea;
    // Feature-96: how the frames of the burst were put onto each other ("tiles",
    // "single shift", "fixed"), and how many points the tiles had. Empty in
    // stacks saved before.
    std::string burstAlignment;
    int burstPoints{0};
    std::string sharpeningProfile{"none"};
    std::string softwareVersion;
    double rawMaxAdu{255.0};
    // Feature-146: made from at least one test frame (isTestFrame). Not known
    // for stacks saved before.
    bool testData{false};
    // Feature-141: a stack joined from two exposures. Everything above is about the short one.
    struct JoinedExposures
    {
        std::string shortFile, longFile; // in the folder of the captured session
        std::chrono::system_clock::time_point longDateObs{}, longDateEnd{};
        double longExptimeSeconds{0};
        uint64_t longFramesKept{0};
    };
    std::optional<JoinedExposures> joined;
};

// Planar 32-bit float image: channels == 1 (NAXIS=2) or 3 (NAXIS=3, R then G then B).
// The time-lapse reader supplies normalized samples, and the still-image reader
// supplies physical FITS values after BSCALE/BZERO as reported by CFITSIO.
struct FitsImage
{
    int width{0};
    int height{0};
    int channels{1};
    std::vector<float> pixels;
    FitsMetadata meta;

    [[nodiscard]] bool valid() const
    {
        return width > 0 && height > 0 && (channels == 1 || channels == 3)
            && pixels.size() == static_cast<size_t>(width) * height * channels;
    }
};

bool writeFitsFloat(const QString& path, const FitsImage& image, QString& error);
bool readFitsFloat(const QString& path, FitsImage& image, QString& error);
// Reads one still image without the time-lapse stack normalization. Undefined
// samples are NaN. A date is supplied only for a complete capture time in UTC.
bool readFitsStill(const QString& path, FitsImage& image,
    std::optional<std::chrono::system_clock::time_point>& captureUtc, QString& error);
bool readFitsMetadata(const QString& path, FitsMetadata& meta,
    int& width, int& height, int& channels, QString& error);
