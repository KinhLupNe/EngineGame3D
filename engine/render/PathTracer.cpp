#include "engine/render/PathTracer.h"
#include "engine/platform/Log.h"
#include "engine/platform/Parallel.h"
#include "engine/render/BoxTree.h"
#include "engine/render/GpuTracer.h"
#include "engine/render/LightMath.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
// Vec3 của engine nằm ở file .cpp khác. Ở đây mỗi giây tính hàng tỉ phép nên cần loại gọn hẳn.
struct V {
  float x, y, z;
};

inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, V b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline V operator*(V a, float t) { return {a.x * t, a.y * t, a.z * t}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V unit(V a) { return a * (1 / std::sqrt((std::max)(1e-20f, dot(a, a)))); }
inline float largest(V a) { return (std::max)({a.x, a.y, a.z}); }
inline V low(V a, V b) { return {(std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::min)(a.z, b.z)}; }
inline V high(V a, V b) { return {(std::max)(a.x, b.x), (std::max)(a.y, b.y), (std::max)(a.z, b.z)}; }
inline V from(const Vec3 &v) { return {v.x, v.y, v.z}; }
inline Vec3 to(V v) { return Vec3(v.x, v.y, v.z); }

using LightMath::toDisplay, LightMath::toLinear, LightMath::schlick;

struct ColorTable {
  float value[256];

  ColorTable() {
    for (int i = 0; i < 256; i++)
      value[i] = toLinear(i / 255.0f);
  }
};

const ColorTable LINEAR;

inline V linear(const Color &c) { return {LINEAR.value[c.r], LINEAR.value[c.g], LINEAR.value[c.b]}; }

// Độ sáng của đèn trong engine được chỉnh bằng mắt trên màn hình, nên phải đổi sang tuyến tính.
// Chỉ đổi độ sáng, giữ nguyên sắc, không thì nắng hơi vàng thành cam đậm.
inline V linear(const Vec3 &light) {
  const float top = (std::max)({light.x, light.y, light.z});
  return top <= 0 ? V{} : V{light.x, light.y, light.z} * (toLinear(top) / top);
}

// PCG, mỗi điểm mỗi lượt một dãy số riêng nên chia luồng kiểu gì cũng ra cùng một hình
struct Random {
  uint32_t state;

  Random(uint32_t x, uint32_t y, uint32_t pass) {
    state = x * 1973u + y * 9277u + pass * 26699u + 1;
    for (int i = 0; i < 3; i++)
      next();
  }

  uint32_t next() {
    state = state * 747796405u + 2891336453u;
    const uint32_t word = ((state >> ((state >> 28) + 4)) ^ state) * 277803737u;
    return (word >> 22) ^ word;
  }

  float real() { return (next() >> 8) * (1 / 16777216.0f); } // từ 0 tới dưới 1

  V inSphere() {
    while (true) {
      const V p{real() * 2 - 1, real() * 2 - 1, real() * 2 - 1};
      const float l = dot(p, p);
      if (l < 1 && l > 1e-6f)
        return p;
    }
  }

  V onSphere() { return unit(inSphere()); }
};

struct Ray {
  V from, way;
};

struct Facet {
  V a, ab, ac;
  uint32_t surface; // số thứ tự trong surfaces
};

// phần chỉ cần khi đã trúng
struct Surface {
  V normal;       // của mặt phẳng, hướng ra ngoài
  V corner[3];    // pháp tuyến ba góc, dùng khi smooth
  Vec2 uv[3];
  V imageRight, imageUp; // chiều của ảnh trên mặt này, dùng khi ảnh gồ ghề
  const Texture *texture;
  Color color;
  float gloss, glow, refraction;
  bool smooth, hidden, cutout, translucent, clean; // clean: không dính vết dán
};

struct Hit {
  float distance;
  uint32_t triangle;
  float b, c;
};

inline V from(const TreePoint &p) { return {p.x, p.y, p.z}; }
inline TreePoint point(V v) { return {v.x, v.y, v.z}; }
} // namespace

