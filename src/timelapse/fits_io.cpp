#include "timelapse/fits_io.h"
#include "recording/metadata_text.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <fitsio.h>

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QTimeZone>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace {

QString fitsErrorText(int status)
{
    char msg[FLEN_STATUS]{};
    fits_get_errstatus(status, msg);
    char detail[FLEN_ERRMSG]{};
    QString text = QString::fromLatin1(msg);
    if (fits_read_errmsg(detail))
        text += QString(" (%1)").arg(QString::fromLatin1(detail));
    return text;
}

QString formatFitsUtc(std::chrono::system_clock::time_point tp)
{
    if (tp == std::chrono::system_clock::time_point{}) return {};
    return utcDateTime(tp).toString("yyyy-MM-ddTHH:mm:ss.zzz");
}

std::chrono::system_clock::time_point parseFitsUtc(const char* value)
{
    if (!value || !*value) return {};
    QString s = QString::fromLatin1(value).trimmed();
    if (s.endsWith('Z')) s.chop(1);
    QDateTime dt = QDateTime::fromString(s, Qt::ISODateWithMs);
    if (!dt.isValid()) dt = QDateTime::fromString(s, Qt::ISODate);
    if (!dt.isValid()) return {};
    dt.setTimeZone(QTimeZone::UTC);
    return std::chrono::system_clock::time_point{} + std::chrono::milliseconds{dt.toMSecsSinceEpoch()};
}

void writeStrKey(fitsfile* fptr, const char* key, const std::string& val, const char* comment, int& status)
{
    if (status || val.empty()) return;
    fits_update_key(fptr, TSTRING, key, const_cast<char*>(val.c_str()), comment, &status);
}

void writeDoubleKey(fitsfile* fptr, const char* key, double val, const char* comment, int& status)
{
    if (status) return;
    fits_update_key(fptr, TDOUBLE, key, &val, comment, &status);
}

void writeLongKey(fitsfile* fptr, const char* key, long long val, const char* comment, int& status)
{
    if (status) return;
    fits_update_key(fptr, TLONGLONG, key, &val, comment, &status);
}

std::string readStrKey(fitsfile* fptr, const char* key)
{
    char buf[FLEN_VALUE]{};
    int status = 0;
    fits_read_key(fptr, TSTRING, key, buf, nullptr, &status);
    if (status != 0) return {};
    return std::string(buf);
}

bool readDoubleKey(fitsfile* fptr, const char* key, double& out)
{
    int status = 0;
    double v = 0;
    fits_read_key(fptr, TDOUBLE, key, &v, nullptr, &status);
    if (status != 0) return false;
    out = v;
    return true;
}

bool readLongKey(fitsfile* fptr, const char* key, uint64_t& out)
{
    int status = 0;
    long long v = 0;
    fits_read_key(fptr, TLONGLONG, key, &v, nullptr, &status);
    if (status != 0 || v < 0) return false;
    out = static_cast<uint64_t>(v);
    return true;
}

void readMetadataKeys(fitsfile* fptr, FitsMetadata& m)
{
    m.dateObs = parseFitsUtc(readStrKey(fptr, "DATE-OBS").c_str());
    m.dateAvg = parseFitsUtc(readStrKey(fptr, "DATE-AVG").c_str());
    m.dateEnd = parseFitsUtc(readStrKey(fptr, "DATE-END").c_str());
    double relative = 0;
    if (readDoubleKey(fptr, "SRCREL", relative) && std::isfinite(relative) && relative >= 0)
        m.sourceRelativeSeconds = relative;
    (void)readDoubleKey(fptr, "EXPTIME", m.exptimeSeconds);
    m.hasGain = readDoubleKey(fptr, "GAIN", m.gain);
    m.camera = readStrKey(fptr, "INSTRUME");
    m.telescope = readStrKey(fptr, "TELESCOP");
    m.observer = readStrKey(fptr, "OBSERVER");
    m.siteName = readStrKey(fptr, "SITENAME");
    m.targetPreset = readStrKey(fptr, "OBJECT");
    m.softwareVersion = readStrKey(fptr, "SWCREATE");
    (void)readLongKey(fptr, "RAWCOUNT", m.framesCaptured);
    (void)readLongKey(fptr, "STACKCNT", m.framesKept);
    (void)readDoubleKey(fptr, "QUALSCOR", m.qualityScore);
    (void)readDoubleKey(fptr, "ALIGNDX", m.shiftX);
    (void)readDoubleKey(fptr, "ALIGNDY", m.shiftY);
    (void)readDoubleKey(fptr, "ALIGNROT", m.rotationDeg);
    double x = 0, y = 0, w = 0, h = 0;
    if (readDoubleKey(fptr, "VALIDX", x) && readDoubleKey(fptr, "VALIDY", y)
        && readDoubleKey(fptr, "VALIDW", w) && readDoubleKey(fptr, "VALIDH", h) && w >= 1 && h >= 1)
        m.validArea = QRect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h));
    m.burstAlignment = readStrKey(fptr, "BURSTALN");
    double burstPoints = 0;
    if (readDoubleKey(fptr, "BURSTPTS", burstPoints)) m.burstPoints = static_cast<int>(burstPoints);
    m.sharpeningProfile = readStrKey(fptr, "SHARPPRO");
    if (m.sharpeningProfile.empty()) m.sharpeningProfile = "none";
    (void)readDoubleKey(fptr, "RAWSCALE", m.rawMaxAdu);
    m.testData = readStrKey(fptr, "TESTDATA") == "yes";
    if (FitsMetadata::JoinedExposures joined; readDoubleKey(fptr, "LONGEXP", joined.longExptimeSeconds))
    {
        joined.shortFile = readStrKey(fptr, "SRCSHORT");
        joined.longFile = readStrKey(fptr, "SRCLONG");
        joined.longDateObs = parseFitsUtc(readStrKey(fptr, "LONGOBS").c_str());
        joined.longDateEnd = parseFitsUtc(readStrKey(fptr, "LONGEND").c_str());
        (void)readLongKey(fptr, "LONGCNT", joined.longFramesKept);
        m.joined = joined;
    }
}

