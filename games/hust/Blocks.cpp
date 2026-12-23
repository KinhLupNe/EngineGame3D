#include "games/hust/Blocks.h"
#include "engine/platform/ImageFile.h"
#include <algorithm>
#include <cstdlib>

enum BlockImage {
  STONE_IMAGE, DIRT_IMAGE, GRASS_TOP_IMAGE, GRASS_SIDE_IMAGE, BRICK_IMAGE, WOOD_SIDE_IMAGE,
  WOOD_TOP_IMAGE, LEAVES_IMAGE, GLASS_IMAGE, IMAGE_COUNT
};

static const char *const NAMES[IMAGE_COUNT] = {"stone",     "dirt",     "grass_top",
                                               "grass_side", "brick",    "wood_side",
                                               "wood_top",  "leaves",   "glass"};
static const int SIZE = 16;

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
  case STONE_IMAGE: // hạt mịn cộng với các mảng sẫm nhạt lớn
    return lighter(142, 144, 150, grain * 9 + noise(x / 4, y / 3, 50) * 13);
  case DIRT_IMAGE:
    return lighter(134, 96, 67, grain * 15 + (noise(x / 2, y / 2, 51) > 0.6f ? -16 : 0));
  case GRASS_TOP_IMAGE:
    return lighter(98, 164, 58, grain * 18);
  case GRASS_SIDE_IMAGE: // cỏ rủ xuống mỗi cột dài ngắn khác nhau
    return y < 3 + (noise(x, 0, 52) > 0) + (noise(x, 1, 52) > 0.4f) ? paint(GRASS_TOP_IMAGE, x, y)
                                                                    : paint(DIRT_IMAGE, x, y);
  case BRICK_IMAGE: { // hàng gạch cao 4, hàng dưới lệch nửa viên so với hàng trên
    const int row = y / 4, shifted = x + (row % 2) * 4;
    if (y % 4 == 3 || shifted % 8 == 7)
      return lighter(172, 150, 138, grain * 8);
    return lighter(190, 48, 46, grain * 8 + noise((shifted / 8) % 2, row, 53) * 18);
  }
  case WOOD_SIDE_IMAGE: // thớ gỗ chạy dọc
    return lighter(110, 82, 48, noise(x, 0, 54) * 18 + noise(x, y / 5, 55) * 9);
  case WOOD_TOP_IMAGE: { // vòng năm
    const int ring = (std::max)(std::abs(2 * x - 15), std::abs(2 * y - 15)) / 2;
    if (ring == 7)
      return paint(WOOD_SIDE_IMAGE, x, y);
    return lighter(172, 134, 82, (ring % 2 ? -22 : 8) + grain * 6);
  }
  case LEAVES_IMAGE:
    if (noise(x, y, 56) > 0.45f)
      return {{0, 0, 0}, 0};
    return lighter(58, 122, 42, grain * 24);
  default: { // kính: viền sáng, giữa gần như trong veo, một vệt loáng chéo
    if (x == 0 || y == 0 || x == 15 || y == 15)
      return {{214, 236, 244}, 230};
    const int diagonal = x + y;
    return {{196, 228, 242}, static_cast<uint8_t>(diagonal == 10 || diagonal == 11 ? 130 : 46)};
  }
  }
}

static std::shared_ptr<const std::vector<Texture>>
makeTextures(const std::filesystem::path &folder) {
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

std::shared_ptr<const BlockSet> makeBlocks(const std::filesystem::path &folder) {
  auto set = std::make_shared<BlockSet>();
  set->textures = makeTextures(folder);
  set->kinds.resize(GLASS + 1);
  const auto define = [&](Block block, uint16_t side, uint16_t top, uint16_t bottom) {
    BlockKind &kind = set->kinds[block];
    kind.sideImage = side;
    kind.topImage = top;
    kind.bottomImage = bottom;
    return &kind;
  };
  define(STONE, STONE_IMAGE, STONE_IMAGE, STONE_IMAGE);
  define(DIRT, DIRT_IMAGE, DIRT_IMAGE, DIRT_IMAGE);
  define(GRASS, GRASS_SIDE_IMAGE, GRASS_TOP_IMAGE, DIRT_IMAGE);
  define(BRICK, BRICK_IMAGE, BRICK_IMAGE, BRICK_IMAGE);
  define(WOOD, WOOD_SIDE_IMAGE, WOOD_TOP_IMAGE, WOOD_TOP_IMAGE);
  define(LEAVES, LEAVES_IMAGE, LEAVES_IMAGE, LEAVES_IMAGE)->opaque = false;
  BlockKind *glass = define(GLASS, GLASS_IMAGE, GLASS_IMAGE, GLASS_IMAGE);
  glass->opaque = false;
  glass->joinsSame = true;
  return set;
}
