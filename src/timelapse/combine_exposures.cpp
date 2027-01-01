#include "timelapse/combine_exposures.h"

#include "recording/output_paths.h"
#include "selenewatch_version.h"
#include "timelapse/fits_io.h"
#include "timelapse/session_log.h"

#include <opencv2/imgproc.hpp>

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

constexpr double kBurntOut = 0.9;  // of the range, in a slightly blurred stack
constexpr double kMargin = 2;      // px around a burnt-out place that also come from the short stack
constexpr double kSoftEdge = 4;    // px over which the long stack takes over
constexpr int kSkyBorder = 12;     // px along the edge of the picture

struct Pair
{
    LoggedStack shortStack, longStack;
};

cv::Mat plane(FitsImage& image, int channel)
{
    return {image.height, image.width, CV_32FC1, image.pixels.data() + static_cast<size_t>(channel) * image.width * image.height};
}

QRect validAreaOf(const FitsImage& image)
{
    const QRect whole(0, 0, image.width, image.height);
    return image.meta.validArea ? whole.intersected(*image.meta.validArea) : whole;
}

// The brightest colour of every place in any of the long stacks, slightly blurred so that one
// noisy pixel does not count.
void keepBrightest(FitsImage& longStack, cv::Mat& brightest)
{
    if (brightest.empty()) brightest = cv::Mat::zeros(longStack.height, longStack.width, CV_32FC1);
    cv::Mat blurred;
    for (int c = 0; c < longStack.channels; ++c)
    {
        cv::GaussianBlur(plane(longStack, c), blurred, {}, 1.0);
        cv::max(brightest, blurred, brightest);
    }
}

// How much of each place comes from the short stack: 1 where a long stack is burnt out.
cv::Mat shareOfShortStack(const cv::Mat& brightest)
{
    double highest = 0;
    cv::minMaxLoc(brightest, nullptr, &highest);
    // The planet always comes from the short stacks, which are the sharp ones, also when it does not burn out.
    const cv::Mat dark = brightest <= (highest > kBurntOut ? kBurntOut : highest / 2);
    cv::Mat share;
    cv::distanceTransform(dark, share, cv::DIST_L2, cv::DIST_MASK_PRECISE);
    share.forEach<float>([](float& v, const int*) {
        const double outside = std::clamp((v - kMargin) / kSoftEdge, 0.0, 1.0);
        v = static_cast<float>(0.5 * (1 + std::cos(std::numbers::pi * outside)));
    });
    return share;
}

// The middle value along the border of the area that every stack covers.
float skyOf(const cv::Mat& image, const QRect& area)
{
    const QRect inside = area.adjusted(kSkyBorder, kSkyBorder, -kSkyBorder, -kSkyBorder);
    std::vector<float> border;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (!inside.contains(x, y)) border.push_back(image.at<float>(y, x));
    const auto middle = border.begin() + static_cast<std::ptrdiff_t>(border.size() / 2);
    std::nth_element(border.begin(), middle, border.end());
    return *middle;
}

// Joins a pair in the short stack.
void join(FitsImage& shortStack, FitsImage& longStack, const cv::Mat& shareOfShort, const QRect& covered)
{
    const auto ratio = static_cast<float>(longStack.meta.exptimeSeconds / shortStack.meta.exptimeSeconds);
    const QRect longArea = validAreaOf(longStack);
    for (int c = 0; c < shortStack.channels; ++c)
    {
        cv::Mat result = plane(shortStack, c);
        const cv::Mat faint = plane(longStack, c);
        const float skyShort = skyOf(result, covered), skyLong = skyOf(faint, covered);
        for (int y = longArea.top(); y <= longArea.bottom(); ++y)
            for (int x = longArea.left(); x <= longArea.right(); ++x)
            {
                const float share = shareOfShort.at<float>(y, x);
                float& pixel = result.at<float>(y, x);
                if (share < 1) pixel = share * pixel + (1 - share) * (skyShort + (faint.at<float>(y, x) - skyLong) / ratio);
            }
    }
    FitsMetadata& meta = shortStack.meta;
    meta.validArea = validAreaOf(shortStack).intersected(longArea);
    meta.softwareVersion = SELENEWATCH_VERSION;
}

