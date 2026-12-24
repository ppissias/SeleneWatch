#include "session/faint_flash_watch.h"

#include "recording/metadata_text.h"
#include "recording/output_paths.h"
#include "recording/ser_writer.h"
#include "selenewatch_version.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QStorageInfo>
#include <QtGui/QImage>

#include <algorithm>
#include <cmath>
#include <new>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

bool appendLine(const QString& path, const QString& line)
{
    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::Text)) return false;
    const QByteArray utf8 = line.toUtf8();
    return file.write(utf8) == utf8.size() && file.flush();
}

double cropSample(const Frame& crop, int x, int y)
{
    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(crop.width) + static_cast<size_t>(x);
    if (crop.format == PixelFormat::Mono8) return crop.data[i];
    return (crop.data[2 * i] | (crop.data[2 * i + 1] << 8)) >> frameBitShift(crop);
}

// Seven frames side by side, from two before the flash to four after it,
// three times enlarged and with one stretch for all.
QImage strip(const FaintFlash& flash)
{
    constexpr int before = 2, count = 7, zoom = 3, gap = 2;
    const int side = FaintFlashSearch::kCropSide;
    QImage image(count * (side * zoom + gap) - gap, side * zoom, QImage::Format_Grayscale8);
    image.fill(200);
    // The height of a faint spot decides the stretch, so that it can be seen.
    const double span = std::max(6.0, 1.6 * flash.heightAdu);
    const double black = flash.backgroundAdu - 0.4 * span;
    for (int k = 0; k < count; ++k)
    {
        const auto index = static_cast<std::ptrdiff_t>(flash.peakCrop) + k - before;
        if (index < 0 || index >= static_cast<std::ptrdiff_t>(flash.crops.size())) continue;
        const Frame& crop = flash.crops[static_cast<size_t>(index)];
        for (int y = 0; y < side * zoom; ++y)
        {
            uchar* row = image.scanLine(y) + k * (side * zoom + gap);
            for (int x = 0; x < side * zoom; ++x)
                row[x] = static_cast<uchar>(std::clamp(255 * (cropSample(crop, x / zoom, y / zoom) - black) / (1.4 * span), 0.0, 255.0));
        }
    }
    return image;
}

QString writeSer(const QString& path, const FaintFlash& flash)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::Truncate)) return file.errorString();
    SerWriter writer(file);
    QString error;
    const bool test = std::any_of(flash.crops.begin(), flash.crops.end(), [](const Frame& f) { return isTestFrame(f); });
    if (!writer.start(flash.crops.front(), "SeleneWatch faint search", error, test, {}, flash.crops.front().timestamp)) return error;
    for (const Frame& crop : flash.crops)
        if (!writer.append(crop, error)) return error;
    if (!writer.finish(error)) return error;
    return file.flush() ? QString() : file.errorString();
}

} // namespace

FaintFlashWatch::FaintFlashWatch() : thread_([this](std::stop_token stop) { run(stop); }) {}

FaintFlashWatch::~FaintFlashWatch()
{
    finish("the program closed");
    waitIdle();
    thread_.request_stop();
    wake_.notify_all();
}

void FaintFlashWatch::start(const QString& watchFolder, const FaintSearchSettings& settings, uint64_t diskReserveBytes)
{
    std::lock_guard lock(mutex_);
    if (status_.active) return;
    status_ = {};
    status_.active = true;
    status_.folder = QDir(watchFolder).filePath("faint");
    searching_ = true;
    finishQueued_ = false;
    queue_.push_back(Begin{status_.folder, settings, diskReserveBytes});
    wake_.notify_all();
}

void FaintFlashWatch::offer(const FramePtr& frame)
{
    std::unique_lock lock(mutex_);
    if (!searching_ || !frame) return;
    if (frame->replayed)
    {
        idle_.wait(lock, [this] { return framesWaiting_ < kWaiting || !searching_; });
        if (!searching_) return;
    }
    if (framesWaiting_ >= kWaiting)
    {
        ++status_.skipped;
        return;
    }
    ++framesWaiting_;
    queue_.push_back(frame);
    wake_.notify_all();
}

void FaintFlashWatch::interrupted()
{
    std::lock_guard lock(mutex_);
    if (!searching_ || (!queue_.empty() && std::holds_alternative<Interrupted>(queue_.back()))) return;
    queue_.push_back(Interrupted{});
    wake_.notify_all();
}

void FaintFlashWatch::finish(const QString& reason)
{
    std::lock_guard lock(mutex_);
    if (!status_.active || finishQueued_) return;
    searching_ = false;
    finishQueued_ = true;
    queue_.push_back(Finish{reason});
    wake_.notify_all();
}

void FaintFlashWatch::waitIdle()
{
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return queue_.empty() && !busy_; });
}

FaintFlashWatch::Status FaintFlashWatch::status() const
{
    std::lock_guard lock(mutex_);
    return status_;
}

void FaintFlashWatch::run(std::stop_token stop)
{
#ifdef _WIN32
    // The camera, the live detection and the disk come first.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
    for (;;)
    {
        Item item;
        {
            std::unique_lock lock(mutex_);
            if (!wake_.wait(lock, stop, [this] { return !queue_.empty(); })) return;
            item = std::move(queue_.front());
            queue_.pop_front();
            if (std::holds_alternative<FramePtr>(item)) --framesWaiting_;
            busy_ = true;
        }
        try
        {
            if (const auto* job = std::get_if<Begin>(&item)) begin(*job);
            else if (auto* frame = std::get_if<FramePtr>(&item))
            {
                search(*frame);
                frame->reset(); // Return the source buffer before signalling idle.
            }
            else if (std::holds_alternative<Interrupted>(item))
            {
                if (search_)
                {
                    write(search_->finish());
                    search_->restart();
                }
            }
            else end(std::get<Finish>(item).reason);
        }
        catch (const std::bad_alloc&)
        {
            stopSearching("Not enough memory for the faint search.");
        }
        {
            std::lock_guard lock(mutex_);
            busy_ = false;
        }
        idle_.notify_all();
    }
}