struct MallocGuard
{
    void** ptr{nullptr};
    ~MallocGuard()
    {
        if (ptr && *ptr) std::free(*ptr);
    }
};

// Opens a FITS file through Qt's Unicode-safe QFile (memory-mapped when possible,
// avoiding CFITSIO's Windows ANSI fopen path limitation) into a read-only memfile.
struct MappedFitsReader
{
    QFile file;
    uchar* mapped{nullptr};
    QByteArray ownedBytes;
    void* memPtr{nullptr};
    size_t memSize{0};
    fitsfile* fptr{nullptr};

    ~MappedFitsReader()
    {
        if (fptr)
        {
            int cs = 0;
            fits_close_file(fptr, &cs);
        }
        if (mapped) file.unmap(mapped);
    }

    bool open(const QString& path, QString& error)
    {
        file.setFileName(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            error = QString("Could not open FITS file %1: %2").arg(path, file.errorString());
            return false;
        }
        const qint64 sz = file.size();
        if (sz <= 0)
        {
            error = QString("FITS file %1 is empty").arg(path);
            return false;
        }
        mapped = file.map(0, sz);
        if (mapped)
        {
            memPtr = mapped;
            memSize = static_cast<size_t>(sz);
        }
        else
        {
            ownedBytes = file.readAll();
            if (ownedBytes.isEmpty())
            {
                error = QString("Could not read FITS file %1: %2").arg(path, file.errorString());
                return false;
            }
            memPtr = ownedBytes.data();
            memSize = static_cast<size_t>(ownedBytes.size());
        }

        int status = 0;
        if (fits_open_memfile(&fptr, "mem://fits", READONLY, &memPtr, &memSize, 0, nullptr, &status) != 0)
        {
            error = QString("CFITSIO open failed for %1: %2").arg(path, fitsErrorText(status));
            fptr = nullptr;
            return false;
        }
        return true;
    }
};

} // namespace