struct PathTracer::Impl {
  std::vector<Facet> triangles;
  std::vector<Surface> surfaces;
  std::vector<TreeNode> nodes;
  std::vector<const PointLight *> lamps;
  std::vector<DecalBox> decals;
  const FragmentShader *shader = nullptr;
  Sky sky;
  V toSun{}, sun{};
  float fogStart = 0, fogEnd = 0;

  std::vector<V> sum;
  int passes = 0, width = 0, height = 0;
  Camera camera;
  Settings used;
  std::unique_ptr<GpuTracer> gpu; // trống là tính bằng CPU

  // false nếu card gặp sự cố, khi đó đã chuyển sang CPU
  bool traceOnGpu(const Settings &settings, const Camera &camera, int width, int height, float milliseconds,
                  int exactly);

  void addModel(const Model &model);

  void build();

  Hit closest(const Ray &ray, bool primary) const;

  bool blocked(const Ray &ray, float distance) const;

  // gọi visit(tam giác) cho mọi tam giác có thể trúng, visit trả về khoảng cách xa nhất còn quan tâm
  template <typename Visit> void walk(const Ray &ray, float limit, Visit visit) const;

  V directLight(V place, V normal, V view, float gloss, V &shine, Random &random) const;

  V follow(Ray ray, Random &random) const;
};

PathTracer::PathTracer(bool useGpu) : impl(std::make_unique<Impl>()) {
  if (useGpu)
    impl->gpu = GpuTracer::create();
}
PathTracer::~PathTracer() = default;
PathTracer::PathTracer(PathTracer &&) noexcept = default;
PathTracer &PathTracer::operator=(PathTracer &&) noexcept = default;

// ---------------------------- dựng cảnh ----------------------------

void PathTracer::Impl::addModel(const Model &model) {
  if (!model.mesh || model.mesh->indices.empty())
    return;
  const Mesh &mesh = *model.mesh;
  const Mat4 world = model.getWorldMatrix(), turned = model.getNormalMatrix();
  std::vector<V> places, normals;
  for (const Vertex &vertex : mesh.vertices) {
    const Vec3 &p = vertex.positon, &n = vertex.normalize;
    const Vec4 q = world * Vec4(p.x, p.y, p.z, 1), m = turned * Vec4(n.x, n.y, n.z, 0);
    places.push_back({q.x, q.y, q.z});
    normals.push_back(unit({m.x, m.y, m.z}));
  }
  const Look &look = model.getLook();
  for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
    const uint32_t i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
    const V a = places[i0], ab = places[i1] - a, ac = places[i2] - a;
    const V n = cross(ab, ac);
    if (dot(n, n) < 1e-18f)
      continue; // bẹp dí
    Surface s{};
    s.normal = unit(n);
    s.smooth = mesh.smooth;
    s.corner[0] = normals[i0], s.corner[1] = normals[i1], s.corner[2] = normals[i2];
    s.color = model.getColor(k / 3);
    s.texture = model.getTexture(k / 3);
    if (s.texture) {
      for (int i = 0; i < 3; i++)
        s.uv[i] = Vec2(mesh.cornerUVs[k + i].x * model.getRepeat(), mesh.cornerUVs[k + i].y * model.getRepeat());
      Vec3 right, up;
      LightMath::imageAxes(to(ab), to(ac), s.uv[1].x - s.uv[0].x, s.uv[1].y - s.uv[0].y, s.uv[2].x - s.uv[0].x, s.uv[2].y - s.uv[0].y, right, up);
      s.imageRight = from(right), s.imageUp = from(up);
      s.cutout = s.texture->getKind() == Texture::Kind::CUTOUT;
      s.translucent = s.texture->getKind() == Texture::Kind::TRANSLUCENT;
    }
    s.gloss = std::clamp(look.gloss, 0.0f, 1.0f);
    s.glow = look.glow;
    s.refraction = look.refraction;
    s.hidden = !model.visible;
    s.clean = !model.takesDecals;
    triangles.push_back({a, ab, ac, static_cast<uint32_t>(surfaces.size())});
    surfaces.push_back(s);
  }
}

