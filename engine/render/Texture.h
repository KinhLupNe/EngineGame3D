/**
 * @file Texture.h
 * @brief Ảnh vuông dán lên mặt, lấy màu kiểu sắc cạnh để ra chất pixel
 */
#ifndef TEXTURE_H
#define TEXTURE_H
#include "engine/render/Color.h"
#include <vector>

struct Texel {
  Color color;
  uint8_t alpha = 255; // 0 là trong suốt hoàn toàn
};

class Texture {
public:
  enum class Kind {
    SOLID,      // kín hết
    CUTOUT,     // chỗ có chỗ thủng, như lá cây
    TRANSLUCENT // nhìn xuyên qua được, như kính
  };

private:
  // Ảnh gốc rồi tới các bản thu nhỏ một nửa dần. Mặt ở xa dùng bản nhỏ,
  // không thì mỗi điểm ảnh vớ đại một chấm trên ảnh gốc, nhìn lấp lánh như cát.
  std::vector<std::vector<Texel>> levels;
  int size = 0;
  Kind kind = Kind::SOLID;
  uint64_t id; // mỗi ảnh một số, bản sao thì cùng số

public:
  // texels: size x size điểm, dòng đầu là dòng trên cùng của ảnh. size phải là lũy thừa của 2.
  Texture(int size, std::vector<Texel> texels);

  // u sang phải, v lên trên, từ 0 tới 1 là hết một ảnh, quá nữa thì lặp lại
  const Texel &sample(float u, float v, int level = 0) const;

  int getSize() const { return size; }

  // ảnh gốc, dòng đầu là dòng trên cùng
  const std::vector<Texel> &getTexels() const { return levels[0]; }

  // bản thu nhỏ thứ level, 0 là ảnh gốc
  const std::vector<Texel> &getLevel(int level) const { return levels[level]; }

  // Không ảnh nào khác trùng số này, kể cả ảnh đã hủy từng nằm ở cùng địa chỉ
  uint64_t getId() const { return id; }

  int getLevelCount() const { return static_cast<int>(levels.size()); }

  Kind getKind() const { return kind; }

  // màu trung bình của cả ảnh
  const Color &getAverage() const { return levels.back()[0].color; }
};
#endif
