#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/fcntl.h>
#include <unistd.h>
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "eye_secrets.h"

enum {
    got_ip = BIT0,
    mqtt_accepted = BIT1,
    mqtt_failed = BIT2,
    tcp_timeout_s = 5,
};

static EventGroupHandle_t events;
static esp_netif_t *station;
static esp_err_t ps_set_rc = ESP_ERR_INVALID_STATE;
static const char broker_a[] = "185.213.2.21";
static const char broker_b[] = "185.213.2.121";

static size_t internal_heap(void)
{
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static void report_power_save(const char *phase, esp_err_t set_rc)
{
    wifi_ps_type_t mode = WIFI_PS_MIN_MODEM;
    const esp_err_t rc = esp_wifi_get_ps(&mode);
    printf("[WIFI] | phase=%s | set_ps_rc=%s | get_ps_rc=%s | mode=%d | sleep_disabled=%s\n",
           phase, esp_err_to_name(set_rc), esp_err_to_name(rc), (int)mode,
           rc == ESP_OK && mode == WIFI_PS_NONE ? "yes" : "no");
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        ps_set_rc = esp_wifi_set_ps(WIFI_PS_NONE);
        report_power_save("sta_start", ps_set_rc);
        printf("[WIFI] | connect_rc=%s\n", esp_err_to_name(esp_wifi_connect()));
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        printf("[WIFI] | state=associated\n");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        xEventGroupClearBits(events, got_ip);
        printf("[WIFI] | state=disconnected | reason=%u | reconnect_rc=%s\n",
               (unsigned)event->reason, esp_err_to_name(esp_wifi_connect()));
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        if (event->esp_netif == station && event->ip_info.ip.addr != 0) {
            xEventGroupSetBits(events, got_ip);
        }
    }
}

static bool report_route(void)
{
    esp_netif_ip_info_t ip = {0};
    const esp_err_t ip_rc = esp_netif_get_ip_info(station, &ip);
    esp_netif_t *default_netif = esp_netif_get_default_netif();
    const char *default_key = default_netif ? esp_netif_get_ifkey(default_netif) : NULL;
    char name[16] = "";
    const esp_err_t name_rc = esp_netif_get_netif_impl_name(station, name);
    esp_netif_dhcp_status_t dhcp = ESP_NETIF_DHCP_INIT;
    const esp_err_t dhcp_rc = esp_netif_dhcpc_get_status(station, &dhcp);
    const bool up = esp_netif_is_netif_up(station);
    const bool on_link = ip.gw.addr && ip.netmask.addr &&
                         (ip.gw.addr & ip.netmask.addr) == (ip.ip.addr & ip.netmask.addr);
    printf("[ROUTE] | sta=%s | name_rc=%s | default=%s | sta_is_default=%d | up=%d | priority=%d"
           " | dhcp_rc=%s | dhcp_started=%d | ip_rc=%s | ip=" IPSTR " | gateway=" IPSTR
           " | subnet=" IPSTR " | gateway_on_link=%d | internal_heap=%zu\n",
           name, esp_err_to_name(name_rc), default_key ? default_key : "none", default_netif == station,
           up, esp_netif_get_route_prio(station), esp_err_to_name(dhcp_rc), dhcp == ESP_NETIF_DHCP_STARTED,
           esp_err_to_name(ip_rc), IP2STR(&ip.ip), IP2STR(&ip.gw), IP2STR(&ip.netmask), on_link, internal_heap());
    return up && ip_rc == ESP_OK && ip.ip.addr != 0;
}

static void report_dns_servers(void)
{
    const esp_netif_dns_type_t slots[] = {ESP_NETIF_DNS_MAIN, ESP_NETIF_DNS_BACKUP, ESP_NETIF_DNS_FALLBACK};
    const char *const labels[] = {"primary", "backup", "fallback"};
    for (unsigned i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        esp_netif_dns_info_t dns = {0};
        const esp_err_t rc = esp_netif_get_dns_info(station, slots[i], &dns);
        char buf[INET6_ADDRSTRLEN];
        const char *address = NULL;
        if (rc == ESP_OK && dns.ip.type == ESP_IPADDR_TYPE_V4) {
            address = inet_ntop(AF_INET, &dns.ip.u_addr.ip4.addr, buf, sizeof(buf));
        } else if (rc == ESP_OK && dns.ip.type == ESP_IPADDR_TYPE_V6) {
            address = inet_ntop(AF_INET6, dns.ip.u_addr.ip6.addr, buf, sizeof(buf));
        }
        printf("[DNS] | slot=%s | rc=%s | address=%s\n",
               labels[i], esp_err_to_name(rc), address ? address : "unavailable");
    }
}

