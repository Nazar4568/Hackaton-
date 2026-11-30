#include "audio_analysis.hpp"

#include <cmath>

namespace {
constexpr float two_pi = 6.2831853071795864769f;
constexpr float bin_hz = float(sample_rate) / fft_length;
constexpr float full_scale = 32768.0f;
}

static_assert(pcm16(0x7fffff00) == 32767 && pcm16(0x80000000) == -32768);
static_assert(pcm16(0xffffff00) == -1 && pcm16(0x0000ff00) == 0);

void Levels::add(int16_t sample) {
    if (count == 0) {
        first = sample;
    }
    varies |= sample != first;
    nonzero += sample != 0;
    const int32_t value = sample;
    const auto magnitude = static_cast<unsigned>(value < 0 ? -value : value);
    if (magnitude > peak) {
        peak = magnitude;
    }
    squares += static_cast<uint64_t>(value * value);
    ++count;
}

double Levels::rms() const {
    return count == 0 ? NAN : std::sqrt(double(squares) / count);
}

double Levels::dbfs() const {
    return count != 0 && squares == 0 ? -INFINITY : 20.0 * std::log10(rms() / full_scale);
}

SpectrumAnalyzer::SpectrumAnalyzer() {
    for (size_t i = 0, reverse = 0; i < fft_length; ++i) {
        window_[i] = (0.5f - 0.5f * std::cos(two_pi * i / fft_length)) / full_scale;
        reversed_[i] = static_cast<uint16_t>(reverse);
        size_t bit = fft_length >> 1;
        while (reverse & bit) {
            reverse ^= bit;
            bit >>= 1;
        }
        reverse ^= bit;
    }
    for (size_t i = 0; i < fft_length / 2; ++i) {
        const float angle = -two_pi * i / fft_length;
        twiddle_real_[i] = std::cos(angle);
        twiddle_imag_[i] = std::sin(angle);
    }
}

Spectrum SpectrumAnalyzer::analyze(const int16_t *ring, size_t first, unsigned low_hz, unsigned high_hz) {
    int32_t sum = 0;
    for (size_t i = 0; i < fft_length; ++i) {
        sum += ring[i];
    }
    const float mean = float(sum) / fft_length;
    // Seed the FFT in bit-reversed order with the windowed, DC-removed samples.
    for (size_t i = 0; i < fft_length; ++i) {
        const size_t reverse = reversed_[i];
        real_[reverse] = (ring[(first + i) % fft_length] - mean) * window_[i];
        imag_[reverse] = 0;
    }

    for (size_t width = 2; width <= fft_length; width <<= 1) {
        const size_t half = width / 2;
        const size_t step = fft_length / width;
        for (size_t offset = 0; offset < half; ++offset) {
            const float wr = twiddle_real_[offset * step];
            const float wi = twiddle_imag_[offset * step];
            for (size_t a = offset; a < fft_length; a += width) {
                const size_t b = a + half;
                const float tr = wr * real_[b] - wi * imag_[b];
                const float ti = wr * imag_[b] + wi * real_[b];
                real_[b] = real_[a] - tr;
                imag_[b] = imag_[a] - ti;
                real_[a] += tr;
                imag_[a] += ti;
            }
        }
    }

    float peak_power = 0;
    size_t peak_bin = 0;
    float hum_power = 0;
    float total_power = 0;
    constexpr float window_power = 0.375f * fft_length;
    for (size_t bin = 1; bin <= fft_length / 2; ++bin) {
        const float power = real_[bin] * real_[bin] + imag_[bin] * imag_[bin];
        if (power > peak_power) {
            peak_power = power;
            peak_bin = bin;
        }
        const float power_one_sided = (bin == fft_length / 2 ? 1.0f : 2.0f) * power;
        total_power += power_one_sided;
        const float hz = bin * bin_hz;
        if (hz >= low_hz && hz <= high_hz) {
            hum_power += power_one_sided;
        }
    }
    return {peak_bin ? peak_bin * bin_hz : NAN, hum_power / (fft_length * window_power),
            total_power > 0 ? hum_power / total_power : NAN};
}

bool sine_self_test(SpectrumAnalyzer &analyzer, int16_t *buffer, Levels &levels, Spectrum &spectrum) {
    constexpr float tone_bin = 8;
    constexpr float amplitude = 12000;
    levels = {};
    for (size_t i = 0; i < fft_length; ++i) {
        const auto sample = static_cast<int16_t>(std::lround(amplitude * std::sin(two_pi * tone_bin * i / fft_length)));
        buffer[i] = sample;
        levels.add(sample);
    }
    spectrum = analyzer.analyze(buffer, 0, 45, 75);
    const float expected_power = 0.5f * (amplitude / full_scale) * (amplitude / full_scale);
    return levels.count == fft_length && levels.peak == amplitude &&
           std::abs(levels.rms() - amplitude / std::sqrt(2.0)) < 1.0 &&
           std::abs(spectrum.dominant_hz - tone_bin * bin_hz) < 0.01f &&
           std::abs(spectrum.hum_power_fs2 - expected_power) < 0.0001f && spectrum.hum_fraction > 0.999f;
}
