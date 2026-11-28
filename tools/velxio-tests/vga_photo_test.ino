// Velxio test for ESP32-S3-EYE: grab a real 640x480 frame, encode it to JPEG at a few
// quality levels, print the sizes, and publish one check_result with the photo to flespi.
// Paste the devices token below before running. Do not save or share the project with it.
#include <WiFi.h>
#include "esp_camera.h"
#include "img_converters.h"
#include "mbedtls/base64.h"

static const char* TOKEN = "PASTE_DEVICES_TOKEN_HERE";
static const char* HOST = "mqtt.flespi.io";
static const char* TOPIC = "aau-hack-ping_india/rooms/velxio-test/event";

static camera_config_t cam = {
  .pin_pwdn = -1, .pin_reset = -1, .pin_xclk = 15, .pin_sccb_sda = 4, .pin_sccb_scl = 5,
  .pin_d7 = 16, .pin_d6 = 17, .pin_d5 = 18, .pin_d4 = 12, .pin_d3 = 10, .pin_d2 = 8, .pin_d1 = 9, .pin_d0 = 11,
  .pin_vsync = 6, .pin_href = 7, .pin_pclk = 13, .xclk_freq_hz = 16000000,
  .ledc_timer = LEDC_TIMER_0, .ledc_channel = LEDC_CHANNEL_0,
  .pixel_format = PIXFORMAT_RGB565, .frame_size = FRAMESIZE_VGA, .jpeg_quality = 12,
  .fb_count = 1, .fb_location = CAMERA_FB_IN_PSRAM, .grab_mode = CAMERA_GRAB_WHEN_EMPTY };

WiFiClient net;

static void putLen(uint8_t* b, size_t& i, uint32_t len) {
  do { uint8_t d = len % 128; len /= 128; if (len) d |= 0x80; b[i++] = d; } while (len);
}
static void putStr(uint8_t* b, size_t& i, const char* s, size_t n) {
  b[i++] = n >> 8; b[i++] = n & 0xFF; memcpy(b + i, s, n); i += n;
}
static int readType(uint32_t timeoutMs) {
  unsigned long t = millis();
  while (!net.available()) { if (millis() - t > timeoutMs || !net.connected()) return -1; delay(5); }
  int h = net.read(); uint32_t len = 0, mul = 1; int b;
  do { while (!net.available()) delay(1); b = net.read(); len += (b & 0x7F) * mul; mul *= 128; } while (b & 0x80);
  uint8_t body[8];
  for (uint32_t k = 0; k < len; k++) { while (!net.available()) delay(1); int c = net.read(); if (k < sizeof(body)) body[k] = c; }
  if ((h >> 4) == 2) return body[1] == 0 ? 2 : -2;  // CONNACK accepted or refused
  return h >> 4;
}
static bool mqttConnect() {
  uint8_t vh[160]; size_t j = 0;
  putStr(vh, j, "MQTT", 4); vh[j++] = 4; vh[j++] = 0x82; vh[j++] = 0; vh[j++] = 60;
  putStr(vh, j, "eye-vga-test", 12); putStr(vh, j, TOKEN, strlen(TOKEN));
  uint8_t b[180]; size_t i = 0; b[i++] = 0x10; putLen(b, i, j); memcpy(b + i, vh, j); i += j;
  net.write(b, i);
  return readType(8000) == 2;
}
static void mqttPublish(const char* topic, const uint8_t* payload, size_t plen) {
  uint8_t h[200]; size_t i = 0; size_t tl = strlen(topic);
  h[i++] = 0x30; putLen(h, i, 2 + tl + plen); putStr(h, i, topic, tl);
  net.write(h, i);
  for (size_t off = 0; off < plen; off += 1024) net.write(payload + off, min((size_t)1024, plen - off));
}
static bool mqttPing() {
  uint8_t p[2] = {0xC0, 0}; net.write(p, 2);
  for (int k = 0; k < 5; k++) { int t = readType(8000); if (t == 13) return true; if (t < 0) return false; }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("VGA-TEST-START");
  if (esp_camera_init(&cam) != ESP_OK) { Serial.println("CAMERA INIT FAIL"); return; }

  camera_fb_t* fb = nullptr;
  for (int i = 0; i < 3; i++) {  // drop the first frames, the sensor needs a moment
    fb = esp_camera_fb_get();
    if (fb && i < 2) { esp_camera_fb_return(fb); fb = nullptr; }
  }
  if (!fb) { Serial.println("FRAME NULL (is the Camera button on?)"); return; }
  Serial.printf("FRAME %ux%u, %u bytes raw RGB565\n", fb->width, fb->height, (unsigned)fb->len);

  uint8_t* keepJpg = nullptr; size_t keepLen = 0;
  const uint8_t qualities[] = {50, 70, 85};
  for (uint8_t q : qualities) {
    uint8_t* jpg = nullptr; size_t len = 0;
    unsigned long t = millis();
    bool ok = frame2jpg(fb, q, &jpg, &len);
    size_t b64 = 4 * ((len + 2) / 3);
    Serial.printf("JPEG q%u: %s, %u bytes, base64 %u bytes, %lu ms\n", q, ok ? "OK" : "FAIL", (unsigned)len, (unsigned)b64, millis() - t);
    if (ok && q == 70) { keepJpg = jpg; keepLen = len; } else if (jpg) free(jpg);
  }
  esp_camera_fb_return(fb);
  if (!keepJpg) return;

  if (strcmp(TOKEN, "PASTE_DEVICES_TOKEN_HERE") == 0) { Serial.println("no token, skip publish"); return; }
  WiFi.begin("Velxio-GUEST", "");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  if (WiFi.status() != WL_CONNECTED || !net.connect(HOST, 1883) || !mqttConnect()) { Serial.println("MQTT CONNECT FAIL"); return; }

  size_t b64cap = 4 * ((keepLen + 2) / 3) + 1, b64len = 0;
  char head[160];
  int hl = snprintf(head, sizeof(head), "{\"v\":1,\"type\":\"check_result\",\"requestId\":\"vga-test\",\"status\":\"ok\",\"photo\":{\"format\":\"jpeg\",\"width\":640,\"height\":480,\"data\":\"");
  uint8_t* msg = (uint8_t*)ps_malloc(hl + b64cap + 4);
  memcpy(msg, head, hl);
  mbedtls_base64_encode(msg + hl, b64cap, &b64len, keepJpg, keepLen);
  memcpy(msg + hl + b64len, "\"}}", 3);
  size_t total = hl + b64len + 3;
  unsigned long tp = millis();
  mqttPublish(TOPIC, msg, total);
  bool alive = mqttPing();
  Serial.printf("PUB check_result q70 %u bytes in %lu ms -> %s\n", (unsigned)total, millis() - tp, alive ? "PASS connection alive" : "FAIL connection dropped");
  free(msg); free(keepJpg);
  Serial.println("VGA-TEST-DONE");
}

void loop() { delay(1000); }
