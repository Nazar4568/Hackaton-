#include "audio_monitor.hpp"
#include "audio_rms.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

namespace {
constexpr unsigned low_hz = CONFIG_AUDIO_TEST_HUM_LOW_HZ;
constexpr unsigned high_hz = CONFIG_AUDIO_TEST_HUM_HIGH_HZ;
constexpr unsigned max_dma_frames = audio_default_dma_frames;
constexpr int64_t rms_period_us = 1'000'000;
constexpr int64_t fft_period_us = 5'000'000;
constexpr int64_t diagnostics_period_us = 5'000'000;
constexpr float full_scale_squared = 32768.0f * 32768.0f;
static_assert(max_dma_frames * sizeof(StereoFrame) <= 4092);
static_assert(low_hz <= high_hz);
static_assert((low_hz * fft_length + sample_rate - 1) / sample_rate <= high_hz * fft_length / sample_rate);

portMUX_TYPE reading_lock = portMUX_INITIALIZER_UNLOCKED;
AudioReading reading;

DRAM_ATTR portMUX_TYPE overflow_lock = portMUX_INITIALIZER_UNLOCKED;
struct Overflows {
    uint64_t dropped = 0;
    uint32_t count = 0;
};
DRAM_ATTR Overflows overflow;

bool IRAM_ATTR on_rx_overrun(i2s_chan_handle_t, i2s_event_data_t *event, void *) {
    portENTER_CRITICAL_ISR(&overflow_lock);
    overflow.dropped += event->size / sizeof(StereoFrame);
    ++overflow.count;
    portEXIT_CRITICAL_ISR(&overflow_lock);
    return false;
}

Overflows read_overflows() {
    portENTER_CRITICAL(&overflow_lock);
    const auto result = overflow;
    portEXIT_CRITICAL(&overflow_lock);
    return result;
}

void publish_reading(const AudioReading &value) {
    portENTER_CRITICAL(&reading_lock);
    reading = value;
    portEXIT_CRITICAL(&reading_lock);
}

esp_err_t start_microphone(i2s_chan_handle_t &rx) {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = max_dma_frames;
    esp_err_t err = i2s_new_channel(&channel, nullptr, &rx);
    if (err != ESP_OK) {
        return err;
    }

    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate);
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    config.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
    config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk = GPIO_NUM_41;
    config.gpio_cfg.ws = GPIO_NUM_42;
    config.gpio_cfg.dout = I2S_GPIO_UNUSED;
    config.gpio_cfg.din = GPIO_NUM_2;

    err = i2s_channel_init_std_mode(rx, &config);
    if (err == ESP_OK) {
        // The inactive slot is high impedance on a single I2S microphone.
        err = gpio_pulldown_en(GPIO_NUM_2);
    }
    if (err == ESP_OK) {
        i2s_event_callbacks_t callbacks{};
        callbacks.on_recv_q_ovf = on_rx_overrun;
        err = i2s_channel_register_event_callback(rx, &callbacks, nullptr);
    }
    if (err == ESP_OK) {
        err = i2s_channel_enable(rx);
    }
    if (err != ESP_OK) {
        i2s_del_channel(rx);
        rx = nullptr;
    }
    return err;
}

const char *capture_error(esp_err_t err, size_t bytes, bool overran) {
    if (overran) return "dma_overrun";
    if (err == ESP_ERR_TIMEOUT) return "i2s_timeout";
    if (err != ESP_OK) return "i2s_read_failed";
    if (bytes != max_dma_frames * sizeof(StereoFrame)) return "partial_read";
    return nullptr;
}

struct CaptureWindow {
    int64_t started_us;
    RmsWindow rms{};
    unsigned received = 0;
    unsigned gaps = 0;
    const char *gap_reason = nullptr;
    int64_t processing_us = 0;
};

void measure_noise(const CaptureWindow &window, int64_t now, const Overflows &lost,
                   AudioReading &value, int64_t &diagnostics_at) {
    const int64_t started = esp_timer_get_time();
    const auto &rms = window.rms;
    const double rate = double(window.received) * 1'000'000 / (now - window.started_us);
    const double mean = rms.samples ? double(rms.sum) / rms.samples : NAN;
    const double power = rms.samples ? double(rms.squares) / rms.samples : NAN;
    const double ac_power = power - mean * mean;
    const char *reason = window.gap_reason;
    if (!reason) {
        if (!rms.samples) reason = "no_samples";
        else if (rms.minimum == rms.maximum) reason = rms.minimum == 0 ? "constant_zero" : "constant_pcm";
        else if (rms.clipped) reason = "clipped_pcm";
        else if (rate < sample_rate * 0.90 || rate > sample_rate * 1.10) reason = "sample_rate_mismatch";
        else if (!std::isfinite(ac_power) || ac_power <= 0) reason = "invalid_rms";
    }
    if (!reason) {
        // Retain the previous nominal offset. Remove DC before estimating acoustic level.
        value.noise_db = 120.0 + 10.0 * std::log10(ac_power / full_scale_squared);
        value.noise_at_us = now;
    }
    const bool changed = value.noise_error != reason;
    value.noise_error = reason;
    if (reason && !window.gap_reason) value.hum_error = reason;
    publish_reading(value);

    if (changed || now >= diagnostics_at) {
        diagnostics_at = now + diagnostics_period_us;
        const double raw_rms = std::sqrt(power);
        const double ac_rms = ac_power > 0 ? std::sqrt(ac_power) : rms.samples ? 0.0 : NAN;
        const long long work_us = window.processing_us + esp_timer_get_time() - started;
        std::printf("[AUDIO] | state=%s | reason=%s | pcm_min=%d | pcm_max=%d | mean=%.2f"
                    " | rms=%.2f | ac_rms=%.2f | pcm_samples=%lu | clipped=%lu | rx_hz=%.1f | frames=%u"
                    " | gaps=%u | dropped=%llu | overruns=%lu | processing_us=%lld\n",
                    reason ? "invalid" : "valid", reason ? reason : "ok",
                    rms.samples ? rms.minimum : 0, rms.samples ? rms.maximum : 0,
                    mean, raw_rms, ac_rms, static_cast<unsigned long>(rms.samples),
                    static_cast<unsigned long>(rms.clipped), rate,
                    window.received, window.gaps, static_cast<unsigned long long>(lost.dropped),
                    static_cast<unsigned long>(lost.count), work_us);
    }
}

