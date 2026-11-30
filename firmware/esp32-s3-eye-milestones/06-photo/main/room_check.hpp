#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

constexpr std::size_t room_check_id_capacity = 65;
constexpr int64_t room_check_budget_us = 29'000'000;
constexpr std::size_t room_check_mqtt_buffer_bytes = 64 * 1024;

struct RoomCheckRequest {
    char id[room_check_id_capacity]{};
    int64_t received_us = 0;
};

struct FreeHeapBuffer {
    void operator()(void *buffer) const { std::free(buffer); }
};

struct RoomCheckPhoto {
    std::unique_ptr<char, FreeHeapBuffer> payload;
    std::size_t size = 0;
};

struct RoomCheckMeasurements {
    float noise = 0;
    float hum = 0;
    bool noise_valid = false;
    bool hum_valid = false;
};

struct RoomCheckResult {
    std::size_t people = 0;
    const char *error = nullptr;
    RoomCheckMeasurements audio;
    RoomCheckPhoto photo;
};

void start_room_checks();
bool submit_room_check(const char *id, int64_t received_us);
bool take_room_check(RoomCheckRequest &request);
bool room_check_waiting();
void finish_room_check(const RoomCheckRequest &request, RoomCheckResult result);
void disable_room_checks(const char *error);
