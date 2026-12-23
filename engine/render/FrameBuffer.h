/**
 * @file FrameBuffer.h
 * @brief Khung ảnh màu mà engine vẽ vào. Cửa sổ và terminal chỉ việc đọc ra rồi hiện.
 * @detail dòng y = 0 nằm dưới cùng
 */
#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H
#include "engine/render/Color.h"
#include <vector>

// Thứ tự b, g, r đúng kiểu ảnh của Windows nên cửa sổ dùng thẳng, khỏi đổi.
struct Pixel {
  uint8_t b = 0;
  uint8_t g = 0;
  uint8_t r = 0;
  uint8_t light = 0; // 0: nền, 1-255: độ sáng, dùng cho chế độ ký tự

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
  std::vector<float> depths;
  std::vector<Pixel> pixels;

public:
  FrameBuffer() = default;

  FrameBuffer(int width, int height);

  // xóa cả khung về màu nền
  void clear(const Color &background);

  // tô một điểm nếu nó gần hơn điểm đang có, z từ 0 (gần) tới 1 (xa)
  void plot(int x, int y, float z, const Pixel &pixel) {
    const size_t i = static_cast<size_t>(y) * width + x;
    if (z < depths[i]) {
      depths[i] = z;
      pixels[i] = pixel;
    }
  }

  const Pixel &at(int x, int y) const {
    return pixels[static_cast<size_t>(y) * width + x];
  }

  const std::vector<Pixel> &getPixels() const { return pixels; }

  int getWidth() const { return width; }

  int getHeight() const { return height; }
};
#endif