const char *measure_hum(SpectrumAnalyzer &analyzer, const int16_t *pcm, AudioReading &value, int64_t now) {
    const auto [lo, hi] = std::minmax_element(pcm, pcm + fft_length);
    if (*lo == *hi) return "fft_constant_pcm";
    if (*lo == INT16_MIN || *hi == INT16_MAX) return "fft_clipped_pcm";

    const auto spectrum = analyzer.analyze(pcm, 0, low_hz, high_hz);
    if (!std::isfinite(spectrum.hum_fraction) || spectrum.hum_fraction < 0.0f || spectrum.hum_fraction > 1.0f) {
        return "fft_invalid";
    }
    value.hum_fraction = spectrum.hum_fraction;
    value.hum_at_us = now;
    return nullptr;
}

void audio_task(void *) {
    static StereoFrame frames[max_dma_frames];
    static int16_t pcm[fft_length];
    static SpectrumAnalyzer analyzer;

    i2s_chan_handle_t rx = nullptr;
    const esp_err_t init = start_microphone(rx);
    if (init != ESP_OK) {
        std::printf("[AUDIO] | state=init_failed | reason=%s\n", esp_err_to_name(init));
        AudioReading value;
        value.noise_error = value.hum_error = "i2s_init_failed";
        publish_reading(value);
        vTaskDelete(nullptr);
        return;
    }

    AudioReading value;
    CaptureWindow window{esp_timer_get_time()};
    int64_t fft_at = window.started_us;
    int64_t diagnostics_at = window.started_us;
    size_t fft_samples = 0;
    uint32_t last_overruns = 0;
    for (;;) {
        size_t bytes = 0;
        const esp_err_t err = i2s_channel_read(rx, frames, sizeof(frames), &bytes, 120);
        const int64_t now = esp_timer_get_time();
        const auto lost = read_overflows();
        const char *gap = capture_error(err, bytes, lost.count != last_overruns);
        last_overruns = lost.count;
        window.received += bytes / sizeof(StereoFrame);
        long long fft_us = -1;
        if (gap) {
            ++window.gaps;
            window.gap_reason = gap;
            fft_samples = 0;
            // Invalidate both readings immediately. The old timestamps still give the last valid ages.
            value.noise_error = value.hum_error = gap;
            publish_reading(value);
        } else {
            window.rms.add(frames, max_dma_frames);
            if (now >= fft_at) {
                const size_t take = std::min<size_t>(max_dma_frames, fft_length - fft_samples);
                for (size_t i = 0; i < take; ++i) pcm[fft_samples + i] = pcm16(frames[i].left);
                fft_samples += take;
                if (fft_samples == fft_length) {
                    const int64_t started = esp_timer_get_time();
                    value.hum_error = measure_hum(analyzer, pcm, value, now);
                    fft_us = esp_timer_get_time() - started;
                    publish_reading(value);
                    fft_samples = 0;
                    fft_at = now + fft_period_us;
                }
            }
        }
        window.processing_us += esp_timer_get_time() - now;
        if (now - window.started_us >= rms_period_us) {
            measure_noise(window, now, lost, value, diagnostics_at);
            window = {now};
        }
        if (fft_us >= 0) {
            const long long age_ms = value.hum_at_us < 0 ? -1 : (now - value.hum_at_us) / 1000;
            std::printf("[AUDIO_FFT] | state=%s | reason=%s | hum=%.6f | hum_age_ms=%lld | fft_us=%lld\n",
                        value.hum_error ? "invalid" : "valid", value.hum_error ? value.hum_error : "ok",
                        value.hum_error ? NAN : value.hum_fraction, age_ms, fft_us);
        }
        if (!bytes && err != ESP_ERR_TIMEOUT) vTaskDelay(1);
    }
}
}

AudioReading latest_audio_reading() {
    portENTER_CRITICAL(&reading_lock);
    const auto value = reading;
    portEXIT_CRITICAL(&reading_lock);
    return value;
}

bool start_audio_monitor() {
    if (xTaskCreatePinnedToCore(audio_task, "eye_audio", 4096, nullptr,
                                tskIDLE_PRIORITY + 1, nullptr, 1) == pdPASS) {
        return true;
    }
    AudioReading value;
    value.noise_error = value.hum_error = "audio_task_unavailable";
    publish_reading(value);
    std::printf("[AUDIO] | state=init_failed | reason=%s\n", value.noise_error);
    return false;
}

