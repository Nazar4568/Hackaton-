#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "esp_camera.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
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

    const char *count_people(const dl::image::img_t &image, size_t &people) {
        if (m_image_preprocessor->preprocess_checked(image) != ESP_OK) return "preprocess_failed";
        if (m_model->run_checked(dl::RUNTIME_MODE_SINGLE_CORE) != ESP_OK) return "inference_failed";
        m_postprocessor->clear_result();
        m_postprocessor->postprocess();
        people = 0;
        for (const auto &result : m_postprocessor->get_result(image.width, image.height)) {
            const auto &box = result.box;
            if (box.size() != 4 || !std::isfinite(result.score)) return "invalid_result";
            if (box[0] < box[2] && box[1] < box[3]) ++people;
        }
        return nullptr;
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

const char *capture_frame(camera_fb_t *&frame, const RoomCheckRequest *request) {
    do {
        if (check_expired(request)) return "timeout";
        // Return the only buffer to arm capture. The camera task holds it until its next capture.
        if (frame) esp_camera_fb_return(frame);
        frame = esp_camera_fb_get();
        if (!frame) return "capture_timeout";
        if (!frame->buf || frame->format != PIXFORMAT_RGB565 ||
            frame->width != camera_width || frame->height != camera_height || frame->len != raw_bytes) {
            return "invalid_frame";
        }
    } while (request && frame_timestamp_us(*frame) < request->received_us);
    return nullptr;
}

void process_frame(LocalPico &detector, camera_fb_t *&frame, bool &display_ready,
                   unsigned long frame_id, const RoomCheckRequest *request) {
    if (request) std::printf("[CHECK] | state=capturing | request_id=%s\n", request->id);
    const char *error = capture_frame(frame, request);
    if (!error && check_expired(request)) error = "timeout";
    if (error) {
        if (request) finish_room_check(*request, 0, error);
        else std::printf("[CAMERA] | frame=%lu | status=error | reason=%s\n", frame_id, error);
        return;
    }

    if (request) std::printf("[CHECK] | state=inference_started | request_id=%s\n", request->id);
    const int64_t inference_started_us = esp_timer_get_time();
    const dl::image::img_t image{frame->buf, camera_width, camera_height,
                                 dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
    size_t people = 0;
    error = detector.count_people(image, people);
    const long long inference_ms = (esp_timer_get_time() - inference_started_us) / 1000;
    if (error) {
        if (request) {
            finish_room_check(*request, 0, error);
            std::printf("[CHECK] | state=inference_failed | request_id=%s | reason=%s | inference_ms=%lld\n",
                        request->id, error, inference_ms);
        } else {
            std::printf("[INFERENCE] | frame=%lu | status=error | reason=%s | inference_ms=%lld\n",
                        frame_id, error, inference_ms);
        }
        return;
    }

    record_people_count(people, frame_timestamp_us(*frame));
    if (request) {
        std::printf("[CHECK] | state=inference_finished | request_id=%s | people=%zu | inference_ms=%lld\n",
                    request->id, people, inference_ms);
        finish_room_check(*request, people, nullptr);
    }
    if (display_ready) {
        const esp_err_t err = eye_display_draw(frame->buf, camera_width, camera_height);
        if (err != ESP_OK) {
            display_ready = false;
            std::printf("[LCD] | frame=%lu | status=error | reason=%s\n", frame_id, esp_err_to_name(err));
        }
    }
    if (!request) {
        std::printf("[RESULT] | frame=%lu | resolution=640x480 | people=%zu | inference_ms=%lld\n",
                    frame_id, people, inference_ms);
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
        disable_room_checks("model_input_invalid");
        return;
    }
    for (const char *name : {"score0", "bbox0", "score1", "bbox1", "score2", "bbox2"}) {
        const auto *output = model->get_output(name);
        if (!output || !output->data || output->shape.size() != 4) {
            std::printf("[SYSTEM] | status=error | reason=model_output_invalid | output=%s\n", name);
            disable_room_checks("model_output_invalid");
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
        disable_room_checks("camera_init_failed");
        return;
    }

    camera_fb_t *frame = nullptr;
    unsigned long frame_id = 0;
    int64_t next_capture = esp_timer_get_time();
    for (;;) {
        RoomCheckRequest request;
        if (take_room_check(request)) {
            process_frame(detector, frame, display_ready, ++frame_id, &request);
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
        process_frame(detector, frame, display_ready, ++frame_id, nullptr);
    }
}
