// -------------------
// Dense Model Results:
//  MAE      : 5.52 mg/dL
//  RMSE     : 7.88 mg/dL
//  MAPE     : 3.21%
//  Accuracy : 96.79%

#include "dense_bgl_model.h"
#include <Chirale_TensorFlowLite.h>
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/schema/schema_generated.h"

constexpr int kArenaSize = 20 * 1024;
static uint8_t tensor_arena[kArenaSize];

static const tflite::Model*        model       = nullptr;
static tflite::MicroInterpreter*   interpreter = nullptr;
static TfLiteTensor*               input       = nullptr;
static TfLiteTensor*               output      = nullptr;

static tflite::MicroMutableOpResolver<6> resolver;

void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println("==============================");
  Serial.println("  Dense BGL Model Loader");
  Serial.println("==============================");
  Serial.printf("Model size: %u bytes (%.1f KB)\n",
                dense_model_len, dense_model_len / 1024.0f);

  model = tflite::GetModel(dense_model_data);
  if (model->version() != TFLITE_SCHEMA_VERSION) {
    Serial.println("FATAL: Schema version mismatch!");
    while (true) {}
  }
  Serial.println("[OK] Model loaded from flash.");

  resolver.AddFullyConnected();
  resolver.AddRelu();
  resolver.AddReshape();
  resolver.AddShape();
  resolver.AddStridedSlice();
  resolver.AddPack();
  Serial.println("[OK] Ops registered.");

  static tflite::MicroInterpreter static_interpreter(
      model, resolver, tensor_arena, kArenaSize);
  interpreter = &static_interpreter;

  if (interpreter->AllocateTensors() != kTfLiteOk) {
    Serial.println("FATAL: AllocateTensors() failed!");
    Serial.println("Try increasing kArenaSize.");
    while (true) {}
  }
  Serial.println("[OK] Tensors allocated.");

  input  = interpreter->input(0);
  output = interpreter->output(0);

  Serial.print("[OK] Input  shape: [");
  for (int i = 0; i < input->dims->size; i++) {
    Serial.print(input->dims->data[i]);
    if (i < input->dims->size - 1) Serial.print(", ");
  }
  Serial.println("]");

  Serial.print("[OK] Output shape: [");
  for (int i = 0; i < output->dims->size; i++) {
    Serial.print(output->dims->data[i]);
    if (i < output->dims->size - 1) Serial.print(", ");
  }
  Serial.println("]");

  Serial.printf("[OK] Arena used: %u / %d bytes\n",
                interpreter->arena_used_bytes(), kArenaSize);

  Serial.println("==============================");
  Serial.println("  Model ready. loop() idle.");
  Serial.println("==============================");
}
void loop() {
  // direct input tensor byte by byte
  float dummy_val = 0.3f;
  for (int i = 0; i < 24; i++) {
    input->data.f[i] = dummy_val;
  }

  Serial.printf("Input[0]: %.4f\n", input->data.f[0]);
  Serial.printf("Input[23]: %.4f\n", input->data.f[23]);

  // Run inference
  TfLiteStatus invoke_status = interpreter->Invoke();
  Serial.printf("Invoke status: %d\n", invoke_status);  // 0 = OK

  float scaled_output = output->data.f[0];
  Serial.printf("Raw scaled output: %.6f\n", scaled_output);

  if (isnan(scaled_output) || isinf(scaled_output)) {
    Serial.println("Output is nan/inf — clamping to 0.3");
    scaled_output = 0.3f;
  }

  if (scaled_output < 0.0f) scaled_output = 0.0f;
  if (scaled_output > 1.0f) scaled_output = 1.0f;

  float bgl_predicted = scaled_output * (400.0f - 47.0f) + 47.0f;
  Serial.printf("Predicted BGL: %.2f mg/dL\n", bgl_predicted);
  Serial.println("------------------------------");

  delay(3000);
}