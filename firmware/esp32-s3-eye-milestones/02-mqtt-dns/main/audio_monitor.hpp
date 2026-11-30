#pragma once

#include <cstdint>

enum class AudioMode { Disabled, Capture, Rms, Fft };
constexpr unsigned audio_default_dma_frames = 480;

struct AudioReading {
    bool noise_valid = false;
    bool hum_valid = false;
    float noise_db = 0;
    float hum_fraction = 0;
    uint64_t frames = 0;
    uint64_t dropped = 0;
    uint32_t overruns = 0;
    uint32_t reads = 0;
    uint32_t fft_runs = 0;
};

AudioReading latest_audio_reading();
bool start_audio_monitor(AudioMode mode = AudioMode::Fft, unsigned frames = audio_default_dma_frames);
#if defined(EYE_BENCHMARK)
bool stop_audio_monitor();
#endif