void PathTracer::Impl::build() {
  std::vector<TreeBox> boxes(triangles.size());
  for (size_t i = 0; i < triangles.size(); i++) {
    const Facet &t = triangles[i];
    boxes[i].include(point(t.a));
    boxes[i].include(point(t.a + t.ab));
    boxes[i].include(point(t.a + t.ac));
  }
  std::vector<uint32_t> order;
  buildTree(boxes, nodes, order);
  std::vector<Facet> sorted;
  sorted.reserve(triangles.size());
  for (uint32_t i : order)
    sorted.push_back(triangles[i]);
  triangles = std::move(sorted);
}

void PathTracer::setScene(const Scene &scene, const FragmentShader &shader, const Sky &sky,
                          float fogStart, float fogEnd) {
  impl->triangles.clear();
  impl->surfaces.clear();
  for (const Model *model : scene.get_models())
    impl->addModel(*model);
  impl->build();
  impl->lamps.assign(scene.get_lights().begin(), scene.get_lights().end());
  impl->decals = collectDecals(scene.get_decals(), scene.get_camera() ? scene.get_camera()->pos : Vec3(), 64);
  impl->shader = &shader;
  impl->sky = sky;
  impl->toSun = unit(from(shader.getDistantLight().getDirection(Vec3())));
  impl->sun = linear(shader.getDistantLight().getRadiance(Vec3()));
  impl->fogStart = fogStart;
  impl->fogEnd = fogEnd;
  impl->passes = 0;
  if (impl->gpu) {
    GpuWorld world;
    world.update(scene, shader, sky, fogStart, fogEnd);
    impl->gpu->setWorld(world);
  }
}

// ---------------------------- tính bằng card màn hình ----------------------------

bool PathTracer::Impl::traceOnGpu(const Settings &settings, const Camera &camera, int width, int height,
                                  float milliseconds, int exactly) {
  GpuView view = GpuView::from(camera, width, height);
  view.bounces = settings.bounces;
  view.aperture = settings.aperture;
  view.focus = (std::max)(0.05f, settings.focus);
  view.vignette = settings.vignette;
  view.smooth = settings.smooth;
  bool good = true;
  if (exactly > 0) // chia nhỏ, một lần gửi quá nặng thì Windows tưởng card bị treo
    for (int done = 0; done < exactly && good; done += 8)
      good = gpu->submit(view, milliseconds, (std::min)(8, exactly - done)) && (done + 8 < exactly || gpu->fetch());
  else
    good = gpu->submit(view, milliseconds) && gpu->fetch();
  if (good)
    return true;
  Log::warn("Card màn hình gặp sự cố, chuyển sang tính bằng CPU");
  gpu.reset();
  passes = 0;
  return false;
}

bool PathTracer::isOnGpu() const { return impl->gpu != nullptr; }

float PathTracer::getGpuMilliseconds() const { return impl->gpu ? impl->gpu->getMilliseconds() : 0; }

void PathTracer::traceExactly(const Camera &camera, int width, int height, int passes) {
  if (impl->shader && impl->gpu && impl->traceOnGpu(settings, camera, width, height, 10, passes))
    return;
  for (int i = 0; i < passes; i++)
    trace(camera, width, height, 0);
}

// ---------------------------- dò tia ----------------------------

