/**
 * @file Plants.h
 * @brief Cây, bụi cỏ, bông hoa dựng bằng code
 * @detail Tán lá là nhiều tấm ảnh đục lỗ xoay đủ hướng, nắng lọt qua kẽ lá xuống đất. Một lưới cây dùng cho
 * nhiều Model được, xoay và phóng to nhỏ khác nhau là thành cả khu rừng.
 */
#ifndef CRAFT_PLANTS_H
#define CRAFT_PLANTS_H
#include "modules/craft/Shapes.h"

Texture paintLeaves(uint32_t seed = 77);  // tấm lá rời, màu trắng xám để nhuộm bằng màu tam giác
Texture paintGrass(uint32_t seed = 5);    // một khóm cỏ, gốc ở mép dưới
Texture paintBark(const Color &color, uint32_t seed = 3); // vỏ cây, có gờ sần

struct TreeShape {
  std::shared_ptr<Mesh> wood, leaves;
  float thick = 0.3f; // bán kính gốc, để đặt khung va chạm
};

// height: từ gốc tới ngọn. leaf: màu lá, mỗi chùm đậm nhạt khác nhau một chút.
TreeShape makeTree(uint32_t seed, float height, const Color &leaf, const Pictures &bark, const Pictures &leafPicture);

// Thêm một chùm lá quanh center. Ăn sáng như một khối tròn chứ không như những tấm phẳng.
void addLeaves(Mesh &mesh, const Vec3 &center, float radius, int count, const Color &color, Dice &dice);

// Thêm một khóm cỏ mọc ở foot: ba tấm đứng cắt nhau
void addTuft(Mesh &mesh, const Vec3 &foot, float width, float height, float turn, const Color &color);
#endif
