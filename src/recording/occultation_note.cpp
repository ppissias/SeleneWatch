#include "recording/occultation_note.h"

#include "display/preview_image.h"
#include "display/star_mark.h"
#include "recording/metadata_text.h"
#include "sky/star_lookup.h"

#include <QtCore/QDir>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>

using namespace std::chrono;

namespace {

double secondsBetween(system_clock::time_point a, system_clock::time_point b) { return duration<double>(b - a).count(); }

QString signedMs(double ms) { return QString("%1%2").arg(ms < 0 ? "-" : "+").arg(std::abs(ms), 0, 'f', 1); }

QString clockLine(const OccultationNote::Clock& clock)
{
    return clock.record.empty() ? QString("not made") : QString::fromStdString(clock.record);
}

// The two comparisons with the server. The mean, when both are there.
std::optional<double> clockOffset(const OccultationNote& note)
{
    if (note.before.offsetMs && note.after.offsetMs) return (*note.before.offsetMs + *note.after.offsetMs) / 2;
    return note.before.offsetMs ? note.before.offsetMs : note.after.offsetMs;
}

} // namespace

QString cameraSettingsText(const Frame& frame, const StreamInfo& info, std::optional<double> gain)
{
    QStringList parts{QString("%1 x %2 pixels").arg(frame.width).arg(frame.height)};
    // The rows are read one after the other, so the place of the region counts as well as its size.
    if (const auto at = QRegularExpression("^x=(\\d+) y=(\\d+) ").match(QString::fromStdString(info.roi)); at.hasMatch())
        parts.back() += QString(" from x %1, y %2").arg(at.captured(1), at.captured(2));
    parts << QString::fromLatin1(pixelFormatName(frame.format));
    if (!info.binning.empty()) parts << "binning " + QString::fromStdString(info.binning);
    if (info.liveExposureSeconds > 0) parts << QString("exposure %1 ms").arg(1000 * info.liveExposureSeconds, 0, 'f', 3);
    if (gain) parts << QString("gain %1").arg(*gain);
    if (!info.usbBandwidth.empty()) parts << "USB " + QString::fromStdString(info.usbBandwidth);
    if (!info.highSpeed.empty()) parts << "high speed " + QString::fromStdString(info.highSpeed);
    if (!info.transferSpeed.empty()) parts << "transfer speed " + QString::fromStdString(info.transferSpeed);
    return parts.join(", ");
}

std::optional<double> TimeTerms::sumMs() const
{
    if (!clockMs || !delayMs || !exposureMs) return {};
    return *clockMs + *delayMs + *exposureMs;
}

TimeTerms timeTerms(const OccultationNote& note)
{
    TimeTerms terms;
    terms.clockMs = clockOffset(note);
    if (note.delay) terms.delayMs = -note.delay->ms;
    if (note.exposureSeconds > 0) terms.exposureMs = -500 * note.exposureSeconds;
    if (terms.clockMs && note.delay)
    {
        // The server can be off by half of the way there and back, and the clock can have moved in between.
        const double way = std::max(note.before.offsetMs ? note.before.roundTripMs : 0, note.after.offsetMs ? note.after.roundTripMs : 0) / 2;
        const double moved = note.before.offsetMs && note.after.offsetMs ? std::abs(*note.after.offsetMs - *note.before.offsetMs) / 2 : 0;
        terms.uncertaintyMs = way + moved + note.delay->uncertaintyMs;
    }
    return terms;
}

QString coverageProblem(const OccultationNote& note, const RecordedSpan& span)
{
    if (span.frames == 0) return "No frame was recorded.";
    if (!span.first || !span.last) return "The times of the frames are not known.";
    if (!note.from || !note.until) return {};
    // One exposure and a second for the camera.
    const double slack = 1 + 2 * note.exposureSeconds;
    QStringList problems;
    if (note.predicted && (*span.first > *note.predicted || *span.last < *note.predicted)) problems << "The predicted time is not in the recording.";
    if (const double late = secondsBetween(*note.from, *span.first); late > slack) problems << QString("It began %1 s late.").arg(late, 0, 'f', 1);
    if (const double early = secondsBetween(*span.last, *note.until); early > slack) problems << QString("It ended %1 s early.").arg(early, 0, 'f', 1);
    if (span.missing) problems << QString("%1 frames are missing.").arg(span.missing);
    if (span.timing.maxMs > std::max(500.0, 5 * span.timing.meanMs)) problems << QString("The longest gap is %1 ms.").arg(span.timing.maxMs, 0, 'f', 0);
    return problems.join(' ');
}