static void probe_dns(void)
{
    const struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
    struct addrinfo *result = NULL;
    const int rc = getaddrinfo(MQTT_HOST, NULL, &hints, &result);
    char buf[INET_ADDRSTRLEN];
    const char *address = NULL;
    if (rc == 0 && result && result->ai_addr && result->ai_addrlen >= sizeof(struct sockaddr_in)) {
        const struct sockaddr_in *ip = (const struct sockaddr_in *)result->ai_addr;
        address = inet_ntop(AF_INET, &ip->sin_addr, buf, sizeof(buf));
    }
    printf("[DNS] | getaddrinfo | host=%s | rc=%d | ipv4=%s | internal_heap=%zu\n",
           MQTT_HOST, rc, address ? address : "unavailable", internal_heap());
    if (result) freeaddrinfo(result);
}

static bool probe_tcp(const char *host, unsigned port)
{
    struct sockaddr_in remote = {.sin_family = AF_INET, .sin_port = htons(port)};
    if (inet_pton(AF_INET, host, &remote.sin_addr) != 1) {
        printf("[TCP] | peer=%s:%u | state=invalid_address\n", host, port);
        return false;
    }
    printf("[TCP] | peer=%s:%u | state=testing | internal_heap=%zu\n", host, port, internal_heap());
    const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        const int error = errno;
        printf("[TCP] | peer=%s:%u | state=socket_error | errno=%d | so_error=unavailable | internal_heap=%zu\n",
               host, port, error, internal_heap());
        return false;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        const int error = errno;
        close(fd);
        printf("[TCP] | peer=%s:%u | state=fcntl_error | errno=%d | so_error=unavailable | internal_heap=%zu\n",
               host, port, error, internal_heap());
        return false;
    }

    const int64_t start = esp_timer_get_time();
    const int connect_rc = connect(fd, (struct sockaddr *)&remote, sizeof(remote));
    const int connect_errno = connect_rc < 0 ? errno : 0;
    int select_rc = -2; // The immediate result did not require a select call.
    int select_errno = 0;
    if (connect_rc < 0 && (connect_errno == EINPROGRESS || connect_errno == EWOULDBLOCK)) {
        fd_set write_fds, error_fds;
        FD_ZERO(&write_fds);
        FD_ZERO(&error_fds);
        FD_SET(fd, &write_fds);
        FD_SET(fd, &error_fds);
        struct timeval timeout = {.tv_sec = tcp_timeout_s};
        select_rc = select(fd + 1, NULL, &write_fds, &error_fds, &timeout);
        if (select_rc < 0) select_errno = errno;
    }
    int so_error = -1;
    socklen_t error_size = sizeof(so_error);
    const int so_rc = getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &error_size);
    const int so_errno = so_rc < 0 ? errno : 0;
    const bool connected = (connect_rc == 0 || select_rc > 0) && so_rc == 0 && so_error == 0;

    struct sockaddr_in local = {0};
    socklen_t local_size = sizeof(local);
    char buf[INET_ADDRSTRLEN];
    const char *address = NULL;
    if (getsockname(fd, (struct sockaddr *)&local, &local_size) == 0) {
        address = inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf));
    }
    const long long elapsed_ms = (esp_timer_get_time() - start) / 1000;
    close(fd);
    printf("[TCP] | peer=%s:%u | state=%s | connect_rc=%d | errno=%d | select_rc=%d | select_errno=%d"
           " | so_error=%d | so_errno=%d | local=%s:%u | elapsed_ms=%lld | internal_heap=%zu\n",
           host, port, connected ? "connected" : select_rc == 0 ? "timeout" : "failed", connect_rc, connect_errno,
           select_rc, select_errno, so_error, so_errno, address ? address : "unavailable",
           (unsigned)ntohs(local.sin_port), elapsed_ms, internal_heap());
    return connected;
}

