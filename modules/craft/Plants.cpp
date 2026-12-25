#include "modules/craft/Plants.h"
#include "modules/craft/Terrain.h"
#include <cmath>

static const float PI = 3.14159265f;

static Color mix(const Color &a, const Color &b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  const auto part = [&](int x, int y) { return static_cast<uint8_t>(x + (y - x) * t + 0.5f); };
  return {part(a.r, b.r), part(a.g, b.g), part(a.b, b.b)};
}

void addLimb(Mesh &mesh, const std::vector<Vec3> &points, const std::vector<float> &radii, int sides, float tile, const Color &color) {
  const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
  Vec3 side(1, 0, 0);
  std::vector<float> along(points.size(), 0);
  for (size_t i = 0; i < points.size(); i++) {
    const Vec3 way = (points[(std::min)(i + 1, points.size() - 1)] - points[i ? i - 1 : 0]).normalize();
    if (std::abs(Vec3::multi(side, way)) > 0.95f)
      side = Vec3(0, 0, 1);
    side = (side - way * Vec3::multi(side, way)).normalize(); // giữ hướng cũ nên ống không bị vặn
    const Vec3 other = way * side;
    if (i)
      along[i] = along[i - 1] + lengthOf(points[i] - points[i - 1]);
    for (int k = 0; k < sides; k++) {
      const float angle = 2 * PI * k / sides;
      const Vec3 out = side * std::cos(angle) + other * std::sin(angle);
      mesh.vertices.emplace_back(points[i] + out * radii[i], out);
    }
  }
  const float around = (std::max)(1.0f, std::round(2 * PI * radii[0] / tile));
  for (uint32_t i = 0; i + 1 < points.size(); i++)
    for (int k = 0; k < sides; k++) {
      const uint32_t a = first + i * sides + k, b = first + i * sides + (k + 1) % sides, c = b + sides, d = a + sides;
      const float u0 = around * k / sides, u1 = around * (k + 1) / sides, v0 = along[i] / tile, v1 = along[i + 1] / tile;
      const Vec2 uv[] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
      const uint32_t corner[] = {a, b, c, d};
      for (const int n : {0, 1, 2, 0, 2, 3}) {
        mesh.indices.push_back(corner[n]);
        mesh.cornerUVs.push_back(uv[n]);
      }
      mesh.triangleColors.insert(mesh.triangleColors.end(), 2, color);
    }
}

// Tấm ảnh hai mặt, cả hai mặt cùng một pháp tuyến ở mỗi góc
static void addCard(Mesh &mesh, const Vec3 (&corners)[4], const Vec3 (&normals)[4], int picture, const Color &low, const Color &high) {
  static const Vec2 UV[] = {{0.01f, 0.01f}, {0.99f, 0.01f}, {0.99f, 0.99f}, {0.01f, 0.99f}};
  for (const bool back : {false, true}) {
    const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
    for (int k = 0; k < 4; k++)
      mesh.vertices.emplace_back(corners[k], normals[k]);
    for (const int k : {0, 1, 2, 0, 2, 3}) {
      const int corner = back ? (4 - k) % 4 : k;
      mesh.indices.push_back(first + corner);
      mesh.cornerUVs.push_back(UV[corner]);
    }
    mesh.triangleColors.push_back(back ? high : low);
    mesh.triangleColors.push_back(back ? low : high);
    mesh.triangleTextures.insert(mesh.triangleTextures.end(), 2, static_cast<uint16_t>(picture));
  }
}

// ---------------------------- ảnh ----------------------------