QString occultationText(const OccultationNote& note, const RecordedSpan& span)
{
    QString text;
    QTextStream out(&text);
    const KnownStar& star = note.star;
    if (note.test) out << "test: the frames are from a simulated camera or another test source\n";
    out << "purpose: the recording of a predicted occultation of a star by an asteroid. SeleneWatch does not measure it.\n\n";

    out << "star: " << QString::fromStdString(star.name) << "\n";
    if (!star.catalogue.empty() && star.catalogue != star.name) out << "star_in_catalogue: " << QString::fromStdString(star.catalogue) << "\n";
    out << "star_place_j2000: RA " << QString::number(star.raDeg, 'f', 7) << " Dec " << QString::number(star.decDeg, 'f', 7) << " degrees, for the year "
        << QString::number(star.year, 'f', 1) << " (" << coordinatesText({star.raDeg, star.decDeg}) << ")\n";
    if (star.motionRa != 0 || star.motionDec != 0)
        out << "star_motion: " << QString::number(star.motionRa, 'f', 2) << " in RA, " << QString::number(star.motionDec, 'f', 2) << " in Dec, thousandths of an arcsecond a year\n";
    out << "star_magnitude: " << (star.magnitude ? QString::number(*star.magnitude, 'f', 2) : QString("unknown")) << "\n";
    out << "star_from: " << (star.source.empty() ? QString("the observer's coordinates") : QString::fromStdString(star.source)) << "\n";
    if (!star.neighbours) out << "stars_within_20_arcsec: unknown\n";
    else if (star.neighbours->empty()) out << "stars_within_20_arcsec: none that matters\n";
    else for (const auto& n : *star.neighbours)
        out << "star_within_20_arcsec: " << QString::number(n.arcsec, 'f', 1) << " arcsec away, magnitude " << QString::number(n.magnitude, 'f', 1) << "\n";

    out << "\npredicted_utc: " << (note.predicted ? utcText(*note.predicted) : QString("not given")) << "\n";
    if (note.from && note.until) out << "asked_for: " << utcText(*note.from) << " to " << utcText(*note.until) << "\n";
    out << "first_frame: " << (span.first ? utcText(*span.first) : QString("unknown")) << "\n";
    out << "last_frame: " << (span.last ? utcText(*span.last) : QString(span.ended.isEmpty() ? "still recording" : "unknown")) << "\n";
    if (!span.ended.isEmpty())
    {
        out << "ended: " << span.ended << "\n";
        out << "frames: " << span.frames << ", missing by their numbers: " << span.missing << "\n";
        out << "frame_intervals: " << timingText(span.timing) << "\n";
        const QString problem = coverageProblem(note, span);
        out << "coverage: " << (problem.isEmpty() ? (note.from ? QString("the whole time that was asked for") : QString("started by hand")) : problem) << "\n";
    }

    out << "\nmark: " << (note.solution ? note.identified ? "identified: a star stands at its place, alone and about as bright as expected"
        : "only calculated: " + note.remark : QString("the star was not looked for in the picture")) << "\n";
    if (note.solution)
    {
        const StarSolution& s = *note.solution;
        if (note.identified && !note.remark.isEmpty()) out << "mark_remark: " << note.remark << "\n";
        out << "picture_solved: " << utcText(note.solvedAt) << ", exposure " << QString::number(1000 * note.solvedExposure, 'f', 1) << " ms\n";
        out << "picture_middle_j2000: RA " << QString::number(s.raDeg, 'f', 5) << " Dec " << QString::number(s.decDeg, 'f', 5) << " degrees; "
            << QString::number(s.arcsecPerPixel, 'f', 3) << " arcsec for each pixel; top of the picture " << QString::number(s.upAngleDeg, 'f', 2)
            << " degrees east of north; " << (s.mirrored ? "mirrored" : "not mirrored") << "\n";
        out << "stars_compared: " << note.compared << "\n";
        out << "star_in_star_png: x " << QString::number(note.place.x(), 'f', 1) << " y " << QString::number(note.place.y(), 'f', 1) << " pixels from the top left corner\n";
    }
    for (const auto& seen : note.seen)
        out << "star_in_frame: " << seen.frame << " x " << QString::number(seen.place.x(), 'f', 1) << " y " << QString::number(seen.place.y(), 'f', 1) << ", by " << seen.by << "\n";
    if (!note.light.isEmpty()) out << "light_before: " << note.light << "\n";

    out << "\ntime_of_a_frame: recording.ser and frames.txt hold the time at which this computer had the frame, by its own clock. Nothing below was applied to them.\n";
    out << "clock_before: " << clockLine(note.before) << "\n";
    out << "clock_after: " << (span.ended.isEmpty() ? QString("follows after the recording") : clockLine(note.after)) << "\n";
    const TimeTerms terms = timeTerms(note);
    out << "add_for_the_clock_ms: " << (terms.clockMs ? signedMs(*terms.clockMs) + " (server minus this computer"
        + (note.before.offsetMs && note.after.offsetMs ? ", the mean of before and after)" : ")") : QString("unknown")) << "\n";
    if (note.delay)
    {
        out << "add_for_the_camera_ms: " << signedMs(*terms.delayMs) << " (from the end of the exposure to the time of the frame, +/- "
            << QString::number(note.delay->uncertaintyMs, 'f', 1) << "; measured by the observer " << (note.delay->measured.isEmpty() ? QString("on an unknown date") : "on " + note.delay->measured)
            << (note.delay->where.isEmpty() ? QString() : ", at " + note.delay->where) << ")\n";
        out << "camera_delay_settings: " << (note.delay->settings == note.settings ? "measured with the settings of this recording"
            : "NOT measured with the settings of this recording, so the delay may be another one. Measured with: " + note.delay->settings) << "\n";
    }
    else out << "add_for_the_camera_ms: unknown. The delay of this camera was not measured.\n";
    out << "camera_settings: " << (note.settings.isEmpty() ? QString("see recording.txt") : note.settings) << "\n";
    out << "add_for_the_middle_of_the_exposure_ms: " << (terms.exposureMs ? signedMs(*terms.exposureMs) : QString("unknown")) << "\n";
    if (const auto sum = terms.sumMs())
        out << "sum_ms: " << signedMs(*sum) << " from the time of a frame to the middle of its exposure, +/- " << QString::number(terms.uncertaintyMs, 'f', 1)
            << (note.delay->settings == note.settings ? "" : ", if the delay is the same with these settings") << "\n";
    else out << "sum_ms: unknown, because one of the three is unknown\n";
    out << "rolling_shutter: on most CMOS cameras each row begins a little later than the one above it. The delay holds for the place where it was measured.\n";
    return text;
}

