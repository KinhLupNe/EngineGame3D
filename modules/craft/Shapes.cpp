#include "modules/craft/Shapes.h"
#include <cmath>
#include <utility>

static const float PI = 3.14159265f;

// ---------------------------- Builder ----------------------------

void Builder::corner(const Vec3 &place, const Vec3 &normal, float u, float v) {
  mesh.indices.push_back(static_cast<uint32_t>(mesh.vertices.size()));
  mesh.vertices.emplace_back(place, normal);
  mesh.cornerUVs.emplace_back(u, v);
}

void Builder::quad(const Vec3 &a, const Vec3 &b, const Vec3 &c, const Vec3 &d) {
  const Vec3 normal = ((b - a) * (d - a)).normalize(); // Vec3 * Vec3 là tích có hướng
  const float w = lengthOf(b - a) / tile, h = lengthOf(d - a) / tile;
  const float w2 = lengthOf(c - d) / tile, inset = (w - w2) / 2; // hình thang thì ảnh khỏi bị xéo
  corner(a, normal, 0, 0);
  corner(b, normal, w, 0);
  corner(c, normal, w - inset, h);
  corner(a, normal, 0, 0);
  corner(c, normal, w - inset, h);
  corner(d, normal, inset, h);
  for (int i = 0; i < 2; i++) {
    mesh.triangleColors.push_back(color);
    mesh.triangleTextures.push_back(static_cast<uint16_t>(picture));
  }
}

void Builder::triangle(const Vec3 &a, const Vec3 &b, const Vec3 &c) {
  const Vec3 normal = ((b - a) * (c - a)).normalize();
  corner(a, normal, 0, 0);
  corner(b, normal, lengthOf(b - a) / tile, 0);
  corner(c, normal, lengthOf(b - a) / tile / 2, lengthOf(c - a) / tile);
  mesh.triangleColors.push_back(color);
  mesh.triangleTextures.push_back(static_cast<uint16_t>(picture));
}

void Builder::box(const Vec3 &center, const Vec3 &size, const Quat &turn) {
  const Vec3 x = turn.rotate(Vec3(size.x / 2, 0, 0)), y = turn.rotate(Vec3(0, size.y / 2, 0)),
             z = turn.rotate(Vec3(0, 0, size.z / 2));
  const Vec3 sides[6][3] = {{z, x, y}, {z * -1, x * -1, y}, {x, z * -1, y}, {x * -1, z, y}, {y, x, z * -1}, {y * -1, x, z}};
  for (const auto &[out, right, up] : sides) {
    const Vec3 middle = center + out;
    quad(middle - right - up, middle + right - up, middle + right + up, middle - right + up);
  }
}

void Builder::tube(const Vec3 &bottom, float low, float high, float height, int sides, const Quat &turn) {
  const auto at = [&](int i, float radius, float y) {
    const float angle = 2 * PI * i / sides;
    return bottom + turn.rotate(Vec3(std::sin(angle) * radius, y, std::cos(angle) * radius));
  };
  const Vec3 under = bottom, over = bottom + turn.rotate(Vec3(0, height, 0));
  for (int i = 0; i < sides; i++) {
    if (high > 0)
      quad(at(i, low, 0), at(i + 1, low, 0), at(i + 1, high, height), at(i, high, height));
    else
      triangle(at(i, low, 0), at(i + 1, low, 0), over);
    if (high > 0)
      triangle(at(i, high, height), at(i + 1, high, height), over);
    triangle(at(i + 1, low, 0), at(i, low, 0), under);
  }
}

void Builder::arch(const Vec3 &a, const Vec3 &b, float thick, float deep, int pieces) {
  const Vec3 middle = (a + b) * 0.5f, along = (b - a).normalize(), up(0, 1, 0);
  const Vec3 side = (along * up).normalize() * (deep / 2);
  const float inner = lengthOf(b - a) / 2, outer = inner + thick;
  const auto at = [&](int i, float radius) {
    const float angle = PI * i / pieces;
    return middle + along * (-std::cos(angle) * radius) + up * (std::sin(angle) * radius);
  };
  for (int i = 0; i < pieces; i++) {
    const Vec3 in0 = at(i, inner), in1 = at(i + 1, inner), out0 = at(i, outer), out1 = at(i + 1, outer);
    quad(in0 + side, in1 + side, out1 + side, out0 + side);
    quad(in1 - side, in0 - side, out0 - side, out1 - side);
    quad(out0 + side, out1 + side, out1 - side, out0 - side);
    quad(in1 + side, in0 + side, in0 - side, in1 - side);
  }
}

