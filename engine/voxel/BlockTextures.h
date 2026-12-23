#ifndef BLOCK_TEXTURES_H
#define BLOCK_TEXTURES_H
#include "engine/render/Texture.h"
#include "engine/voxel/Block.h"
#include <filesystem>
#include <memory>
#include <vector>

// Ảnh 16x16 cho mọi loại khối, vẽ sẵn bằng công thức.
// Thư mục folder có ảnh nào thì dùng ảnh đó thay cho ảnh vẽ sẵn: stone.png, dirt.png,
// grass_top.png, grass_side.png, brick.png, wood_side.png, wood_top.png, leaves.png, glass.png
std::shared_ptr<const std::vector<Texture>>
makeBlockTextures(const std::filesystem::path &folder = {});

// Số thứ tự ảnh của một mặt khối. up: 1 là mặt trên, -1 là mặt dưới, 0 là mặt bên.
uint16_t blockTexture(BlockType type, int up);
#endif
