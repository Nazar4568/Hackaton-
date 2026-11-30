#include "connectivity.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <utility>
#include "audio_monitor.hpp"
#include "cJSON.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "mbedtls/base64.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "room_check.hpp"

#include "eye_secrets.h"

namespace {
constexpr char tag[] = "connectivity";
constexpr char status_topic[] = "aau-hack-ping_india/rooms/" ROOM_ID "/status";
constexpr char command_topic[] = "aau-hack-ping_india/rooms/" ROOM_ID "/cmd";
constexpr char telemetry_topic[] = "aau-hack-ping_india/rooms/" ROOM_ID "/telemetry";
constexpr char event_topic[] = "aau-hack-ping_india/rooms/" ROOM_ID "/event";
constexpr char online_status[] = "{\"v\":1,\"deviceId\":\"" DEVICE_ID "\",\"state\":\"online\",\"fw\":\"" EYE_FW_VERSION "\"}";
constexpr char offline_status[] = "{\"v\":1,\"deviceId\":\"" DEVICE_ID "\",\"state\":\"offline\",\"fw\":\"" EYE_FW_VERSION "\"}";
constexpr size_t max_command_bytes = 2048;
constexpr uint64_t wifi_retry_us = 2'000'000;
constexpr TickType_t telemetry_period = pdMS_TO_TICKS(10'000);
constexpr int64_t max_detection_age_us = 30'000'000;
constexpr uint32_t sram_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr uint32_t psram_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr char broker_dns_name[] = MQTT_HOST;
#ifdef EYE_MQTT_IPV4_OVERRIDE
constexpr char broker_host[] = EYE_MQTT_IPV4_OVERRIDE;
constexpr bool direct_ip = true;
#else
constexpr char broker_host[] = MQTT_HOST;
constexpr bool direct_ip = false;
#endif

constexpr bool valid_id(const char *id) {
    if (!*id) return false;
    for (; *id; ++id) {
        if (!(*id >= 'a' && *id <= 'z') && !(*id >= '0' && *id <= '9') && *id != '-') return false;
    }
    return true;
}

static_assert(valid_id(DEVICE_ID) && valid_id(ROOM_ID), "IDs may contain lowercase letters, digits and hyphens");
static_assert(MQTT_PORT >= 1 && MQTT_PORT <= 65535, "Invalid MQTT port");
static_assert(sizeof(MQTT_HOST) > 1, "MQTT_HOST must contain a hostname");

esp_mqtt_client_handle_t mqtt_client = nullptr;
esp_timer_handle_t wifi_retry = nullptr;
TaskHandle_t dns_task = nullptr;
std::atomic<bool> dhcp_ready{false};
std::atomic<bool> mqtt_connected{false};
bool mqtt_started = false;

struct Detection {
    std::size_t people = 0;
    int64_t captured_at_us = -1;
};

// Core 0 writes the latest completed count. The publisher only copies this snapshot under the lock.
portMUX_TYPE detection_lock = portMUX_INITIALIZER_UNLOCKED;
Detection latest_detection;

void log_telemetry_skip(const char *reason, long long interval_ms = -1, long long noise_age_ms = -1,
                        long long hum_age_ms = -1, const char *noise_reason = "unavailable",
                        const char *hum_reason = "unavailable") {
    std::printf("[TELEMETRY] | state=skipped | reason=%s | tick_interval_ms=%lld"
                " | noise_age_ms=%lld | hum_age_ms=%lld | noise_state=%s | hum_state=%s"
                " | sram_free_bytes=%zu | psram_free_bytes=%zu | sram_min_bytes=%zu | psram_min_bytes=%zu\n",
                reason, interval_ms, noise_age_ms, hum_age_ms, noise_reason, hum_reason,
                heap_caps_get_free_size(sram_caps), heap_caps_get_free_size(psram_caps),
                heap_caps_get_minimum_free_size(sram_caps), heap_caps_get_minimum_free_size(psram_caps));
}

void publish_telemetry(long long interval_ms, int64_t &last_sent_us) {
    portENTER_CRITICAL(&detection_lock);
    const Detection detection = latest_detection;
    portEXIT_CRITICAL(&detection_lock);
    const AudioReading audio = latest_audio_reading();
    const int64_t now = esp_timer_get_time();
    const long long noise_age_ms = audio.noise_at_us < 0 ? -1 : (now - audio.noise_at_us) / 1000;
    const long long hum_age_ms = audio.hum_at_us < 0 ? -1 : (now - audio.hum_at_us) / 1000;
    const char *noise_reason = audio.noise_error;
    const char *hum_reason = audio.hum_error;
    if (!noise_reason && now - audio.noise_at_us >= audio_max_noise_age_us) noise_reason = "stale_noise";
    if (!hum_reason && now - audio.hum_at_us >= audio_max_hum_age_us) hum_reason = "stale_hum";
    const auto skip = [&](const char *reason) {
        log_telemetry_skip(reason, interval_ms, noise_age_ms, hum_age_ms,
                           noise_reason ? noise_reason : "valid", hum_reason ? hum_reason : "valid");
    };

    if (detection.captured_at_us < 0) {
        skip("no_detection");
        return;
    }
    const int64_t age = now - detection.captured_at_us;
    if (age >= max_detection_age_us) {
        skip("stale_detection");
        return;
    }
    if (noise_reason || hum_reason) {
        skip("audio_invalid");
        return;
    }
    if (!dhcp_ready.load() || !mqtt_connected.load()) {
        skip("mqtt_disconnected");
        return;
    }

    char payload[sizeof(DEVICE_ID) + 112];
    const int len = std::snprintf(payload, sizeof(payload),
                                  "{\"v\":1,\"deviceId\":\"" DEVICE_ID "\",\"people\":%zu,\"noise\":%.2f,\"hum\":%.6f}",
                                  detection.people, audio.noise_db, audio.hum_fraction);
    if (len < 0 || std::size_t(len) >= sizeof(payload)) {
        skip("payload_error");
        return;
    }
    // A direct QoS 0 publish has no offline backlog. This task owns the transport wait.
    if (esp_mqtt_client_publish(mqtt_client, telemetry_topic, payload, len, 0, 0) < 0) {
        skip("publish_failed");
        return;
    }
    const int64_t sent_us = esp_timer_get_time();
    const long long sent_interval_ms = last_sent_us < 0 ? -1 : (sent_us - last_sent_us) / 1000;
    last_sent_us = sent_us;
    std::printf("[TELEMETRY] | state=sent | people=%zu | age_ms=%lld | noise=%.2f | hum=%.6f"
                " | noise_age_ms=%lld | hum_age_ms=%lld | tick_interval_ms=%lld | sent_interval_ms=%lld"
                " | delivery=unconfirmed | sram_free_bytes=%zu | psram_free_bytes=%zu"
                " | sram_min_bytes=%zu | psram_min_bytes=%zu\n",
                detection.people, static_cast<long long>(age / 1000),
                audio.noise_db, audio.hum_fraction, noise_age_ms, hum_age_ms, interval_ms, sent_interval_ms,
                heap_caps_get_free_size(sram_caps), heap_caps_get_free_size(psram_caps),
                heap_caps_get_minimum_free_size(sram_caps), heap_caps_get_minimum_free_size(psram_caps));
}

void telemetry_worker(void *) {
    TickType_t last_tick = xTaskGetTickCount();
    int64_t last_tick_us = esp_timer_get_time();
    int64_t last_sent_us = -1;
    for (;;) {
        if (xTaskDelayUntil(&last_tick, telemetry_period) == pdFALSE) {
            last_tick = xTaskGetTickCount();
            continue; // Skip missed slots instead of replaying them in a burst.
        }
        const int64_t now = esp_timer_get_time();
        publish_telemetry((now - last_tick_us) / 1000, last_sent_us);
        last_tick_us = now;
    }
}

// Only the MQTT task reads or writes the command assembly buffer.
char command[max_command_bytes + 1];
size_t expected_bytes = 0;
size_t received_bytes = 0;

bool valid_request_id(const cJSON *field) {
    if (!cJSON_IsString(field) || !field->valuestring || !field->valuestring[0]) return false;
    const auto *value = reinterpret_cast<const unsigned char *>(field->valuestring);
    size_t length = 0;
    for (; *value; ++value) {
        if (++length >= room_check_id_capacity || *value < 0x20 || *value == 0x7f) return false;
    }
    return true;
}

void log_command(size_t length, int64_t received_us) {
    auto *json = cJSON_ParseWithLengthOpts(command, length + 1, nullptr, true);
    const auto *version = cJSON_GetObjectItemCaseSensitive(json, "v");
    const auto *kind = cJSON_GetObjectItemCaseSensitive(json, "cmd");
    if (cJSON_IsObject(json) && cJSON_IsNumber(version) && version->valuedouble == 1.0 &&
        cJSON_IsString(kind) && kind->valuestring[0] != '\0') {
        if (std::strcmp(kind->valuestring, "run_check") == 0) {
            const auto *id = cJSON_GetObjectItemCaseSensitive(json, "requestId");
            if (!valid_request_id(id) || std::strstr(command, "\\u0000")) {
                std::printf("[CHECK] | state=rejected | reason=invalid_request_id\n");
            } else if (!submit_room_check(id->valuestring, received_us)) {
                std::printf("[CHECK] | state=rejected | request_id=%s | reason=worker_unavailable\n", id->valuestring);
            }
            cJSON_Delete(json);
            return;
        }
        char *compact = cJSON_PrintUnformatted(json);
        if (compact) {
            std::printf("[CMD] | payload=%s\n", compact);
            cJSON_free(compact);
        } else {
            std::printf("[CMD] | status=error | reason=json_print\n");
        }
    } else {
        std::printf("[CMD] | status=ignored | reason=invalid_v1_command\n");
    }
    cJSON_Delete(json);
}

void on_command_data(const esp_mqtt_event_t &event) {
    if (event.current_data_offset == 0 && event.topic_len > 0) {
        expected_bytes = received_bytes = 0;
        if (event.topic_len != sizeof(command_topic) - 1 ||
            std::memcmp(event.topic, command_topic, sizeof(command_topic) - 1) != 0) return;
        if (event.total_data_len <= 0 || event.total_data_len > max_command_bytes) {
            std::printf("[CMD] | status=ignored | reason=payload_size\n");
            return;
        }
        expected_bytes = event.total_data_len;
    }
    if (!expected_bytes) return;
    if (event.current_data_offset != received_bytes || event.total_data_len != expected_bytes ||
        event.data_len < 0 || size_t(event.data_len) > expected_bytes - received_bytes) {
        expected_bytes = 0;
        std::printf("[CMD] | status=ignored | reason=incomplete_payload\n");
        return;
    }
    if (event.data_len > 0) {
        std::memcpy(command + received_bytes, event.data, event.data_len);
        received_bytes += event.data_len;
    }
    if (received_bytes == expected_bytes) {
        command[received_bytes] = '\0';
        if (std::memchr(command, '\0', received_bytes)) {
            std::printf("[CMD] | status=ignored | reason=embedded_nul\n");
        } else {
            log_command(received_bytes, esp_timer_get_time());
        }
        expected_bytes = 0;
    }
}

void on_mqtt_event(void *, esp_event_base_t, int32_t id, void *data) {
    const auto &event = *static_cast<esp_mqtt_event_t *>(data);
    switch (id) {
        case MQTT_EVENT_CONNECTED:
            std::printf("[MQTT] | state=connected\n");
            if (esp_mqtt_client_subscribe(event.client, command_topic, 0) < 0) {
                std::printf("[MQTT] | state=subscribe_failed\n");
            }
            if (esp_mqtt_client_publish(event.client, status_topic, online_status, 0, 0, 1) >= 0) {
                std::printf("[MQTT] | state=online_sent | topic=%s\n", status_topic);
            } else {
                std::printf("[MQTT] | state=publish_failed\n");
            }
            mqtt_connected.store(true);
            break;
        case MQTT_EVENT_SUBSCRIBED:
            if (event.error_handle && event.error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED) {
                std::printf("[MQTT] | state=subscribe_refused\n");
            } else {
                std::printf("[MQTT] | state=suback | topic=%s\n", command_topic);
            }
            break;
        case MQTT_EVENT_DATA:
            on_command_data(event);
            break;
        case MQTT_EVENT_DISCONNECTED:
            mqtt_connected.store(false);
            expected_bytes = received_bytes = 0;
            std::printf("[MQTT] | state=disconnected | retry=automatic\n");
            break;
        case MQTT_EVENT_ERROR:
            if (event.error_handle && event.error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
                std::printf("[MQTT] | state=refused | code=%d\n", int(event.error_handle->connect_return_code));
            } else {
                std::printf("[MQTT] | state=error\n");
            }
            break;
        default:
            break;
    }
}

void schedule_wifi_retry() {
    const esp_err_t err = esp_timer_start_once(wifi_retry, wifi_retry_us);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::printf("[WIFI] | state=retry_error | reason=%s\n", esp_err_to_name(err));
    }
}

void connect_wifi(void *) {
    std::printf("[WIFI] | state=connecting\n");
    const esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        std::printf("[WIFI] | state=connect_error | reason=%s\n", esp_err_to_name(err));
        schedule_wifi_retry();
    }
}

