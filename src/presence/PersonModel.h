#ifndef PERSON_MODEL_H
#define PERSON_MODEL_H

#include <cstdint>

// TensorFlow's person detection model: is there a person in this picture?
namespace PersonModel {
constexpr int SIZE = 96;   // input is SIZE x SIZE grey pixels

bool begin();
int8_t* input();           // write each pixel as grey - 128
float score();             // 0..1, or -1 if the model failed
}

#endif