// tô một chiếc lá nhọn hai đầu lên ảnh
static void stampLeaf(std::vector<Texel> &texels, int size, float cx, float cy, float angle, float length, float width, const Color &color) {
  const int reach = static_cast<int>(length) + 2;
  for (int y = (std::max)(0, static_cast<int>(cy) - reach); y <= (std::min)(size - 1, static_cast<int>(cy) + reach); y++)
    for (int x = (std::max)(0, static_cast<int>(cx) - reach); x <= (std::min)(size - 1, static_cast<int>(cx) + reach); x++) {
      const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      const float along = (dx * std::cos(angle) + dy * std::sin(angle)) / length, across = (dy * std::cos(angle) - dx * std::sin(angle)) / width;
      if (along < 0 || along > 1)
        continue;
      const float wide = std::sin(PI * std::pow(along, 0.8f));
      if (std::abs(across) > wide)
        continue;
      const float rib = std::abs(across) < 0.16f ? 1.08f : across > 0 ? 0.94f : 0.82f; // gân giữa sáng, một nửa lá khuất hơn
      texels[static_cast<size_t>(y) * size + x] = {shade(color, rib * (0.8f + 0.25f * along)), 255};
    }
}

Pictures leafPictures() {
  auto all = std::make_shared<std::vector<Texture>>();
  const int size = 64;
  for (uint32_t kind = 0; kind < 3; kind++) {
    std::vector<Texel> texels(static_cast<size_t>(size) * size, Texel{{170, 170, 170}, 0});
    Dice dice(71 + kind);
    const int count = 44;
    for (int i = 0; i < count; i++) { // lá trong tối vẽ trước, lá ngoài sáng vẽ sau đè lên
      const float layer = static_cast<float>(i) / count, turn = dice.between(0, 2 * PI);
      const float away = (1 - layer) * 20 * std::sqrt(dice.next()) + 1;
      const float cx = size / 2.0f + std::cos(turn) * away, cy = size / 2.0f + std::sin(turn) * away;
      const float length = dice.between(9, 13.5f), width = length * dice.between(0.24f, 0.33f);
      stampLeaf(texels, size, cx, cy, turn + dice.between(-0.7f, 0.7f), length, width, shade({236, 236, 236}, 0.55f + 0.45f * layer));
    }
    all->emplace_back(size, std::move(texels));
  }
  return all;
}

Pictures needlePicture() {
  auto all = std::make_shared<std::vector<Texture>>();
  const int size = 64;
  for (uint32_t kind = 0; kind < 2; kind++) { // cành thông: xương giữa, lá kim tỏa xuống hai bên
    std::vector<Texel> texels(static_cast<size_t>(size) * size, Texel{{150, 150, 150}, 0});
    Dice dice(171 + kind);
    for (int i = 0; i < 210; i++) {
      const float t = dice.next(), side = dice.next() < 0.5f ? -1.0f : 1.0f; // t: từ gốc cành (trên) ra đầu cành (dưới)
      const float reach = (6 + 21 * std::pow(1 - t, 0.75f)) * dice.between(0.65f, 1);
      stampLeaf(texels, size, size / 2.0f, 3 + t * 52, PI / 2 - side * dice.between(0.62f, 1.05f), reach, 1.15f, shade({235, 235, 235}, dice.between(0.55f, 1)));
    }
    all->emplace_back(size, std::move(texels));
  }
  return all;
}

Pictures barkPicture(const Color &color) {
  const int size = 128;
  std::vector<float> heights;
  Texture bark = paintTexture(size, [&](int x, int y) {
    // Mảng vỏ dài nứt dọc: chia ô bị kéo dãn theo chiều cao. Pha hai bản cho mép khớp nhau.
    const auto plate = [&](float px, float py) {
      uint32_t number;
      float edge;
      const float bend = 0.5f * Land::layered(px * 0.03f + 5, py * 0.02f, 3, 3);
      Land::cells(px * 0.085f + bend * 2, py * 0.026f, 5, number, &edge);
      return std::clamp(edge * 2.6f, 0.0f, 1.0f) * (0.78f + 0.22f * Land::chance(number)) * (0.82f + 0.3f * Land::layered(px * 0.21f, py * 0.12f, 3, 8));
    };
    const float u = static_cast<float>(x) / size, v = static_cast<float>(y) / size;
    const float px = static_cast<float>(x), py = static_cast<float>(y), w = static_cast<float>(size);
    const float level = (plate(px, py) * (1 - u) + plate(px - w, py) * u) * (1 - v) + (plate(px, py - w) * (1 - u) + plate(px - w, py - w) * u) * v;
    heights.push_back(level);
    return shade(color, 0.36f + 0.78f * level);
  });
  bark.setRelief(heights, 9).setSoft(true);
  return onePicture(std::move(bark));
}