struct DnsSlot {
    esp_netif_dns_type_t type;
    const char *name;
};

constexpr DnsSlot primary_dns{ESP_NETIF_DNS_MAIN, "primary"};
constexpr DnsSlot backup_dns{ESP_NETIF_DNS_BACKUP, "backup"};
constexpr DnsSlot fallback_dns{ESP_NETIF_DNS_FALLBACK, "fallback"};

esp_err_t read_dns(esp_netif_t *netif, DnsSlot slot, const char *phase, esp_netif_dns_info_t &dns) {
    const esp_err_t err = esp_netif_get_dns_info(netif, slot.type, &dns);
    char addr[INET6_ADDRSTRLEN];
    const char *display = "unavailable";
    if (err == ESP_OK) {
        if (dns.ip.type == ESP_IPADDR_TYPE_V4) {
            display = inet_ntop(AF_INET, &dns.ip.u_addr.ip4.addr, addr, sizeof(addr));
        } else if (dns.ip.type == ESP_IPADDR_TYPE_V6) {
            display = inet_ntop(AF_INET6, dns.ip.u_addr.ip6.addr, addr, sizeof(addr));
        }
    }
    std::printf("[DNS] | phase=%s | get=%s | rc=%s(%d) | addr=%s\n",
                phase, slot.name, esp_err_to_name(err), int(err), display ? display : "unavailable");
    return err;
}