QString readPair(const QDir& session, const Pair& pair, FitsImage& shortStack, FitsImage& longStack)
{
    QString error;
    if (!readFitsFloat(session.filePath(pair.shortStack.path()), shortStack, error)) return error;
    if (!readFitsFloat(session.filePath(pair.longStack.path()), longStack, error)) return error;
    if (shortStack.width != longStack.width || shortStack.height != longStack.height || shortStack.channels != longStack.channels)
        return "the two stacks differ in size or colour";
    if (shortStack.meta.exptimeSeconds <= 0 || longStack.meta.exptimeSeconds <= shortStack.meta.exptimeSeconds)
        return "the exposures in the two files do not fit";
    return {};
}

// The pairs by period, and what has no partner.
std::vector<Pair> pairsOf(const SessionLog& log, QStringList& leftOut)
{
    std::vector<Pair> pairs;
    const auto partner = [&](const LoggedStack& of) {
        return std::find_if(log.stacks.begin(), log.stacks.end(),
            [&](const LoggedStack& s) { return s.period == of.period && s.longExposure != of.longExposure; });
    };
    for (const LoggedStack& stack : log.stacks)
    {
        const auto other = partner(stack);
        if (other == log.stacks.end())
            leftOut.push_back(QString("period %1: no %2 stack").arg(stack.period, stack.longExposure ? "short" : "long"));
        else if (!stack.longExposure) pairs.push_back({stack, *other});
    }
    return pairs;
}

QString logText(const SessionLog& log, const QString& from, const CombineResult& result, const std::vector<Pair>& pairs, const QRect& covered)
{
    QString out = "combined_from: " + QFileInfo(from).fileName() + " (short and long exposures)\n";
    out += QString("combined_by: SeleneWatch %1\n").arg(SELENEWATCH_VERSION);
    for (const QString& line : log.header)
        if (!line.startsWith("stacks_completed: ") && !line.startsWith("long_stacks_completed: ") && !line.startsWith("common_overlap: "))
            out += line + '\n';
    out += QString("stacks_completed: %1\n").arg(result.stacks);
    out += QString("common_overlap: x=%1 y=%2 width=%3 height=%4\n").arg(covered.x()).arg(covered.y()).arg(covered.width()).arg(covered.height());
    for (const QString& line : result.leftOut) out += "not_combined: " + line + '\n';
    for (const Pair& pair : pairs)
    {
        QString line = pair.shortStack.line;
        line.replace(" exposure=short", " exposure=combined");
        const QString test = " contains_test_signal=yes";
        if (pair.longStack.line.contains(test) && !line.contains(test)) line += test;
        out += line + QString(" long_file=%1 long_start=%2 long_end=%3 long_kept=%4 long_exptime_s=%5\n")
            .arg(pair.longStack.path(), logField(pair.longStack.line, "start"), logField(pair.longStack.line, "end"))
            .arg(pair.longStack.kept).arg(logField(pair.longStack.line, "exptime_s"));
    }
    return out;
}

} // namespace

QString combineObstacle(const QString& sessionDir)
{
    const auto log = readSessionLog(sessionDir);
    if (!log) return "This session has no timelapse.txt.";
    QStringList leftOut;
    return pairsOf(*log, leftOut).empty() ? QString("This session has no pair of a short and a long stack.") : QString();
}