Pictures meadowPictures() {
  auto all = std::make_shared<std::vector<Texture>>();
  const int size = 64;
  const auto blade = [&](std::vector<Texel> &texels, float foot, float tall, float bend, float half, float level) {
    for (int y = 0; y < static_cast<int>(tall); y++) {
      const float t = y / tall, x = foot + bend * t * t, wide = half * (1 - t * t) + 0.32f;
      for (int px = static_cast<int>(std::floor(x - wide)); px <= static_cast<int>(std::floor(x + wide)); px++)
        if (px >= 0 && px < size) {
          const float rib = px < x ? 0.88f : 1.0f;
          texels[static_cast<size_t>(size - 1 - y) * size + px] = {shade({246, 246, 246}, level * rib * (0.34f + 0.66f * std::pow(t, 0.8f))), 255};
        }
    }
  };
  const std::vector<Texel> empty(static_cast<size_t>(size) * size, Texel{{110, 110, 110}, 0});
  Dice dice(33);
  { // cỏ dày
    auto texels = empty;
    for (int i = 0; i < 46; i++)
      blade(texels, dice.between(4, 60), dice.between(26, 62) * (0.72f + 0.28f * i / 46), dice.between(-15, 15), dice.between(1.0f, 1.8f), 0.6f + 0.4f * i / 46);
    all->emplace_back(size, std::move(texels));
  }
  { // cỏ cao thưa, ngọn có bông
    auto texels = empty;
    for (int i = 0; i < 17; i++) {
      const float foot = dice.between(14, 50), tall = dice.between(38, 62), bend = dice.between(-14, 14);
      blade(texels, foot, tall, bend, 0.9f, 0.7f + 0.3f * i / 17);
      if (i % 3 == 0)
        for (int k = 0; k < 9; k++)
          stampLeaf(texels, size, foot + bend * std::pow((tall - k * 1.4f) / tall, 2.0f), size - tall + k * 1.4f, k % 2 ? -0.9f : PI + 0.9f, 4.5f, 1.4f, {255, 250, 236});
    }
    all->emplace_back(size, std::move(texels));
  }
  { // lá rộng, kiểu dương xỉ
    auto texels = empty;
    for (int i = 0; i < 9; i++) {
      const float lean = (i - 4) * 0.27f + dice.between(-0.1f, 0.1f), reach = dice.between(36, 56);
      for (int k = 3; k < 22; k++) {
        const float t = k / 22.0f, x = size / 2.0f + std::sin(lean) * reach * t + lean * 9 * t * t, y = size - 2 - std::cos(lean) * reach * t + 10 * t * t * std::abs(lean);
        for (const float side : {-1.0f, 1.0f})
          stampLeaf(texels, size, x, y, -PI / 2 + lean + side * 1.0f, 9 * (1 - t) + 2, 1.7f, shade({244, 244, 244}, 0.5f + 0.5f * t));
      }
    }
    all->emplace_back(size, std::move(texels));
  }
  static const Color PETALS[][2] = {{{255, 246, 226}, {250, 196, 60}}, {{206, 150, 255}, {255, 230, 120}}, {{255, 120, 96}, {70, 40, 40}}};
  for (const auto &hue : PETALS) { // hoa: vài cọng, mỗi cọng một bông
    auto texels = empty;
    for (int i = 0; i < 9; i++)
      blade(texels, dice.between(18, 46), dice.between(14, 26), dice.between(-10, 10), 1.3f, 0.62f);
    for (int i = 0; i < 6; i++) {
      const float foot = dice.between(20, 44), tall = dice.between(30, 54), bend = dice.between(-13, 13);
      blade(texels, foot, tall, bend, 0.6f, 0.7f);
      const float x = foot + bend, y = size - tall;
      for (int k = 0; k < 7; k++)
        stampLeaf(texels, size, x, y, k * 2 * PI / 7 + i, dice.between(5.2f, 6.6f), 2.0f, shade(hue[0], k % 2 ? 1.0f : 0.88f));
      for (int k = 0; k < 4; k++)
        stampLeaf(texels, size, x - 1, y, k * PI / 2, 2.2f, 1.3f, hue[1]);
    }
    all->emplace_back(size, std::move(texels));
  }
  return all;
}