bool writeFitsFloat(const QString& path, const FitsImage& image, QString& error)
{
    if (!image.valid())
    {
        error = "invalid FITS image buffer";
        return false;
    }

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
    {
        error = QString("could not create directory for %1").arg(path);
        return false;
    }

    // Format the FITS file in memory via CFITSIO and persist atomically via
    // Qt's Unicode-safe QSaveFile, so non-ASCII Windows paths work and an
    // existing target is never deleted before replacement succeeds.
    void* memBuf = nullptr;
    size_t memSize = 0;
    MallocGuard memGuard{&memBuf};

    const size_t estBytes = ((image.pixels.size() * sizeof(float) + 2880 * 2 + 2879) / 2880) * 2880;
    int status = 0;
    fitsfile* fptr = nullptr;
    if (fits_create_memfile(&fptr, &memBuf, &memSize, std::max<size_t>(2880, estBytes), std::realloc, &status) != 0)
    {
        error = QString("CFITSIO memfile create failed for %1: %2").arg(path, fitsErrorText(status));
        return false;
    }

    long naxes[3]{image.width, image.height, image.channels};
    const int naxis = image.channels == 3 ? 3 : 2;
    fits_create_img(fptr, FLOAT_IMG, naxis, naxes, &status);

    writeDoubleKey(fptr, "BSCALE", 1.0, "Linear scale factor", status);
    writeDoubleKey(fptr, "BZERO", 0.0, "Linear zero offset", status);
    if (image.channels == 3)
        writeStrKey(fptr, "CTYPE3", "RGB", "Plane 1=R, 2=G, 3=B", status);

    const FitsMetadata& m = image.meta;
    if (const QString dObs = formatFitsUtc(m.dateObs); !dObs.isEmpty())
        writeStrKey(fptr, "DATE-OBS", dObs.toStdString(), "UTC start of capture window", status);
    if (const QString dAvg = formatFitsUtc(m.dateAvg); !dAvg.isEmpty())
        writeStrKey(fptr, "DATE-AVG", dAvg.toStdString(), "UTC mid-point of capture window", status);
    if (const QString dEnd = formatFitsUtc(m.dateEnd); !dEnd.isEmpty())
        writeStrKey(fptr, "DATE-END", dEnd.toStdString(), "UTC end of capture window", status);
    if (m.sourceRelativeSeconds)
        writeDoubleKey(fptr, "SRCREL", *m.sourceRelativeSeconds, "Source-relative start in seconds, UTC unknown", status);
    if (m.exptimeSeconds > 0)
        writeDoubleKey(fptr, "EXPTIME", m.exptimeSeconds, "Single frame exposure in seconds", status);
    if (m.hasGain)
        writeDoubleKey(fptr, "GAIN", m.gain, "Camera gain setting", status);
    writeStrKey(fptr, "INSTRUME", m.camera, "Camera / instrument", status);
    writeStrKey(fptr, "TELESCOP", m.telescope, "Telescope", status);
    writeStrKey(fptr, "OBSERVER", m.observer, "Observer", status);
    writeStrKey(fptr, "SITENAME", m.siteName, "Observing site", status);
    writeStrKey(fptr, "OBJECT", m.targetPreset, "Time-lapse target preset", status);
    writeStrKey(fptr, "SWCREATE", m.softwareVersion, "Software that created this stack", status);
    writeLongKey(fptr, "RAWCOUNT", static_cast<long long>(m.framesCaptured), "Frames captured in burst window", status);
    writeLongKey(fptr, "STACKCNT", static_cast<long long>(m.framesKept), "Best frames stacked", status);
    writeDoubleKey(fptr, "QUALSCOR", m.qualityScore, "Normalized burst quality score", status);
    writeDoubleKey(fptr, "ALIGNDX", m.shiftX, "Session alignment X shift (px)", status);
    writeDoubleKey(fptr, "ALIGNDY", m.shiftY, "Session alignment Y shift (px)", status);
    writeDoubleKey(fptr, "ALIGNROT", m.rotationDeg, "Session alignment rotation (deg)", status);
    if (m.validArea)
    {
        writeLongKey(fptr, "VALIDX", m.validArea->x(), "Valid area: left (px, from 0)", status);
        writeLongKey(fptr, "VALIDY", m.validArea->y(), "Valid area: top, in saved row order", status);
        writeLongKey(fptr, "VALIDW", m.validArea->width(), "Valid area: width", status);
        writeLongKey(fptr, "VALIDH", m.validArea->height(), "Valid area: height", status);
    }
    if (!m.burstAlignment.empty())
        writeStrKey(fptr, "BURSTALN", m.burstAlignment, "How the frames of the burst were aligned", status);
    if (m.burstPoints > 0)
        writeLongKey(fptr, "BURSTPTS", m.burstPoints, "Alignment points inside the burst", status);
    writeStrKey(fptr, "SHARPPRO", m.sharpeningProfile, "Sharpening profile applied", status);
    writeDoubleKey(fptr, "RAWSCALE", m.rawMaxAdu, "Native full-scale ADU corresponding to 1.0", status);
    if (m.testData)
        writeStrKey(fptr, "TESTDATA", "yes", "Contains a test signal: not an observation", status);
    if (m.joined)
    {
        writeStrKey(fptr, "SRCSHORT", m.joined->shortFile, "Joined: stack with the short exposure", status);
        writeStrKey(fptr, "SRCLONG", m.joined->longFile, "Joined: stack with the long exposure", status);
        writeStrKey(fptr, "LONGOBS", formatFitsUtc(m.joined->longDateObs).toStdString(), "UTC start of the long burst", status);
        writeStrKey(fptr, "LONGEND", formatFitsUtc(m.joined->longDateEnd).toStdString(), "UTC end of the long burst", status);
        writeDoubleKey(fptr, "LONGEXP", m.joined->longExptimeSeconds, "Single frame long exposure in seconds", status);
        writeLongKey(fptr, "LONGCNT", static_cast<long long>(m.joined->longFramesKept), "Frames stacked with the long exposure", status);
    }

    fits_write_img(fptr, TFLOAT, 1, static_cast<LONGLONG>(image.pixels.size()),
        const_cast<float*>(image.pixels.data()), &status);

    int closeStatus = 0;
    fits_close_file(fptr, &closeStatus);
    if (status != 0 || closeStatus != 0)
    {
        error = QString("CFITSIO write failed for %1: %2").arg(path, fitsErrorText(status != 0 ? status : closeStatus));
        return false;
    }

    QSaveFile outFile(path);
    if (!outFile.open(QIODevice::WriteOnly))
    {
        error = QString("Could not create FITS file %1: %2").arg(path, outFile.errorString());
        return false;
    }
    const qint64 toWrite = static_cast<qint64>(memSize);
    if (outFile.write(static_cast<const char*>(memBuf), toWrite) != toWrite || !outFile.commit())
    {
        error = QString("Could not write FITS file %1: %2").arg(path, outFile.errorString());
        outFile.cancelWriting();
        return false;
    }
    return true;
}

