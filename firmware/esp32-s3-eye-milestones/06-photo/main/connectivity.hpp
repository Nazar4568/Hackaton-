#pragma once

#include <cstddef>
#include <cstdint>
#include "esp_err.h"
#include "room_check.hpp"

esp_err_t start_connectivity();
void record_people_count(std::size_t people, int64_t captured_at_us);
const char *encode_room_check_photo(const char *id, const RoomCheckMeasurements &audio,
                                    unsigned brightness, unsigned width, unsigned height,
                                    const uint8_t *jpeg, std::size_t jpeg_size, RoomCheckPhoto &photo);
bool send_room_check_result(const char *id, const RoomCheckResult &result);
