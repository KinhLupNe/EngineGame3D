/**
 * @file BlockSet.h
 * @brief Các loại khối mà một game dùng. Phần voxel không biết trước loại nào, game tự khai báo.
 */
#ifndef BLOCK_SET_H
#define BLOCK_SET_H
#include "engine/render/Texture.h"
#include <cstdint>
#include <memory>
#include <vector>

// số thứ tự của loại khối trong BlockSet::kinds, 0 luôn là khoảng trống
using BlockId = uint8_t;
constexpr BlockId AIR = 0;

struct BlockKind {
  // màu trơn, dùng khi BlockSet không có ảnh
  Color side;
  Color top;
  // số thứ tự ảnh trong BlockSet::textures
  uint16_t sideImage = 0;
  uint16_t topImage = 0;
  uint16_t bottomImage = 0;

  bool opaque = true;     // che hết thứ nằm sau nó, chắn được ánh đèn
  bool joinsSame = false; // hai khối cùng loại đứng sát thì bỏ vách ở giữa, như kính
};

struct BlockSet {
  std::vector<BlockKind> kinds; // kinds[0] là khoảng trống, không dùng tới
  std::shared_ptr<const std::vector<Texture>> textures; // bỏ trống thì khối có màu trơn
};
#endif
