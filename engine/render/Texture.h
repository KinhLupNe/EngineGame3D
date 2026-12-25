/**
 * @file Texture.h
 * @brief Ảnh vuông dán lên mặt, lấy màu kiểu sắc cạnh để ra chất pixel
 */
#ifndef TEXTURE_H
#define TEXTURE_H
#include "engine/render/Color.h"
#include <vector>

// Độ nghiêng của bề mặt tại một điểm trên ảnh: pháp tuyến ngả về bên phải và lên trên bao nhiêu, 127 là nằm hẳn
struct Slope {
  int8_t right = 0, up = 0;
};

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
  std::vector<std::vector<Slope>> relief; // trống là phẳng lì, không thì khớp từng mức với levels
  int size = 0;
  Kind kind = Kind::SOLID;
  bool soft = false;
  uint64_t id; // mỗi ảnh một số, bản sao thì cùng số

public:
  // texels: size x size điểm, dòng đầu là dòng trên cùng của ảnh. size phải là lũy thừa của 2.
  Texture(int size, std::vector<Texel> texels);

  // ---------------- gồ ghề ----------------
  // Mặt vẫn phẳng, chỉ có ánh sáng đổi theo từng chỗ lồi lõm nên nhìn như có gờ thật. Gọi trước khi đưa ảnh cho
  // vật nào dùng.

  // heights: mỗi điểm cao bao nhiêu, từ 0 tới 1, xếp như texels. depth: từ thấp nhất tới cao nhất bằng mấy điểm
  // của ảnh, 1 là gờ nhẹ, 4 là sâu.
  Texture &setRelief(const std::vector<float> &heights, float depth);

  // Đoán từ chính ảnh: chỗ sáng là lồi, chỗ tối là lõm. Hợp với gạch, đá, gỗ có khe sẫm.
  Texture &setReliefFromImage(float depth);

  // độ nghiêng có sẵn, ví dụ từ ảnh gồ ghề (normal map) của file mô hình
  Texture &setSlopes(std::vector<Slope> slopes);

  bool hasRelief() const { return !relief.empty(); }

  const std::vector<Slope> &getReliefLevel(int level) const { return relief[level]; }

  // Bình thường mỗi điểm trên ảnh là một ô vuông sắc cạnh, đúng chất pixel. Bật cái này thì màu và độ gồ ghề
  // chuyển mượt từ điểm này sang điểm kia, hợp với đất đá, núi non nhìn gần.
  Texture &setSoft(bool on);

  bool isSoft() const { return soft; }

  // như sample và slopeAt nhưng pha giữa bốn điểm
  Texel sampleSoft(float u, float v, int level, float &tiltRight, float &tiltUp) const;

  // cùng cách tính chỗ với sample
  Slope slopeAt(float u, float v, int level = 0) const;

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