void Builder::rock(const Vec3 &center, const Vec3 &size, uint32_t seed, int sides) {
  Dice dice(seed);
  const int rings = 5;
  std::vector<Vec3> points(static_cast<size_t>(rings + 1) * sides);
  for (int ring = 0; ring <= rings; ring++)
    for (int i = 0; i < sides; i++) {
      const float down = PI * ring / rings, angle = 2 * PI * (i + (ring % 2) * 0.5f) / sides;
      const float rough = ring == 0 || ring == rings ? 1 : dice.between(0.78f, 1.16f);
      points[static_cast<size_t>(ring) * sides + i] =
          center + Vec3(std::sin(down) * std::sin(angle) * size.x / 2, std::cos(down) * size.y / 2,
                        std::sin(down) * std::cos(angle) * size.z / 2) * rough;
    }
  const auto at = [&](int ring, int i) { return points[static_cast<size_t>(ring) * sides + i % sides]; };
  const Color own = color;
  for (int ring = 0; ring < rings; ring++)
    for (int i = 0; i < sides; i++) {
      color = shade(own, dice.between(0.86f, 1.08f));
      if (ring < rings - 1)
        triangle(at(ring + 1, i), at(ring + 1, i + 1), at(ring, i));
      if (ring > 0)
        triangle(at(ring, i), at(ring + 1, i + 1), at(ring, i + 1));
    }
  color = own;
}

std::shared_ptr<Mesh> Builder::build(const Pictures &pictures, bool smooth) {
  mesh.textures = pictures;
  if (!pictures) {
    mesh.triangleTextures.clear();
    mesh.cornerUVs.clear();
  }
  // không tô khối nào thì bỏ hẳn, để màu của Model còn có tác dụng
  if (std::ranges::all_of(mesh.triangleColors, [](const Color &c) { return c.r == 255 && c.g == 255 && c.b == 255; }))
    mesh.triangleColors.clear();
  mesh.smooth = smooth;
  return std::make_shared<Mesh>(std::exchange(mesh, Mesh()));
}

// ---------------------------- hình riêng ----------------------------

std::shared_ptr<Mesh> makeRing(float radius, float thick, int around, int sides) {
  auto mesh = std::make_shared<Mesh>();
  mesh->smooth = true;
  for (int i = 0; i < around; i++)
    for (int k = 0; k < sides; k++) {
      const float a = 2 * PI * i / around, b = 2 * PI * k / sides;
      const Vec3 out(std::cos(a), std::sin(a), 0);
      const Vec3 normal = out * std::cos(b) + Vec3(0, 0, std::sin(b));
      mesh->vertices.emplace_back(out * radius + normal * thick, normal);
    }
  const auto at = [&](int i, int k) { return static_cast<uint32_t>((i % around) * sides + k % sides); };
  for (int i = 0; i < around; i++)
    for (int k = 0; k < sides; k++)
      mesh->indices.insert(mesh->indices.end(), {at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k), at(i + 1, k + 1), at(i, k + 1)});
  return mesh;
}

std::shared_ptr<Mesh> makeDish(float radius, float bulge, int around, int rings) {
  auto mesh = std::make_shared<Mesh>();
  mesh->smooth = true;
  // một mảnh của quả cầu lớn: biết bề rộng và độ nhô thì ra bán kính quả cầu
  const float deep = std::abs(bulge), side = bulge < 0 ? -1.0f : 1.0f;
  const float ball = (radius * radius + deep * deep) / (2 * deep);
  const auto add = [&](float x, float y) {
    const float z = std::sqrt(ball * ball - x * x - y * y);
    mesh->vertices.emplace_back(Vec3(x, y, side * (z - (ball - deep))), Vec3(side * x, side * y, z).normalize());
  };
  add(0, 0);
  for (int ring = 1; ring <= rings; ring++)
    for (int i = 0; i < around; i++) {
      const float angle = 2 * PI * i / around, away = radius * ring / rings * 0.9999f;
      add(std::cos(angle) * away, std::sin(angle) * away);
    }
  const auto at = [&](int ring, int i) { return ring == 0 ? 0u : static_cast<uint32_t>(1 + (ring - 1) * around + i % around); };
  for (int ring = 0; ring < rings; ring++)
    for (int i = 0; i < around; i++) {
      mesh->indices.insert(mesh->indices.end(), {at(ring, i), at(ring + 1, i), at(ring + 1, i + 1)});
      if (ring > 0)
        mesh->indices.insert(mesh->indices.end(), {at(ring, i), at(ring + 1, i + 1), at(ring, i + 1)});
    }
  return mesh;
}

std::shared_ptr<Mesh> makeCrystal(float radius, float height, int sides) {
  Builder whole;
  const float neck = height * 0.18f; // phần thân ở giữa cao gấp đôi chừng này
  const auto at = [&](int i, float r, float y) {
    const float angle = 2 * PI * i / sides;
    return Vec3(std::sin(angle) * r, y, std::cos(angle) * r);
  };
  for (int i = 0; i < sides; i++) {
    whole.quad(at(i, radius, -neck), at(i + 1, radius, -neck), at(i + 1, radius * 0.86f, neck), at(i, radius * 0.86f, neck));
    whole.triangle(at(i, radius * 0.86f, neck), at(i + 1, radius * 0.86f, neck), Vec3(0, height / 2, 0));
    whole.triangle(at(i + 1, radius, -neck), at(i, radius, -neck), Vec3(0, -height / 2, 0));
  }
  return whole.build();
}

