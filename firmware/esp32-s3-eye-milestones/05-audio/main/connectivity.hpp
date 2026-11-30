#pragma once

#include <cstddef>
#include <cstdint>
#include "esp_err.h"

esp_err_t start_connectivity();
void record_people_count(std::size_t people, int64_t captured_at_us);
const char *send_room_check_result(const char *id, std::size_t people, bool occupied);
