#include "room_check.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include "connectivity.hpp"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
enum class State { Empty, Queued, Running, Finished };

struct Entry {
    RoomCheckRequest request;
    State state = State::Empty;
    std::size_t people = 0;
    const char *error = nullptr;
    int64_t finished_us = 0;
    bool reply_pending = false;
    bool reply_attempted = false;
};

constexpr int64_t remember_us = 5 * 60'000'000LL;
constexpr size_t max_active_checks = 2;
constexpr int64_t no_deadline = std::numeric_limits<int64_t>::max();
Entry checks[24];
portMUX_TYPE checks_lock = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t camera_task = nullptr;
TaskHandle_t reply_task = nullptr;
const char *camera_error = nullptr;

bool active(const Entry &entry) {
    return entry.state == State::Queued || entry.state == State::Running;
}

bool deadline_passed(const RoomCheckRequest &request, int64_t now) {
    return now - request.received_us >= room_check_budget_us;
}

void set_result(Entry &entry, std::size_t people, const char *error, int64_t now) {
    entry.people = people;
    entry.error = error;
    entry.finished_us = now;
    entry.state = State::Finished;
    entry.reply_pending = true;
}

void publish_result(const Entry &entry) {
    const bool occupied = entry.error == nullptr;
    const char *send_error = send_room_check_result(entry.request.id, entry.people, occupied);
    const long long elapsed_ms = (esp_timer_get_time() - entry.request.received_us) / 1000;
    std::printf("[CHECK] | state=%s | request_id=%s | status=%s | total_ms=%lld | result=%s"
                " | transport=%s | delivery=%s | replay=%s | sram_free_bytes=%zu | psram_free_bytes=%zu\n",
                send_error ? "publish_failed" : "published", entry.request.id, occupied ? "occupied" : "error",
                elapsed_ms, occupied ? "people_detected" : entry.error,
                send_error ? send_error : "accepted", send_error ? "failed" : "unconfirmed",
                entry.reply_attempted ? "yes" : "no",
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

void reply_worker(void *) {
    for (;;) {
        const int64_t now = esp_timer_get_time();
        int64_t next_deadline = no_deadline;
        Entry reply;
        portENTER_CRITICAL(&checks_lock);
        for (auto &entry : checks) {
            if (active(entry)) {
                if (deadline_passed(entry.request, now)) {
                    set_result(entry, 0, "timeout", now);
                } else {
                    next_deadline = std::min(next_deadline, entry.request.received_us + room_check_budget_us);
                }
            }
            if (entry.reply_pending && reply.state == State::Empty) {
                if (entry.error == nullptr && !entry.reply_attempted && deadline_passed(entry.request, now)) {
                    set_result(entry, 0, "timeout", now);
                }
                reply = entry;
                entry.reply_pending = false;
                entry.reply_attempted = true;
            }
        }
        portEXIT_CRITICAL(&checks_lock);
        if (reply.state == State::Finished) {
            publish_result(reply);
        } else {
            const TickType_t wait = next_deadline == no_deadline ? portMAX_DELAY :
                std::max<TickType_t>(1, pdMS_TO_TICKS((next_deadline - now + 999) / 1000));
            ulTaskNotifyTake(pdTRUE, wait);
        }
    }
}
}

void start_room_checks() {
    camera_task = xTaskGetCurrentTaskHandle();
    if (xTaskCreatePinnedToCore(reply_worker, "check_mqtt", 4096, nullptr, 4, &reply_task, 1) != pdPASS) {
        std::printf("[CHECK] | state=unavailable | reason=worker_init_failed\n");
    }
}

bool submit_room_check(const char *id, int64_t received_us) {
    if (!reply_task) return false;
    bool accepted = false;
    bool replay = false;
    const char *state = "request_table_full";
    portENTER_CRITICAL(&checks_lock);
    Entry *available = nullptr;
    Entry *duplicate = nullptr;
    size_t active_count = 0;
    for (auto &entry : checks) {
        if (entry.state == State::Finished && !entry.reply_pending && received_us - entry.finished_us >= remember_us) {
            entry.state = State::Empty;
        }
        if (entry.state == State::Empty) {
            if (!available) available = &entry;
        } else if (std::strcmp(entry.request.id, id) == 0) {
            duplicate = &entry;
        }
        if (active(entry)) ++active_count;
    }
    if (duplicate) {
        replay = duplicate->state == State::Finished;
        if (replay) duplicate->reply_pending = true;
        state = "duplicate";
    } else if (available) {
        *available = Entry{};
        std::strcpy(available->request.id, id); // Validated and bounded by the command parser.
        available->request.received_us = received_us;
        available->state = State::Queued;
        if (camera_error || active_count >= max_active_checks) {
            set_result(*available, 0, camera_error ? camera_error : "queue_full", received_us);
        }
        accepted = true;
        state = "received";
    }
    portEXIT_CRITICAL(&checks_lock);
    std::printf("[CHECK] | state=%s | request_id=%s | replay=%s\n", state, id, replay ? "yes" : "no");
    if (accepted || replay) xTaskNotifyGive(reply_task);
    if (accepted) xTaskNotifyGive(camera_task);
    return true;
}

bool take_room_check(RoomCheckRequest &request) {
    const int64_t now = esp_timer_get_time();
    bool expired = false;
    portENTER_CRITICAL(&checks_lock);
    Entry *next = nullptr;
    for (auto &entry : checks) {
        if (entry.state != State::Queued) continue;
        if (deadline_passed(entry.request, now)) {
            set_result(entry, 0, "timeout", now);
            expired = true;
        } else if (!next || entry.request.received_us < next->request.received_us) {
            next = &entry;
        }
    }
    if (next) {
        next->state = State::Running;
        request = next->request;
    }
    portEXIT_CRITICAL(&checks_lock);
    if (expired) xTaskNotifyGive(reply_task);
    return next != nullptr;
}

void finish_room_check(const RoomCheckRequest &request, std::size_t people, const char *error) {
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&checks_lock);
    for (auto &entry : checks) {
        if (entry.state == State::Running && entry.request.received_us == request.received_us &&
            std::strcmp(entry.request.id, request.id) == 0) {
            const char *result = deadline_passed(request, now) ? "timeout" :
                                 error ? error : people == 0 ? "photo_unavailable" : nullptr;
            set_result(entry, people, result, now);
            break;
        }
    }
    portEXIT_CRITICAL(&checks_lock);
    xTaskNotifyGive(reply_task);
}

void disable_room_checks(const char *error) {
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&checks_lock);
    camera_error = error;
    for (auto &entry : checks) {
        if (active(entry)) set_result(entry, 0, error, now);
    }
    portEXIT_CRITICAL(&checks_lock);
    if (reply_task) xTaskNotifyGive(reply_task);
}
