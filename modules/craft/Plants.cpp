#include "modules/craft/Plants.h"
#include <cmath>

static const float PI = 3.14159265f;

// Tấm ảnh hai mặt. normalOf(góc, là mặt sau) trả về hướng để tính sáng.
template <typename Fn>
static void addSheet(Mesh &mesh, const Vec3 (&corners)[4], const Color &color, Fn normalOf) {
  static const Vec2 UV[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  for (const bool back : {false, true}) {
    const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
    for (const Vec3 &place : corners)
      mesh.vertices.emplace_back(place, normalOf(place, back));
    for (const int k : {0, 1, 2, 0, 2, 3}) {
      const int corner = back ? (4 - k) % 4 : k;
      mesh.indices.push_back(first + corner);
      mesh.cornerUVs.push_back(UV[corner]);
    }
    mesh.triangleColors.insert(mesh.triangleColors.end(), 2, color);
  }
}

void addLeaves(Mesh &mesh, const Vec3 &center, float radius, int count, const Color &color, Dice &dice) {
  const Color tone = shade(color, dice.between(0.8f, 1.05f));
  for (int i = 0; i < count; i++) {
    const Quat turn = Quat::around(Vec3(0, 1, 0), dice.between(0, 2 * PI)) * Quat::around(Vec3(1, 0, 0), dice.between(-1.1f, 1.1f));
    const Vec3 middle = center + Vec3(dice.between(-0.4f, 0.4f), dice.between(-0.3f, 0.35f), dice.between(-0.4f, 0.4f)) * radius;
    const float half = radius * dice.between(0.75f, 1.0f);
    Vec3 corners[4];
    static const float SIDES[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int k = 0; k < 4; k++)
      corners[k] = middle + turn.rotate(Vec3(SIDES[k][0], SIDES[k][1], 0)) * half;
    addSheet(mesh, corners, tone, [&](const Vec3 &place, bool back) { return ((place - center).normalize() * 0.6f + Vec3(0, back ? -0.35f : 1, 0)).normalize(); });
  }
}

void addTuft(Mesh &mesh, const Vec3 &foot, float width, float height, float turn, const Color &color) {
  for (int i = 0; i < 3; i++) {
    const float angle = turn + i * PI / 3;
    const Vec3 side = Vec3(std::cos(angle), 0, std::sin(angle)) * (width / 2), up(0, height, 0);
    const Vec3 corners[4] = {foot - side, foot + side, foot + side + up, foot - side + up};
    addSheet(mesh, corners, color, [](const Vec3 &, bool) { return Vec3(0, 1, 0); }); // sáng như mặt đất dưới nó
  }
}

TreeShape makeTree(uint32_t seed, float height, const Color &leaf, const Pictures &bark, const Pictures &leafPicture) {
  Dice dice(seed);
  TreeShape tree;
  tree.thick = height * 0.045f;
  Builder wood;
  wood.tile = 1.4f;
  Mesh leaves;
  leaves.smooth = true;
  leaves.textures = leafPicture;

  // rễ phình ra ở gốc, thân hơi nghiêng
  const Quat lean = Quat::around(Vec3(dice.between(-1, 1), 0, dice.between(-1, 1)).normalize(), dice.between(0.02f, 0.09f));
  const float trunk = height * 0.62f;
  wood.tube(Vec3(0, -0.4f, 0), tree.thick * 1.9f, tree.thick, 0.4f + height * 0.07f, 9, lean);
  wood.tube(lean.rotate(Vec3(0, height * 0.06f, 0)), tree.thick, tree.thick * 0.5f, trunk, 9, lean);
  const Vec3 top = lean.rotate(Vec3(0, height * 0.06f + trunk, 0));
  const float spread = height * 0.17f, start = dice.between(0, 2 * PI);
  const int branches = 4;
  for (int i = 0; i < branches; i++) {
    const float angle = start + i * 2 * PI / branches + dice.between(-0.3f, 0.3f), slant = dice.between(0.7f, 1.0f);
    const Vec3 from = lean.rotate(Vec3(0, height * dice.between(0.42f, 0.58f), 0));
    const Quat turn = Quat::around(Vec3(std::cos(angle), 0, -std::sin(angle)), slant);
    const float length = spread * dice.between(1.3f, 1.7f);
    wood.tube(from, tree.thick * 0.42f, tree.thick * 0.16f, length, 6, turn);
    addLeaves(leaves, from + turn.rotate(Vec3(0, length, 0)), spread * dice.between(0.85f, 1.1f), 6, leaf, dice);
  }
  addLeaves(leaves, top + Vec3(0, spread * 0.5f, 0), spread * 1.2f, 8, leaf, dice);
  tree.wood = wood.build(bark, false);
  tree.leaves = std::make_shared<Mesh>(std::move(leaves));
  return tree;
}

Texture paintLeaves(uint32_t seed) {
  const int size = 64;
  std::vector<Texel> texels(static_cast<size_t>(size) * size, Texel{{150, 150, 150}, 0});
  Dice dice(seed);
  for (int i = 0; i < 62; i++) {
    const float angle = dice.between(0, 2 * PI), away = std::sqrt(dice.next()) * 0.86f, lean = dice.between(0, PI);
    const float cx = (std::cos(angle) * away + 1) * size / 2, cy = (std::sin(angle) * away + 1) * size / 2;
    const float length = dice.between(4.5f, 7), width = length * 0.45f, level = dice.between(0.72f, 1);
    for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        const float u = (dx * std::cos(lean) + dy * std::sin(lean)) / length, v = (dy * std::cos(lean) - dx * std::sin(lean)) / width;
        if (u * u + v * v < 1)
          texels[static_cast<size_t>(y) * size + x] = {shade({250, 250, 250}, level * (std::abs(v) < 0.14f ? 1.0f : 0.92f - 0.16f * std::abs(v))), 255};
      }
  }
  return Texture(size, std::move(texels));
}

