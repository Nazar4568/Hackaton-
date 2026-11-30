#pragma once

#include <cstdint>

constexpr unsigned audio_default_dma_frames = 480;
constexpr int64_t audio_max_noise_age_us = 2'500'000;
constexpr int64_t audio_max_hum_age_us = 7'000'000;

struct AudioReading {
    const char *noise_error = "audio_starting";
    const char *hum_error = "fft_pending";
    float noise_db = 0;
    float hum_fraction = 0;
    int64_t noise_at_us = -1;
    int64_t hum_at_us = -1;
};

AudioReading latest_audio_reading();
bool start_audio_monitor();
