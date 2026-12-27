#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  int16_t x, y, z;
} Vector;

typedef struct {
  Vector last, previous;
  uint8_t quiet, cooldown;
  bool initialized, armed;
} Motion;

// Feed one sample per 20 ms. Acceleration is measured in milli-g.
bool motion_update(Motion *motion, Vector sample, bool vibrating);
