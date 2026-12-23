/**
 * @file Image.h
 * @brief Ảnh phẳng để vẽ lên màn hình, kích thước bất kỳ. Dán lên vật 3D thì dùng Texture.
 */
#ifndef IMAGE_H
#define IMAGE_H
#include "engine/render/Texture.h"
#include <stdexcept>
#include <vector>

class Image {
private:
  int width = 0, height = 0;
  std::vector<Texel> texels; // dòng đầu là dòng trên cùng

public:
  Image() = default;

  Image(int width, int height, std::vector<Texel> texels)
    : width(width), height(height), texels(std::move(texels)) {
    if (width <= 0 || height <= 0 || this->texels.size() != static_cast<size_t>(width) * height)
      throw std::invalid_argument("Image size does not match its pixels");
  }

  int getWidth() const { return width; }

  int getHeight() const { return height; }

  const Texel &at(int x, int y) const { return texels[static_cast<size_t>(y) * width + x]; }
};
#endif