// ---------------------------- cây ----------------------------

TreeShape makeTree(uint32_t seed, const TreeStyle &style, const Pictures &bark, const Pictures &leafPicture) {
  Dice dice(seed);
  TreeShape tree;
  const float tall = style.height;
  tree.thick = tall * 0.036f;
  Mesh wood, leaves;
  wood.smooth = leaves.smooth = true;
  wood.textures = bark;
  leaves.textures = leafPicture;
  const int sides = style.detail > 1 ? 10 : style.detail ? 7 : 5;

  struct Tuft {
    Vec3 center;
    float radius;
  };
  std::vector<Tuft> tufts;

  // thân cong nhẹ
  const float lean = dice.between(0, 2 * PI), sway = tall * dice.between(0.02f, 0.06f);
  const auto trunkAt = [&](float t) { return Vec3(std::sin(lean + t * 2.2f) * sway * t, tall * 0.80f * t, std::cos(lean + t * 2.2f) * sway * t); };
  std::vector<Vec3> points;
  std::vector<float> radii;
  const int joints = style.detail > 1 ? 9 : 5;
  for (int i = 0; i <= joints; i++) {
    const float t = static_cast<float>(i) / joints;
    points.push_back(trunkAt(t) - Vec3(0, i ? 0 : 0.5f, 0));
    radii.push_back(tree.thick * (std::pow(1 - t, 0.75f) * 0.92f + 0.08f + 0.85f * std::exp(-t * 17)));
  }
  addLimb(wood, points, radii, sides, 1.5f, {255, 255, 255});
  if (style.detail > 1) // rễ nổi
    for (int i = 0; i < 6; i++) {
      const float angle = i * PI / 3 + dice.between(-0.3f, 0.3f), reach = tree.thick * dice.between(2.3f, 3.4f);
      const Vec3 out(std::sin(angle), 0, std::cos(angle));
      addLimb(wood, {out * tree.thick * 0.7f + Vec3(0, tree.thick * 2.0f, 0), out * (reach * 0.55f) + Vec3(0, tree.thick * 0.35f, 0), out * reach - Vec3(0, tree.thick * 1.6f, 0)},
              {tree.thick * 0.55f, tree.thick * 0.42f, tree.thick * 0.1f}, 6, 1.5f, {255, 255, 255});
    }

  // cành lớn xoắn quanh thân, cành thấp vươn ngang, cành cao vươn lên
  const int limbs = style.detail > 1 ? 9 : style.detail ? 7 : 5;
  for (int i = 0; i < limbs; i++) {
    const float t = style.bare + (0.98f - style.bare) * (i + dice.between(0, 0.6f)) / limbs, angle = i * 2.4f + dice.between(-0.4f, 0.4f);
    const Vec3 out(std::sin(angle), 0, std::cos(angle)), foot = trunkAt(t);
    const float share = (t - style.bare) / (1 - style.bare), length = tall * style.spread * (1.06f - 0.62f * share) * dice.between(0.82f, 1.12f);
    const float climb = 0.34f + 0.75f * share;
    std::vector<Vec3> bend;
    std::vector<float> thin;
    for (int k = 0; k <= 4; k++) {
      const float s = k / 4.0f;
      bend.push_back(foot + out * (length * s) + Vec3(dice.between(-0.05f, 0.05f), climb * s - 0.10f * s * s, dice.between(-0.05f, 0.05f)) * length);
      thin.push_back(tree.thick * (0.42f - 0.2f * share) * (1 - 0.8f * s));
    }
    addLimb(wood, bend, thin, style.detail > 1 ? 6 : 4, 1.5f, {255, 255, 255});
    const float round = tall * 0.128f * (1.1f - 0.25f * share);
    tufts.push_back({bend[4] + Vec3(0, round * 0.2f, 0), round * dice.between(0.95f, 1.2f)});
    if (style.detail > 0)
      tufts.push_back({bend[2] + Vec3(dice.between(-0.5f, 0.5f), 0.75f, dice.between(-0.5f, 0.5f)) * round, round * dice.between(0.75f, 0.95f)});
  }
  tufts.push_back({trunkAt(1) + Vec3(0, tall * 0.05f, 0), tall * 0.14f});
  tufts.push_back({trunkAt(0.86f) + Vec3(0, tall * 0.04f, 0), tall * 0.15f});

  Vec3 heart;
  float low = 1e9f, high = -1e9f;
  for (const Tuft &one : tufts) {
    heart = heart + one.center * (1.0f / tufts.size());
    low = (std::min)(low, one.center.y - one.radius);
    high = (std::max)(high, one.center.y + one.radius);
  }
  const int cards = style.detail > 1 ? 15 : style.detail ? 7 : 5;
  const float bulk = style.detail > 1 ? 0.62f : style.detail ? 0.86f : 1.05f;
  for (const Tuft &one : tufts) {
    const float tone = dice.between(-0.12f, 0.12f);
    for (int i = 0; i < cards; i++) {
      // rải đều trên vỏ quả cầu theo đường xoắn ốc
      const float y = 1 - 2 * (i + 0.5f) / cards, ring = std::sqrt((std::max)(0.0f, 1 - y * y)), angle = i * 2.39996f + dice.between(-0.3f, 0.3f);
      const Vec3 way(std::sin(angle) * ring, y, std::cos(angle) * ring);
      const Vec3 middle = one.center + Vec3(way.x, way.y * 0.78f, way.z) * (one.radius * dice.between(0.55f, 0.92f));
      const float half = one.radius * bulk * dice.between(0.8f, 1.1f);
      // tấm lá quay mặt ra ngoài, ngả ngẫu nhiên một chút
      Vec3 face = (way + Vec3(dice.between(-0.7f, 0.7f), dice.between(-0.5f, 0.7f), dice.between(-0.7f, 0.7f))).normalize();
      Vec3 right = (std::abs(face.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0)) * face;
      right = right.normalize();
      const Vec3 up = face * right;
      const float spin = dice.between(0, 2 * PI);
      const Vec3 a = right * std::cos(spin) + up * std::sin(spin), b = up * std::cos(spin) - right * std::sin(spin);
      const Vec3 corners[4] = {middle - (a + b) * half, middle + (a - b) * half, middle + (a + b) * half, middle + (b - a) * half};
      Vec3 normals[4];
      for (int k = 0; k < 4; k++)
        normals[k] = ((corners[k] - one.center).normalize() * 0.62f + (corners[k] - heart).normalize() * 0.5f + Vec3(0, 0.18f, 0)).normalize();
      // trên cao và ngoài rìa thì ngả màu nắng, dưới bụng và trong lòng tán thì sẫm
      const auto toneAt = [&](float py) {
        const float lift = (py - low) / (high - low), rim = lengthOf(Vec3(middle.x - heart.x, 0, middle.z - heart.z)) / (tall * style.spread);
        return std::clamp(0.12f + 0.62f * lift + 0.28f * rim + 0.18f * way.y + tone + dice.between(-0.08f, 0.08f), 0.0f, 1.0f);
      };
      const auto colorAt = [&](float t) { return shade(mix(style.leaf, style.tip, t), 0.60f + 0.44f * t); };
      addCard(leaves, corners, normals, static_cast<int>(dice.between(0, 2.99f)), colorAt(toneAt(middle.y - half * 0.4f)), colorAt(toneAt(middle.y + half * 0.4f)));
    }
  }
  tree.wood = std::make_shared<Mesh>(std::move(wood));
  tree.leaves = std::make_shared<Mesh>(std::move(leaves));
  return tree;
}

