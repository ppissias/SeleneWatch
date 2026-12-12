#pragma once

#include <algorithm>
#include <cstdint>
#include <numeric>

// Keep a regular stride when it cycles through both row phases and all
// columns. Otherwise spread the samples across a deterministic 2-D grid.
// The callback returns false to try a replacement inside the same cell.
template<class Accept>
void sampleGrid(int width, int height, int limit, Accept accept)
{
    if (width <= 0 || height <= 0) return;
    const int64_t pixels = static_cast<int64_t>(width) * height;
    if (pixels <= limit)
    {
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) accept(x, y);
        return;
    }
    // Coprimality with two full rows guarantees that each column is visited
    // on even and odd rows within a cycle. Require at least two such cycles.
    const int64_t step = (pixels + limit - 1) / limit;
    if (step < width && pixels / step >= 4LL * width && std::gcd(step, 2LL * width) == 1)
    {
        for (int64_t start = 0; start < pixels; start += step)
        {
            const auto end = std::min(start + step, pixels);
            for (auto i = start; i < end; ++i)
                if (accept(static_cast<int>(i % width), static_cast<int>(i / width))) break;
        }
        return;
    }
    const int rows = std::min(height, std::max(64, limit / width));
    const int cols = std::min(width, limit / rows);
    uint32_t state = 0x9e3779b9u;
    const auto pick = [&](int start, int span, int phase) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        if (span == 1) return 0;
        const int offset = (phase ^ start) & 1;
        return offset + 2 * static_cast<int>(state % ((span + 1 - offset) / 2));
    };
    for (int row = 0; row < rows; ++row)
    {
        const int top = row * height / rows;
        const int h = (row + 1) * height / rows - top;
        for (int col = 0; col < cols; ++col)
        {
            const int left = col * width / cols;
            const int w = (col + 1) * width / cols - left;
            const int x = pick(left, w, col + row / 2);
            const int y = pick(top, h, row + col / 2);
            if (accept(left + x, top + y)) continue;
            for (int j = 0; j < w * h; ++j)
                if (accept(left + j % w, top + j / w)) break;
        }
    }
}
