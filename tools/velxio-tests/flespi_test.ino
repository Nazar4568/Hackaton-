// Velxio broker test for ESP32-S3-EYE: connect to flespi with the devices token,
// check CONNACK, subscriptions allowed and denied by the ACL, a forbidden cmd publish,
// and a large check_result publish (photo size).
// Paste the devices token below before running. Do not save or share the project with it.
#include <WiFi.h>

static const char* TOKEN = "PASTE_DEVICES_TOKEN_HERE";
static const char* HOST = "mqtt.flespi.io";
static const char* ROOM = "aau-hack-ping_india/rooms/velxio-test";
static const char* CLIENT_ID = "eye-test";

WiFiClient net;
int gotPublish = 0;  // PUBLISH packets received from the broker

static void putLen(uint8_t* b, size_t& i, uint32_t len) {
  do { uint8_t d = len % 128; len /= 128; if (len) d |= 0x80; b[i++] = d; } while (len);
}
static void putStr(uint8_t* b, size_t& i, const char* s, size_t n) {
  b[i++] = n >> 8; b[i++] = n & 0xFF; memcpy(b + i, s, n); i += n;
}

// Reads one packet. Returns type nibble or -1 on timeout. Body is copied up to cap bytes.
static int readPacket(uint8_t* body, size_t cap, uint32_t* outLen, uint32_t timeoutMs) {
  unsigned long t = millis();
  while (!net.available()) { if (millis() - t > timeoutMs || !net.connected()) return -1; delay(5); }
  int h = net.read();
  uint32_t len = 0, mul = 1; int b;
  do {
    while (!net.available()) { if (millis() - t > timeoutMs) return -1; delay(1); }
    b = net.read(); len += (b & 0x7F) * mul; mul *= 128;
  } while (b & 0x80);
  for (uint32_t k = 0; k < len; k++) {
    while (!net.available()) { if (millis() - t > timeoutMs) return -1; delay(1); }
    int c = net.read(); if (k < cap) body[k] = c;
  }
  *outLen = len;
  return h >> 4;
}

static bool mqttConnect() {
  char willTopic[96]; snprintf(willTopic, sizeof(willTopic), "%s/status", ROOM);
  const char* willMsg = "{\"v\":1,\"deviceId\":\"eye-test\",\"state\":\"offline\"}";
  uint8_t b[512]; size_t i = 0; uint8_t vh[400]; size_t j = 0;
  putStr(vh, j, "MQTT", 4); vh[j++] = 4;
  vh[j++] = 0x80 | 0x20 | 0x04 | 0x02;  // username, will retain, will flag, clean session
  vh[j++] = 0; vh[j++] = 60;
  putStr(vh, j, CLIENT_ID, strlen(CLIENT_ID));
  putStr(vh, j, willTopic, strlen(willTopic));
  putStr(vh, j, willMsg, strlen(willMsg));
  putStr(vh, j, TOKEN, strlen(TOKEN));
  b[i++] = 0x10; putLen(b, i, j); memcpy(b + i, vh, j); i += j;
  net.write(b, i);
  uint8_t r[8]; uint32_t n;
  int type = readPacket(r, sizeof(r), &n, 8000);
  Serial.printf("CONNACK type %d, code %d\n", type, type == 2 ? r[1] : -1);  // code 0 = accepted, 5 = bad token
  return type == 2 && r[1] == 0;
}

static int mqttSubscribe(const char* topic, uint16_t pid) {
  uint8_t b[160]; size_t i = 0; size_t tl = strlen(topic);
  b[i++] = 0x82; putLen(b, i, 2 + 2 + tl + 1);
  b[i++] = pid >> 8; b[i++] = pid & 0xFF; putStr(b, i, topic, tl); b[i++] = 0;
  net.write(b, i);
  uint8_t r[8]; uint32_t n;
  int type = readPacket(r, sizeof(r), &n, 8000);
  if (type != 9) return -1;
  return r[2];  // 0 = granted QoS 0, 128 = denied
}

static void mqttPublish(const char* topic, const uint8_t* payload, size_t plen, bool retain) {
  uint8_t h[200]; size_t i = 0; size_t tl = strlen(topic);
  h[i++] = 0x30 | (retain ? 1 : 0); putLen(h, i, 2 + tl + plen); putStr(h, i, topic, tl);
  net.write(h, i);
  for (size_t off = 0; off < plen; off += 1024) net.write(payload + off, min((size_t)1024, plen - off));
}