void configure_dns(esp_netif_t *netif) {
    esp_netif_dns_info_t primary{};
    esp_netif_dns_info_t other{};
    const esp_err_t primary_err = read_dns(netif, primary_dns, "lease", primary);
    read_dns(netif, backup_dns, "lease", other);
    read_dns(netif, fallback_dns, "lease", other);
    if (primary_err != ESP_OK) return;

    const bool primary_missing = primary.ip.type == ESP_IPADDR_TYPE_V4 && primary.ip.u_addr.ip4.addr == 0;
    const auto &slot = primary_missing ? primary_dns : backup_dns;
    esp_netif_dns_info_t google{};
    google.ip.type = ESP_IPADDR_TYPE_V4;
    google.ip.u_addr.ip4.addr = ESP_IP4TOADDR(8, 8, 8, 8);
    const esp_err_t err = esp_netif_set_dns_info(netif, slot.type, &google);
    std::printf("[DNS] | set=%s | addr=8.8.8.8 | rc=%s(%d)\n", slot.name, esp_err_to_name(err), int(err));
    read_dns(netif, slot, "effective", other);
}

void probe_broker_dns() {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *result = nullptr;
    const int rc = getaddrinfo(broker_dns_name, nullptr, &hints, &result);
    char addr[INET_ADDRSTRLEN];
    const char *display = nullptr;
    if (rc == 0 && result && result->ai_addr && result->ai_addrlen >= sizeof(sockaddr_in)) {
        const auto *ipv4 = reinterpret_cast<const sockaddr_in *>(result->ai_addr);
        display = inet_ntop(AF_INET, &ipv4->sin_addr, addr, sizeof(addr));
    }
    std::printf("[DNS] | getaddrinfo | host=%s | rc=%d | ipv4=%s\n",
                broker_dns_name, rc, display ? display : "unavailable");
    if (result) freeaddrinfo(result);
}

