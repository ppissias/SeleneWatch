#include "sky/plate_solve.h"

#include "core/frame_intensity.h"
#include "core/sample_grid.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <QtCore/QtEndian>
#include <QtCore/QtMath>

#include <algorithm>
#include <cmath>

namespace
{
double median(std::vector<double>& values)
{
    const auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

bool validFrame(const Frame& f)
{
    return f.width > 0 && f.height > 0 && f.significantBits > 0 && f.significantBits <= 16
        && f.data.size() == frameBytes(f.width, f.height, f.format);
}

// Only a primary, unsigned 16-bit mono HDU. Stream a row at a time through
// QFile so Unicode paths work without a second full-frame FITS memory buffer.
// FITS row 1 is the bottom of the view. Keep the camera's native ADU.
bool writeImage(const QString& path, const Frame& frame, const std::atomic_bool& cancel)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    QByteArray header;
    auto card = [&](QByteArray key, QByteArray value) {
        header += (key.leftJustified(8) + "= " + value.rightJustified(20)).leftJustified(80);
    };
    card("SIMPLE", "T");
    card("BITPIX", "16");
    card("NAXIS", "2");
    card("NAXIS1", QByteArray::number(frame.width));
    card("NAXIS2", QByteArray::number(frame.height));
    card("BZERO", "32768");
    card("BSCALE", "1");
    header += "END";
    if (file.write(header.leftJustified(2880)) != 2880) return false;
    QByteArray row(2LL * frame.width, Qt::Uninitialized);
    for (int y = frame.height - 1; y >= 0; --y)
    {
        if (cancel) return false;
        for (int x = 0; x < frame.width; ++x)
        {
            const auto value = static_cast<quint16>(frameIntensity(frame, x, y));
            qToBigEndian<quint16>(value ^ 0x8000, row.data() + 2LL * x);
        }
        if (file.write(row) != row.size()) return false;
    }
    const auto pad = (2880 - file.pos() % 2880) % 2880;
    return file.write(QByteArray(pad, '\0')) == pad && file.flush();
}

QByteArray smallFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 65536) return {};
    return file.readAll();
}

// Both solvers emit 80-byte WCS cards. Accept only the linear TAN convention
// requested here. CRPIX can differ from the centre, particularly with Watney.
std::optional<StarSolution> readSolution(const QByteArray& data, int width, int height, double hint)
{
    QMap<QByteArray, QByteArray> cards;
    bool ended = false;
    for (qsizetype i = 0; i + 80 <= data.size(); i += 80)
    {
        auto card = data.mid(i, 80);
        const auto key = card.left(8).trimmed();
        if (key == "END") { ended = true; break; }
        if (card[8] != '=') continue;
        if (cards.contains(key)) return {};
        cards.insert(key, card.mid(10).split('/').first().trimmed());
    }
    if (!ended || cards.value("CTYPE1") != "'RA---TAN'" || cards.value("CTYPE2") != "'DEC--TAN'"
        || cards.value("EQUINOX").toDouble() != 2000
        || (cards.contains("IMAGEW") && cards["IMAGEW"].toInt() != width)
        || (cards.contains("IMAGEH") && cards["IMAGEH"].toInt() != height)) return {};
    bool complete = true;
    auto number = [&](const char* key) {
        bool ok;
        const double value = cards.value(key).toDouble(&ok);
        if (!ok || !std::isfinite(value)) complete = false;
        return value;
    };
    const double ra = number("CRVAL1"), dec = number("CRVAL2");
    const double dx = (width + 1.0) / 2 - number("CRPIX1");
    const double dy = (height + 1.0) / 2 - number("CRPIX2");
    const double a = number("CD1_1"), b = number("CD1_2"), c = number("CD2_1"), d = number("CD2_2");
    const double sx = std::hypot(a, c), sy = std::hypot(b, d);
    const double det = a*d - b*c;
    if (!complete || ra < 0 || ra >= 360 || std::abs(dec) > 90 || std::abs(dx) > width / 2.0
        || std::abs(dy) > height / 2.0 || sx <= 0 || sy <= 0 || sx*width >= 180 || sy*height >= 180
        || std::abs(det) < 0.98*sx*sy || std::abs(sx/sy - 1) > 0.1
        || (hint > 0 && std::abs(sy*height / hint - 1) > 0.25)) return {};
    const double x = qDegreesToRadians(a*dx + b*dy), y = qDegreesToRadians(c*dx + d*dy);
    const double pole = qDegreesToRadians(dec);
    const double denominator = std::cos(pole) - y*std::sin(pole);
    return StarSolution{std::fmod(ra + qRadiansToDegrees(std::atan2(x, denominator)) + 360, 360.0),
        qRadiansToDegrees(std::atan2(std::sin(pole) + y*std::cos(pole), std::hypot(x, denominator))),
        1800*(sx+sy), qRadiansToDegrees(std::atan2(b, d)), det > 0};
}
}