template <typename Visit>
void PathTracer::Impl::walk(const Ray &ray, float limit, Visit visit) const {
  if (nodes.empty())
    return;
  const auto flip = [](float v) { return 1 / (std::abs(v) < 1e-12f ? (v < 0 ? -1e-12f : 1e-12f) : v); };
  const V inverse{flip(ray.way.x), flip(ray.way.y), flip(ray.way.z)};
  const auto enter = [&](const TreeNode &node) {
    const V t0 = (from(node.low) - ray.from) * inverse, t1 = (from(node.high) - ray.from) * inverse;
    const V near_ = low(t0, t1), far_ = high(t0, t1);
    const float in = (std::max)({near_.x, near_.y, near_.z, 0.0f});
    const float out = (std::min)({far_.x, far_.y, far_.z}) * 1.000001f;
    return in <= out && in < limit ? in : 1e30f;
  };
  struct Waiting {
    uint32_t node;
    float distance;
  };
  Waiting stack[96];
  int waiting = 0;
  uint32_t current = 0;
  if (enter(nodes[0]) >= 1e30f)
    return;
  while (true) {
    const TreeNode &node = nodes[current];
    if (node.count > 0) {
      for (uint32_t i = node.first; i < node.first + node.count; i++)
        limit = visit(i, limit);
    } else {
      uint32_t near_ = node.first, far_ = node.first + 1;
      float a = enter(nodes[near_]), b = enter(nodes[far_]);
      if (b < a) {
        std::swap(a, b);
        std::swap(near_, far_);
      }
      if (b < 1e30f && waiting < 96) // con gần đi trước, con xa để dành
        stack[waiting++] = {far_, b};
      if (a < 1e30f) {
        current = near_;
        continue;
      }
    }
    do {
      if (waiting == 0)
        return;
      waiting--;
    } while (stack[waiting].distance >= limit);
    current = stack[waiting].node;
  }
}

// Möller-Trumbore. Trả về khoảng cách, âm là trượt. facing > 0 là tia đâm vào mặt trước.
static inline float strike(const Facet &t, const Ray &ray, float &b, float &c, float &facing) {
  const V p = cross(ray.way, t.ac);
  facing = dot(t.ab, p);
  if (std::abs(facing) < 1e-12f)
    return -1;
  const float inverse = 1 / facing;
  const V d = ray.from - t.a;
  b = dot(d, p) * inverse;
  if (b < 0 || b > 1)
    return -1;
  const V q = cross(d, t.ab);
  c = dot(ray.way, q) * inverse;
  if (c < 0 || b + c > 1)
    return -1;
  return dot(t.ac, q) * inverse;
}

static Texel texelOf(const Surface &s, float b, float c) {
  const float a = 1 - b - c;
  if (s.texture->isSoft()) {
    float right, up;
    return s.texture->sampleSoft(s.uv[0].x * a + s.uv[1].x * b + s.uv[2].x * c, s.uv[0].y * a + s.uv[1].y * b + s.uv[2].y * c, 0, right, up);
  }
  return s.texture->sample(s.uv[0].x * a + s.uv[1].x * b + s.uv[2].x * c,
                           s.uv[0].y * a + s.uv[1].y * b + s.uv[2].y * c);
}

Hit PathTracer::Impl::closest(const Ray &ray, bool primary) const {
  Hit hit{1e30f, 0, 0, 0};
  walk(ray, 1e30f, [&](uint32_t i, float limit) {
    float b = 0, c = 0, facing = 0;
    const float distance = strike(triangles[i], ray, b, c, facing);
    if (distance <= 1e-4f || distance >= limit)
      return limit;
    const Surface &s = surfaces[triangles[i].surface];
    if (facing < 0 && s.refraction <= 0)
      return limit; // mặt sau thì trong suốt, y như lúc chơi. Thủy tinh thì cần cả mặt sau.
    if (primary && s.hidden)
      return limit;
    if (s.cutout && texelOf(s, b, c).alpha < 128)
      return limit;
    hit = {distance, i, b, c};
    return distance;
  });
  return hit;
}

bool PathTracer::Impl::blocked(const Ray &ray, float distance) const {
  bool found = false;
  walk(ray, distance, [&](uint32_t i, float limit) {
    float b = 0, c = 0, facing = 0;
    if (found)
      return 0.0f;
    const float t = strike(triangles[i], ray, b, c, facing);
    if (t <= 1e-4f || t >= limit)
      return limit;
    const Surface &s = surfaces[triangles[i].surface];
    // vỏ bóng đèn không chắn chính nó, kính cho sáng đi qua
    if (s.glow > 0.5f || s.translucent || s.refraction > 0 || (s.cutout && texelOf(s, b, c).alpha < 128))
      return limit;
    found = true;
    return 0.0f;
  });
  return found;
}

