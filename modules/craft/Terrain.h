/**
 * @file Terrain.h
 * @brief Mặt đất từ một hàm độ cao: đồi, núi bị bào mòn, khe đá xếp bậc
 * @detail Lưới chỉ cần thưa. Màu đất, vệt mòn, khe nứt, sỏi đá được vẽ sẵn lên một tấm ảnh riêng cho từng ô đất,
 * kèm độ gồ ghề lấy từ chính hàm độ cao, nên nhìn chi tiết hơn số tam giác rất nhiều.
 *   LandSpec land;
 *   land.height = [](float x, float z) { return 40 * Land::ridged(x / 200, z / 200, 6, 1); };
 *   land.paint = [](const LandPoint &p) { return p.normal.y > 0.8f ? GRASS : ROCK; };
 *   for (LandChunk &chunk : buildLand(land)) ...
 */
#ifndef CRAFT_TERRAIN_H
#define CRAFT_TERRAIN_H
#include "modules/craft/Shapes.h"
#include <functional>
#include <vector>

namespace Land {
// nhiễu mượt từ 0 tới 1
float noise(float x, float z, uint32_t seed);

// nhiều tầng chồng lên nhau, khoảng 0 tới 1
float layered(float x, float z, int octaves, uint32_t seed);

// Sống núi nhọn: chỗ nhiễu đi qua số giữa thì dựng thành gờ. Khoảng 0 tới 1.
float ridged(float x, float z, int octaves, uint32_t seed);

// Núi bị nước bào: chỗ đã dốc thì bớt chi tiết đi, nên sườn thoai thoải mà đỉnh vẫn gãy khúc (Inigo Quilez, More Noise)
float eroded(float x, float z, int octaves, uint32_t seed);

// Xếp độ cao thành bậc như vách đá trầm tích. sharp: 0 là như cũ, 1 là bậc vuông.
float terraced(float height, float step, float sharp);

// Chia mặt phẳng thành các ô ngẫu nhiên, trả về khoảng cách tới tâm gần nhất. number: ô nào.
float cells(float x, float z, uint32_t seed, uint32_t &number, float *toEdge = nullptr);

uint32_t scramble(uint32_t number);
inline float chance(uint32_t number) { return (scramble(number) & 0xFFFFFF) / 16777215.0f; }
} // namespace Land

struct LandPoint {
  float x, y, z;
  Vec3 normal;  // của mặt đất ở mức chi tiết của ảnh
  float hollow; // lõm xuống so với chung quanh thì dương, gồ lên thì âm, khoảng -1 tới 1
};

struct LandSpec {
  std::function<float(float x, float z)> height;
  std::function<float(float x, float z)> detail; // chỉ để vẽ gồ ghề, không đổi lưới. Trống là không có.
  std::function<Color(const LandPoint &)> paint;
  float left = 0, near = 0, width = 100, deep = 100; // từ góc (left, near) sang +x, +z
  float chunk = 24, cell = 2;                        // mỗi ô đất rộng bao nhiêu, mỗi mắt lưới rộng bao nhiêu
  int pixels = 128;                                  // ảnh của mỗi ô đất, lũy thừa của 2
  float bump = 1;                                    // gồ ghề mạnh cỡ nào
  // Vách dựng đứng mà dán ảnh nhìn từ trên xuống thì ảnh bị kéo nhòe. Chỗ dốc hơn cliffSlope (y của pháp tuyến) dán
  // tấm này theo chiều đứng: rộng cliffWide mét, cao cliffTall mét thì lặp lại. Trống là không dùng.
  Pictures cliff;
  float cliffSlope = 0.6f, cliffWide = 24, cliffTall = 24;
  float skirt = 0;                                   // rủ mép xuống bấy nhiêu mét, để hai lưới thưa dày khác nhau khỏi hở
  std::function<bool(const Vec3 &center, float reach)> keep; // ô nào khỏi dựng thì trả về false
};

struct LandChunk {
  std::shared_ptr<Mesh> mesh;
  Vec3 center;
};

std::vector<LandChunk> buildLand(const LandSpec &spec);

// Tảng đá bị đẽo bởi nhiều mặt phẳng, dán ảnh đá sần. size: bề ngang trung bình.
std::shared_ptr<Mesh> makeBoulder(uint32_t seed, const Vec3 &size, const Pictures &stone, const Color &color, const Color &moss = {0, 0, 0});

// Vách đá nhiều lớp nằm ngang, có gờ, có rãnh nứt dọc. layers: màu từng lớp từ dưới lên, ledge: phủ gì trên mặt gờ.
Texture paintCliff(uint32_t seed, const std::vector<Color> &layers, const Color &ledge, float cover);

Texture paintRock(uint32_t seed = 1); // đá xám nhạt có vết nứt, để nhuộm bằng màu khác
#endif
