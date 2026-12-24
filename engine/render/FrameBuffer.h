/**
 * @file FrameBuffer.h
 * @brief Khung ảnh màu mà engine vẽ vào. Cửa sổ và terminal chỉ việc đọc ra rồi hiện.
 * @detail dòng y = 0 nằm dưới cùng
 */
#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H
#include "engine/render/Color.h"
#include "engine/render/Matter.h"
#include <vector>

// Thứ tự b, g, r đúng kiểu ảnh của Windows nên cửa sổ dùng thẳng, khỏi đổi.
struct Pixel {
  uint8_t b = 0;
  uint8_t g = 0;
  uint8_t r = 0;
  uint8_t light = 0; // 0: nền, 1-255: độ sáng

  Pixel() = default;

  Pixel(const Color &color, uint8_t light)
    : b(color.b), g(color.g), r(color.r), light(light) {
  }

  Color color() const { return {r, g, b}; }

  bool operator==(const Pixel &) const = default;
};

class FrameBuffer {
private:
  int width = 0;
  int height = 0;
  std::vector<Pixel> pixels;
  std::vector<Matter> matters;

public:
  FrameBuffer() = default;

  FrameBuffer(int width, int height);

  // xóa cả khung về màu nền
  void clear(const Color &background);

  void set(int x, int y, const Pixel &pixel) {
    pixels[static_cast<size_t>(y) * width + x] = pixel;
  }

  const Pixel &at(int x, int y) const {
    return pixels[static_cast<size_t>(y) * width + x];
  }

  // Điểm này là đá, gỗ hay kính... Chỉ có khi Render::setMatters(true), không thì đều là AUTO.
  Matter matterAt(int x, int y) const { return matters[static_cast<size_t>(y) * width + x]; }

  void setMatter(int x, int y, Matter matter) { matters[static_cast<size_t>(y) * width + x] = matter; }

  const std::vector<Pixel> &getPixels() const { return pixels; }

  int getWidth() const { return width; }

  int getHeight() const { return height; }
};
#endif
