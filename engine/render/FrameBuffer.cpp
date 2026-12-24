#include "engine/render/FrameBuffer.h"
#include <algorithm>

FrameBuffer::FrameBuffer(int width, int height)
  : width(width), height(height), pixels(static_cast<size_t>(width) * height), matters(pixels.size(), Matter::AUTO) {
}

void FrameBuffer::clear(const Color &background) {
  std::fill(pixels.begin(), pixels.end(), Pixel(background, 0));
  std::fill(matters.begin(), matters.end(), Matter::AUTO);
}