void start_mqtt_after_dhcp() {
    if (!MQTT_USERNAME[0]) {
        std::printf("[MQTT] | state=credentials_missing | config=main/secrets.h\n");
    } else if (!mqtt_started) {
        std::printf("[MQTT] | state=starting | host=%s | port=%u | mode=%s\n",
                    broker_host, unsigned(MQTT_PORT), direct_ip ? "direct_ip" : "dns");
        const esp_err_t err = esp_mqtt_client_start(mqtt_client);
        mqtt_started = err == ESP_OK;
        if (!mqtt_started) std::printf("[MQTT] | state=start_error | reason=%s\n", esp_err_to_name(err));
    }
}

void network_worker(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!dhcp_ready.load()) continue;

        // The literal-IP build can connect while the hostname probe waits for DNS.
        if (!direct_ip) probe_broker_dns();
        if (dhcp_ready.load()) start_mqtt_after_dhcp();
        if (direct_ip) probe_broker_dns();
    }
}

void on_wifi_event(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        connect_wifi(nullptr);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        dhcp_ready.store(false);
        const auto &event = *static_cast<wifi_event_sta_disconnected_t *>(data);
        std::printf("[WIFI] | state=disconnected | reason=%u\n", unsigned(event.reason));
        schedule_wifi_retry();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        dhcp_ready.store(false);
        if (esp_timer_is_active(wifi_retry)) esp_timer_stop(wifi_retry);
        const auto &event = *static_cast<ip_event_got_ip_t *>(data);
        if (!event.esp_netif || event.ip_info.ip.addr == 0) {
            std::printf("[WIFI] | state=invalid_dhcp_lease\n");
            return;
        }
        std::printf("[WIFI] | state=dhcp_bound | ip=" IPSTR " | gateway=" IPSTR " | subnet=" IPSTR "\n",
                    IP2STR(&event.ip_info.ip), IP2STR(&event.ip_info.gw), IP2STR(&event.ip_info.netmask));
        configure_dns(event.esp_netif);
        dhcp_ready.store(true);
        xTaskNotifyGive(dns_task);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        dhcp_ready.store(false);
        std::printf("[WIFI] | state=dhcp_lost\n");
    }
}
}

