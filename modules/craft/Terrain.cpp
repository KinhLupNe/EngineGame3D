#include "modules/craft/Terrain.h"
#include "engine/platform/Parallel.h"
#include <array>
#include <cmath>
#include <map>

static const float PI = 3.14159265f;

namespace Land {
uint32_t scramble(uint32_t h) {
  h = (h ^ (h >> 16)) * 0x45d9f3bu;
  h = (h ^ (h >> 16)) * 0x45d9f3bu;
  return h ^ (h >> 16);
}

static float corner(int x, int z, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(z) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

// trả về giá trị và hai độ dốc
static std::array<float, 3> sloped(float x, float z, uint32_t seed) {
  const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
  const float fx = x - ix, fz = z - iz;
  const float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fz * fz * fz * (fz * (fz * 6 - 15) + 10);
  const float du = 30 * fx * fx * (fx * (fx - 2) + 1), dv = 30 * fz * fz * (fz * (fz - 2) + 1);
  const float a = corner(ix, iz, seed), b = corner(ix + 1, iz, seed), c = corner(ix, iz + 1, seed), d = corner(ix + 1, iz + 1, seed);
  const float k1 = b - a, k2 = c - a, k3 = a - b - c + d;
  return {a + k1 * u + k2 * v + k3 * u * v, du * (k1 + k3 * v), dv * (k2 + k3 * u)};
}

float noise(float x, float z, uint32_t seed) { return sloped(x, z, seed)[0]; }

// xoay lưới giữa các tầng, không thì thấy vân thẳng hàng
static void turn(float &x, float &z) {
  const float a = (0.8f * x - 0.6f * z) * 2.02f;
  z = (0.6f * x + 0.8f * z) * 2.02f;
  x = a;
}

float layered(float x, float z, int octaves, uint32_t seed) {
  float sum = 0, share = 0.5f, whole = 0;
  for (int i = 0; i < octaves; i++, share *= 0.5f) {
    sum += share * noise(x, z, seed + i * 31);
    whole += share;
    turn(x, z);
  }
  return sum / whole;
}

float ridged(float x, float z, int octaves, uint32_t seed) {
  float sum = 0, share = 0.5f, whole = 0, last = 1;
  for (int i = 0; i < octaves; i++, share *= 0.5f) {
    float own = 1 - std::abs(noise(x, z, seed + i * 31) * 2 - 1);
    own *= own;
    sum += share * own * last; // gờ nhỏ chỉ mọc trên gờ lớn
    whole += share;
    last = std::clamp(own * 1.6f, 0.0f, 1.0f);
    turn(x, z);
  }
  return sum / whole;
}

float eroded(float x, float z, int octaves, uint32_t seed) {
  float sum = 0, share = 0.5f, whole = 0, dx = 0, dz = 0;
  for (int i = 0; i < octaves; i++, share *= 0.5f) {
    const auto [value, sx, sz] = sloped(x, z, seed + i * 31);
    dx += sx;
    dz += sz;
    sum += share * value / (1 + 0.8f * (dx * dx + dz * dz));
    whole += share;
    turn(x, z);
  }
  return std::clamp(sum / whole * 1.5f, 0.0f, 1.0f);
}

float terraced(float height, float step, float sharp) {
  const float place = height / step, base = std::floor(place), t = place - base;
  const float steep = std::clamp((t - 0.5f) / (std::max)(0.05f, 1 - 0.85f * sharp) + 0.5f, 0.0f, 1.0f);
  const float bent = steep * steep * (3 - 2 * steep);
  return (base + t + (bent - t) * sharp) * step;
}

float cells(float x, float z, uint32_t seed, uint32_t &number, float *toEdge) {
  const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
  float best = 9, second = 9;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      const uint32_t own = scramble(static_cast<uint32_t>(ix + i) * 73856093u ^ static_cast<uint32_t>(iz + j) * 19349663u ^ seed * 83492791u);
      const float px = ix + i + (own & 0xFFFF) / 65535.0f - x, pz = iz + j + (own >> 16) / 65535.0f - z;
      const float d = std::sqrt(px * px + pz * pz);
      if (d < best) {
        second = best;
        best = d;
        number = own;
      } else {
        second = (std::min)(second, d);
      }
    }
  if (toEdge)
    *toEdge = second - best;
  return best;
}
} // namespace Land