static bool mqttPing() {
  uint8_t p[2] = {0xC0, 0}; net.write(p, 2);
  uint8_t r[8]; uint32_t n;
  for (int k = 0; k < 5; k++) {
    int type = readPacket(r, sizeof(r), &n, 8000);
    if (type == 3) gotPublish++;
    if (type == 13) return true;
    if (type < 0) return false;
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("FLESPI-TEST-START");
  WiFi.begin("Velxio-GUEST", "");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  if (WiFi.status() != WL_CONNECTED) { Serial.println("WIFI FAIL"); return; }
  Serial.println("WIFI OK");

  if (!net.connect(HOST, 1883)) { Serial.println("TCP FAIL"); return; }
  Serial.println("TCP OK");
  if (!mqttConnect()) { Serial.println("RESULT FAIL: login rejected"); return; }

  char topic[96];
  snprintf(topic, sizeof(topic), "%s/cmd", ROOM);
  int rcCmd = mqttSubscribe(topic, 1);
  Serial.printf("SUB cmd -> %d (%s)\n", rcCmd, rcCmd == 0 ? "PASS allowed" : "FAIL");
  snprintf(topic, sizeof(topic), "%s/event", ROOM);
  int rcEvt = mqttSubscribe(topic, 2);
  Serial.printf("SUB event -> %d (%s)\n", rcEvt, rcEvt == 128 ? "PASS denied" : "FAIL should be denied");

  snprintf(topic, sizeof(topic), "%s/status", ROOM);
  const char* st = "{\"v\":1,\"deviceId\":\"eye-test\",\"state\":\"online\",\"fw\":\"test\"}";
  mqttPublish(topic, (const uint8_t*)st, strlen(st), true);
  snprintf(topic, sizeof(topic), "%s/telemetry", ROOM);
  const char* tel = "{\"v\":1,\"deviceId\":\"eye-test\",\"people\":0,\"busy\":0,\"noise\":40.0,\"hum\":0.1}";
  mqttPublish(topic, (const uint8_t*)tel, strlen(tel), false);
  Serial.printf("PUB status+telemetry, ping -> %s\n", mqttPing() ? "PASS connection alive" : "FAIL");

  // Forbidden: devices publishing a command. We are subscribed to cmd, so an echo means the ACL is broken.
  snprintf(topic, sizeof(topic), "%s/cmd", ROOM);
  const char* fake = "{\"v\":1,\"type\":\"run_check\",\"requestId\":\"fake\"}";
  mqttPublish(topic, (const uint8_t*)fake, strlen(fake), false);
  uint8_t r[256]; uint32_t n; bool echoed = false;
  unsigned long te = millis();
  while (millis() - te < 4000) { int type = readPacket(r, sizeof(r), &n, 500); if (type == 3) echoed = true; if (!net.connected()) break; }
  Serial.printf("PUB cmd from device -> %s\n", echoed ? "FAIL command went through" : "PASS dropped");
  if (!net.connected()) { Serial.println("note: broker closed the connection after the forbidden publish, reconnecting"); net.connect(HOST, 1883); mqttConnect(); }

  // Large check_result, like a 320x240 JPEG in base64.
  snprintf(topic, sizeof(topic), "%s/event", ROOM);
  const size_t sizes[] = {20 * 1024, 40 * 1024, 64 * 1024};
  for (size_t s : sizes) {
    uint8_t* buf = (uint8_t*)ps_malloc(s + 200);
    int pre = snprintf((char*)buf, 200, "{\"v\":1,\"type\":\"check_result\",\"requestId\":\"size\",\"status\":\"ok\",\"photo\":{\"format\":\"jpeg\",\"data\":\"");
    memset(buf + pre, 'A', s);
    memcpy(buf + pre + s, "\"}}", 3);
    unsigned long tp = millis();
    mqttPublish(topic, buf, pre + s + 3, false);
    bool alive = mqttPing();
    Serial.printf("PUB event %u KB in %lu ms -> %s\n", (unsigned)(s / 1024), millis() - tp, alive ? "PASS connection alive" : "FAIL connection dropped");
    free(buf);
    if (!alive) break;
  }

  // Wait a bit more for anything the broker still delivers on event.
  { uint8_t rr[64]; uint32_t nn; unsigned long tw = millis(); while (millis() - tw < 4000) { if (readPacket(rr, sizeof(rr), &nn, 500) == 3) gotPublish++; } }
  Serial.printf("RECEIVED on event after subscribing: %d messages -> %s\n", gotPublish, gotPublish == 0 ? "PASS photos not delivered to devices token" : "FAIL devices token can read photos");

  // Clear the retained test status.
  snprintf(topic, sizeof(topic), "%s/status", ROOM);
  mqttPublish(topic, (const uint8_t*)"", 0, true);
  mqttPing();
  Serial.println("FLESPI-TEST-DONE");
}

void loop() { delay(1000); }
