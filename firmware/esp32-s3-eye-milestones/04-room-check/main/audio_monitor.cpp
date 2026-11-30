#include "audio_monitor.hpp"
#include "audio_rms.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

namespace {
constexpr unsigned low_hz = CONFIG_AUDIO_TEST_HUM_LOW_HZ;
constexpr unsigned high_hz = CONFIG_AUDIO_TEST_HUM_HIGH_HZ;
constexpr unsigned max_dma_frames = audio_default_dma_frames;
constexpr int64_t rms_period_us = 1'000'000;
constexpr int64_t fft_period_us = 5'000'000;
constexpr float full_scale_squared = 32768.0f * 32768.0f;
#if defined(EYE_BENCHMARK_SYNTHETIC)
constexpr bool synthetic_input = true;
#else
constexpr bool synthetic_input = false;
#endif
static_assert(max_dma_frames * sizeof(StereoFrame) <= 4092);
static_assert(low_hz <= high_hz);
static_assert((low_hz * fft_length + sample_rate - 1) / sample_rate <= high_hz * fft_length / sample_rate);

portMUX_TYPE reading_lock = portMUX_INITIALIZER_UNLOCKED;
AudioReading reading;
int64_t last_publish_us = 0;

DRAM_ATTR portMUX_TYPE overflow_lock = portMUX_INITIALIZER_UNLOCKED;
struct Overflows {
    uint64_t dropped = 0;
    uint32_t count = 0;
};
DRAM_ATTR Overflows overflow;
TaskHandle_t task_handle = nullptr;
#if defined(EYE_BENCHMARK)
StaticSemaphore_t stopped_storage;
SemaphoreHandle_t stopped = nullptr;
#endif
struct AudioConfig {
    AudioMode mode;
    unsigned frames;
};
AudioConfig config;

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

void publish_reading(AudioReading value, int64_t now) {
    portENTER_CRITICAL(&reading_lock);
    reading = value;
    last_publish_us = now;
    portEXIT_CRITICAL(&reading_lock);
}

esp_err_t start_microphone(i2s_chan_handle_t &rx, unsigned dma_frames) {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = dma_frames;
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

void finish_audio_task(i2s_chan_handle_t rx, AudioReading totals) {
    if (rx) {
        i2s_channel_disable(rx);
        const auto lost = read_overflows();
        totals.overruns = lost.count;
        totals.dropped = lost.dropped;
        i2s_del_channel(rx);
    }
    publish_reading(totals, esp_timer_get_time());
#if defined(EYE_BENCHMARK)
    xSemaphoreGive(stopped);
#endif
    vTaskDelete(nullptr);
}

void audio_task(void *) {
    const auto current = config;
    const bool with_rms = current.mode == AudioMode::Rms || current.mode == AudioMode::Fft;
    const bool with_fft = current.mode == AudioMode::Fft;
    static StereoFrame frames[max_dma_frames];
    static int16_t pcm[fft_length];
    SpectrumAnalyzer *analyzer = nullptr;
    if (with_fft) {
        static SpectrumAnalyzer fft_analyzer;
        analyzer = &fft_analyzer;
    }

    i2s_chan_handle_t rx = nullptr;
    esp_err_t init = ESP_OK;
#if defined(EYE_BENCHMARK_SYNTHETIC)
    static StereoFrame tone[max_dma_frames];
    for (size_t i = 0; i < current.frames; ++i) {
        const int16_t sample = static_cast<int16_t>(12000.0f * std::sin(6.2831853f * i / 128.0f));
        tone[i].left = uint32_t(uint16_t(sample)) << 16;
    }
    const int64_t block_us = int64_t(current.frames) * 1'000'000 / sample_rate;
    int64_t next_block = esp_timer_get_time() + block_us;
#endif
    if constexpr (!synthetic_input) {
        init = start_microphone(rx, current.frames);
    }
    if (init != ESP_OK) {
        std::printf("[AUDIO] | status=ERROR | reason=%s\n", esp_err_to_name(init));
#if defined(EYE_BENCHMARK)
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#endif
        finish_audio_task(nullptr, {});
        return;
    }

    AudioReading value;
    RmsWindow rms;
    uint32_t window_frames = 0;
    uint32_t reported_overruns = 0;
    unsigned read_errors = 0;
    size_t fft_samples = 0;
    bool fft_pending = false;
    const char *previous_error = nullptr;
    int64_t rms_at = esp_timer_get_time() + rms_period_us;
    int64_t fft_at = rms_at - rms_period_us;
    for (;;) {
#if defined(EYE_BENCHMARK)
        if (ulTaskNotifyTake(pdTRUE, 0)) break;
#endif
        size_t bytes = 0;
        esp_err_t err = ESP_OK;
#if defined(EYE_BENCHMARK_SYNTHETIC)
        bool stop_requested = false;
        for (auto remaining = next_block - esp_timer_get_time(); remaining > 0;
             remaining = next_block - esp_timer_get_time()) {
            const TickType_t ticks = pdMS_TO_TICKS(remaining / 1000);
            if (ulTaskNotifyTake(pdTRUE, ticks ? ticks : 1)) {
                stop_requested = true;
                break;
            }
        }
        if (stop_requested) break;
        bytes = current.frames * sizeof(StereoFrame);
        std::memcpy(frames, tone, bytes);
        next_block += block_us;
#else
        err = i2s_channel_read(rx, frames, current.frames * sizeof(StereoFrame), &bytes, 120);
#endif
        const size_t count = bytes / sizeof(StereoFrame);
        const int64_t now = esp_timer_get_time();
        const auto lost = read_overflows();
        const bool overran = lost.count != value.overruns;
        value.overruns = lost.count;
        value.dropped = lost.dropped;
        value.frames += count;
        value.reads += count != 0;
        window_frames += count;
        if (err != ESP_OK || !count || bytes % sizeof(StereoFrame) != 0 || overran) {
            ++read_errors;
            fft_samples = 0;
            value.hum_valid = false;
        }
        if (with_rms) {
            rms.add(frames, count);
        }

        if (with_fft) {
            if (now >= fft_at && !fft_pending) {
                fft_pending = true;
                fft_samples = 0;
            }
            if (fft_pending && err == ESP_OK && !overran) {
                const size_t take = std::min(count, fft_length - fft_samples);
                for (size_t i = 0; i < take; ++i) {
                    pcm[fft_samples + i] = pcm16(frames[i].left);
                }
                fft_samples += take;
                if (fft_samples == fft_length) {
                    const auto spectrum = analyzer->analyze(pcm, 0, low_hz, high_hz);
                    value.hum_valid = std::isfinite(spectrum.hum_fraction);
                    value.hum_fraction = spectrum.hum_fraction;
                    ++value.fft_runs;
                    fft_pending = false;
                    fft_at = esp_timer_get_time() + fft_period_us;
                }
            }
        }

        if (now >= rms_at) {
            const char *reason = !window_frames ? "no_samples" : read_errors ? "capture_gap" : nullptr;
            if (!reason && with_rms && !rms.variation) reason = rms.first ? "constant_pcm" : "constant_zero";
            value.noise_valid = with_rms && !reason;
            if (value.noise_valid) {
                const float power = float(rms.squares) / (float(rms.samples) * full_scale_squared);
                // Nominal -26 dBFS at 94 dB SPL. No calibration is applied.
                value.noise_db = 120.0f + 10.0f * std::log10(power);
            }
            if (reason && (reason != previous_error || value.overruns != reported_overruns)) {
                std::printf("[AUDIO] | status=ERROR | reason=%s | frames=%lu | dropped=%llu | overruns=%lu\n",
                            reason, static_cast<unsigned long>(window_frames),
                            static_cast<unsigned long long>(value.dropped),
                            static_cast<unsigned long>(value.overruns));
            }
            previous_error = reason;
            reported_overruns = value.overruns;
            publish_reading(value, now);
            rms = {};
            window_frames = 0;
            read_errors = 0;
            rms_at += rms_period_us;
            if (rms_at <= now) rms_at = now + rms_period_us;
        }
        if (!count && err != ESP_ERR_TIMEOUT) vTaskDelay(1);
    }
    finish_audio_task(rx, value);
}
}

AudioReading latest_audio_reading() {
    portENTER_CRITICAL(&reading_lock);
    auto value = reading;
    const auto updated = last_publish_us;
    portEXIT_CRITICAL(&reading_lock);
    if (!updated || esp_timer_get_time() - updated > 2 * rms_period_us) {
        value.noise_valid = false;
        value.hum_valid = false;
    }
    return value;
}

bool start_audio_monitor(AudioMode mode, unsigned frames) {
    if (mode == AudioMode::Disabled) return true;
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    if (task_handle || frames == 0 || frames > max_dma_frames) return false;
#if defined(EYE_BENCHMARK)
    stopped = xSemaphoreCreateBinaryStatic(&stopped_storage);
#endif
    config = {mode, frames};
    portENTER_CRITICAL(&overflow_lock);
    overflow = {};
    portEXIT_CRITICAL(&overflow_lock);
    publish_reading({}, 0);
    if (xTaskCreatePinnedToCore(audio_task, "eye_audio", 4096, nullptr,
                                tskIDLE_PRIORITY + 1, &task_handle, 1) == pdPASS) {
        return true;
    }
#endif
    std::printf("[AUDIO] | status=ERROR | reason=task_unavailable\n");
    return false;
}

#if defined(EYE_BENCHMARK)
bool stop_audio_monitor() {
    if (!task_handle) return true;
    xTaskNotifyGive(task_handle);
    if (xSemaphoreTake(stopped, pdMS_TO_TICKS(1500)) != pdTRUE) return false;
    task_handle = nullptr;
    return true;
}
#endif
