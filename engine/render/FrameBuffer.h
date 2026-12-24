/**
 * @file FrameBuffer.h
 * @brief Khung ảnh màu mà engine vẽ vào. Cửa sổ và terminal chỉ việc đọc ra rồi hiện.
 * @detail dòng y = 0 nằm dưới cùng
 */
#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H
#include "engine/render/Color.h"
#include "engine/render/Matter.h"
#include <string>
#include <utility>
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

// Dòng chữ để nguyên dạng chữ: terminal in bằng ký tự của chính nó, cửa sổ đồ họa viết bằng phông của Windows.
// y là giữa dòng, đếm từ góc trên trái. x là mép trái, chính giữa hay mép phải của chữ, tùy anchor là 0, 0.5 hay 1.
struct Caption {
  int x = 0, y = 0;
  std::u32string text;
  Color color;
  float anchor = 0;
  bool status = false; // dòng trạng thái của engine: tốc độ, F1, F2, F6

  bool operator==(const Caption &) const = default;
};

class FrameBuffer {
private:
  bool wantsCaptions = false;
  std::vector<Caption> captions;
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

  // Bật thì chữ nhỏ của Canvas không tô thành điểm ảnh mà gom vào đây. Dùng khi khung hình ít điểm ảnh: chữ tô
  // bằng điểm ảnh lúc đó to choán hết hình, còn ghép từ ký tự thì không ai đọc nổi. Gọi trước mỗi lần vẽ chữ,
  // nó xóa luôn chữ cũ.
  void startCaptions(bool wanted) {
    wantsCaptions = wanted;
    captions.clear();
  }

  bool takesCaptions() const { return wantsCaptions; }

  void addCaption(Caption caption) { captions.push_back(std::move(caption)); }

  const std::vector<Caption> &getCaptions() const { return captions; }

  int getWidth() const { return width; }

  int getHeight() const { return height; }
};
#endif