std::shared_ptr<Mesh> makeWater(float size, int cells, float repeat, float height) {
  auto mesh = std::make_shared<Mesh>();
  mesh->smooth = true;
  // vài con sóng khác hướng, con nào cũng lặp tròn trong repeat mét
  struct Wave {
    int x, z;
    float share, start;
  };
  static const Wave WAVES[] = {{1, 2, 0.5f, 0}, {-3, 1, 0.3f, 1.7f}, {2, -3, 0.22f, 4.1f}, {3, 3, 0.14f, 2.3f}};
  const float turn = 2 * PI / repeat;
  for (int z = 0; z <= cells; z++)
    for (int x = 0; x <= cells; x++) {
      const float px = size * (static_cast<float>(x) / cells - 0.5f), pz = size * (static_cast<float>(z) / cells - 0.5f);
      float y = 0, slopeX = 0, slopeZ = 0;
      for (const Wave &wave : WAVES) {
        const float angle = turn * (wave.x * px + wave.z * pz) + wave.start;
        y += std::sin(angle) * wave.share * height;
        slopeX += std::cos(angle) * wave.share * height * turn * wave.x;
        slopeZ += std::cos(angle) * wave.share * height * turn * wave.z;
      }
      mesh->vertices.emplace_back(Vec3(px, y, pz), Vec3(-slopeX, 1, -slopeZ));
    }
  const auto at = [&](int x, int z) { return static_cast<uint32_t>(z * (cells + 1) + x); };
  for (int z = 0; z < cells; z++)
    for (int x = 0; x < cells; x++)
      mesh->indices.insert(mesh->indices.end(), {at(x, z), at(x, z + 1), at(x + 1, z + 1), at(x, z), at(x + 1, z + 1), at(x + 1, z)});
  return mesh;
}

// ---------------------------- ảnh ----------------------------

// nhiễu mượt, lặp tròn sau mỗi period ô nên ghép ảnh không thấy đường nối
static float softNoise(float x, float y, int period, uint32_t seed) {
  const auto value = [&](int ix, int iy) {
    ix = ((ix % period) + period) % period;
    iy = ((iy % period) + period) % period;
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u + static_cast<uint32_t>(iy) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
  };
  const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
  const float fx = smoothStep(x - ix), fy = smoothStep(y - iy);
  const float top = value(ix, iy) * (1 - fx) + value(ix + 1, iy) * fx;
  const float low = value(ix, iy + 1) * (1 - fx) + value(ix + 1, iy + 1) * fx;
  return top * (1 - fy) + low * fy;
}

static float cloud(int x, int y, int size, uint32_t seed) {
  float sum = 0, share = 0.5f;
  for (int cells = 4; cells <= 32; cells *= 2, share /= 2)
    sum += share * softNoise(static_cast<float>(x) * cells / size, static_cast<float>(y) * cells / size, cells, seed + cells);
  return sum / 0.9375f;
}

Texture paintBricks(const Color &color, uint32_t seed) {
  return paintTexture(64, [&](int x, int y) {
    const int row = y / 16, shifted = (x + (row % 2) * 16) % 64;
    const bool joint = y % 16 == 15 || shifted % 32 == 31;
    const bool shine = y % 16 == 0 || shifted % 32 == 0;
    Dice own(seed + row * 71 + (shifted / 32) * 13);
    const float level = joint ? 0.52f : 0.82f + own.next() * 0.18f + (cloud(x, y, 64, seed) - 0.5f) * 0.34f + (shine ? 0.08f : 0);
    return shade(color, level);
  });
}

Texture paintSlabs(const Color &light, const Color &dark, uint32_t seed) {
  return paintTexture(128, [&](int x, int y) {
    const bool line = x % 64 == 0 || y % 64 == 0;
    const bool odd = (x / 64 + y / 64) % 2;
    const float vein = std::abs(cloud(x, y, 128, seed + odd * 7) - 0.5f);
    const float level = line ? 0.45f : 0.92f + (vein < 0.025f ? (odd ? 0.5f : -0.22f) : 0) + (cloud(y, x, 128, seed + 3) - 0.5f) * 0.18f;
    return shade(odd ? dark : light, level);
  });
}

Texture paintGround(const Color &color, uint32_t seed) {
  return paintTexture(64, [&](int x, int y) {
    Dice speck(seed + x * 7919 + y * 104729);
    speck.next();
    return shade(color, 0.72f + cloud(x, y, 64, seed) * 0.44f + speck.next() * 0.14f);
  });
}

Texture paintPlanks(const Color &color, uint32_t seed) {
  return paintTexture(64, [&](int x, int y) {
    Dice own(seed + (y / 16) * 31);
    const float grain = softNoise(x * 4 / 64.0f, y * 32 / 64.0f, 32, seed);
    return shade(color, y % 16 == 0 ? 0.5f : 0.78f + own.next() * 0.16f + grain * 0.2f);
  });
}

Texture paintStripes(const Color &a, const Color &b) {
  return paintTexture(32, [&](int x, int y) { return ((x + y) / 8) % 2 ? a : b; });
}
