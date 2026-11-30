#include <array>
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
#include "connectivity.hpp"
#include "eye_display.hpp"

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

    size_t count_people(const dl::image::img_t &image) {
        m_image_preprocessor->preprocess(image);
        m_model->run(dl::RUNTIME_MODE_SINGLE_CORE);
        m_postprocessor->clear_result();
        m_postprocessor->postprocess();
        size_t people = 0;
        for (const auto &result : m_postprocessor->get_result(image.width, image.height)) {
            const auto &box = result.box;
            if (box[0] < box[2] && box[1] < box[3]) ++people;
        }
        return people;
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

void wait_until_capture(int64_t deadline) {
    for (int64_t remaining = deadline - esp_timer_get_time(); remaining > 0;
         remaining = deadline - esp_timer_get_time()) {
        const TickType_t ticks = pdMS_TO_TICKS(remaining / 1000);
        vTaskDelay(ticks ? ticks : 1);
    }
}
}

extern "C" void app_main() {
    esp_log_level_set("*", ESP_LOG_ERROR);
    const esp_err_t network = start_connectivity();
    if (network != ESP_OK) {
        std::printf("[WIFI] | state=init_error | reason=%s\n", esp_err_to_name(network));
    }

    LocalPico detector;
    auto *model = detector.get_raw_model();
    const auto *input = model ? model->get_input() : nullptr;
    if (!input || !input->data || input->dtype != dl::DATA_TYPE_INT8 ||
        input->shape != std::vector<int>{1, model_size, model_size, 3}) {
        std::printf("[SYSTEM] | status=error | reason=model_input_invalid\n");
        return;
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
        return;
    }

    camera_fb_t *frame = nullptr;
    unsigned long frame_id = 0;
    int64_t next_capture = esp_timer_get_time();
    for (;;) {
        const int64_t now = esp_timer_get_time();
        if (frame_id && now > next_capture) {
            const unsigned long skipped = (now - next_capture + capture_period_us - 1) / capture_period_us;
            next_capture += int64_t(skipped) * capture_period_us;
            std::printf("[CAMERA] | status=error | reason=schedule_overrun | skipped=%lu\n", skipped);
        }
        wait_until_capture(next_capture);
        next_capture += capture_period_us;
        const unsigned long id = ++frame_id;

        // Returning the only buffer arms one capture. Hold it through the next slot.
        if (frame) esp_camera_fb_return(frame);
        frame = esp_camera_fb_get();
        if (!frame) {
            std::printf("[CAMERA] | frame=%lu | status=error | reason=capture_timeout\n", id);
            continue;
        }
        if (!frame->buf || frame->format != PIXFORMAT_RGB565 ||
            frame->width != camera_width || frame->height != camera_height || frame->len != raw_bytes) {
            std::printf("[CAMERA] | frame=%lu | status=error | reason=invalid_frame\n", id);
            continue;
        }

        const dl::image::img_t image{frame->buf, camera_width, camera_height,
                                     dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
        const int64_t captured_at_us = int64_t(frame->timestamp.tv_sec) * 1'000'000 + frame->timestamp.tv_usec;
        const size_t people = detector.count_people(image);
        record_people_count(people, captured_at_us);
        if (display_ready) {
            const esp_err_t err = eye_display_draw(frame->buf, camera_width, camera_height);
            if (err != ESP_OK) {
                display_ready = false;
                std::printf("[LCD] | frame=%lu | status=error | reason=%s\n", id, esp_err_to_name(err));
            }
        }
        std::printf("[RESULT] | frame=%lu | resolution=640x480 | people=%zu\n", id, people);
    }
}
