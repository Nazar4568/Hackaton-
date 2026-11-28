// ESP32-S3-EYE feasibility test: TFLite Micro person detection on a real photo and on
// camera frames, microphone level, Wi-Fi + MQTT, and how long the simulation keeps running.
// Needs the library Chirale_TensorFLowLite, model.h (person_detect.tflite as g_model)
// and img.h (a test JPEG as g_ped_jpg), see README.md.
#include <WiFi.h>
#include "esp_camera.h"
#include "img_converters.h"
#include <driver/i2s.h>
#include <Chirale_TensorFlowLite.h>
#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"
#include "model.h"
#include "img.h"

// Camera pins of the ESP32-S3-EYE (from the Velxio camera example)
static camera_config_t cam = {
  .pin_pwdn = -1,
  .pin_reset = -1,
  .pin_xclk = 15,
  .pin_sccb_sda = 4,
  .pin_sccb_scl = 5,
  .pin_d7 = 16,
  .pin_d6 = 17,
  .pin_d5 = 18,
  .pin_d4 = 12,
  .pin_d3 = 10,
  .pin_d2 = 8,
  .pin_d1 = 9,
  .pin_d0 = 11,
  .pin_vsync = 6,
  .pin_href = 7,
  .pin_pclk = 13,
  .xclk_freq_hz = 16000000,
  .ledc_timer = LEDC_TIMER_0,
  .ledc_channel = LEDC_CHANNEL_0,
  .pixel_format = PIXFORMAT_RGB565,
  .frame_size = FRAMESIZE_VGA,
  .jpeg_quality = 12,
  .fb_count = 2,
  .fb_location = CAMERA_FB_IN_PSRAM,
  .grab_mode = CAMERA_GRAB_LATEST,
};

const int kArenaSize = 200 * 1024;
static uint8_t* arena;
static tflite::MicroInterpreter* interp;
static uint8_t gray96[96 * 96];
static bool camOk = false;
static int32_t micBuf[512];

// Person probability for a 96x96 grayscale image
float runPerson(const uint8_t* g, uint32_t* ms) {
  TfLiteTensor* in = interp->input(0);
  for (int i = 0; i < 96 * 96; i++) in->data.int8[i] = (int8_t)((int)g[i] - 128);
  uint32_t t = millis();
  interp->Invoke();
  *ms = millis() - t;
  TfLiteTensor* out = interp->output(0);
  return (out->data.int8[1] - out->params.zero_point) * out->params.scale;
}

// Nearest-neighbour crop and resize of an RGB888 image to 96x96 grayscale
void rgb888ToGray96(const uint8_t* rgb, int w, int x0, int y0, int cw, int ch, uint8_t* dst) {
  for (int y = 0; y < 96; y++)
    for (int x = 0; x < 96; x++) {
      int sx = x0 + x * cw / 96, sy = y0 + y * ch / 96;
      const uint8_t* p = rgb + (sy * w + sx) * 3;
      dst[y * 96 + x] = (uint8_t)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
    }
}

// Resize a big-endian RGB565 frame to 96x96 grayscale
void rgb565ToGray96(const uint8_t* buf, int w, int h, uint8_t* dst) {
  for (int y = 0; y < 96; y++)
    for (int x = 0; x < 96; x++) {
      int sx = x * w / 96, sy = y * h / 96;
      const uint8_t* p = buf + (sy * w + sx) * 2;
      uint16_t v = (p[0] << 8) | p[1];
      int r = (v >> 11) << 3, g = ((v >> 5) & 0x3F) << 2, b = (v & 0x1F) << 3;
      dst[y * 96 + x] = (uint8_t)((r * 77 + g * 150 + b * 29) >> 8);
    }
}

// Width and height from the JPEG SOF marker
bool jpegSize(const uint8_t* d, size_t n, int& w, int& h) {
  size_t i = 2;
  while (i + 9 < n) {
    if (d[i] != 0xFF) { i++; continue; }
    uint8_t m = d[i + 1];
    if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
      h = (d[i + 5] << 8) | d[i + 6];
      w = (d[i + 7] << 8) | d[i + 8];
      return true;
    }
    if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) { i += 2; continue; }
    size_t len = (d[i + 2] << 8) | d[i + 3];
    i += 2 + len;
  }
  return false;
}

// On-board I2S microphone of the ESP32-S3-EYE
void micInit() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 4,
    .dma_buf_len = 256,
    .use_apll = false,
  };
  i2s_pin_config_t pins = {
    .bck_io_num = 41,
    .ws_io_num = 42,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = 2,
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
}

float micRms() {
  size_t got = 0;
  i2s_read(I2S_NUM_0, micBuf, sizeof(micBuf), &got, 1000);
  int n = got / 4;
  if (n == 0) return -1;
  double acc = 0;
  for (int i = 0; i < n; i++) { double s = (double)(micBuf[i] >> 14); acc += s * s; }
  return sqrt(acc / n);
}

