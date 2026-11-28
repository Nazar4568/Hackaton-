// Velxio network test: Wi-Fi, raw MQTT CONNECT to public brokers, HTTP to the internet
#include <WiFi.h>

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("NET-TEST-START");
  WiFi.begin("Velxio-GUEST", "");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { delay(250); Serial.print("."); }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("WIFI FAIL"); return; }
  Serial.print("\nWIFI OK ");
  Serial.println(WiFi.localIP());

  const char* hosts[] = {"broker.hivemq.com", "test.mosquitto.org", "broker.emqx.io"};
  for (int i = 0; i < 3; i++) {
    WiFiClient c;
    unsigned long t = millis();
    bool ok = c.connect(hosts[i], 1883);
    Serial.printf("TCP %s:1883 -> %s (%lu ms)\n", hosts[i], ok ? "OK" : "FAIL", millis() - t);
    if (!ok) continue;
    // Minimal MQTT 3.1.1 CONNECT packet, client id "velx1"
    uint8_t pkt[] = {0x10, 17, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x02, 0x00, 0x3C, 0x00, 0x05, 'v', 'e', 'l', 'x', '1'};
    c.write(pkt, sizeof(pkt));
    unsigned long t2 = millis();
    while (!c.available() && millis() - t2 < 5000) delay(10);
    if (c.available()) {
      uint8_t b[4] = {0};
      int n = c.read(b, 4);
      Serial.printf("CONNACK %d bytes: %02X %02X %02X %02X\n", n, b[0], b[1], b[2], b[3]);  // 20 02 00 00 = accepted
    } else {
      Serial.println("no CONNACK");
    }
    c.stop();
  }

  WiFiClient h;
  bool ok = h.connect("example.com", 80);
  Serial.printf("HTTP example.com:80 -> %s\n", ok ? "OK" : "FAIL");
  if (ok) {
    h.print("GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n");
    unsigned long t = millis();
    while (!h.available() && millis() - t < 5000) delay(10);
    Serial.println(h.readStringUntil('\n'));
  }
  Serial.printf("PSRAM size: %u, free heap: %u\n", ESP.getPsramSize(), ESP.getFreeHeap());
  Serial.println("NET-TEST-DONE");
}

void loop() { delay(1000); }