// Ánh sáng đi thẳng từ mặt trời và đèn tới một điểm. Bắn thẳng về phía đèn chứ không chờ tia
// ngẫu nhiên tình cờ trúng, nhờ vậy hình sạch nhanh hơn rất nhiều.
// view: hướng tia đi tới. gloss lớn hơn 0 thì cộng cả đốm loáng của chính những ngọn đèn đó vào shine: đèn
// chỉ là một điểm nên tia bật ngẫu nhiên không bao giờ trúng nó.
V PathTracer::Impl::directLight(V place, V normal, V view, float gloss, V &shine, Random &random) const {
  V light{};
  const auto loaded = [&](V way, float facing, V bright) {
    light = light + bright * facing;
    if (gloss > 0)
      shine = shine + bright * LightMath::highlight(dot(normal, unit(way - view)), facing, gloss);
  };
  if (largest(sun) > 0) {
    const V way = unit(toSun + random.inSphere() * 0.02f); // mặt trời có bề rộng nên bóng mềm dần
    const float facing = dot(way, normal);
    if (facing > 0 && !blocked({place, way}, 1e30f))
      loaded(way, facing, sun);
  }
  // nhiều đèn thì mỗi lần chỉ thử một, đèn nào sáng hơn thì dễ được chọn hơn
  V chosen{};
  float total = 0, weight = 0;
  const PointLight *lamp = nullptr;
  const Vec3 point = to(place);
  for (const PointLight *candidate : lamps) {
    const V radiance = linear(candidate->getRadiance(point));
    const float power = largest(radiance) * (std::max)(0.0f, dot(unit(from(candidate->getPosition()) - place), normal) + 0.05f);
    if (power <= 0)
      continue;
    total += power;
    if (random.real() * total < power) {
      lamp = candidate;
      chosen = radiance;
      weight = power;
    }
  }
  if (lamp) {
    const V target = from(lamp->getPosition()) + random.inSphere() * 0.08f - place;
    const float distance = std::sqrt(dot(target, target));
    const V way = target * (1 / (std::max)(1e-6f, distance));
    const float facing = dot(way, normal);
    if (facing > 0 && !blocked({place, way}, distance))
      loaded(way, facing, chosen * (total / weight));
  }
  return light;
}

