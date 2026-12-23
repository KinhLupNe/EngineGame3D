/**
 * @file Block.h
 * @brief Thông số của block
 */
#ifndef BLOCK_H
#define BLOCK_H
#include "engine/render/Color.h"

enum class BlockType : int {
  AIR = 0,
  STONE = 1,
  DIRT = 2,
  GRASS = 3,
  BRICK = 4,
  WOOD = 5,
  LEAVES = 6,
  GLASS = 7
};

// khối kín che hết thứ nằm sau nó, còn lá và kính thì không
inline bool isOpaque(BlockType type) {
  return type != BlockType::AIR && type != BlockType::LEAVES && type != BlockType::GLASS;
}

// màu trơn của một mặt khối khi không dán ảnh, mặt trên có thể khác mặt bên (ví dụ cỏ)
inline Color blockColor(BlockType type, bool topFace) {
  switch (type) {
  case BlockType::STONE:
    return {150, 152, 158};
  case BlockType::DIRT:
    return {134, 96, 67};
  case BlockType::GRASS:
    return topFace ? Color{104, 172, 62} : Color{134, 96, 67};
  case BlockType::BRICK:
    return {206, 44, 48};
  case BlockType::WOOD:
    return {112, 84, 50};
  case BlockType::LEAVES:
    return {62, 130, 44};
  case BlockType::GLASS:
    return {200, 226, 236};
  default:
    return {255, 0, 255}; // hồng chóe: quên đặt màu cho loại khối mới
  }
}
#endif
