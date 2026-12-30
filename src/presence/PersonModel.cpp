#include "../gen/profile.h"
#if HAS_PRESENCE

#include "PersonModel.h"

#include <esp_heap_caps.h>

#include "person_detect_model_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"

namespace PersonModel {

static constexpr size_t ARENA_SIZE = 160 * 1024;
static constexpr int PERSON = 1;   // output 0 is "no person"
static tflite::MicroInterpreter* interpreter = nullptr;

bool begin() {
  const tflite::Model* model = tflite::GetModel(g_person_detect_model_data);
  if (model->version() != TFLITE_SCHEMA_VERSION) return false;

  uint8_t* arena = (uint8_t*)heap_caps_malloc(ARENA_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!arena) return false;

  static tflite::MicroMutableOpResolver<5> ops;
  ops.AddAveragePool2D();
  ops.AddConv2D();
  ops.AddDepthwiseConv2D();
  ops.AddReshape();
  ops.AddSoftmax();

  static tflite::MicroInterpreter instance(model, ops, arena, ARENA_SIZE);
  if (instance.AllocateTensors() != kTfLiteOk) return false;
  interpreter = &instance;
  return true;
}

int8_t* input() { return interpreter->input(0)->data.int8; }

float score() {
  if (interpreter->Invoke() != kTfLiteOk) return -1;
  const TfLiteTensor* out = interpreter->output(0);
  return (out->data.int8[PERSON] - out->params.zero_point) * out->params.scale;
}

}  // namespace PersonModel

#endif