CombineResult combineExposures(const QString& sessionDir, const std::function<void(int done, int total)>& progress, std::atomic<bool>* cancel)
{
    CombineResult result;
    result.error = combineObstacle(sessionDir);
    if (!result.error.isEmpty()) return result;
    const SessionLog log = *readSessionLog(sessionDir);
    const QDir from(sessionDir);
    const auto cancelled = [&] { return cancel && cancel->load(); };

    // First what is the same for the whole session, so that nothing changes from picture to picture:
    // the places that burn out in any long stack, and the area that all of them cover.
    std::vector<Pair> pairs;
    cv::Mat brightest;
    QRect covered;
    const std::vector<Pair> wanted = pairsOf(log, result.leftOut);
    const int total = 2 * static_cast<int>(wanted.size());
    int done = 0;
    for (const Pair& pair : wanted)
    {
        if (progress) progress(done++, total);
        if (cancelled()) { result.error = "cancelled"; return result; }
        FitsImage shortStack, longStack;
        QString problem = readPair(from, pair, shortStack, longStack);
        if (problem.isEmpty() && !brightest.empty() && (brightest.cols != longStack.width || brightest.rows != longStack.height))
            problem = "its size differs from the other stacks";
        if (!problem.isEmpty())
        {
            result.leftOut.push_back(QString("period %1: %2").arg(pair.shortStack.period, problem));
            continue;
        }
        const QRect both = validAreaOf(shortStack).intersected(validAreaOf(longStack));
        covered = pairs.empty() ? both : covered.intersected(both);
        keepBrightest(longStack, brightest);
        pairs.push_back(pair);
    }
    if (pairs.empty() || covered.isEmpty())
    {
        result.error = pairs.empty() ? "no pair could be read. " + result.leftOut.value(0) : QString("the stacks have no area in common");
        return result;
    }
    const cv::Mat share = shareOfShortStack(brightest);

    result.folder = createUniqueOutputFolder(QFileInfo(from.absolutePath()).absolutePath(), from.dirName() + "_combined", result.error);
    if (result.folder.isEmpty() || !QDir(result.folder).mkdir("stacks"))
    {
        if (result.error.isEmpty()) result.error = "could not create the new session folder";
        return result;
    }
    // This folder was made above and holds nothing but what this function wrote.
    const auto giveUp = [&](const QString& why) {
        QDir(result.folder).removeRecursively();
        result.folder.clear();
        result.error = why;
        return result;
    };

    done = total / 2;
    for (const Pair& pair : pairs)
    {
        if (progress) progress(done++, total);
        if (cancelled()) return giveUp("cancelled");
        FitsImage shortStack, longStack;
        if (const QString problem = readPair(from, pair, shortStack, longStack); !problem.isEmpty()) return giveUp(problem);
        join(shortStack, longStack, share, covered);
        shortStack.meta.joined = FitsMetadata::JoinedExposures{pair.shortStack.path().toStdString(), pair.longStack.path().toStdString(),
            longStack.meta.dateObs, longStack.meta.dateEnd, longStack.meta.exptimeSeconds, longStack.meta.framesKept};
        shortStack.meta.testData = shortStack.meta.testData || longStack.meta.testData;
        QString writeError;
        if (!writeFitsFloat(QDir(result.folder).filePath("stacks/" + pair.shortStack.fits), shortStack, writeError))
            return giveUp("could not write " + pair.shortStack.fits + ": " + writeError);
        ++result.stacks;
    }
    if (progress) progress(total, total);

    QSaveFile record(QDir(result.folder).filePath("timelapse.txt"));
    const QByteArray text = logText(log, from.absolutePath(), result, pairs, covered).toUtf8();
    if (!record.open(QIODevice::WriteOnly | QIODevice::Text) || record.write(text) != text.size() || !record.commit())
        return giveUp("could not write timelapse.txt: " + record.errorString());
    QString profileError;
    if (!saveProfileJson(QDir(result.folder).filePath("sharpening_profile.json"), sharpeningForPreset(SharpeningPreset::Off),
            defaultTimelapseTone(log.preset), profileError, covered))
        return giveUp(profileError);
    result.ok = true;
    return result;
}
