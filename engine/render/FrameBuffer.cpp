#include "engine/render/FrameBuffer.h"
#include <algorithm>

static const float FARTHEST = 100.0f;

FrameBuffer::FrameBuffer(int width, int height)
  : width(width), height(height),
    depths(static_cast<size_t>(width) * height, FARTHEST),
    pixels(static_cast<size_t>(width) * height) {
}

void FrameBuffer::clear(const Color &background) {
  std::fill(depths.begin(), depths.end(), FARTHEST);
  std::fill(pixels.begin(), pixels.end(), Pixel(background, 0));
}
