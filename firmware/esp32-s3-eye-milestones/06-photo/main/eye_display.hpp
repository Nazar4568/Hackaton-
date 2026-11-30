#pragma once

#include <cstdint>
#include "esp_err.h"

constexpr uint16_t eye_width = 240;
constexpr uint16_t eye_height = 240;

esp_err_t eye_display_init();
esp_err_t eye_display_draw(const uint8_t *rgb565_be, unsigned width, unsigned height);
