#include "engine/voxel/BlockTextures.h"
#include "engine/platform/ImageFile.h"
#include <algorithm>
#include <cstdlib>

enum BlockImage : uint16_t {
  STONE, DIRT, GRASS_TOP, GRASS_SIDE, BRICK, WOOD_SIDE, WOOD_TOP, LEAVES, GLASS, IMAGE_COUNT
};

static const char *const NAMES[IMAGE_COUNT] = {"stone",     "dirt",     "grass_top",
                                               "grass_side", "brick",    "wood_side",
                                               "wood_top",  "leaves",   "glass"};
static const int SIZE = 16;

uint16_t blockTexture(BlockType type, int up) {
  switch (type) {
  case BlockType::DIRT:
    return DIRT;
  case BlockType::GRASS:
    return up > 0 ? GRASS_TOP : up < 0 ? DIRT : GRASS_SIDE;
  case BlockType::BRICK:
    return BRICK;
  case BlockType::WOOD:
    return up == 0 ? WOOD_SIDE : WOOD_TOP;
  case BlockType::LEAVES:
    return LEAVES;
  case BlockType::GLASS:
    return GLASS;
  default:
    return STONE;
  }
}

// số ngẫu nhiên từ -1 tới 1 nhưng luôn như nhau với cùng x, y, seed
static float noise(int x, int y, int seed) {
  uint32_t h = x * 374761393u + y * 668265263u + seed * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 1023) / 511.5f - 1;
}

static Texel lighter(int r, int g, int b, float amount) {
  const auto channel = [&](int c) {
    return static_cast<uint8_t>(std::clamp(static_cast<int>(c + amount), 0, 255));
  };
  return {{channel(r), channel(g), channel(b)}, 255};
}

// màu tại điểm (x, y), y = 0 là dòng trên cùng
static Texel paint(int image, int x, int y) {
  const float grain = noise(x, y, image);
  switch (image) {
  case STONE: // hạt mịn cộng với các mảng sẫm nhạt lớn
    return lighter(142, 144, 150, grain * 9 + noise(x / 4, y / 3, 50) * 13);
  case DIRT:
    return lighter(134, 96, 67, grain * 15 + (noise(x / 2, y / 2, 51) > 0.6f ? -16 : 0));
  case GRASS_TOP:
    return lighter(98, 164, 58, grain * 18);
  case GRASS_SIDE: // cỏ rủ xuống mỗi cột dài ngắn khác nhau
    return y < 3 + (noise(x, 0, 52) > 0) + (noise(x, 1, 52) > 0.4f) ? paint(GRASS_TOP, x, y)
                                                                    : paint(DIRT, x, y);
  case BRICK: { // hàng gạch cao 4, hàng dưới lệch nửa viên so với hàng trên
    const int row = y / 4, shifted = x + (row % 2) * 4;
    if (y % 4 == 3 || shifted % 8 == 7)
      return lighter(172, 150, 138, grain * 8);
    return lighter(190, 48, 46, grain * 8 + noise((shifted / 8) % 2, row, 53) * 18);
  }
  case WOOD_SIDE: // thớ gỗ chạy dọc
    return lighter(110, 82, 48, noise(x, 0, 54) * 18 + noise(x, y / 5, 55) * 9);
  case WOOD_TOP: { // vòng năm
    const int ring = (std::max)(std::abs(2 * x - 15), std::abs(2 * y - 15)) / 2;
    if (ring == 7)
      return paint(WOOD_SIDE, x, y);
    return lighter(172, 134, 82, (ring % 2 ? -22 : 8) + grain * 6);
  }
  case LEAVES:
    if (noise(x, y, 56) > 0.45f)
      return {{0, 0, 0}, 0};
    return lighter(58, 122, 42, grain * 24);
  default: { // GLASS: viền sáng, giữa gần như trong veo, một vệt loáng chéo
    if (x == 0 || y == 0 || x == 15 || y == 15)
      return {{214, 236, 244}, 230};
    const int diagonal = x + y;
    return {{196, 228, 242}, static_cast<uint8_t>(diagonal == 10 || diagonal == 11 ? 130 : 46)};
  }
  }
}

std::shared_ptr<const std::vector<Texture>>
makeBlockTextures(const std::filesystem::path &folder) {
  auto textures = std::make_shared<std::vector<Texture>>();
  for (int image = 0; image < IMAGE_COUNT; image++) {
    const std::filesystem::path file = folder / (std::string(NAMES[image]) + ".png");
    if (!folder.empty() && std::filesystem::exists(file)) {
      textures->push_back(loadTexture(file));
      continue;
    }
    std::vector<Texel> texels;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++)
        texels.push_back(paint(image, x, y));
    textures->emplace_back(SIZE, std::move(texels));
  }
  return textures;
}
