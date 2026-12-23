#include "tools/tile_bench.h"

#include "recording/recording_reader.h"
#include "session/session.h"
#include "sources/recording_source.h"
#include "timelapse/stack_image.h"
#include "timelapse/stack_processor.h"
#include "timelapse/tile_alignment.h"
#include "timelapse/burst_tiles.h"
#include "timelapse/raw_rebuild.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/imgproc.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTextStream>

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <stdexcept>

namespace {

const cv::Matx23d kNoChange(1, 0, 0, 0, 1, 0);

struct Method
{
    QString name;
    bool tiles{true};
    int spacing{32};
    int side{40};
    std::vector<float> reach{1.0f}; // times the spacing, one per pass
    WholeImageFit fit{WholeImageFit::ShiftRotation};
};

QString reachText(const std::vector<float>& reach)
{
    QStringList parts;
    for (const float r : reach) parts << QString::number(r);
    return parts.join('+');
}

std::vector<float> inPixels(std::vector<float> reach, int spacing)
{
    for (float& r : reach) r *= static_cast<float>(spacing);
    return reach;
}

cv::Mat throughMap(const cv::Mat& image, const cv::Mat& map)
{
    cv::Mat out;
    cv::remap(image, out, map, {}, cv::INTER_LANCZOS4, cv::BORDER_REPLICATE);
    return out;
}

double rms(const std::vector<cv::Point2f>& v)
{
    double sum = 0;
    for (const auto& p : v) sum += p.dot(p);
    return v.empty() ? 0 : std::sqrt(sum / static_cast<double>(v.size()));
}

cv::Point2f medianOf(std::vector<cv::Point2f> v)
{
    const auto middle = v.begin() + static_cast<ptrdiff_t>(v.size() / 2);
    std::nth_element(v.begin(), middle, v.end(), [](auto a, auto b) { return a.x < b.x; });
    const float x = middle->x;
    std::nth_element(v.begin(), middle, v.end(), [](auto a, auto b) { return a.y < b.y; });
    return {x, middle->y};
}

// The places kept out of the fit, in four sets, so that every set leaves most
// of the ground to the fit and all sets together cover it.
std::vector<cv::Point2f> heldBack(cv::Size size, int set)
{
    std::vector<cv::Point2f> out;
    for (int y = 60 + (set / 2) * 60; y < size.height - 40; y += 120)
        for (int x = 60 + (set % 2) * 60; x < size.width - 40; x += 120)
            out.emplace_back(static_cast<float>(x), static_cast<float>(y));
    return out;
}

int runStacks(const QStringList& args)
{
    if (args.size() < 4) throw std::invalid_argument("tile-stacks needs SESSION OUT.txt");
    const QDir dir(QDir(args[2]).filePath("stacks"));
    const QStringList files = dir.entryList({"*.fits"}, QDir::Files, QDir::Name);
    std::vector<cv::Mat> stacks;
    std::vector<double> quality;
    for (const QString& f : files)
    {
        FitsImage image;
        QString error;
        if (!readFitsFloat(dir.filePath(f), image, error)) throw std::runtime_error(error.toStdString());
        quality.push_back(image.meta.qualityScore);
        stacks.push_back(matLuminance(fitsToMat(image)));
    }
    if (stacks.size() < 6) throw std::runtime_error("too few stacks");
    size_t ref = static_cast<size_t>(std::max_element(quality.begin(), quality.end()) - quality.begin());
    if (args.size() > 4) ref = args[4].toUInt() - 1;
    QFile file(args[3]);
    if (!file.open(QIODevice::WriteOnly)) throw std::runtime_error("cannot write the output");
    QTextStream out(&file), screen(stdout);
    const auto say = [&](const QString& line) { out << line << '\n'; out.flush(); screen << line << '\n'; screen.flush(); };
    say(QString("stacks %1 reference %2").arg(stacks.size()).arg(ref + 1));

    const auto R = WholeImageFit::ShiftRotation, A = WholeImageFit::ShiftRotationStretch;
    std::vector<Method> methods{{"saved", false}, {"whole image", false}};
    for (const auto& [spacing, side, reach, fit] : std::vector<std::tuple<int, int, std::vector<float>, WholeImageFit>>{
             {32, 40, {1.0f}, A}, {32, 40, {1.5f}, A}, {32, 40, {3.0f, 1.0f}, R}, {32, 40, {3.0f, 1.0f}, A},
             {32, 40, {3.0f, 1.5f, 0.75f}, A}, {32, 40, {4.0f, 2.0f, 1.0f}, A}, {24, 40, {3.0f, 1.0f}, A}, {32, 56, {3.0f, 1.0f}, A},
             {24, 40, {3.0f, 1.5f, 0.75f}, A}, {24, 40, {3.0f, 1.5f, 0.75f, 0.75f}, A}, {24, 32, {3.0f, 1.5f, 0.75f, 0.75f}, A}})
        methods.push_back({QString("tiles %1 side %2 reach %3 %4").arg(spacing).arg(side).arg(reachText(reach)).arg(fit == A ? "stretch" : "rigid"),
            true, spacing, side, reach, fit});

    // Methods by number, so that parts of a long comparison can run at the same time.
    std::vector<Method> chosen;
    if (args.size() > 5)
        for (const QString& k : args[5].split(',')) chosen.push_back(methods.at(k.toUInt()));
    else chosen = methods;

    const QRect crop(542, 307, 150, 150);
    for (const Method& m : chosen)
    {
        std::vector<cv::Mat> once(stacks.size()); // the whole image is aligned without regard to the held-back places

        QElapsedTimer clock;
        clock.start();
        double sum2 = 0, crop2 = 0, cropShared2 = 0, drift2 = 0, used = 0;
        size_t n = 0, cropN = 0, cropSharedN = 0, driftN = 0, places = 0, lost = 0, asked = 0;
        std::vector<double> shakes, drifts;
        std::vector<std::vector<cv::Point2f>> cropAt(stacks.size());
        std::map<std::pair<int, size_t>, std::vector<cv::Point2f>> windowAt; // every 180 px window, every stack
        std::vector<std::vector<cv::Point2f>> series; // one per held-back place
        std::vector<cv::Point2f> where;
        for (int set = 0; set < 4; ++set)
        {
            const std::vector<cv::Point2f> held = heldBack(stacks[ref].size(), set);
            const TileReference test(stacks[ref], held, 40);
            TileGridRequest request;
            request.spacing = m.spacing;
            request.side = m.side;
            for (const auto& h : held) request.zones.emplace_back(static_cast<int>(h.x) - 21, static_cast<int>(h.y) - 21, 43, 43);
            const TileGrid grid = tileGrid(stacks[ref], buildSourceValidMask(stacks[ref]), request);
            const TileReference fitter(stacks[ref], grid.points, m.side);
            std::vector<std::vector<TileMatch>> seen;
            for (size_t i = 0; i < stacks.size(); ++i)
            {
                cv::Mat aligned = stacks[i];
                if (m.name == "whole image" && i != ref)
                {
                    if (once[i].empty())
                        once[i] = fitsToMat(realignStackToReference(matToFits(stacks[i]), matToFits(stacks[ref]),
                            {.mode = StackRealignMode::AutoMultiPoint}).aligned);
                    aligned = once[i];
                }
                else if (m.tiles && i != ref)
                {
                    const cv::Matx23d whole = refineWholeImageMap(grid.points, fitter.match(stacks[i], kNoChange), kNoChange, m.fit);
                    const auto matches = fitter.match(stacks[i], whole);
                    used += static_cast<double>(std::count_if(matches.begin(), matches.end(),
                        [](const TileMatch& t) { return t.state == AlignmentPointState::Used; })) / static_cast<double>(4 * (stacks.size() - 1));
                    const TileField field(stacks[i].size(), grid.points, matches, inPixels(m.reach, m.spacing));
                    cv::Mat map;
                    field.pictureMap(whole, map);
                    aligned = throughMap(stacks[i], map);
                }
                seen.push_back(test.match(aligned, kNoChange));
            }
            for (size_t p = 0; p < held.size(); ++p)
            {
                std::vector<cv::Point2f> line;
                size_t good = 0;
                for (const auto& s : seen)
                {
                    const bool ok = s[p].state == AlignmentPointState::Used || s[p].state == AlignmentPointState::AgainstNeighbours;
                    good += ok;
                    line.push_back(ok ? s[p].shift : line.empty() ? cv::Point2f{} : line.back());
                }
                if (good < seen.size() / 2) continue;
                asked += seen.size();
                lost += seen.size() - good;
                if (good < seen.size() * 95 / 100) continue;
                series.push_back(line);
                where.push_back(held[p]);
            }
        }
        places = series.size();
        for (size_t p = 0; p < series.size(); ++p)
        {
            const auto& line = series[p];
            std::vector<cv::Point2f> shake;
            for (size_t i = 0; i < line.size(); ++i)
            {
                const size_t a = i < 2 ? 0 : i - 2, b = std::min(line.size(), i + 3);
                const cv::Point2f s = line[i] - medianOf({line.begin() + static_cast<ptrdiff_t>(a), line.begin() + static_cast<ptrdiff_t>(b)});
                shake.push_back(s);
                windowAt[{static_cast<int>(where[p].x) / 180 + 100 * (static_cast<int>(where[p].y) / 180), i}].push_back(s);
                if (crop.contains(QPoint(static_cast<int>(where[p].x), static_cast<int>(where[p].y)))) cropAt[i].push_back(s);
            }
            const double r = rms(shake);
            shakes.push_back(r);
            sum2 += r * r; ++n;
            const ptrdiff_t end = static_cast<ptrdiff_t>(std::min<size_t>(15, line.size() / 3));
            const cv::Point2f d = medianOf({line.end() - end, line.end()}) - medianOf({line.begin(), line.begin() + end});
            drifts.push_back(std::hypot(d.x, d.y));
            drift2 += d.dot(d); ++driftN;
        }
        for (const auto& at : cropAt)
        {
            if (at.empty()) continue;
            const cv::Point2f mean = std::accumulate(at.begin(), at.end(), cv::Point2f{}) * (1.0f / static_cast<float>(at.size()));
            for (const auto& s : at) { crop2 += s.dot(s); ++cropN; const auto e = s - mean; cropShared2 += e.dot(e); ++cropSharedN; }
        }
        double window2 = 0, windowShared2 = 0;
        size_t windowN = 0;
        for (const auto& [key, at] : windowAt)
        {
            if (at.size() < 5) continue;
            const cv::Point2f mean = std::accumulate(at.begin(), at.end(), cv::Point2f{}) * (1.0f / static_cast<float>(at.size()));
            for (const auto& s : at) { window2 += s.dot(s); const auto e = s - mean; windowShared2 += e.dot(e); ++windowN; }
        }
        std::sort(shakes.begin(), shakes.end());
        std::sort(drifts.begin(), drifts.end());
        const auto at = [](const std::vector<double>& v, double q) { return v.empty() ? 0.0 : v[static_cast<size_t>(q * static_cast<double>(v.size() - 1))]; };
        say(QString("%1 | shake %2 median %3 p90 %4 | drift median %5 p90 %6 | crop %7 (%8 without its shared shift, %9 places) | places %10 lost %11% | points used %12 | 180 px windows %14 (%15 without the shared shift) | %13 s")
                .arg(m.name, -38).arg(std::sqrt(sum2 / std::max<size_t>(1, n)), 0, 'f', 3).arg(at(shakes, .5), 0, 'f', 3).arg(at(shakes, .9), 0, 'f', 3)
                .arg(at(drifts, .5), 0, 'f', 2).arg(at(drifts, .9), 0, 'f', 2)
                .arg(std::sqrt(crop2 / std::max<size_t>(1, cropN)), 0, 'f', 3).arg(std::sqrt(cropShared2 / std::max<size_t>(1, cropSharedN)), 0, 'f', 3)
                .arg(cropN / stacks.size()).arg(places).arg(100.0 * static_cast<double>(lost) / std::max<size_t>(1, asked), 0, 'f', 1)
                .arg(used, 0, 'f', 0).arg(static_cast<double>(clock.elapsed()) / 1000, 0, 'f', 1)
                .arg(std::sqrt(window2 / std::max<size_t>(1, windowN)), 0, 'f', 3).arg(std::sqrt(windowShared2 / std::max<size_t>(1, windowN)), 0, 'f', 3));
    }
    return 0;
}

struct Detail
{
    double fine{0}, middle{0}, coarse{0}, noise{0};
};

cv::Mat band(const cv::Mat& image, double from, double to)
{
    cv::Mat a, b;
    cv::GaussianBlur(image, a, {}, from);
    cv::GaussianBlur(image, b, {}, to);
    return a - b;
}

// What two halves of the frames agree on is detail; what they do not is noise.
Detail detailOf(const cv::Mat& even, const cv::Mat& odd, const cv::Mat& where)
{
    const auto shared = [&](double from, double to) {
        return std::sqrt(std::max(0.0, cv::mean(band(even, from, to).mul(band(odd, from, to)), where)[0]));
    };
    const cv::Mat off = (band(even, 0.8, 1.6) - band(odd, 0.8, 1.6)) * 0.5;
    return {shared(0.8, 1.6), shared(1.6, 3.2), shared(3.2, 6.4), std::sqrt(cv::mean(off.mul(off), where)[0])};
}

int runBurst(const QStringList& args)
{
    if (args.size() < 4) throw std::invalid_argument("tile-burst needs RECORDING OUT_DIR");
    const int frames = args.size() > 4 ? args[4].toInt() : 450;
    const double keep = args.size() > 5 ? args[5].toDouble() : 25;
    std::string error;
    const auto reader = openRecordingReader(args[2].toStdWString(), 30, error);
    if (!reader) throw std::runtime_error(error);
    QDir().mkpath(args[3]);
    const QDir dir(args[3]);
    const QRect anchor(493, 264, 248, 236);

    std::vector<RawBurstFrame> kept;
    for (int i = 0; i < std::min(frames, reader->frameCount()); ++i)
    {
        Frame frame;
        frame.data.resize(reader->frameBytes());
        if (!reader->readFrame(i, frame, error)) throw std::runtime_error(error);
        RawBurstFrame scored = scoreRawBurstFrame(frame, {}, anchor);
        scored.copyPixels(frame);
        kept.push_back(std::move(scored));
    }
    std::sort(kept.begin(), kept.end(), [](const auto& a, const auto& b) { return a.sharpness > b.sharpness; });
    kept.resize(static_cast<size_t>(std::ceil(static_cast<double>(kept.size()) * keep / 100)));
    std::vector<cv::Mat> pictures;
    for (const auto& k : kept)
        pictures.push_back(cv::Mat(k.height, k.width, k.format == PixelFormat::Mono16 ? CV_16U : CV_8U, const_cast<uint8_t*>(k.data.data())));
    for (auto& p : pictures) p.convertTo(p, CV_32F, 1 / kept.front().rawMaxAdu);
    const cv::Size size = pictures.front().size();
    QTextStream screen(stdout);
    QFile file(dir.filePath("burst.txt"));
    if (!file.open(QIODevice::WriteOnly)) throw std::runtime_error("cannot write the output");
    QTextStream out(&file);
    const auto say = [&](const QString& line) { out << line << '\n'; out.flush(); screen << line << '\n'; screen.flush(); };
    say(QString("frames kept %1").arg(kept.size()));

    const auto shiftsTo = [&](const cv::Mat& ref, const cv::Rect& box) {
        cv::Mat hann;
        cv::createHanningWindow(hann, box.size(), CV_32F);
        std::vector<cv::Matx23d> maps;
        for (const auto& p : pictures)
        {
            const cv::Point2d d = estimateShiftPhase(ref(box), p(box), hann);
            maps.emplace_back(1, 0, -d.x, 0, 1, -d.y);
        }
        return maps;
    };
    const auto stacked = [&](const std::vector<cv::Matx23d>& whole, const std::vector<TileField>* fields, size_t count, cv::Mat* even, cv::Mat* odd, const BurstTiles* program = nullptr) {
        cv::Mat sums[2] = {cv::Mat::zeros(size, CV_32F), cv::Mat::zeros(size, CV_32F)}, map;
        const TileField none(size, {}, {}, {});
        for (size_t i = 0; i < count; ++i)
        {
            if (program) program->frameMap(i, map);
            else (fields ? (*fields)[i] : none).pictureMap(whole[i], map);
            sums[i % 2] += throughMap(pictures[i], map);
        }
        if (even) *even = sums[0] * (2.0 / static_cast<double>(count + count % 2));
        if (odd) *odd = sums[1] * (2.0 / static_cast<double>(count - count % 2));
        return cv::Mat((sums[0] + sums[1]) * (1.0 / static_cast<double>(count)));
    };
    const auto twoPass = [&](const cv::Rect& box) {
        const cv::Mat first = stacked(shiftsTo(pictures.front(), box), nullptr, std::max<size_t>(4, pictures.size() / 4), nullptr, nullptr);
        return std::pair{first, shiftsTo(first, box)};
    };

    // Lit ground, away from the picture's edges and the limb.
    cv::Mat lit = targetForegroundMask(pictures.front());
    cv::erode(lit, lit, cv::Mat::ones(31, 31, CV_8U));
    cv::Mat inner = cv::Mat::zeros(size, CV_8U);
    inner(cv::Rect(80, 80, size.width - 160, size.height - 160)).setTo(255);
    lit &= inner;
    cv::Mat inAnchor = cv::Mat::zeros(size, CV_8U);
    inAnchor(cv::Rect(anchor.x(), anchor.y(), anchor.width(), anchor.height())).setTo(255);

    Detail base, baseAnchor;
    const auto report = [&](const QString& name, const std::vector<cv::Matx23d>& whole, const std::vector<TileField>* fields, double seconds, const BurstTiles* program = nullptr) {
        cv::Mat even, odd;
        const cv::Mat all = stacked(whole, fields, pictures.size(), &even, &odd, program);
        const Detail d = detailOf(even, odd, lit), a = detailOf(even, odd, inAnchor);
        if (base.fine == 0) { base = d; baseAnchor = a; }
        const auto change = [](double now, double then) { return QString("%1%").arg(100 * (now / then - 1), 0, 'f', 1); };
        say(QString("%1 | fine %2 middle %3 coarse %4 noise %5 | in the anchor fine %6 | %7 s").arg(name, -36)
                .arg(change(d.fine, base.fine), change(d.middle, base.middle), change(d.coarse, base.coarse), change(d.noise, base.noise),
                    change(a.fine, baseAnchor.fine)).arg(seconds, 0, 'f', 1));
        QString failed;
        if (!writeFitsFloat(dir.filePath(QString(name).replace(' ', '_') + ".fits"), matToFits(all), failed)) say(failed);
    };
    const cv::Rect everything(0, 0, size.width, size.height);
    report("anchor shift (today)", twoPass(cv::Rect(anchor.x(), anchor.y(), anchor.width(), anchor.height())).second, nullptr, 0);
    const auto [first, whole] = twoPass(everything);
    report("whole-frame shift", whole, nullptr, 0);
    // The program's own burst tiles, starting from the anchor's shift or from the whole frame's.
    const auto [anchorFirst, anchorShifts] = twoPass(cv::Rect(anchor.x(), anchor.y(), anchor.width(), anchor.height()));
    for (const bool fromAnchor : {true, false})
    {
        QElapsedTimer clock;
        clock.start();
        BurstTiles program(fromAnchor ? anchorFirst : first);
        for (size_t i = 0; i < pictures.size(); ++i)
        {
            const cv::Matx23d& map = (fromAnchor ? anchorShifts : whole)[i];
            program.measure(pictures[i], {-map(0, 2), -map(1, 2)});
        }
        const bool usable = program.finish();
        report(fromAnchor ? "program tiles, anchor shift first" : "program tiles, whole shift first", whole, nullptr,
            static_cast<double>(clock.elapsed()) / 1000, &program);
        say(QString("    usable %1 points %2 used %3% frames with one shift %4").arg(usable).arg(program.points())
                .arg(100 * program.usedShare(), 0, 'f', 0).arg(program.singleShiftFrames()));
    }
    for (const bool withTiles : {false, true})
    {
        QElapsedTimer clock;
        clock.start();
        const BurstStackResult result = stackBurst(kept, {.area = anchor, .tiles = withTiles});
        say(QString("stackBurst %1: %2 s%3").arg(withTiles ? "with tiles" : "single shift").arg(static_cast<double>(clock.elapsed()) / 1000, 0, 'f', 1).arg(result.logFields() + QString(" valid %1,%2 %3 x %4").arg(result.validOverlap.x()).arg(result.validOverlap.y()).arg(result.validOverlap.width()).arg(result.validOverlap.height())));
        QString failed;
        if (!writeFitsFloat(dir.filePath(withTiles ? "stackburst_tiles.fits" : "stackburst_single.fits"), result.stack, failed)) say(failed);
    }
    for (const auto& [spacing, side, reach] : std::vector<std::tuple<int, int, std::vector<float>>>{
             {32, 40, {1.0f}}, {32, 40, {0.7f}}, {32, 40, {3.0f, 1.0f}}, {32, 40, {3.0f, 1.5f, 0.75f}}, {24, 40, {0.7f}}, {24, 40, {3.0f, 1.5f, 0.75f}}, {24, 32, {3.0f, 1.5f, 0.75f}}, {24, 40, {3.0f, 1.5f, 0.75f, 0.75f}}})
    {
        QElapsedTimer clock;
        clock.start();
        TileGridRequest request;
        request.spacing = spacing;
        request.side = side;
        const TileGrid grid = tileGrid(first, cv::Mat(size, CV_8U, cv::Scalar(255)), request);
        const TileReference reference(first, grid.points, side);
        std::vector<TileField> fields;
        double used = 0, move = 0;
        for (size_t i = 0; i < pictures.size(); ++i)
        {
            const auto matches = reference.match(pictures[i], whole[i]);
            double sum = 0;
            size_t n = 0;
            for (const auto& m : matches) if (m.state == AlignmentPointState::Used) { sum += m.shift.dot(m.shift); ++n; }
            used += static_cast<double>(n) / static_cast<double>(pictures.size());
            move += sum / std::max<size_t>(1, n) / static_cast<double>(pictures.size());
            fields.emplace_back(size, grid.points, matches, inPixels(reach, spacing));
        }
        const double matched = static_cast<double>(clock.elapsed()) / 1000;
        report(QString("tiles %1 side %2 reach %3").arg(spacing).arg(side).arg(reachText(reach)), whole, &fields, matched);
        say(QString("    points %1 used %2, movement left after the whole-frame shift %3 px").arg(grid.points.size()).arg(used, 0, 'f', 0).arg(std::sqrt(move), 0, 'f', 2));
    }
    return 0;
}

// Plays a recording forward and back at its own speed through the program's
// capture path, as a time-lapse of the Moon with the transit watch on.
int runCapture(const QStringList& args)
{
    if (args.size() < 5) throw std::invalid_argument("tile-capture needs RECORDING OUT_DIR MINUTES");
    const bool withTiles = !args.contains("--single");
    const int at = static_cast<int>(args.indexOf("--interval"));
    const auto minutes = std::chrono::duration<double, std::ratio<60>>(args[4].toDouble());
    TimelapseSettings settings = defaultTimelapseSettings(TimelapsePreset::Moon);
    settings.lunarAnchor = QRect(493, 264, 248, 236);
    settings.watchTransits = true;
    settings.alignTiles = withTiles;
    settings.saveRawSer = args.contains("--raw");
    if (at > 0) settings.intervalSeconds = args.value(at + 1).toDouble();

    QDir().mkpath(args[3]);
    QObject context;
    std::optional<TimelapseFinishResult> finished;
    Session::Notifications notices;
    notices.timeLapseFinished = [&](const TimelapseFinishResult& result) { finished = result; };
    Session session(&context, args[3], std::move(notices));
    auto source = std::make_unique<RecordingSource>(args[2].toStdWString());
    source->setLoopSeconds(1e6);
    source->setLoopMode(RecordingSource::LoopMode::ContinuousPingPong);
    session.setSource(std::move(source));
    QString error;
    if (!session.startTimeLapse(settings, error)) throw std::runtime_error(error.toStdString());
    QElapsedTimer clock;
    clock.start();
    while (clock.durationElapsed() < minutes && session.isRunning())
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 200);
    const uint64_t frames = session.acquiredFrames();
    const double seconds = static_cast<double>(clock.elapsed()) / 1000;
    session.stopTimeLapse();
    while (!finished) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 200);
    session.stop();
    QTextStream(stdout) << finished->sessionDir << "\nseconds " << seconds << " frames " << frames
        << " stacks " << finished->stacksCompleted << " skipped " << finished->periodsSkipped << '\n';
    return 0;
}

} // namespace

int runTileBench(const QStringList& args)
{
    if (args[1] == "tile-capture") return runCapture(args);
    if (args[1] == "tile-rebuild")
    {
        const RawRebuildResult made = rebuildStacksFromRaw(args[2], !args.contains("--single"));
        QTextStream(stdout) << (made.ok ? made.folder : made.error) << "\nstacks " << made.stacks << " with tiles " << made.withTiles
            << '\n' << made.leftOut.join('\n') << '\n';
        return made.ok ? 0 : 1;
    }
    return args[1] == "tile-burst" ? runBurst(args) : runStacks(args);
}