static LandChunk buildChunk(const LandSpec &spec, float x0, float z0, float size) {
  const int n = spec.pixels, steps = (std::max)(1, static_cast<int>(std::lround(size / spec.cell)));
  const float texel = size / (n - 1);
  const int wide = (std::max)(2, static_cast<int>(std::lround(spec.cell / texel))), side = n + 2 * wide;
  // độ cao ở mọi điểm ảnh, cộng một viền chung quanh
  std::vector<float> ground(static_cast<size_t>(side) * side), full(ground.size());
  for (int j = 0; j < side; j++)
    for (int i = 0; i < side; i++) {
      const float x = x0 + (i - wide) * texel, z = z0 + (j - wide) * texel;
      const size_t at = static_cast<size_t>(j) * side + i;
      ground[at] = spec.height(x, z);
      full[at] = ground[at] + (spec.detail ? spec.detail(x, z) : 0);
    }
  const auto at = [&](const std::vector<float> &table, int i, int j) { return table[static_cast<size_t>(j + wide) * side + i + wide]; };
  std::vector<Texel> texels;
  std::vector<Slope> slopes;
  texels.reserve(static_cast<size_t>(n) * n);
  slopes.reserve(texels.capacity());
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      const float gx = (at(full, i + 1, j) - at(full, i - 1, j)) / (2 * texel), gz = (at(full, i, j + 1) - at(full, i, j - 1)) / (2 * texel);
      const float bx = (at(ground, i + wide, j) - at(ground, i - wide, j)) / (2 * wide * texel), bz = (at(ground, i, j + wide) - at(ground, i, j - wide)) / (2 * wide * texel);
      LandPoint point{x0 + i * texel, at(ground, i, j), z0 + j * texel, Vec3(-gx, 1, -gz).normalize(), 0};
      const int reach = (std::max)(1, wide / 2);
      const float around = (at(full, i + reach, j) + at(full, i - reach, j) + at(full, i, j + reach) + at(full, i, j - reach)) / 4;
      point.hollow = std::clamp((around - at(full, i, j)) / (reach * texel) * 2.2f, -1.0f, 1.0f);
      texels.push_back({spec.paint(point)});
      const float right = -(gx - bx) * spec.bump, up = (gz - bz) * spec.bump, whole = 127 / std::sqrt(1 + right * right + up * up);
      slopes.push_back({static_cast<int8_t>(right * whole), static_cast<int8_t>(up * whole)});
    }
  Texture picture(n, std::move(texels));
  picture.setSlopes(std::move(slopes)).setSoft(true);

  auto mesh = std::make_shared<Mesh>();
  mesh->smooth = true;
  if (spec.cliff)
    mesh->textures = std::make_shared<const std::vector<Texture>>(std::vector<Texture>{std::move(picture), spec.cliff->front()});
  else
    mesh->textures = onePicture(std::move(picture));
  const float cell = size / steps;
  Vec3 middle(x0 + size / 2, 0, z0 + size / 2);
  for (int j = 0; j <= steps; j++)
    for (int i = 0; i <= steps; i++) {
      const float x = x0 + i * cell, z = z0 + j * cell, y = spec.height(x, z), e = cell * 0.6f;
      mesh->vertices.emplace_back(Vec3(x, y, z), Vec3(spec.height(x - e, z) - spec.height(x + e, z), 2 * e, spec.height(x, z - e) - spec.height(x, z + e)).normalize());
      middle.y += y / ((steps + 1) * (steps + 1));
    }
  const auto uv = [&](const Vec3 &p) { // tâm điểm ảnh ngoài cùng nằm đúng mép ô
    return Vec2((0.5f + (p.x - x0) / texel) / n, 1 - (0.5f + (p.z - z0) / texel) / n);
  };
  const auto corner = [&](uint32_t k) {
    mesh->indices.push_back(k);
    mesh->cornerUVs.push_back(uv(mesh->vertices[k].positon));
    if (!spec.cliff || mesh->indices.size() % 3)
      return;
    // vừa đủ một tam giác: dốc quá thì chuyển sang ảnh vách đứng
    const size_t first = mesh->indices.size() - 3;
    const Vec3 &a = mesh->vertices[mesh->indices[first]].positon, &b = mesh->vertices[mesh->indices[first + 1]].positon, &c = mesh->vertices[mesh->indices[first + 2]].positon;
    const Vec3 normal = ((b - a) * (c - a)).normalize();
    const bool steep = normal.y < spec.cliffSlope;
    mesh->triangleTextures.push_back(steep);
    if (steep)
      for (int i = 0; i < 3; i++) {
        const Vec3 &p = mesh->vertices[mesh->indices[first + i]].positon;
        mesh->cornerUVs[first + i] = Vec2((std::abs(normal.x) > std::abs(normal.z) ? p.z : p.x) / spec.cliffWide, p.y / spec.cliffTall);
      }
  };
  for (int j = 0; j < steps; j++)
    for (int i = 0; i < steps; i++) {
      const uint32_t a = (j + 1) * (steps + 1) + i, b = a + 1, d = j * (steps + 1) + i, c = d + 1;
      // cắt theo đường chéo nào gãy ít hơn
      const auto high = [&](uint32_t k) { return mesh->vertices[k].positon.y; };
      if (std::abs(high(a) - high(c)) < std::abs(high(b) - high(d)))
        for (const uint32_t k : {a, b, c, a, c, d}) corner(k);
      else
        for (const uint32_t k : {a, b, d, b, c, d}) corner(k);
    }
  if (spec.skirt > 0) {
    const auto hang = [&](uint32_t p, uint32_t q) { // p tới q, ngoài nằm bên phải
      const uint32_t first = static_cast<uint32_t>(mesh->vertices.size());
      for (const uint32_t k : {p, q}) {
        Vertex low = mesh->vertices[k];
        low.positon.y -= spec.skirt;
        mesh->vertices.push_back(low);
      }
      for (const uint32_t k : {p, first, q, q, first, first + 1}) corner(k);
    };
    for (int i = 0; i < steps; i++) {
      hang(steps * (steps + 1) + i, steps * (steps + 1) + i + 1); // mép +z
      hang(i + 1, i);                                             // mép -z
      hang((steps - i) * (steps + 1) + steps, (steps - i - 1) * (steps + 1) + steps); // mép +x
      hang(i * (steps + 1), (i + 1) * (steps + 1));               // mép -x
    }
  }
  return {mesh, middle};
}

