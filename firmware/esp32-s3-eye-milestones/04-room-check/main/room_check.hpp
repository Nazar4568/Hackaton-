#pragma once

#include <cstddef>
#include <cstdint>

constexpr std::size_t room_check_id_capacity = 65;
constexpr int64_t room_check_budget_us = 29'000'000;

struct RoomCheckRequest {
    char id[room_check_id_capacity]{};
    int64_t received_us = 0;
};

void start_room_checks();
bool submit_room_check(const char *id, int64_t received_us);
bool take_room_check(RoomCheckRequest &request);
void finish_room_check(const RoomCheckRequest &request, std::size_t people, const char *error);
void disable_room_checks(const char *error);