static void mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    const esp_mqtt_event_handle_t event = data;
    if (id == MQTT_EVENT_CONNECTED) {
        printf("[MQTT] | state=authenticated | internal_heap=%zu\n", internal_heap());
        xEventGroupSetBits(events, mqtt_accepted);
    } else if (id == MQTT_EVENT_ERROR) {
        const esp_mqtt_error_codes_t *error = event->error_handle;
        if (error && error->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
            printf("[MQTT] | state=refused | connack=%d\n", (int)error->connect_return_code);
        } else if (error && error->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            printf("[MQTT] | state=transport_error | transport=%d | stack=%d | errno=%d | internal_heap=%zu\n",
                   (int)error->esp_tls_last_esp_err, error->esp_tls_stack_err,
                   error->esp_transport_sock_errno, internal_heap());
        } else {
            printf("[MQTT] | state=error\n");
        }
        xEventGroupSetBits(events, mqtt_failed);
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        xEventGroupSetBits(events, mqtt_failed);
    }
}

static void probe_mqtt(const char *ip)
{
    if (!MQTT_USERNAME[0]) {
        printf("[MQTT] | state=skipped | reason=credentials_missing\n");
        return;
    }
    const esp_mqtt_client_config_t config = {
        .broker.address = {.hostname = ip, .port = MQTT_PORT, .transport = MQTT_TRANSPORT_OVER_TCP},
        .credentials = {.username = MQTT_USERNAME, .client_id = DEVICE_ID "-netdiag",
                        .authentication.password = MQTT_PASSWORD},
        .session = {.protocol_ver = MQTT_PROTOCOL_V_3_1_1, .keepalive = 30},
        .network = {.timeout_ms = tcp_timeout_s * 1000, .disable_auto_reconnect = true},
    };
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&config);
    if (!client) {
        printf("[MQTT] | state=init_error | internal_heap=%zu\n", internal_heap());
        return;
    }
    xEventGroupClearBits(events, mqtt_accepted | mqtt_failed);
    esp_err_t rc = esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, mqtt_event, NULL);
    if (rc == ESP_OK) rc = esp_mqtt_client_start(client);
    printf("[MQTT] | peer=%s:%u | start_rc=%s\n", ip, (unsigned)MQTT_PORT, esp_err_to_name(rc));
    if (rc == ESP_OK) {
        const EventBits_t result = xEventGroupWaitBits(events, mqtt_accepted | mqtt_failed, pdTRUE, pdFALSE,
                                                     pdMS_TO_TICKS(12000));
        if (!(result & (mqtt_accepted | mqtt_failed))) printf("[MQTT] | state=auth_timeout\n");
        esp_mqtt_client_stop(client);
    }
    esp_mqtt_client_destroy(client);
}

void app_main(void)
{
    esp_log_level_set("*", ESP_LOG_WARN);
    esp_log_level_set("wifi", ESP_LOG_INFO);
    printf("[CONFIG] | idf=%s | wifi_rx_static=%d | wifi_rx_dynamic=%d | wifi_tx_type=%d"
           " | lwip_sockets=%d | tcp_mss=%d | syn_retries=%d | tcpip_affinity=0x%x | internal_heap=%zu\n",
           esp_get_idf_version(), CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM, CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM,
           CONFIG_ESP_WIFI_TX_BUFFER_TYPE, CONFIG_LWIP_MAX_SOCKETS, CONFIG_LWIP_TCP_MSS, CONFIG_LWIP_TCP_SYNMAXRTX,
           (unsigned)CONFIG_LWIP_TCPIP_TASK_AFFINITY, internal_heap());
    events = xEventGroupCreate();
    ESP_ERROR_CHECK(events ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    station = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(station ? ESP_OK : ESP_FAIL);

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    wifi_config_t config = {.sta = {.ssid = WIFI_SSID, .password = WIFI_PASSWORD,
                                   .threshold.authmode = WIFI_AUTH_OPEN}};
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    printf("[DIAG] | state=waiting_for_dhcp\n");
    ESP_ERROR_CHECK(esp_wifi_start());

    for (;;) {
        xEventGroupWaitBits(events, got_ip, pdTRUE, pdTRUE, portMAX_DELAY);
        report_power_save("dhcp", ps_set_rc);
        if (!report_route()) continue;
        report_dns_servers();
        const bool a_ok = probe_tcp(broker_a, 1883);
        const bool b_ok = probe_tcp(broker_b, 1883);
        probe_tcp("1.1.1.1", 443);
        if ((a_ok || b_ok) && esp_netif_is_netif_up(station)) {
            probe_mqtt(a_ok ? broker_a : broker_b);
        } else {
            printf("[MQTT] | state=skipped | reason=%s\n", a_ok || b_ok ? "link_down" : "broker_tcp_failed");
        }
        probe_dns();
        printf("[DIAG] | state=complete | internal_heap=%zu\n", internal_heap());
    }
}