std::vector<LandChunk> buildLand(const LandSpec &spec) {
  const int columns = (std::max)(1, static_cast<int>(std::ceil(spec.width / spec.chunk))), rows = (std::max)(1, static_cast<int>(std::ceil(spec.deep / spec.chunk)));
  std::vector<LandChunk> all(static_cast<size_t>(columns) * rows);
  parallelFor(columns * rows, [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const float x = spec.left + i % columns * spec.chunk, z = spec.near + i / columns * spec.chunk;
      if (!spec.keep || spec.keep(Vec3(x + spec.chunk / 2, 0, z + spec.chunk / 2), spec.chunk * 0.71f))
        all[i] = buildChunk(spec, x, z, spec.chunk);
    }
  });
  std::erase_if(all, [](const LandChunk &chunk) { return !chunk.mesh; });
  return all;
}

Texture paintCliff(uint32_t seed, const std::vector<Color> &layers, const Color &ledge, float cover) {
  const int size = 256;
  std::vector<float> heights;
  const auto wrapped = [&](float x, float y, auto own) { // pha bốn bản lệch nhau cho các mép khớp nhau
    const float u = x / size, v = y / size, w = static_cast<float>(size);
    return (own(x, y) * (1 - u) + own(x - w, y) * u) * (1 - v) + (own(x, y - w) * (1 - u) + own(x - w, y - w) * u) * v;
  };
  const int count = static_cast<int>(layers.size());
  Texture picture = paintTexture(size, [&](int px, int py) {
    const float x = static_cast<float>(px), y = static_cast<float>(size - 1 - py); // y đi lên
    const float wave = wrapped(x, y, [&](float a, float b) { return Land::layered(a * 0.022f, b * 0.022f, 4, seed); });
    const float level = (y / size + 0.055f * (wave - 0.5f)) * count, base = std::floor(level), t = level - base;
    const int layer = ((static_cast<int>(base) % count) + count) % count;
    // rãnh dọc do nước chảy, mỗi lớp đá nứt một kiểu
    const float gully = wrapped(x, y, [&](float a, float b) { return Land::ridged(a * 0.045f + layer * 3.7f, b * 0.009f, 4, seed + 5); });
    const float grain = wrapped(x, y, [&](float a, float b) { return Land::layered(a * 0.12f, b * 0.2f, 4, seed + 9); });
    // mỗi lớp phình ra ở giữa, thắt lại ở khe giữa hai lớp
    const float bulge = std::pow(std::clamp(4 * t * (1 - t), 0.0f, 1.0f), 0.4f);
    const float height = std::clamp(0.45f * bulge + 0.38f * (1 - gully) + 0.3f * grain - 0.12f, 0.0f, 1.0f);
    heights.push_back(height);
    const float light = 0.46f + 0.42f * bulge + 0.30f * (grain - 0.5f) - 0.26f * gully * gully + 0.10f * (1 - t);
    Color color = shade(layers[layer], std::clamp(light + 0.14f, 0.32f, 1.12f));
    // mặt gờ hứng tuyết, hứng rêu
    const float top = cover * std::clamp((t - 0.72f + 0.5f * (grain - 0.5f)) / 0.12f, 0.0f, 1.0f);
    const auto part = [&](int a, int b) { return static_cast<uint8_t>(a + (b - a) * (std::min)(1.0f, top)); };
    return Color{part(color.r, ledge.r), part(color.g, ledge.g), part(color.b, ledge.b)};
  });
  picture.setRelief(heights, 11).setSoft(true);
  return picture;
}