void FaintFlashWatch::begin(const Begin& job)
{
    folder_ = job.folder;
    diskReserveBytes_ = job.diskReserveBytes;
    settings_ = job.settings;
    written_ = 0;
    search_.emplace(job.settings);
    if (!ensureOutputFolder(folder_)) { stopSearching("Could not create " + folder_); return; }
    const QString head = QString("# SeleneWatch faint search (Feature-100): possible flashes, also those too faint for the live detection.\n"
        "# This search triggers no clip and sends nothing. Most finds are noise until a second telescope confirms one.\n"
        "software: SeleneWatch %1\nmin_score: %2\npoint_width_px: %3\n")
        .arg(QStringLiteral(SELENEWATCH_VERSION)).arg(job.settings.minScore, 0, 'g', 4).arg(job.settings.pointWidthPixels, 0, 'f', 2);
    if (!appendLine(QDir(folder_).filePath("faint.txt"), head)) stopSearching("Could not write faint.txt.");
}

void FaintFlashWatch::search(const FramePtr& frame)
{
    if (!search_) return;
    if (!FaintFlashSearch::supports(*frame))
    {
        stopSearching("The faint search needs a mono camera and a picture of at least 192 x 192 pixels.");
        return;
    }
    const std::vector<FaintFlash> decided = search_->add(frame);
    {
        std::lock_guard lock(mutex_);
        status_.searched = search_->counts().searched;
    }
    if (!decided.empty()) write(decided);
}

void FaintFlashWatch::write(const std::vector<FaintFlash>& decided)
{
    for (const FaintFlash& flash : decided)
    {
        if (flash.verdict != FaintVerdict::Possible) continue;
        const QString name = QString("%1").arg(++written_, 3, 10, QChar('0'));
        QString files;
        QStorageInfo storage(folder_);
        const uint64_t needed = diskReserveBytes_ + 16 * 1024 * 1024;
        const bool room = !storage.isValid() || static_cast<uint64_t>(storage.bytesAvailable()) >= needed;
        if (room && written_ <= kMostPictures && !flash.crops.empty())
        {
            const QString error = writeSer(QDir(folder_).filePath(name + ".ser"), flash);
            files = error.isEmpty() ? QString(" ser=%1.ser").arg(name) : QString(" ser_failed=yes");
            if (strip(flash).save(QDir(folder_).filePath(name + ".png"), "PNG")) files += QString(" png=%1.png").arg(name);
        }
        QStringList light;
        for (size_t i = 0; i < flash.light.size() && i < 12; ++i) light << QString::number(flash.light[i], 'f', 1);
        QString line = QString("%1 possible id=%2 frame=%3 x=%4 y=%5 score=%6 frames_summed=%7 height_adu=%8 background_adu=%9 width_px=%10")
            .arg(captureUtcText(flash.timestamp, flash.timestampKnown), name).arg(flash.frameIndex).arg(flash.x).arg(flash.y)
            .arg(flash.score, 0, 'f', 1).arg(flash.framesSummed).arg(flash.heightAdu, 0, 'f', 1).arg(flash.backgroundAdu, 0, 'f', 1)
            .arg(flash.widthPixels, 0, 'f', 1);
        line += QString(" same_place=%1 light=%2").arg(flash.samePlace).arg(light.join(','));
        if (std::any_of(flash.crops.begin(), flash.crops.end(), [](const Frame& f) { return isTestFrame(f); }))
            line += " contains_test_signal=yes";
        if (!appendLine(QDir(folder_).filePath("faint.txt"), line + files + '\n'))
        {
            stopSearching("Could not write faint.txt.");
            return;
        }
        std::lock_guard lock(mutex_);
        ++status_.possible;
    }
}

void FaintFlashWatch::end(const QString& reason)
{
    if (search_)
    {
        write(search_->finish());
        const FaintFlashSearch::Counts& c = search_->counts();
        const Status now = status();
        QString line = QString("%1 end searched_frames=%2 learning_frames=%3 disturbed_frames=%4 skipped_frames=%5 possible=%6 sharp=%7"
                " irregular=%8 satellites=%9")
            .arg(utcText(std::chrono::system_clock::now())).arg(c.searched).arg(c.learning).arg(c.disturbed).arg(now.skipped)
            .arg(c.possible).arg(c.sharp).arg(c.irregular).arg(c.satellites);
        line += QString(" lasting=%1").arg(c.lasting);
        if (!now.problem.isEmpty()) line += " problem=\"" + now.problem + "\"";
        // reason= must stay last because a reason contains spaces.
        appendLine(QDir(folder_).filePath("faint.txt"), line + " reason=" + reason + "\n");
    }
    search_.reset();
    std::lock_guard lock(mutex_);
    status_.active = false;
}

void FaintFlashWatch::stopSearching(const QString& problem)
{
    std::lock_guard lock(mutex_);
    searching_ = false;
    framesWaiting_ = 0;
    std::erase_if(queue_, [](const Item& item) { return std::holds_alternative<FramePtr>(item); });
    if (status_.problem.isEmpty()) status_.problem = problem;
}