void record_people_count(std::size_t people, int64_t captured_at_us) {
    portENTER_CRITICAL(&detection_lock);
    latest_detection = {people, captured_at_us};
    portEXIT_CRITICAL(&detection_lock);
}

namespace {
constexpr size_t check_metadata_capacity = 6 * room_check_id_capacity + sizeof(DEVICE_ID) + 256;

bool format_check_metadata(char *payload, size_t capacity, const char *id, const char *status,
                           size_t people, const RoomCheckMeasurements &audio, const char *reason) {
    auto *json = cJSON_CreateObject();
    const bool encoded = json &&
        cJSON_AddNumberToObject(json, "v", 1) &&
        cJSON_AddStringToObject(json, "deviceId", DEVICE_ID) &&
        cJSON_AddStringToObject(json, "type", "check_result") &&
        cJSON_AddStringToObject(json, "requestId", id) &&
        cJSON_AddStringToObject(json, "status", status) &&
        (reason ? cJSON_AddStringToObject(json, "reason", reason) :
                  cJSON_AddNumberToObject(json, "people", double(people))) &&
        (reason || !audio.noise_valid || cJSON_AddNumberToObject(json, "noise", audio.noise)) &&
        (reason || !audio.hum_valid || cJSON_AddNumberToObject(json, "hum", audio.hum)) &&
        cJSON_PrintPreallocated(json, payload, capacity, false);
    cJSON_Delete(json);
    return encoded;
}

size_t check_mqtt_packet_size(size_t payload_bytes) {
    // MQTT 3.1.1 QoS 0 PUBLISH has a topic length, the topic, and no packet identifier.
    size_t remaining = 2 + sizeof(event_topic) - 1 + payload_bytes;
    size_t header = 2;
    for (size_t value = remaining; value >= 128; value /= 128) ++header;
    return header + remaining;
}
}

