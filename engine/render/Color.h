#ifndef COLOR_H
#define COLOR_H
#include <cstdint>

struct Color {
  uint8_t r = 255;
  uint8_t g = 255;
  uint8_t b = 255;

  bool operator==(const Color &) const = default;
};
#endif
