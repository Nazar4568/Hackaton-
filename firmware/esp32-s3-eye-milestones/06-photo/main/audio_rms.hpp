#pragma once

#include <algorithm>
#include <limits>
#include "audio_analysis.hpp"

struct StereoFrame {
    uint32_t left;
    uint32_t right;
};
static_assert(sizeof(StereoFrame) == 8);

struct RmsWindow {
    uint64_t squares = 0;
    int64_t sum = 0;
    uint32_t samples = 0;
    int16_t minimum = std::numeric_limits<int16_t>::max();
    int16_t maximum = std::numeric_limits<int16_t>::min();
    uint32_t clipped = 0;

    void add(const StereoFrame *frames, size_t count) {
        uint64_t block_squares = 0;
        int32_t block_sum = 0;
        int16_t block_min = minimum;
        int16_t block_max = maximum;
        uint32_t block_clipped = 0;
        for (size_t i = 0; i < count; ++i) {
            const int16_t pcm = pcm16(frames[i].left);
            block_squares += static_cast<uint64_t>(int32_t(pcm) * pcm);
            block_sum += pcm;
            block_min = std::min(block_min, pcm);
            block_max = std::max(block_max, pcm);
            block_clipped += pcm == INT16_MIN || pcm == INT16_MAX;
        }
        squares += block_squares;
        sum += block_sum;
        minimum = block_min;
        maximum = block_max;
        clipped += block_clipped;
        samples += count;
    }
};