V PathTracer::Impl::follow(Ray ray, Random &random) const {
  V light{}, strength{1, 1, 1};
  bool sharp = true;   // từ mắt tới giờ chỉ qua gương và kính, chưa chạm mặt nhám nào
  bool primary = true; // chưa trúng gì
  float fog = 0;
  V haze{};
  int passed = 0;
  for (int bounce = 0; bounce <= used.bounces;) {
    const Hit hit = closest(ray, primary);
    if (hit.distance >= 1e30f) {
      const Vec3 way = to(ray.way);
      // tia khuếch tán thì chỉ lấy ánh sáng nền: mặt trời đã tính riêng rồi, không tính hai lần
      const V sky_ = sharp ? linear(sky.at(way)) : linear(shader->ambient(way));
      light = light + strength * sky_;
      break;
    }
    const Facet &t = triangles[hit.triangle];
    const Surface &s = surfaces[t.surface];
    const V place = ray.from + ray.way * hit.distance;
    if (primary && fogEnd > fogStart) {
      fog = std::clamp((hit.distance - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
      haze = linear(sky.hazeAt(to(ray.way)));
    }
    primary = false;

    V color = linear(s.color);
    if (s.texture) {
      const Texel texel = texelOf(s, hit.b, hit.c);
      color = color * linear(texel.color);
      if (s.translucent && random.real() * 255 >= texel.alpha) {
        if (++passed > 16)
          break;
        ray.from = place + ray.way * 1e-3f; // lọt qua, không đổi hướng
        continue;
      }
    }

    const bool inside = dot(ray.way, s.normal) > 0;
    V normal = s.normal;
    if (s.smooth) {
      normal = unit(s.corner[0] * (1 - hit.b - hit.c) + s.corner[1] * hit.b + s.corner[2] * hit.c);
      if ((dot(ray.way, normal) > 0) != inside)
        normal = s.normal;
    }
    if (sharp && s.texture && s.texture->hasRelief()) {
      const float a = 1 - hit.b - hit.c;
      const float u = s.uv[0].x * a + s.uv[1].x * hit.b + s.uv[2].x * hit.c, v = s.uv[0].y * a + s.uv[1].y * hit.b + s.uv[2].y * hit.c;
      float right, up;
      if (s.texture->isSoft()) {
        s.texture->sampleSoft(u, v, 0, right, up);
      } else {
        const Slope slope = s.texture->slopeAt(u, v);
        right = slope.right / 127.0f, up = slope.up / 127.0f;
      }
      const V rough = from(LightMath::tilt(to(normal), to(s.imageRight), to(s.imageUp), right, up));
      if ((dot(ray.way, rough) > 0) == inside)
        normal = rough;
    }
    if (sharp && s.refraction <= 0 && !s.clean) // tia đã tản thì vết nhỏ không còn thấy được
      for (const DecalBox &decal : decals) {
        Color paint;
        const float amount = decal.cover(to(place), to(normal), 0, paint);
        if (amount > 0)
          color = color * (1 - amount) + linear(paint) * amount;
      }
    bounce++;

    if (s.refraction > 0) { // thủy tinh: một phần bật lại, một phần đi xuyên và gãy hướng
      const V out = inside ? normal * -1 : normal;
      const float ratio = inside ? s.refraction : 1 / s.refraction;
      const float cosine = (std::min)(1.0f, -dot(ray.way, out));
      const float sine = ratio * std::sqrt((std::max)(0.0f, 1 - cosine * cosine));
      const float straight = (1 - s.refraction) / (1 + s.refraction);
      V way;
      if (sine > 1 || random.real() < schlick(cosine, straight * straight)) {
        way = ray.way + out * (2 * cosine);
      } else {
        const V across = (ray.way + out * cosine) * ratio;
        way = across - out * std::sqrt((std::max)(0.0f, 1 - dot(across, across)));
        strength = strength * color;
      }
      way = unit(way);
      ray = {place + s.normal * (dot(way, s.normal) > 0 ? 1e-3f : -1e-3f), way};
      continue;
    }

    light = light + strength * color * s.glow;
    // Mặt nhám. Lưới cong mà ít tam giác thì đẩy điểm ra tới mặt cong thật, không thì mép bóng
    // hiện hình răng cưa theo từng tam giác (Hanika, Hacking the Shadow Terminator).
    V start = place;
    if (s.smooth) {
      const V corners[3] = {t.a, t.a + t.ab, t.a + t.ac};
      const float weights[3] = {1 - hit.b - hit.c, hit.b, hit.c};
      V shift{};
      for (int i = 0; i < 3; i++)
        shift = shift - s.corner[i] * ((std::min)(0.0f, dot(place - corners[i], s.corner[i])) * weights[i]);
      start = place + shift;
    }
    start = start + s.normal * 1e-3f;
    V shine{};
    const V lit = directLight(start, normal, ray.way, s.gloss, shine, random);
    if (s.gloss > 0) { // kim loại: bật như gương, càng ít bóng thì càng tản
      const float mirrored = LightMath::mirrorShare((std::max)(0.0f, -dot(ray.way, normal)), s.gloss);
      const V white{1, 1, 1}, metal = white + (color - white) * s.gloss;
      V spot = strength * metal * shine * mirrored;
      if (bounce > 1)
        spot = spot * (std::min)(1.0f, 3 / (std::max)(1e-6f, largest(spot)));
      light = light + spot;
      if (random.real() < mirrored) {
        const V mirror = ray.way - normal * (2 * dot(ray.way, normal));
        const V way = unit(mirror + random.inSphere() * ((1 - s.gloss) * 0.5f));
        if (dot(way, s.normal) <= 0)
          break;
        strength = strength * metal;
        ray = {place + s.normal * 1e-3f, way};
        continue;
      }
    }
    strength = strength * color * 0.95f;
    V direct = strength * lit;
    if (bounce > 1) // tia nảy lạc vào chỗ quá chói thì ghìm lại, kẻo thành đốm trắng lâu tan
      direct = direct * (std::min)(1.0f, 3 / (std::max)(1e-6f, largest(direct)));
    light = light + direct;

    if (bounce > 3) { // tia đã yếu thì thường bỏ, tia sống sót được bù lại cho đủ
      const float keep = std::clamp(largest(strength), 0.05f, 0.95f);
      if (random.real() >= keep)
        break;
      strength = strength * (1 / keep);
    }
    const V way = unit(normal + random.onSphere() * 0.999f);
    if (dot(way, s.normal) <= 0)
      break;
    ray = {start, way};
    sharp = false;
  }
  return light * (1 - fog) + haze * fog;
}

// ---------------------------- dồn lượt ----------------------------

void PathTracer::trace(const Camera &camera, int width, int height, float milliseconds) {
  Impl &d = *impl;
  const auto same = [&] {
    const Camera &c = d.camera;
    return c.pos == camera.pos && c.yaw == camera.yaw && c.pitch == camera.pitch &&
           c.roll == camera.roll && c.fovY == camera.fovY && c.aspect == camera.aspect;
  };
  if (!d.shader)
    return;
  if (d.gpu && d.traceOnGpu(settings, camera, width, height, milliseconds, 0))
    return;
  if (d.passes == 0 || width != d.width || height != d.height || !(settings == d.used) || !same()) {
    d.sum.assign(static_cast<size_t>(width) * height, V{});
    d.passes = 0;
    d.width = width;
    d.height = height;
    d.camera = camera;
    d.used = settings;
  }
  const V eye = from(camera.pos), forward = from(camera.getForward());
  const float halfHeight = std::tan(camera.fovY * 0.5f), halfWidth = halfHeight * camera.aspect;
  const V right = from(camera.getRight()), up = from(camera.getUp());
  const float focus = (std::max)(0.05f, settings.focus);

  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  do {
    const uint32_t pass = static_cast<uint32_t>(d.passes);
    parallelFor(height, [&](int first, int last) {
      for (int y = first; y < last; y++)
        for (int x = 0; x < width; x++) {
          Random random(x, y, pass);
          // rung trong phạm vi một điểm ảnh, dồn lại thì mép vật hết răng cưa
          const float sx = ((x + random.real()) * 2 / width - 1) * halfWidth;
          const float sy = ((y + random.real()) * 2 / height - 1) * halfHeight;
          V way = forward + right * sx + up * sy;
          V origin = eye;
          if (settings.aperture > 0) { // ống kính thật: tia xuất phát từ khắp mặt kính, gặp nhau ở chỗ nét
            const float angle = random.real() * 6.2831853f;
            const float radius = std::sqrt(random.real()) * settings.aperture / 2;
            const V lens = right * (std::cos(angle) * radius) + up * (std::sin(angle) * radius);
            origin = eye + lens;
            way = way * focus - lens;
          }
          way = unit(way);
          V color = d.follow({origin, way}, random);
          if (settings.vignette > 0) {
            const float c = (std::max)(0.0f, dot(way, forward));
            color = color * (std::max)(0.0f, 1 - settings.vignette * (1 - c * c * c * c));
          }
          V &total = d.sum[static_cast<size_t>(y) * width + x];
          total = total + color;
        }
    });
    d.passes++;
  } while (std::chrono::duration<float, std::milli>(Clock::now() - start).count() < milliseconds);
}

int PathTracer::getPasses() const { return impl->gpu ? impl->gpu->getPasses() : impl->passes; }

Color PathTracer::colorAt(int x, int y) const {
  if (impl->gpu)
    return impl->gpu->colorAt(x, y);
  const V v = impl->sum[static_cast<size_t>(y) * impl->width + x] * (1.0f / (std::max)(1, impl->passes));
  const auto channel = [](float light) { return LightMath::encode(LightMath::soften(light)); };
  return {channel(v.x), channel(v.y), channel(v.z)};
}

float PathTracer::distanceTo(const Vec3 &origin, const Vec3 &direction) const {
  const float distance = impl->closest({from(origin), unit(from(direction))}, true).distance;
  return distance >= 1e30f ? 0.0f : distance;
}