// Minimal MQTT 3.1.1: CONNECT, wait for CONNACK, PUBLISH QoS 0
bool mqttPublishOnce(const char* host, const char* topic, const char* payload) {
  WiFiClient c;
  if (!c.connect(host, 1883)) { Serial.println("MQTT TCP FAIL"); return false; }
  const char* cid = "aau-eye-test";
  int cidl = strlen(cid);
  uint8_t pkt[64]; int n = 0;
  pkt[n++] = 0x10; pkt[n++] = 10 + 2 + cidl;
  pkt[n++] = 0; pkt[n++] = 4; memcpy(pkt + n, "MQTT", 4); n += 4;
  pkt[n++] = 4; pkt[n++] = 2; pkt[n++] = 0; pkt[n++] = 60;
  pkt[n++] = 0; pkt[n++] = cidl; memcpy(pkt + n, cid, cidl); n += cidl;
  c.write(pkt, n);
  unsigned long t = millis();
  while (!c.available() && millis() - t < 5000) delay(10);
  uint8_t b[4] = {0};
  int got = c.read(b, 4);
  bool ok = (got == 4 && b[0] == 0x20 && b[3] == 0);
  Serial.printf("MQTT CONNACK %s (%02X %02X %02X %02X)\n", ok ? "OK" : "FAIL", b[0], b[1], b[2], b[3]);
  if (!ok) return false;
  int tl = strlen(topic), pl = strlen(payload);
  uint8_t hdr[4] = {0x30, (uint8_t)(2 + tl + pl), (uint8_t)(tl >> 8), (uint8_t)tl};
  c.write(hdr, 4);
  c.write((const uint8_t*)topic, tl);
  c.write((const uint8_t*)payload, pl);
  delay(300);
  c.stop();
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EYE-TEST-START psram %u\n", ESP.getPsramSize());

  // 1. Neural network
  arena = (uint8_t*)heap_caps_aligned_alloc(16, kArenaSize, MALLOC_CAP_SPIRAM);
  static tflite::AllOpsResolver resolver;
  static tflite::MicroInterpreter it(tflite::GetModel(g_model), resolver, arena, kArenaSize);
  interp = &it;
  Serial.printf("TFLM alloc %s\n", interp->AllocateTensors() == kTfLiteOk ? "OK" : "FAIL");

  // 2. Accuracy on a real photo with three pedestrians
  int w = 0, h = 0;
  if (jpegSize(g_ped_jpg, g_ped_jpg_len, w, h)) {
    uint8_t* rgb = (uint8_t*)ps_malloc(w * h * 3);
    uint32_t t = millis();
    bool dec = fmt2rgb888(g_ped_jpg, g_ped_jpg_len, PIXFORMAT_JPEG, rgb);
    Serial.printf("PHOTO %dx%d decode %s in %u ms\n", w, h, dec ? "OK" : "FAIL", millis() - t);
    if (dec) {
      uint32_t ms;
      rgb888ToGray96(rgb, w, 0, 0, w, h, gray96);
      float p = runPerson(gray96, &ms);
      Serial.printf("PHOTO whole: person %.2f (%u ms)\n", p, ms);
      for (int gy = 0; gy < 2; gy++)
        for (int gx = 0; gx < 3; gx++) {
          rgb888ToGray96(rgb, w, gx * w / 3, gy * h / 2, w / 3, h / 2, gray96);
          p = runPerson(gray96, &ms);
          Serial.printf("PHOTO tile %d,%d: person %.2f (%u ms)\n", gx, gy, p, ms);
        }
    }
    free(rgb);
  } else {
    Serial.println("PHOTO size parse FAIL");
  }

  // 3. Camera (frames come from the webcam once the Camera button is on)
  camOk = esp_camera_init(&cam) == ESP_OK;
  if (!camOk) {
    Serial.println("CAMERA VGA FAIL, trying 240x240");
    cam.frame_size = FRAMESIZE_240X240;
    camOk = esp_camera_init(&cam) == ESP_OK;
  }
  Serial.printf("CAMERA %s\n", camOk ? "OK" : "FAIL");
  for (int i = 0; camOk && i < 3; i++) {
    uint32_t t = millis();
    camera_fb_t* fb = esp_camera_fb_get();
    uint32_t cap = millis() - t;
    if (!fb) { Serial.println("FRAME NULL"); continue; }
    uint32_t ms;
    rgb565ToGray96(fb->buf, fb->width, fb->height, gray96);
    float p = runPerson(gray96, &ms);
    Serial.printf("FRAME %d: %dx%d len %u capture %u ms, person %.2f (%u ms)\n", i, fb->width, fb->height, (unsigned)fb->len, cap, p, ms);
    esp_camera_fb_return(fb);
  }

  // 4. Microphone
  micInit();
  for (int i = 0; i < 3; i++) Serial.printf("MIC rms %.1f\n", micRms());

  // 5. Wi-Fi and MQTT
  WiFi.begin("Velxio-GUEST", "");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  Serial.printf("WIFI %s\n", WiFi.status() == WL_CONNECTED ? "OK" : "FAIL");
  if (WiFi.status() == WL_CONNECTED)
    mqttPublishOnce("broker.hivemq.com", "aau-campus-test/eye/telemetry", "{\"people\":0,\"noise\":1}");

  Serial.println("EYE-TEST-DONE");
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= 15000) {
    last = millis();
    float p = -1; uint32_t ms = 0;
    if (camOk) {
      camera_fb_t* fb = esp_camera_fb_get();
      if (fb) { rgb565ToGray96(fb->buf, fb->width, fb->height, gray96); esp_camera_fb_return(fb); p = runPerson(gray96, &ms); }
    }
    Serial.printf("ALIVE %lu s, person %.2f (%u ms), mic %.1f\n", millis() / 1000, p, ms, micRms());
  }
  delay(100);
}