const char *encode_room_check_photo(const char *id, const RoomCheckMeasurements &audio,
                                    unsigned brightness, unsigned width, unsigned height,
                                    const uint8_t *jpeg, size_t jpeg_size, RoomCheckPhoto &photo) {
    char prefix[check_metadata_capacity];
    if (!format_check_metadata(prefix, sizeof(prefix), id, "ok", 0, audio, nullptr)) {
        return "allocation_failed";
    }
    const size_t metadata_len = std::strlen(prefix) - 1; // Replace the closing brace.
    const int added = std::snprintf(prefix + metadata_len, sizeof(prefix) - metadata_len,
                                    ",\"brightness\":%u,\"photo\":{\"format\":\"jpeg\",\"width\":%u,"
                                    "\"height\":%u,\"data\":\"", brightness, width, height);
    if (added < 0 || size_t(added) >= sizeof(prefix) - metadata_len) return "payload_too_large";

    constexpr char suffix[] = "\"}}";
    const size_t prefix_size = metadata_len + size_t(added);
    const size_t encoded_size = 4 * ((jpeg_size + 2) / 3);
    const size_t payload_size = prefix_size + encoded_size + sizeof(suffix) - 1;
    const size_t packet_size = check_mqtt_packet_size(payload_size);
    // ESP-MQTT reserves the maximum five-byte header while assembling the outgoing packet.
    const size_t buffer_used = 5 + 2 + sizeof(event_topic) - 1 + payload_size;
    if (buffer_used > room_check_mqtt_buffer_bytes) {
        std::printf("[BASE64] | state=rejected | jpeg_bytes=%zu | payload_bytes=%zu"
                    " | mqtt_packet_bytes=%zu | mqtt_capacity=%zu\n",
                    jpeg_size, payload_size, packet_size, room_check_mqtt_buffer_bytes);
        return "payload_too_large";
    }
    std::unique_ptr<char, FreeHeapBuffer> payload{
        static_cast<char *>(heap_caps_malloc(payload_size + 1, psram_caps))};
    if (!payload) return "allocation_failed";

    std::memcpy(payload.get(), prefix, prefix_size);
    size_t written = 0;
    const int rc = mbedtls_base64_encode(reinterpret_cast<unsigned char *>(payload.get() + prefix_size),
                                         encoded_size + 1, &written, jpeg, jpeg_size);
    if (rc != 0 || written != encoded_size) {
        std::printf("[BASE64] | state=error | rc=%d | bytes=%zu\n", rc, written);
        return "base64_failed";
    }
    std::memcpy(payload.get() + prefix_size + written, suffix, sizeof(suffix));
    photo.payload = std::move(payload);
    photo.size = payload_size;
    std::printf("[BASE64] | bytes=%zu | payload_bytes=%zu | mqtt_packet_bytes=%zu | mqtt_capacity=%zu\n",
                written, payload_size, packet_size, room_check_mqtt_buffer_bytes);
    return nullptr;
}

bool send_room_check_result(const char *id, const RoomCheckResult &result) {
    if (!dhcp_ready.load() || !mqtt_connected.load()) {
        std::printf("[MQTT] | state=event_not_sent | reason=disconnected\n");
        return false;
    }

    char small[check_metadata_capacity];
    const char *payload = result.photo.payload.get();
    size_t payload_size = result.photo.size;
    if (!payload) {
        if (!result.error && !result.people) return false;
        if (!format_check_metadata(small, sizeof(small), id, result.error ? "error" : "occupied",
                                   result.people, result.audio, result.error)) {
            std::printf("[MQTT] | state=event_not_sent | reason=metadata_encode_failed\n");
            return false;
        }
        payload = small;
        payload_size = std::strlen(small);
    }
    const int rc = esp_mqtt_client_publish(mqtt_client, event_topic, payload, int(payload_size), 0, 0);
    if (rc < 0) std::printf("[MQTT] | state=event_not_sent | rc=%d | bytes=%zu\n", rc, payload_size);
    return rc >= 0;
}

