#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include "esp_camera.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "img_converters.h"
#include "pedestrian_detect.hpp"
#include "sdkconfig.h"
#include "audio_monitor.hpp"
#include "connectivity.hpp"
#include "eye_display.hpp"
#include "room_check.hpp"

namespace {
constexpr uint16_t camera_width = 640;
constexpr uint16_t camera_height = 480;
constexpr uint16_t model_size = 224;
constexpr size_t raw_bytes = size_t(camera_width) * camera_height * 2;
constexpr float detection_threshold = CONFIG_EYE_SCORE_PERCENT / 100.0f;
constexpr int64_t capture_period_us = 20'000'000;

class LocalPico final : public pedestrian_detect::Pico {
public:
    LocalPico()
        : Pico("pedestrian_detect_pico_s8_v1.espdl", detection_threshold, default_nms_thr) {
        m_image_preprocessor->enable_letterbox(std::array<uint8_t, 3>{0, 0, 0});
    }

    const char *count_people(const dl::image::img_t &image, size_t &people, bool for_room_check) {
        if (m_image_preprocessor->preprocess_checked(image) != ESP_OK) return "inference_failed";
        if (m_model->run_checked(dl::RUNTIME_MODE_SINGLE_CORE) != ESP_OK) return "inference_failed";
        m_postprocessor->clear_result();
        m_postprocessor->postprocess();
        people = 0;
        bool degenerate_box = false;
        for (const auto &result : m_postprocessor->get_result(image.width, image.height)) {
            const auto &box = result.box;
            if (box.size() != 4 || !std::isfinite(result.score)) return "privacy_uncertain";
            if (box[0] < box[2] && box[1] < box[3]) ++people;
            else degenerate_box = true;
        }
        return for_room_check && !people && degenerate_box ? "privacy_uncertain" : nullptr;
    }
};

camera_config_t eye_camera_config() {
    camera_config_t cfg{};
    cfg.pin_pwdn = -1;
    cfg.pin_reset = -1;
    cfg.pin_xclk = 15;
    cfg.pin_sccb_sda = 4;
    cfg.pin_sccb_scl = 5;
    cfg.pin_d7 = 16;
    cfg.pin_d6 = 17;
    cfg.pin_d5 = 18;
    cfg.pin_d4 = 12;
    cfg.pin_d3 = 10;
    cfg.pin_d2 = 8;
    cfg.pin_d1 = 9;
    cfg.pin_d0 = 11;
    cfg.pin_vsync = 6;
    cfg.pin_href = 7;
    cfg.pin_pclk = 13;
    cfg.xclk_freq_hz = 16000000;
    cfg.ledc_timer = LEDC_TIMER_0;
    cfg.ledc_channel = LEDC_CHANNEL_0;
    cfg.pixel_format = PIXFORMAT_RGB565;
    cfg.frame_size = FRAMESIZE_VGA;
    cfg.jpeg_quality = 12;
    cfg.fb_count = 1;
    cfg.fb_location = CAMERA_FB_IN_PSRAM;
    cfg.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    cfg.sccb_i2c_port = 0;
    return cfg;
}

int64_t frame_timestamp_us(const camera_fb_t &frame) {
    return int64_t(frame.timestamp.tv_sec) * 1'000'000 + frame.timestamp.tv_usec;
}

bool check_expired(const RoomCheckRequest *request) {
    return request && esp_timer_get_time() - request->received_us >= room_check_budget_us;
}

void release_frame(camera_fb_t *frame) {
    esp_camera_fb_return(frame);
    std::printf("[CAMERA] | state=fb_released\n");
}
using Frame = std::unique_ptr<camera_fb_t, decltype(&release_frame)>;

const char *capture_frame(Frame &frame, const RoomCheckRequest *request) {
    const int64_t minimum_timestamp = request ? request->received_us : esp_timer_get_time();
    for (;;) {
        if (check_expired(request)) return "check_timeout";
        frame.reset(esp_camera_fb_get());
        if (!frame) return "fb_timeout";
        if (!frame->buf || frame->format != PIXFORMAT_RGB565 ||
            frame->width != camera_width || frame->height != camera_height || frame->len != raw_bytes) {
            return "invalid_frame";
        }
        const int64_t acquired_us = esp_timer_get_time();
        const int64_t captured_us = frame_timestamp_us(*frame);
        if (captured_us <= 0 || captured_us > acquired_us) return "invalid_frame";
        if (captured_us > minimum_timestamp) {
            std::printf("[CAMERA] | state=fb_acquired | frame_age_ms=%lld | capture_latency_ms=%lld"
                        " | capture_start_latency_ms=%lld\n",
                        static_cast<long long>((acquired_us - captured_us) / 1000),
                        static_cast<long long>((acquired_us - minimum_timestamp) / 1000),
                        static_cast<long long>((captured_us - minimum_timestamp) / 1000));
            return nullptr;
        }
        // With fb_count=1 the driver can have one prefetched frame. Return it before waiting again.
        std::printf("[CAMERA] | state=fb_discarded | reason=stale | frame_age_ms=%lld\n",
                    static_cast<long long>((acquired_us - captured_us) / 1000));
        frame.reset();
        if (!request && room_check_waiting()) return "periodic_deferred";
    }
}

RoomCheckMeasurements check_audio_measurements() {
    const AudioReading audio = latest_audio_reading();
    const int64_t now = esp_timer_get_time();
    RoomCheckMeasurements result;
    result.noise = audio.noise_db;
    result.hum = audio.hum_fraction;
    result.noise_valid = !audio.noise_error && audio.noise_at_us >= 0 &&
                         now - audio.noise_at_us < audio_max_noise_age_us && std::isfinite(result.noise);
    result.hum_valid = !audio.hum_error && audio.hum_at_us >= 0 &&
                       now - audio.hum_at_us < audio_max_hum_age_us &&
                       std::isfinite(result.hum) && result.hum >= 0.0f && result.hum <= 1.0f;
    if (!result.noise_valid || !result.hum_valid) {
        std::printf("[CHECK] | state=audio_unavailable | noise=%s | hum=%s\n",
                    result.noise_valid ? "valid" : audio.noise_error ? audio.noise_error : "stale_or_invalid",
                    result.hum_valid ? "valid" : audio.hum_error ? audio.hum_error : "stale_or_invalid");
    }
    return result;
}

unsigned mean_brightness(const camera_fb_t &frame) {
    uint32_t luminance = 0;
    for (size_t i = 0; i < frame.len; i += 2) {
        const unsigned rgb = unsigned(frame.buf[i]) << 8 | frame.buf[i + 1];
        const unsigned r = rgb >> 11;
        const unsigned g = (rgb >> 5) & 63;
        const unsigned b = rgb & 31;
        luminance += 77 * ((r << 3) | (r >> 2)) + 150 * ((g << 2) | (g >> 4)) +
                     29 * ((b << 3) | (b >> 2));
    }
    const unsigned divisor = 256 * frame.width * frame.height;
    return (luminance + divisor / 2) / divisor;
}

// Base64 uses four bytes per three JPEG bytes. The complete MQTT packet is checked separately.
constexpr size_t max_jpeg_bytes = room_check_mqtt_buffer_bytes * 3 / 4;

struct JpegOutput {
    std::unique_ptr<uint8_t, FreeHeapBuffer> data;
    size_t size = 0;
    bool overflow = false;
};

size_t write_jpeg(void *context, size_t offset, const void *data, size_t bytes) {
    auto &out = *static_cast<JpegOutput *>(context);
    if (out.overflow || offset > max_jpeg_bytes || bytes > max_jpeg_bytes - offset) {
        out.overflow = true;
        return 0;
    }
    if (bytes) std::memcpy(out.data.get() + offset, data, bytes);
    out.size = offset + bytes;
    return bytes;
}

const char *encode_jpeg(camera_fb_t &frame, JpegOutput &out) {
    out.data.reset(static_cast<uint8_t *>(heap_caps_malloc(max_jpeg_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
    if (!out.data) return "allocation_failed";
    const int64_t started = esp_timer_get_time();
    const bool encoded = frame2jpg_cb(&frame, 85, write_jpeg, &out);
    const long long elapsed_ms = (esp_timer_get_time() - started) / 1000;
    if (out.overflow) {
        std::printf("[JPEG] | state=rejected | capacity=%zu | duration_ms=%lld\n", max_jpeg_bytes, elapsed_ms);
        return "payload_too_large";
    }
    const auto *data = out.data.get();
    if (!encoded || out.size < 4 || data[0] != 0xff || data[1] != 0xd8 ||
        data[out.size - 2] != 0xff || data[out.size - 1] != 0xd9) {
        std::printf("[JPEG] | state=error | bytes=%zu | duration_ms=%lld\n", out.size, elapsed_ms);
        return "jpeg_failed";
    }
    std::printf("[JPEG] | state=encoded | bytes=%zu | duration_ms=%lld\n", out.size, elapsed_ms);
    return nullptr;
}

void process_frame(LocalPico &detector, bool &display_ready, unsigned long frame_id,
                   const RoomCheckRequest *request) {
    Frame frame{nullptr, release_frame};
    RoomCheckResult result;
    if (request) {
        std::printf("[CAMERA] | state=wakeup | trigger=run_check | request_id=%s | wake_latency_ms=%lld\n",
                    request->id, static_cast<long long>((esp_timer_get_time() - request->received_us) / 1000));
    }
    result.error = capture_frame(frame, request);
    if (!result.error && check_expired(request)) result.error = "check_timeout";
    if (result.error) {
        frame.reset();
        if (request) finish_room_check(*request, std::move(result));
        else if (std::strcmp(result.error, "periodic_deferred") != 0) {
            std::printf("[CAMERA] | frame=%lu | status=error | reason=%s\n", frame_id, result.error);
        }
        return;
    }
    if (!request && room_check_waiting()) return;

    if (request) {
        result.audio = check_audio_measurements();
        std::printf("[CHECK] | state=inference_started | request_id=%s\n", request->id);
    }
    const int64_t inference_started_us = esp_timer_get_time();
    const dl::image::img_t image{frame->buf, camera_width, camera_height,
                                 dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
    result.error = detector.count_people(image, result.people, request != nullptr);
    const long long inference_ms = (esp_timer_get_time() - inference_started_us) / 1000;
    if (result.error) {
        frame.reset();
        if (request) {
            std::printf("[CHECK] | state=inference_failed | request_id=%s | reason=%s | inference_ms=%lld\n",
                        request->id, result.error, inference_ms);
            finish_room_check(*request, std::move(result));
        } else {
            std::printf("[INFERENCE] | frame=%lu | status=error | reason=%s | inference_ms=%lld\n",
                        frame_id, result.error, inference_ms);
        }
        return;
    }

    record_people_count(result.people, frame_timestamp_us(*frame));
    if (request) {
        std::printf("[CHECK] | state=inference_finished | request_id=%s | people=%zu | inference_ms=%lld\n",
                    request->id, result.people, inference_ms);
    }

    JpegOutput jpeg;
    unsigned brightness = 0;
    if (request && result.people == 0) {
        if (check_expired(request)) result.error = "check_timeout";
        else if (!result.audio.noise_valid || !result.audio.hum_valid) result.error = "audio_invalid";
        else {
            brightness = mean_brightness(*frame);
            result.error = encode_jpeg(*frame, jpeg);
        }
    }
    if (display_ready && !room_check_waiting() && !check_expired(request)) {
        const esp_err_t err = eye_display_draw(frame->buf, camera_width, camera_height);
        if (err != ESP_OK) {
            display_ready = false;
            std::printf("[LCD] | frame=%lu | status=error | reason=%s\n", frame_id, esp_err_to_name(err));
        }
    }

    frame.reset();
    if (request) {
        if (check_expired(request)) result.error = "check_timeout";
        if (!result.error && result.people == 0) {
            result.error = encode_room_check_photo(request->id, result.audio, brightness, camera_width,
                                                   camera_height, jpeg.data.get(), jpeg.size, result.photo);
        }
        finish_room_check(*request, std::move(result));
    } else {
        std::printf("[RESULT] | frame=%lu | resolution=640x480 | people=%zu | inference_ms=%lld\n",
                    frame_id, result.people, inference_ms);
    }
}
}

extern "C" void app_main() {
    esp_log_level_set("*", ESP_LOG_ERROR);
    start_room_checks();
    const esp_err_t network = start_connectivity();
    if (network != ESP_OK) {
        std::printf("[WIFI] | state=init_error | reason=%s\n", esp_err_to_name(network));
    }
    start_audio_monitor();

    LocalPico detector;
    auto *model = detector.get_raw_model();
    const auto *input = model ? model->get_input() : nullptr;
    if (!input || !input->data || input->dtype != dl::DATA_TYPE_INT8 ||
        input->shape != std::vector<int>{1, model_size, model_size, 3}) {
        std::printf("[SYSTEM] | status=error | reason=model_input_invalid\n");
        disable_room_checks("inference_failed");
        return;
    }
    for (const char *name : {"score0", "bbox0", "score1", "bbox1", "score2", "bbox2"}) {
        const auto *output = model->get_output(name);
        if (!output || !output->data || output->shape.size() != 4) {
            std::printf("[SYSTEM] | status=error | reason=model_output_invalid | output=%s\n", name);
            disable_room_checks("inference_failed");
            return;
        }
    }

    const esp_err_t display_init = eye_display_init();
    bool display_ready = display_init == ESP_OK;
    if (!display_ready) {
        std::printf("[LCD] | status=init_error | reason=%s\n", esp_err_to_name(display_init));
    }
    const auto config = eye_camera_config();
    const esp_err_t camera_init = esp_camera_init(&config);
    if (camera_init != ESP_OK) {
        std::printf("[CAMERA] | status=init_error | reason=%s\n", esp_err_to_name(camera_init));
        disable_room_checks("fb_timeout");
        return;
    }

    jpgSetRgb565BE(true);
    unsigned long frame_id = 0;
    int64_t next_capture = esp_timer_get_time();
    for (;;) {
        RoomCheckRequest request;
        if (take_room_check(request)) {
            process_frame(detector, display_ready, ++frame_id, &request);
            continue;
        }
        const int64_t now = esp_timer_get_time();
        if (now < next_capture) {
            const TickType_t ticks = pdMS_TO_TICKS((next_capture - now + 999) / 1000);
            ulTaskNotifyTake(pdTRUE, ticks ? ticks : 1);
            continue;
        }
        const unsigned long skipped = (now - next_capture) / capture_period_us;
        if (skipped) {
            std::printf("[CAMERA] | status=error | reason=schedule_overrun | skipped=%lu\n", skipped);
        }
        next_capture += (int64_t(skipped) + 1) * capture_period_us;
        process_frame(detector, display_ready, ++frame_id, nullptr);
    }
}
