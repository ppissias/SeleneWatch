#include "tools/faint_probe.h"

#include "detection/faint_flash_search.h"
#include "recording/metadata_text.h"
#include "recording/recording_reader.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QTextStream>

#include <cmath>
#include <filesystem>
#include <map>
#include <numbers>
#include <random>
#include <stdexcept>

namespace {

struct Drawn
{
    int position, x, y;
    double height, width;
    int frames;
    bool found{false};
    FaintVerdict verdict{FaintVerdict::Possible};
    bool seen{false};
};

// The light falls to a half on each further frame.
void draw(Frame& frame, const Drawn& flash, int age)
{
    const double k = 4 * std::numbers::ln2 / (flash.width * flash.width);
    const int reach = static_cast<int>(2 * flash.width) + 1;
    for (int y = flash.y - reach; y <= flash.y + reach; ++y)
        for (int x = flash.x - reach; x <= flash.x + reach; ++x)
        {
            const double r2 = (x - flash.x) * (x - flash.x) + (y - flash.y) * (y - flash.y);
            uint8_t& sample = frame.data[static_cast<size_t>(y) * static_cast<size_t>(frame.width) + static_cast<size_t>(x)];
            sample = static_cast<uint8_t>(std::min(255.0, std::round(sample + flash.height * std::pow(0.5, age) * std::exp(-k * r2))));
        }
}

} // namespace