esp_err_t start_connectivity() {
    esp_log_level_set("wifi", ESP_LOG_INFO);
    esp_log_level_set("esp_netif_handlers", ESP_LOG_INFO);
    esp_log_level_set("transport_base", ESP_LOG_INFO);
    esp_log_level_set("mqtt_client", ESP_LOG_INFO);
    esp_mqtt_client_config_t mqtt{};
    mqtt.broker.address.hostname = broker_host;
    mqtt.broker.address.port = MQTT_PORT;
    mqtt.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
    mqtt.credentials.client_id = DEVICE_ID;
    mqtt.credentials.username = MQTT_USERNAME;
    mqtt.credentials.authentication.password = MQTT_PASSWORD;
    mqtt.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    mqtt.session.keepalive = 30;
    mqtt.session.last_will.topic = status_topic;
    mqtt.session.last_will.msg = offline_status;
    mqtt.session.last_will.msg_len = sizeof(offline_status) - 1;
    mqtt.session.last_will.qos = 0;
    mqtt.session.last_will.retain = 1;
    mqtt.network.reconnect_timeout_ms = 3000;
    mqtt.buffer.size = room_check_mqtt_buffer_bytes;
    mqtt.buffer.out_size = room_check_mqtt_buffer_bytes;
    mqtt.task.stack_size = 6144;
    mqtt_client = esp_mqtt_client_init(&mqtt);
    ESP_RETURN_ON_FALSE(mqtt_client, ESP_FAIL, tag, "MQTT init");
    ESP_RETURN_ON_ERROR(esp_mqtt_client_register_event(mqtt_client, MQTT_EVENT_ANY, on_mqtt_event, nullptr),
                        tag, "MQTT handler");

    ESP_RETURN_ON_ERROR(nvs_flash_init(), tag, "NVS init");
    ESP_RETURN_ON_ERROR(esp_netif_init(), tag, "network interface init");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), tag, "default event loop");
    ESP_RETURN_ON_FALSE(esp_netif_create_default_wifi_sta(), ESP_FAIL, tag, "Wi-Fi station interface");
    ESP_RETURN_ON_FALSE(xTaskCreate(network_worker, "dns_probe", 4096, nullptr, 4, &dns_task) == pdPASS,
                        ESP_ERR_NO_MEM, tag, "DNS worker");

    esp_timer_create_args_t retry_args{};
    retry_args.callback = connect_wifi;
    retry_args.name = "wifi_retry";
    ESP_RETURN_ON_ERROR(esp_timer_create(&retry_args, &wifi_retry), tag, "Wi-Fi retry timer");

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), tag, "Wi-Fi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), tag, "Wi-Fi RAM storage");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, nullptr),
                        tag, "Wi-Fi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, nullptr),
                        tag, "DHCP handler");

    wifi_config_t station{};
    static_assert(sizeof(WIFI_SSID) <= sizeof(station.sta.ssid));
    static_assert(sizeof(WIFI_PASSWORD) <= sizeof(station.sta.password));
    std::memcpy(station.sta.ssid, WIFI_SSID, sizeof(WIFI_SSID));
    std::memcpy(station.sta.password, WIFI_PASSWORD, sizeof(WIFI_PASSWORD));
    station.sta.threshold.authmode = WIFI_AUTH_OPEN;
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), tag, "Wi-Fi station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &station), tag, "Wi-Fi station config");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), tag, "Wi-Fi start");
    if (xTaskCreatePinnedToCore(telemetry_worker, "eye_telemetry", 4096, nullptr, 4, nullptr, 1) != pdPASS) {
        log_telemetry_skip("task_init_failed");
    }
    return ESP_OK;
}