bool readFitsMetadata(const QString& path, FitsMetadata& meta,
    int& width, int& height, int& channels, QString& error)
{
    MappedFitsReader reader;
    if (!reader.open(path, error)) return false;

    int status = 0;
    int bitpix = 0;
    int naxis = 0;
    long naxes[3]{0, 0, 1};
    fits_get_img_param(reader.fptr, 3, &bitpix, &naxis, naxes, &status);
    if (status != 0 || (naxis != 2 && !(naxis == 3 && (naxes[2] == 1 || naxes[2] == 3)))
        || naxes[0] <= 0 || naxes[1] <= 0)
    {
        error = status != 0
            ? QString("CFITSIO read header failed: %1").arg(fitsErrorText(status))
            : QString("unsupported FITS image dimensions (NAXIS=%1)").arg(naxis);
        return false;
    }
    if (bitpix != FLOAT_IMG && bitpix != SHORT_IMG && bitpix != BYTE_IMG)
    {
        error = QString("unsupported FITS BITPIX=%1 (expected 32-bit float, 16-bit, or 8-bit image)").arg(bitpix);
        return false;
    }

    width = static_cast<int>(naxes[0]);
    height = static_cast<int>(naxes[1]);
    channels = (naxis == 3 && naxes[2] == 3) ? 3 : 1;
    meta = {};
    readMetadataKeys(reader.fptr, meta);
    return true;
}

