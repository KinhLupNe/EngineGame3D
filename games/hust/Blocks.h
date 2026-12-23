#ifndef BLOCKS_H
#define BLOCKS_H
#include "modules/voxel/BlockSet.h"
#include <filesystem>

// Các loại khối của game này, số khớp với cột cuối trong worldMap.txt
enum Block : BlockId { STONE = 1, DIRT, GRASS, BRICK, WOOD, LEAVES, GLASS };

// Ảnh 16x16 được vẽ sẵn bằng công thức. Thư mục folder có ảnh nào thì dùng ảnh đó thay cho
// ảnh vẽ sẵn: stone.png, dirt.png, grass_top.png, grass_side.png, brick.png, wood_side.png,
// wood_top.png, leaves.png, glass.png
std::shared_ptr<const BlockSet> makeBlocks(const std::filesystem::path &folder = {});
#endif
