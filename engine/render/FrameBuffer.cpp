#include "engine/render/FrameBuffer.h"
#include <algorithm>

FrameBuffer::FrameBuffer(int width, int height)
  : width(width), height(height), pixels(static_cast<size_t>(width) * height) {
}

void FrameBuffer::clear(const Color &background) {
  std::fill(pixels.begin(), pixels.end(), Pixel(background, 0));
}