namespace
{

bool readFitsPixels(fitsfile* file, FitsImage& image, bool normalizeStack, QString& error)
{
    int status = 0;
    int bitpix = 0;
    int naxis = 0;
    long naxes[3]{0, 0, 1};
    fits_get_img_param(file, 3, &bitpix, &naxis, naxes, &status);
    if (status != 0 || (naxis != 2 && !(naxis == 3 && (naxes[2] == 1 || naxes[2] == 3)))
        || naxes[0] <= 0 || naxes[1] <= 0
        || naxes[0] > std::numeric_limits<int>::max() || naxes[1] > std::numeric_limits<int>::max())
    {
        error = status != 0
            ? QString("CFITSIO read header failed: %1").arg(fitsErrorText(status))
            : QString("unsupported FITS image dimensions (NAXIS=%1)").arg(naxis);
        return false;
    }
    if (bitpix != FLOAT_IMG && bitpix != SHORT_IMG && bitpix != BYTE_IMG)
    {
        error = QString("unsupported FITS BITPIX=%1 (expected 32-bit float, 16-bit, or 8-bit image)").arg(bitpix);
        return false;
    }

    FitsImage result;
    result.width = static_cast<int>(naxes[0]);
    result.height = static_cast<int>(naxes[1]);
    result.channels = (naxis == 3 && naxes[2] == 3) ? 3 : 1;
    const uint64_t count = uint64_t(result.width) * result.height * result.channels;
    constexpr uint64_t kMaxStillSamples = 64 * 1024 * 1024;
    if (count > result.pixels.max_size() || (!normalizeStack && count > kMaxStillSamples))
    {
        error = QStringLiteral("FITS image is too large to load.");
        return false;
    }
    const size_t total = static_cast<size_t>(count);
    result.pixels.resize(total);

    float nulval = normalizeStack ? 0.0f : std::numeric_limits<float>::quiet_NaN();
    int anynul = 0;
    fits_read_img(file, TFLOAT, 1, static_cast<LONGLONG>(total), &nulval, result.pixels.data(), &anynul, &status);

    // Consistent per-BITPIX normalization into [0, 1] with sanity clamping for
    // out-of-range or non-finite samples (no per-frame 4095 ADU threshold jump).
    if (status == 0 && normalizeStack)
    {
        const float invScale = bitpix == BYTE_IMG ? (1.0f / 255.0f)
            : (bitpix == SHORT_IMG ? (1.0f / 65535.0f) : 1.0f);
        for (float& p : result.pixels)
        {
            const float scaled = p * invScale;
            p = std::isfinite(scaled) ? std::clamp(scaled, 0.0f, 1.0f) : 0.0f;
        }
    }

    if (status != 0)
    {
        error = QString("CFITSIO read pixels failed: %1").arg(fitsErrorText(status));
        return false;
    }

    if (normalizeStack)
        readMetadataKeys(file, result.meta);
    image = std::move(result);
    return true;
}

std::optional<std::chrono::system_clock::time_point> readStillCaptureUtc(fitsfile* file)
{
    const QString timeSystem = QString::fromStdString(readStrKey(file, "TIMESYS")).trimmed();
    if (!timeSystem.isEmpty() && timeSystem.compare("UTC", Qt::CaseInsensitive) != 0)
        return std::nullopt;

    // DATE-AVG represents a stack better than the start of its capture window.
    // FITS defaults to UTC when TIMESYS is absent. A date alone is incomplete.
    for (const char* key : {"DATE-AVG", "DATE-OBS"})
    {
        QString value = QString::fromStdString(readStrKey(file, key)).trimmed();
        const qsizetype separator = value.indexOf('T');
        if (separator < 0)
            continue;
        const QString clock = value.mid(separator + 1);
        if (!clock.endsWith('Z') && !clock.contains('+') && !clock.contains('-'))
            value += 'Z';
        const QDateTime time = QDateTime::fromString(value, Qt::ISODateWithMs);
        if (!time.isValid())
            continue;
        return std::chrono::system_clock::time_point{std::chrono::milliseconds{time.toMSecsSinceEpoch()}};
    }
    return std::nullopt;
}

} // namespace

bool readFitsFloat(const QString& path, FitsImage& image, QString& error)
{
    MappedFitsReader reader;
    return reader.open(path, error) && readFitsPixels(reader.fptr, image, true, error);
}

bool readFitsStill(const QString& path, FitsImage& image,
    std::optional<std::chrono::system_clock::time_point>& captureUtc, QString& error)
{
    MappedFitsReader reader;
    if (!reader.open(path, error) || !readFitsPixels(reader.fptr, image, false, error))
        return false;
    captureUtc = readStillCaptureUtc(reader.fptr);
    return true;
}
