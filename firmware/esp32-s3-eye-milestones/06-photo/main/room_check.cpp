#include "room_check.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>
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
    RoomCheckResult result;
    int64_t finished_us = 0;
    bool reply_pending = false;
    bool reply_attempted = false;
    bool publishing = false;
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

RoomCheckResult error_result(const char *reason) {
    RoomCheckResult result;
    result.error = reason;
    return result;
}

void set_result(Entry &entry, RoomCheckResult result, int64_t now) {
    entry.result = std::move(result);
    entry.finished_us = now;
    entry.state = State::Finished;
    entry.reply_pending = true;
}

void publish_result(const Entry &entry, bool replay) {
    const auto &result = entry.result;
    const char *status = result.error ? "error" : result.people ? "occupied" : "ok";
    if (result.error) {
        std::printf("[CHECK] | state=error | request_id=%s | reason=%s\n", entry.request.id, result.error);
    }
    const bool sent = send_room_check_result(entry.request.id, result);
    const long long elapsed_ms = (esp_timer_get_time() - entry.request.received_us) / 1000;
    if (!sent) {
        std::printf("[CHECK] | state=error | request_id=%s | reason=publish_failed | status=%s | total_ms=%lld"
                    " | sram_free_bytes=%zu | psram_free_bytes=%zu\n", entry.request.id, status, elapsed_ms,
                    heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                    heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        return;
    }
    std::printf("[CHECK] | state=published | request_id=%s | status=%s | total_ms=%lld"
                " | delivery=unconfirmed | replay=%s | sram_free_bytes=%zu | psram_free_bytes=%zu\n",
                entry.request.id, status, elapsed_ms, replay ? "yes" : "no",
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

void reply_worker(void *) {
    for (;;) {
        const int64_t now = esp_timer_get_time();
        int64_t next_deadline = no_deadline;
        Entry *reply = nullptr;
        RoomCheckPhoto discarded;
        bool replay = false;
        bool expired_record = false;
        portENTER_CRITICAL(&checks_lock);
        for (auto &entry : checks) {
            if (active(entry)) {
                if (deadline_passed(entry.request, now)) {
                    set_result(entry, error_result("check_timeout"), now);
                } else {
                    next_deadline = std::min(next_deadline, entry.request.received_us + room_check_budget_us);
                }
            }
            if (entry.reply_pending && !reply) reply = &entry;
        }
        if (reply) {
            if (!reply->result.error && !reply->reply_attempted && deadline_passed(reply->request, now)) {
                discarded = std::move(reply->result.photo);
                set_result(*reply, error_result("check_timeout"), now);
            }
            replay = reply->reply_attempted;
            reply->reply_pending = false;
            reply->reply_attempted = true;
            reply->publishing = true;
        } else {
            for (auto &entry : checks) {
                if (entry.state != State::Finished) continue;
                const int64_t expires = entry.finished_us + remember_us;
                if (now >= expires) {
                    // Free large PSRAM buffers outside the critical section.
                    discarded = std::move(entry.result.photo);
                    entry.state = State::Empty;
                    expired_record = true;
                    break;
                }
                next_deadline = std::min(next_deadline, expires);
            }
        }
        portEXIT_CRITICAL(&checks_lock);
        discarded.payload.reset();
        if (reply) {
            // Only this worker retires finished results. A duplicate can only schedule a replay.
            publish_result(*reply, replay);
            portENTER_CRITICAL(&checks_lock);
            reply->publishing = false;
            portEXIT_CRITICAL(&checks_lock);
        } else if (!expired_record) {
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
    bool wake_camera = false;
    bool replay = false;
    const char *state = "request_table_full";
    portENTER_CRITICAL(&checks_lock);
    Entry *available = nullptr;
    Entry *duplicate = nullptr;
    size_t active_count = 0;
    for (auto &entry : checks) {
        if (entry.state == State::Empty) {
            if (!available) available = &entry;
        } else if (std::strcmp(entry.request.id, id) == 0) {
            duplicate = &entry;
        }
        if (active(entry)) ++active_count;
    }
    if (duplicate) {
        replay = duplicate->state == State::Finished && !duplicate->publishing;
        if (replay) duplicate->reply_pending = true;
        state = "duplicate";
    } else if (available) {
        *available = Entry{};
        std::strcpy(available->request.id, id); // Validated and bounded by the command parser.
        available->request.received_us = received_us;
        available->state = State::Queued;
        if (camera_error || active_count >= max_active_checks) {
            set_result(*available, error_result(camera_error ? camera_error : "queue_full"), received_us);
        } else {
            wake_camera = true;
        }
        accepted = true;
        state = "received";
    }
    portEXIT_CRITICAL(&checks_lock);
    if (wake_camera) xTaskNotifyGive(camera_task);
    if (accepted || replay) xTaskNotifyGive(reply_task);
    std::printf("[CHECK] | state=%s | request_id=%s | replay=%s\n", state, id, replay ? "yes" : "no");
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
            set_result(entry, error_result("check_timeout"), now);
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

bool room_check_waiting() {
    portENTER_CRITICAL(&checks_lock);
    const bool pending = std::any_of(std::begin(checks), std::end(checks),
                                     [](const Entry &entry) { return entry.state == State::Queued; });
    portEXIT_CRITICAL(&checks_lock);
    return pending;
}

void finish_room_check(const RoomCheckRequest &request, RoomCheckResult result) {
    const int64_t now = esp_timer_get_time();
    if (deadline_passed(request, now)) result = error_result("check_timeout");
    portENTER_CRITICAL(&checks_lock);
    for (auto &entry : checks) {
        if (entry.state == State::Running && entry.request.received_us == request.received_us &&
            std::strcmp(entry.request.id, request.id) == 0) {
            set_result(entry, std::move(result), now);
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
        if (active(entry)) set_result(entry, error_result(error), now);
    }
    portEXIT_CRITICAL(&checks_lock);
    if (reply_task) xTaskNotifyGive(reply_task);
}
