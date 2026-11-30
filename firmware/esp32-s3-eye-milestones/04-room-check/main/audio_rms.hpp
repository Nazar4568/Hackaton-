#pragma once

#include "audio_analysis.hpp"

struct StereoFrame {
    uint32_t left;
    uint32_t right;
};
static_assert(sizeof(StereoFrame) == 8);

struct RmsWindow {
    uint64_t squares = 0;
    uint32_t samples = 0;
    int32_t first = 0;
    int32_t variation = 0;

    void add(const StereoFrame *frames, size_t count) {
        if (!count) return;
        if (!samples) first = pcm16(frames[0].left);
        uint64_t block_squares = 0;
        int32_t block_variation = 0;
        for (size_t i = 0; i < count; ++i) {
            const int32_t pcm = pcm16(frames[i].left);
            block_squares += static_cast<uint64_t>(pcm * pcm);
            block_variation |= pcm ^ first;
        }
        squares += block_squares;
        variation |= block_variation;
        samples += count;
    }
};
