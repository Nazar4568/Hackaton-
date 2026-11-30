#pragma once

#include <cstddef>
#include <cstdint>

constexpr unsigned sample_rate = 16000;
constexpr size_t fft_length = 2048;

constexpr int16_t pcm16(uint32_t word) {
    const int32_t high = word >> 16;
    return static_cast<int16_t>(high >= 0x8000 ? high - 0x10000 : high);
}

struct Levels {
    uint64_t squares = 0;
    uint32_t count = 0;
    uint32_t nonzero = 0;
    unsigned peak = 0;
    int16_t first = 0;
    bool varies = false;

    void add(int16_t sample);
    double rms() const;
    double dbfs() const;
};

struct Spectrum {
    float dominant_hz;
    float hum_power_fs2;
    float hum_fraction;
};

class SpectrumAnalyzer {
public:
    SpectrumAnalyzer();
    Spectrum analyze(const int16_t *ring, size_t first, unsigned low_hz, unsigned high_hz);

private:
    float window_[fft_length];
    float twiddle_real_[fft_length / 2];
    float twiddle_imag_[fft_length / 2];
    uint16_t reversed_[fft_length];
    float real_[fft_length];
    float imag_[fft_length];
};

bool sine_self_test(SpectrumAnalyzer &analyzer, int16_t *buffer, Levels &levels, Spectrum &spectrum);