int runFaintProbe(const QStringList& arguments)
{
    QTextStream out(stdout);
    FaintSearchSettings settings;
    bool drawing = false;
    QStringList files;
    for (int i = 2; i < arguments.size(); ++i)
    {
        const QString& a = arguments[i];
        if (a == "--draw") drawing = true;
        else if (a == "--score" && i + 1 < arguments.size()) settings.minScore = arguments[++i].toDouble();
        else if (a == "--width" && i + 1 < arguments.size()) settings.pointWidthPixels = arguments[++i].toDouble();
        else if (a == "--ignore" && i + 1 < arguments.size()) settings.ignoreAboveShare = arguments[++i].toDouble();
        else files << a;
    }
    if (files.isEmpty())
        throw std::invalid_argument("usage: SeleneWatchProbe faint-search [--draw] [--score S] [--width PX] [--ignore SHARE] RECORDING...");
    FaintFlashSearch::Counts total;
    std::map<std::tuple<double, double, int>, std::array<int, 4>> found; // Drawn, found, called sharp, called something else.
    double milliseconds = 0, longest = 0;
    uint64_t frames = 0;
    std::mt19937 random(100);
    for (const QString& path : files)
    {
        std::string error;
        auto reader = openRecordingReader(std::filesystem::path(path.toStdWString()), 30, error);
        if (!reader) throw std::runtime_error(error);
        const QString name = QFileInfo(path).fileName() == "event.ser" ? QFileInfo(path).dir().dirName() : QFileInfo(path).fileName();
        FaintFlashSearch search(settings);
        std::vector<Drawn> drawn;
        std::vector<FaintFlash> all;
        for (int position = 0; position < reader->frameCount(); ++position)
        {
            auto frame = std::make_shared<Frame>();
            frame->data.resize(reader->frameBytes());
            if (!reader->readFrame(position, *frame, error)) throw std::runtime_error(error);
            frame->frameIndex = static_cast<uint64_t>(position);
            frame->timestamp = reader->frameTime(position);
            if (drawing && frame->format == PixelFormat::Mono8)
            {
                // Four flashes at a time, far apart, on the dark part.
                if (position >= 60 && position % 20 == 0 && position + 50 < reader->frameCount())
                    for (int n = 0; n < 4; ++n)
                    {
                        static constexpr double heights[]{10, 13, 16, 20, 25, 32, 45, 70, 120, 200}, widths[]{4, 5.5, 7};
                        Drawn d{position, 0, 0, heights[random() % 10], widths[random() % 3], random() % 2 ? 1 : 3};
                        for (int tries = 0; tries < 50; ++tries)
                        {
                            d.x = 60 + static_cast<int>(random() % static_cast<unsigned>(frame->width - 120));
                            d.y = 60 + static_cast<int>(random() % static_cast<unsigned>(frame->height - 120));
                            double level = 0, sum = 0;
                            for (int y = -20; y <= 20; y += 4)
                                for (int x = -20; x <= 20; x += 4)
                                {
                                    const double value = frame->data[static_cast<size_t>(d.y + y) * static_cast<size_t>(frame->width) + static_cast<size_t>(d.x + x)];
                                    level = std::max(level, value);
                                    sum += value / 121;
                                }
                            const bool apart = std::none_of(drawn.begin(), drawn.end(), [&](const Drawn& o) {
                                return position - o.position < 80 && std::hypot(o.x - d.x, o.y - d.y) < 80;
                            });
                            if (level < 60 && sum < 34 && apart) { drawn.push_back(d); break; }
                        }
                    }
                for (const Drawn& d : drawn)
                    if (position >= d.position && position < d.position + d.frames) draw(*frame, d, position - d.position);
            }
            QElapsedTimer timer;
            timer.start();
            for (FaintFlash& flash : search.add(std::move(frame))) all.push_back(std::move(flash));
            const double ms = static_cast<double>(timer.nsecsElapsed()) / 1e6;
            milliseconds += ms;
            longest = std::max(longest, ms);
            ++frames;
        }
        for (FaintFlash& flash : search.finish()) all.push_back(std::move(flash));
        for (const FaintFlash& flash : all)
        {
            const auto it = std::find_if(drawn.begin(), drawn.end(), [&](const Drawn& d) {
                return std::abs(d.x - flash.x) <= 6 && std::abs(d.y - flash.y) <= 6
                    && std::abs(d.position - static_cast<int>(flash.frameIndex)) <= 4;
            });
            if (it != drawn.end())
            {
                it->seen = true;
                it->verdict = flash.verdict;
                it->found = it->found || flash.verdict == FaintVerdict::Possible;
            }
            else if (flash.verdict == FaintVerdict::Possible)
            {
                out << name << " frame=" << flash.frameIndex << " x=" << flash.x << " y=" << flash.y << " score=" << QString::number(flash.score, 'f', 1)
                    << " summed=" << flash.framesSummed << " height=" << QString::number(flash.heightAdu, 'f', 1)
                    << " width=" << QString::number(flash.widthPixels, 'f', 1) << " background=" << QString::number(flash.backgroundAdu, 'f', 0) << " light=";
                for (size_t i = 0; i < flash.light.size() && i < 9; ++i) out << QString::number(flash.light[i], 'f', 1) << ' ';
                out << "\n";
            }
        }
        for (const Drawn& d : drawn)
        {
            auto& row = found[{d.height, d.width, d.frames}];
            ++row[0];
            if (d.found) ++row[1];
            else if (d.seen && d.verdict == FaintVerdict::TooSharp) ++row[2];
            else if (d.seen) ++row[3];
        }
        const auto& c = search.counts();
        total.searched += c.searched; total.learning += c.learning; total.disturbed += c.disturbed; total.sharp += c.sharp;
        total.irregular += c.irregular; total.satellites += c.satellites; total.lasting += c.lasting; total.possible += c.possible;
    }
    for (const auto& [key, row] : found)
        out << "drawn height=" << std::get<0>(key) << " width=" << std::get<1>(key) << " frames=" << std::get<2>(key) << " n=" << row[0]
            << " found=" << row[1] << " sharp=" << row[2] << " other=" << row[3] << "\n";
    out << "total recordings=" << files.size() << " searched=" << total.searched << " learning=" << total.learning << " disturbed=" << total.disturbed
        << " possible=" << total.possible << " sharp=" << total.sharp << " irregular=" << total.irregular << " satellites=" << total.satellites
        << " lasting=" << total.lasting << " ms_per_frame=" << QString::number(milliseconds / static_cast<double>(std::max<uint64_t>(1, frames)), 'f', 2)
        << " longest_ms=" << QString::number(longest, 'f', 1) << "\n";
    return 0;
}