TreeShape makePine(uint32_t seed, float height, float snow, const Pictures &bark, const Pictures &needles, int detail) {
  Dice dice(seed);
  TreeShape tree;
  tree.thick = height * 0.024f;
  Mesh wood, leaves;
  wood.smooth = leaves.smooth = true;
  wood.textures = bark;
  leaves.textures = needles;
  addLimb(wood, {Vec3(0, -0.6f, 0), Vec3(0, height * 0.12f, 0), Vec3(0, height * 0.5f, 0), Vec3(0, height * 0.96f, 0)}, {tree.thick * 1.5f, tree.thick, tree.thick * 0.6f, tree.thick * 0.12f},
          detail > 1 ? 7 : 4, 1.5f, {255, 255, 255});
  const int floors = detail > 1 ? 10 : 6, around = detail > 1 ? 8 : 5;
  const Color deep{38, 74, 62}, bright{92, 132, 92}, white{236, 243, 252};
  for (int f = 0; f < floors; f++) {
    const float t = (f + 0.4f) / floors, y = height * (0.13f + 0.84f * t);
    const float reach = height * 0.235f * std::pow(1 - t, 0.85f) + height * 0.02f;
    for (int i = 0; i < around; i++) {
      const float angle = (i + 0.5f * (f % 2)) * 2 * PI / around + dice.between(-0.18f, 0.18f), length = reach * dice.between(0.85f, 1.15f);
      const Vec3 out(std::sin(angle), 0, std::cos(angle)), side(std::cos(angle), 0, -std::sin(angle));
      const float half = length * 0.52f + 0.1f, drop = length * dice.between(0.38f, 0.55f);
      const Vec3 root = Vec3(0, y, 0), end = root + out * length - Vec3(0, drop, 0);
      const Vec3 corners[4] = {end - side * half, end + side * half, root + side * half * 0.8f + Vec3(0, 0.05f, 0), root - side * half * 0.8f + Vec3(0, 0.05f, 0)};
      Vec3 normals[4];
      for (int k = 0; k < 4; k++)
        normals[k] = (out * 0.55f + Vec3(0, 0.85f, 0) + side * (k == 1 || k == 2 ? 0.25f : -0.25f)).normalize();
      const Color base = mix(deep, bright, dice.between(0.1f, 0.7f) * (0.5f + 0.5f * t));
      const float cover = std::clamp(snow * dice.between(0.65f, 1.35f), 0.0f, 1.0f);
      addCard(leaves, corners, normals, static_cast<int>(dice.between(0, 1.99f)), mix(base, white, cover), mix(shade(base, 0.8f), white, cover * 0.55f));
    }
  }
  tree.wood = std::make_shared<Mesh>(std::move(wood));
  tree.leaves = std::make_shared<Mesh>(std::move(leaves));
  return tree;
}

