#include "core/row_bands.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <execution>
#include <numeric>
#include <thread>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

namespace {

// Gives a thread of the pool the priority of the thread it works for, and then its own again.
class BorrowedPriority
{
public:
#ifdef _WIN32
    [[nodiscard]] static int ofThisThread() { return GetThreadPriority(GetCurrentThread()); }
    explicit BorrowedPriority(int priority) : own_(ofThisThread()), changed_(own_ != priority)
    {
        if (changed_) SetThreadPriority(GetCurrentThread(), priority);
    }
    ~BorrowedPriority()
    {
        if (changed_) SetThreadPriority(GetCurrentThread(), own_);
    }
#else
    [[nodiscard]] static int ofThisThread() { return 0; }
    explicit BorrowedPriority(int) : own_(0), changed_(false) {}
#endif
    BorrowedPriority(const BorrowedPriority&) = delete;
    BorrowedPriority& operator=(const BorrowedPriority&) = delete;

private:
    int own_;
    bool changed_;
};

} // namespace

int rowBands(int width, int rows, BandShare share)
{
    if (const int asked = rowBandsForTests) return std::clamp(asked, 1, kMostRowBands);
    constexpr int64_t kPixelsForABand = 200'000;
    static const int threads = static_cast<int>(std::thread::hardware_concurrency());
    const int most = std::clamp(threads / (share == BandShare::Half ? 2 : 4), 1, kMostRowBands);
    return static_cast<int>(std::clamp<int64_t>(int64_t{width} * rows / kPixelsForABand, 1, most));
}

void forEachRowBand(int bands, int firstRow, int endRow, const std::function<void(int band, int firstRow, int endRow)>& work)
{
    if (bands <= 1)
    {
        work(0, firstRow, endRow);
        return;
    }
    const auto edge = [&](int band) { return firstRow + static_cast<int>(int64_t{endRow - firstRow} * band / bands); };
    std::array<int, kMostRowBands> numbers;
    std::iota(numbers.begin(), numbers.end(), 0);
    std::array<std::exception_ptr, kMostRowBands> thrown;
    const int priority = BorrowedPriority::ofThisThread();
    std::for_each(std::execution::par, numbers.begin(), numbers.begin() + bands, [&](int band) {
        const BorrowedPriority borrowed(priority);
        // An exception that leaves a parallel algorithm would end the program.
        try { work(band, edge(band), edge(band + 1)); }
        catch (...) { thrown[static_cast<size_t>(band)] = std::current_exception(); }
    });
    for (const std::exception_ptr& problem : thrown)
        if (problem) std::rethrow_exception(problem);
}