Texture paintGrass(uint32_t seed) {
  const int size = 32;
  std::vector<Texel> texels(static_cast<size_t>(size) * size, Texel{{120, 120, 120}, 0});
  Dice dice(seed);
  for (int blade = 0; blade < 13; blade++) {
    const float foot = dice.between(5, 27), tall = dice.between(0.5f, 0.98f), bend = dice.between(-9, 9), level = dice.between(0.75f, 1);
    for (int y = 0; y < static_cast<int>(tall * size); y++) {
      const float t = y / (tall * size), x = foot + bend * t * t, half = 1.5f * (1 - t) + 0.35f;
      for (int px = static_cast<int>(x - half); px <= static_cast<int>(x + half); px++)
        if (px >= 0 && px < size)
          texels[static_cast<size_t>(size - 1 - y) * size + px] = {shade({250, 250, 250}, level * (0.45f + 0.55f * t)), 255};
    }
  }
  return Texture(size, std::move(texels));
}

Texture paintBark(const Color &color, uint32_t seed) {
  Texture bark = paintTexture(64, [&](int x, int y) {
    // khe dọc uốn lượn, ngắt quãng
    float level = 1;
    for (int i = 0; i < 5; i++) {
      Dice own(seed * 31 + i);
      const float at = own.next() * 64, wave = own.between(1.5f, 3.5f), phase = own.next() * 6.28f;
      const float line = at + wave * std::sin(y * 2 * PI / 64 + phase);
      const float away = std::abs(std::remainder(x - line, 64.0f));
      const bool gap = std::sin(y * 4 * PI / 64 + phase * 3) > 0.75f;
      if (!gap)
        level = (std::min)(level, 0.42f + away * 0.2f);
    }
    Dice speck(seed + x * 7919 + y * 104729);
    speck.next();
    return shade(color, (std::min)(level, 1.0f) * speck.between(0.85f, 1.0f));
  });
  bark.setReliefFromImage(5);
  return bark;
}