Texture paintRock(uint32_t seed) {
  const int size = 128;
  const auto wrap = [&](float x, float y, float scale, int octaves, uint32_t own) { // pha bốn bản lệch nhau cho hai mép khớp
    const float u = x / size, v = y / size, s = size * scale;
    const auto at = [&](float a, float b) { return Land::ridged(a * scale, b * scale, octaves, own); };
    (void)s;
    return (at(x, y) * (1 - u) + at(x - size, y) * u) * (1 - v) + (at(x, y - size) * (1 - u) + at(x - size, y - size) * u) * v;
  };
  std::vector<float> heights;
  Texture rock = paintTexture(size, [&](int x, int y) {
    const float crack = wrap(static_cast<float>(x), static_cast<float>(y), 0.028f, 5, seed), grain = wrap(static_cast<float>(x), static_cast<float>(y), 0.17f, 3, seed + 9);
    const float level = 0.70f + 0.34f * crack + 0.16f * (grain - 0.4f);
    heights.push_back(std::clamp(crack * 0.8f + grain * 0.25f, 0.0f, 1.0f));
    return shade({250, 248, 244}, std::clamp(level, 0.5f, 1.0f));
  });
  rock.setRelief(heights, 6).setSoft(true);
  return rock;
}

std::shared_ptr<Mesh> makeBoulder(uint32_t seed, const Vec3 &size, const Pictures &stone, const Color &color, const Color &moss) {
  // khối hai mươi mặt chia nhỏ hai lần, rồi bị đẽo
  const float t = 1.618034f;
  std::vector<Vec3> points = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  std::vector<std::array<uint32_t, 3>> faces = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                                {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
  for (Vec3 &p : points)
    p = p.normalize();
  for (int round = 0; round < 2; round++) {
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> middles;
    const auto middle = [&](uint32_t a, uint32_t b) {
      const auto [slot, fresh] = middles.try_emplace(std::minmax(a, b), static_cast<uint32_t>(points.size()));
      if (fresh)
        points.push_back(((points[a] + points[b]) * 0.5f).normalize());
      return slot->second;
    };
    std::vector<std::array<uint32_t, 3>> finer;
    for (const auto &[a, b, c] : faces) {
      const uint32_t ab = middle(a, b), bc = middle(b, c), ca = middle(c, a);
      finer.insert(finer.end(), {{a, ab, ca}, {b, bc, ab}, {c, ca, bc}, {ab, bc, ca}});
    }
    faces = std::move(finer);
  }
  Dice dice(seed);
  std::vector<std::pair<Vec3, float>> cuts;
  for (int i = 0; i < 13; i++)
    cuts.emplace_back(Vec3(dice.between(-1, 1), dice.between(-0.7f, 1), dice.between(-1, 1)).normalize(), dice.between(0.58f, 0.86f));
  for (Vec3 &p : points) {
    for (const auto &[way, limit] : cuts)
      if (const float over = Vec3::multi(p, way) - limit; over > 0)
        p = p - way * over;
    const float rough = 1 + 0.10f * (Land::layered(p.x * 2 + 9, p.z * 2 + p.y * 1.7f, 3, seed) - 0.5f);
    p = Vec3(p.x * size.x, p.y * size.y, p.z * size.z) * (0.62f * rough);
  }
  auto mesh = std::make_shared<Mesh>();
  mesh->textures = stone;
  for (const auto &face : faces) {
    const Vec3 &a = points[face[0]], &b = points[face[1]], &c = points[face[2]];
    const Vec3 normal = ((b - a) * (c - a)).normalize();
    const bool flat = std::abs(normal.y) > 0.62f, across = std::abs(normal.x) > std::abs(normal.z);
    for (const Vec3 &p : {a, b, c}) {
      mesh->indices.push_back(static_cast<uint32_t>(mesh->vertices.size()));
      mesh->vertices.emplace_back(p, normal);
      flat ? mesh->cornerUVs.emplace_back(p.x / 3, p.z / 3) : across ? mesh->cornerUVs.emplace_back(p.z / 3, p.y / 3) : mesh->cornerUVs.emplace_back(p.x / 3, p.y / 3);
    }
    Color own = shade(color, dice.between(0.9f, 1.06f));
    if (moss.r + moss.g + moss.b > 0 && normal.y > 0.35f)
      own = Color{static_cast<uint8_t>((own.r + moss.r * 3) / 4), static_cast<uint8_t>((own.g + moss.g * 3) / 4), static_cast<uint8_t>((own.b + moss.b * 3) / 4)};
    mesh->triangleColors.push_back(own);
  }
  return mesh;
}
