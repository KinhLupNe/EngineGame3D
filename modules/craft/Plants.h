/**
 * @file Plants.h
 * @brief Cây, cỏ, hoa, thông dựng bằng code
 * @detail Tán lá là rất nhiều tấm ảnh nhỏ đục lỗ rải quanh từng cụm cành, nhưng ăn sáng như một khối tròn, nên nhìn
 * bông xốp chứ không thành từng tấm phẳng (cách của Airborn, Breath of the Wild). Cỏ mọc theo cụm, mỗi cụm chung một
 * dáng, gốc sẫm hòa vào đất, ngọn sáng (cách của Ghost of Tsushima).
 */
#ifndef CRAFT_PLANTS_H
#define CRAFT_PLANTS_H
#include "modules/craft/Shapes.h"
#include <functional>

struct TreeShape {
  std::shared_ptr<Mesh> wood, leaves;
  float thick = 0.3f; // bán kính gốc, để đặt khung va chạm
};

struct TreeStyle {
  float height = 10;
  Color leaf{120, 160, 60}, tip{200, 210, 90}; // màu lá trong tán, màu lá ngoài nắng
  float spread = 0.42f;  // tán rộng bao nhiêu so với chiều cao
  float bare = 0.32f;    // thân trơ bao nhiêu phần
  int detail = 2;        // 2 là cây đứng gần, 1 là xa, 0 là rất xa
};

Pictures leafPictures();                 // vài kiểu cụm lá
Pictures barkPicture(const Color &color);

TreeShape makeTree(uint32_t seed, const TreeStyle &style, const Pictures &bark, const Pictures &leaves);

// Thông nhiều tầng cành rủ. snow: tuyết phủ bao nhiêu, từ 0 tới 1
TreeShape makePine(uint32_t seed, float height, float snow, const Pictures &bark, const Pictures &needles, int detail = 2);
Pictures needlePicture();

// ---------------- cỏ ----------------

struct Meadow {
  std::function<float(float x, float z)> ground;
  std::function<Color(float x, float z)> soil;    // màu đất ở đó, gốc cỏ nhuộm theo
  std::function<float(float x, float z)> grow;    // mọc dày cỡ nào ở đó, 0 là không mọc
  std::function<float(float x, float z)> bloom;   // hoa nhiều cỡ nào, trống là không có hoa
  Color fresh{120, 170, 60}, dry{206, 180, 90};
  float tall = 0.5f;
};

// thứ tự ảnh: 0 cỏ dày, 1 cỏ cao thưa, 2 lá rộng, 3 tới 5 là hoa
Pictures meadowPictures();

// Một mảng cỏ vuông cạnh size, góc ở (x, z), chừng count khóm. Thêm nhau được nên mỗi mảng một lưới.
std::shared_ptr<Mesh> makeMeadow(const Meadow &meadow, float x, float z, float size, int count, uint32_t seed, const Pictures &pictures);

// Gió: đẩy ngọn cỏ nghiêng đi, gốc đứng yên. still: lưới lúc lặng gió.
void blowMeadow(Mesh &mesh, const Mesh &still, float clock, float strength);

// Ống cong đi qua các điểm, mặt mượt: thân cây, rễ, dây leo
void addLimb(Mesh &mesh, const std::vector<Vec3> &points, const std::vector<float> &radii, int sides, float tile, const Color &color);
#endif