// ---------------------------- cỏ ----------------------------

std::shared_ptr<Mesh> makeMeadow(const Meadow &meadow, float x, float z, float size, int count, uint32_t seed, const Pictures &pictures) {
  auto mesh = std::make_shared<Mesh>();
  mesh->smooth = true;
  mesh->textures = pictures;
  Dice dice(seed);
  for (int i = 0; i < count; i++) {
    const float px = x + dice.between(0, size), pz = z + dice.between(0, size);
    const float thick = meadow.grow(px, pz);
    if (dice.next() > thick)
      continue;
    // cả cụm chung một dáng: cao thấp, ngả về đâu, tươi hay khô
    uint32_t clump;
    Land::cells(px * 0.42f, pz * 0.42f, 17, clump);
    const float tall = meadow.tall * (0.55f + 0.95f * Land::chance(clump)) * (0.6f + 0.4f * thick) * dice.between(0.8f, 1.2f);
    const float lean = 2 * PI * Land::chance(clump + 1), bow = tall * (0.12f + 0.4f * Land::chance(clump + 2));
    const float ripe = std::clamp(0.75f * Land::layered(px * 0.045f, pz * 0.045f, 3, 23) + 0.5f * Land::chance(clump + 3) - 0.18f, 0.0f, 1.0f);
    const float petals = meadow.bloom ? meadow.bloom(px, pz) : 0;
    const bool flower = dice.next() < petals * (0.35f + 0.65f * Land::chance(clump + 4));
    const float roll = Land::chance(clump + 5);
    const int picture = flower ? 3 + static_cast<int>(Land::chance(clump + 6) * 2.99f) : roll < 0.62f ? 0 : roll < 0.84f ? 1 : 2;
    const Vec3 foot(px, meadow.ground(px, pz) - 0.04f, pz), tip(std::sin(lean) * bow, 0, std::cos(lean) * bow);
    const float high = tall * (picture == 1 ? 1.5f : picture == 2 ? 0.95f : flower ? 1.1f : 1.0f), wide = (picture == 1 ? 0.75f : 1.1f) * (0.45f + tall * 0.9f);
    const Color soil = meadow.soil(px, pz), leaf = mix(meadow.fresh, meadow.dry, ripe);
    const Color low = flower ? Color{255, 255, 255} : mix(soil, leaf, 0.68f), top = flower ? Color{255, 255, 255} : shade(leaf, dice.between(1.0f, 1.18f));
    const float e = 0.5f;
    const Vec3 up = Vec3(meadow.ground(px - e, pz) - meadow.ground(px + e, pz), 2 * e, meadow.ground(px, pz - e) - meadow.ground(px, pz + e)).normalize();
    const float turn = dice.between(0, PI);
    for (int k = 0; k < 2; k++) {
      const float angle = turn + k * PI / 2;
      const Vec3 side = Vec3(std::cos(angle), 0, std::sin(angle)) * (wide / 2);
      const Vec3 corners[4] = {foot - side, foot + side, foot + side + tip + Vec3(0, high, 0), foot - side + tip + Vec3(0, high, 0)};
      const Vec3 normals[4] = {up, up, (up + tip * 0.5f).normalize(), (up + tip * 0.5f).normalize()};
      addCard(*mesh, corners, normals, picture, low, top);
    }
  }
  return mesh;
}

void blowMeadow(Mesh &mesh, const Mesh &still, float clock, float strength) {
  // mỗi tấm có bốn đỉnh, hai đỉnh sau là ngọn
  for (size_t i = 0; i + 3 < still.vertices.size(); i += 4)
    for (const size_t k : {i + 2, i + 3}) {
      const Vec3 &home = still.vertices[k].positon;
      // đợt gió lớn quét qua đồng cỏ, cộng thêm rung rinh nhỏ
      const float gust = Land::noise(home.x * 0.09f - clock * 0.55f, home.z * 0.09f + clock * 0.2f, 41);
      const float push = strength * (0.05f + 0.34f * gust * gust) + 0.018f * std::sin(clock * 5.3f + home.x * 3.1f + home.z * 2.3f);
      mesh.vertices[k].positon = home + Vec3(push, -push * push * 0.6f, -push * 0.35f);
    }
}
