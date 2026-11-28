// Velxio test: TFLite Micro person detection (96x96 grayscale, int8) and its speed in the emulator.
// Needs the library Chirale_TensorFLowLite (Library Manager -> Add to project)
// and model.h with the model as a C array (see README.md).
#include <Chirale_TensorFlowLite.h>
#include "model.h"
#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"

const int kArenaSize = 200 * 1024;  // about 83 KB is actually used
uint8_t* arena;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("TFLM-TEST-START");
  arena = (uint8_t*)heap_caps_aligned_alloc(16, kArenaSize, MALLOC_CAP_SPIRAM);
  const tflite::Model* model = tflite::GetModel(g_model);
  static tflite::AllOpsResolver resolver;
  static tflite::MicroInterpreter interp(model, resolver, arena, kArenaSize);
  if (interp.AllocateTensors() != kTfLiteOk) { Serial.println("ALLOC FAIL"); return; }
  TfLiteTensor* in = interp.input(0);
  Serial.printf("input dims %d x %d x %d, arena used %u\n",
                in->dims->data[1], in->dims->data[2], in->dims->data[3], (unsigned)interp.arena_used_bytes());
  for (int run = 0; run < 3; run++) {
    // Synthetic input, replace with a 96x96 grayscale camera crop
    for (int i = 0; i < in->bytes; i++) in->data.int8[i] = (int8_t)((i * 31 + run * 7) & 0x7f);
    uint32_t t = millis();
    TfLiteStatus s = interp.Invoke();
    uint32_t dt = millis() - t;
    TfLiteTensor* out = interp.output(0);
    // Output order of this model: [no_person, person]
    Serial.printf("INFER %d status %d in %u ms, scores %d %d\n", run, (int)s, dt, out->data.int8[0], out->data.int8[1]);
  }
  Serial.println("TFLM-TEST-DONE");
}

void loop() { delay(1000); }