bool saveOccultation(const QString& folder, const OccultationNote& note, const RecordedSpan& span, bool pictures, QString& error)
{
    const QDir dir(folder);
    QSaveFile file(dir.filePath("occultation.txt"));
    const QByteArray bytes = occultationText(note, span).toUtf8();
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text) || file.write(bytes) != bytes.size() || !file.commit())
    {
        error = "occultation.txt could not be written: " + file.errorString();
        return false;
    }
    if (!pictures || !note.field) return true;
    QImage picture = frameToPreviewImage(*note.field, {DisplayMode::Auto});
    if (picture.isNull()) return true;
    bool saved = picture.save(dir.filePath("star.png"));
    picture = picture.convertToFormat(QImage::Format_RGB32);
    {
        QPainter painter(&picture);
        const double unit = std::max(1.0, std::max(picture.width(), picture.height()) / 1400.0);
        const QRectF inside(0, 0, picture.width(), picture.height());
        paintStarMark(painter, note.place, {QString::fromStdString(note.star.name), note.identified, QColor(0x65, 0xe5, 0xff), 16 * unit, 16 * unit}, inside);
        QFont font = painter.font();
        font.setPixelSize(static_cast<int>(13 * unit));
        painter.setFont(font);
        painter.setPen(QColor(230, 236, 245));
        const QString caption = QString("%1%2 UTC, exposure %3 ms. %4 Stretched for display.")
            .arg(note.test || note.field->testSource ? "SIMULATED. " : "", utcText(note.solvedAt).left(19).replace('T', ' ')).arg(1000 * note.solvedExposure, 0, 'f', 0)
            .arg(note.identified ? "" : "Calculated place.").simplified();
        painter.drawText(inside.adjusted(8 * unit, 0, -8 * unit, -6 * unit), Qt::AlignLeft | Qt::AlignBottom, caption);
    }
    saved = picture.save(dir.filePath("star_marked.png")) && saved;
    if (!saved) error = "The pictures of the star could not be written.";
    return saved;
}