StarField measureStarField(const Frame& frame)
{
    StarField field;
    if (!validFrame(frame)) return field;
    const int full = (1 << frame.significantBits) - 1;
    std::vector<double> samples;
    sampleGrid(frame.width, frame.height, 8192, [&](int x, int y) {
        samples.push_back(frameIntensity(frame, x, y));
        if (samples.back() >= 0.98 * full) ++field.clipped;
        return true;
    });
    field.clipped /= samples.size();
    const double sky = median(samples);
    field.background = sky / full;
    for (double& value : samples) value = std::abs(value - sky);
    const double noise = std::max(1.0, 1.4826 * median(samples));

    // Count isolated maxima with neighbouring signal. Single hot pixels,
    // flat bright surfaces and long edges are poor reasons to stop exposing.
    for (int y = 2; y < frame.height - 2; ++y)
        for (int x = 2; x < frame.width - 2; ++x)
        {
            const double peak = frameIntensity(frame, x, y);
            if (peak < sky + 7*noise) continue;
            int wings = 0, outer = 0;
            bool maximum = true;
            for (int j = -2; j <= 2 && maximum; ++j)
                for (int i = -2; i <= 2; ++i)
                {
                    if (!i && !j) continue;
                    const double v = frameIntensity(frame, x+i, y+j);
                    if (v > peak || (v == peak && (j < 0 || (!j && i < 0)))) { maximum = false; break; }
                    if (std::abs(i) == 2 || std::abs(j) == 2) outer += v < peak - 3*noise;
                    else wings += v > sky + 3*noise;
                }
            if (maximum && wings >= 3 && outer >= 12)
            {
                if (peak < 0.98*full) field.candidates.emplace_back(x+0.5,y+0.5);
                if (++field.peaks == 500) return field;
            }
        }
    return field;
}

std::optional<double> nextStarExposure(StarField field, ExposureTrial trial)
{
    if (trial.maximum <= 0 || trial.minimum > trial.maximum || trial.seconds <= 0 || trial.changes >= 6) return {};
    const bool bright = field.background > 0.45 || field.clipped > 0.01;
    if (!bright && (field.peaks >= 30 || field.background > 0.25)) return {};
    const int direction = bright ? -1 : 1;
    if (trial.direction == -direction) return {};
    const double next = std::clamp(bright ? trial.seconds / 3 : trial.seconds * 4,
        trial.minimum, trial.maximum);
    if ((next - trial.seconds) * direction < 0.01 * trial.seconds) return {};
    return next;
}

namespace
{
QString unavailable(StarSolver solver, const QString& path, double height, double radius, bool nearby)
{
    const QFileInfo program(path);
    if (!program.isAbsolute() || !program.isFile() || !program.isExecutable())
        return "Choose the installed solver executable.";
    if (solver == StarSolver::Watney)
    {
        if (nearby && !height) return "Enter the field height for a nearby Watney search.";
        if (height && (radius < 0.1 || radius > 16)) return "Watney needs a field radius from 0.1° to 16°.";
    }
    return {};
}

SolveResult runSolver(const QTemporaryDir& directory, const SolveOptions& options, int width, int rows,
                      double radius, const std::atomic_bool& cancel)
{
    SolveResult result;
    auto fail = [&](QString message) {
        result.message = cancel ? "Cancelled." : message;
        return result;
    };
    const double height = options.heightDeg;
    const bool astap = options.solver == StarSolver::Astap;
    const auto& centre = options.centre;
    const QString image = directory.filePath("field.fits");
    // ASTAP names its own file. Never accept the first solver's WCS as
    // the second solver's output, even if the first left a valid header.
    const QString wcs = directory.filePath(astap ? "field.wcs" : "watney.wcs");
    const QString json = directory.filePath("field.json");
    QStringList args;
    if (astap)
    {
        args = {"-f", image, "-fov", QString::number(height), "-r", centre ? "3" : "180", "-wcs"};
        if (centre) args << "-ra" << QString::number(centre->raDeg / 15, 'f', 8)
                         << "-spd" << QString::number(centre->decDeg + 90, 'f', 8);
        if (options.fullResolution) args << "-z" << "1";
    }
    else
    {
        args = {centre ? "nearby" : "blind", "--image", image, "--out", json, "--out-format", "json", "--wcs", wcs};
        if (centre) args << "--manual" << "--ra" << QString::number(centre->raDeg, 'f', 8)
                         << "--dec" << QString::number(centre->decDeg, 'f', 8)
                         << "--field-radius" << QString::number(radius) << "--search-radius" << "3";
        else if (height) args << "--min-radius" << QString::number(std::max(0.1, radius * 0.75))
                         << "--max-radius" << QString::number(std::min(16.0, radius * 1.25));
    }
    QProcess process;
    process.setWorkingDirectory(directory.path());
    process.setProcessChannelMode(QProcess::MergedChannels);
    QDeadlineTimer deadline(options.timeoutMs);
    if (cancel) return fail({});
    process.start(options.executable, args, QIODevice::ReadOnly);
    if (!process.waitForStarted(5000)) return fail("Cannot start solver. " + process.errorString());
    QByteArray diagnostic;
    while (process.state() != QProcess::NotRunning)
    {
        if (cancel || deadline.hasExpired())
        {
            process.kill();
            process.waitForFinished();
            return fail("Solver timed out. Check the catalogue and field height.");
        }
        process.waitForFinished(75);
        diagnostic = (diagnostic + process.readAll()).right(512);
    }
    if (cancel) return fail({});
    QString warning;
    bool solved = false;
    if (astap)
    {
        for (auto line : smallFile(directory.filePath("field.ini")).split('\n'))
        {
            line = line.trimmed();
            if (line == "PLTSOLVD=T") solved = true;
            if (line.startsWith("WARNING=") || line.startsWith("ERROR="))
                warning += QString::fromUtf8(line.mid(line.indexOf('=') + 1)) + " ";
        }
    }
    else solved = QJsonDocument::fromJson(smallFile(json)).object().value("success").toBool();
    if (!solved || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        if (warning.isEmpty()) warning = QString::fromLocal8Bit(diagnostic).simplified().right(210);
        return fail("No solution. Check focus, field height and the solver's star database. " + warning);
    }
    result.solution = readSolution(smallFile(wcs), width, rows, height);
    if (!result.solution) return fail("Missing or inconsistent WCS. Check the optics and field height.");
    if (centre)
    {
        const auto& solution = *result.solution;
        const double a = qDegreesToRadians(centre->decDeg), b = qDegreesToRadians(solution.decDeg);
        const double cosine = std::sin(a)*std::sin(b)
            + std::cos(a)*std::cos(b)*std::cos(qDegreesToRadians(solution.raDeg - centre->raDeg));
        if (cosine < std::cos(qDegreesToRadians(3.0)))
        {
            result.solution.reset();
            return fail("The match is outside the 3° search area. Check the approximate centre.");
        }
    }
    result.message = warning.trimmed();
    return result;
}
}

SolveResult solveStarField(FramePtr frame, SolveOptions options, ExposureTrial trial, const std::atomic_bool& cancel)
{
    SolveResult result;
    auto fail = [&](QString message) {
        result.solution.reset();
        result.message = cancel ? "Cancelled." : message;
        return result;
    };
    if (cancel || !frame || !validFrame(*frame)) return fail("No usable Preview frame.");
    const auto& centre = options.centre;
    if (centre && (!std::isfinite(centre->raDeg) || !std::isfinite(centre->decDeg)
        || centre->raDeg < 0 || centre->raDeg >= 360 || std::abs(centre->decDeg) > 90))
        return fail("Check the J2000 centre in degrees.");
    const int width = frame->width, rows = frame->height;
    const double height = options.heightDeg;
    if (!std::isfinite(height) || height < 0 || height >= 180) return fail("Check the field height.");
    const double radius = height * std::hypot(width, rows) / (2.0 * rows);
    QTemporaryDir directory;
    if (!directory.isValid()) return fail("Cannot create a temporary folder.");
    QStringList reports;
    for (int attempt = 0; attempt < (options.fallbackExecutable ? 2 : 1); ++attempt)
    {
        if (cancel) return fail({});
        if (attempt)
        {
            options.solver = options.solver == StarSolver::Astap ? StarSolver::Watney : StarSolver::Astap;
            options.executable = *options.fallbackExecutable;
        }
        const QString name = options.solver == StarSolver::Astap ? "ASTAP" : "Watney";
        const QString reason = unavailable(options.solver, options.executable, height, radius, centre.has_value());
        if (!reason.isEmpty())
        {
            reports << name + " skipped. " + reason;
            continue;
        }
        if (frame)
        {
            result.field = measureStarField(*frame);
            if (cancel) return fail({});
            result.nextSeconds = nextStarExposure(result.field, trial);
            if (result.nextSeconds) return result;
            if (!writeImage(directory.filePath("field.fits"), *frame, cancel))
                return fail("Could not write the temporary FITS image.");
            frame.reset();
        }
        auto run = runSolver(directory, options, width, rows, radius, cancel);
        if (cancel) return fail({});
        reports << (name + (run.solution ? " solved. " : " failed. ") + run.message).trimmed();
        if (run.solution)
        {
            result.solution = run.solution;
            break;
        }
    }
    result.message = reports.join('\n');
    return result;
}
