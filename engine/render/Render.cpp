#include "engine/render/Render.h"
#include "engine/platform/Log.h"
#include "engine/platform/Profiler.h"
#include "engine/math/Math.h"
#include "engine/platform/Parallel.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>

static const uint32_t NO_FACE = 0xFFFFFFFF;
// Màn hình chia thành chừng này ô cho các nhân CPU tô. Chia ô vuông chứ không chia dải ngang, vì cảnh
// ngoài trời thì gần như mọi vật dồn vào mấy dòng quanh chân trời.
static const int COLUMNS = 10, ROWS = 12;

void Render::drawFrame(bool plain) {
  if (!scene.get_camera()) {
    Log::error("Chưa có camera nên không vẽ được, gọi scene.set_camera trước");
    frameBuffer.clear({40, 0, 40});
    return;
  }
  const View view = makeView();
  const bool traced = live && !photo && !plain && startLive();
  {
    ProfileScope scope("đặt vật");
    poseModels(view);
  }
  shadowReady = shadow && (!traced || mist > 0); // lúc dò tia chỉ khói cần tới bóng này, bỏ đi cho nhẹ
  if (shadowReady) {
    ProfileScope scope("bóng nắng");
    drawSunShadow();
  }
  {
    ProfileScope scope("bề mặt");
    drawSurfaces(view);
  }
  if ((!photo && !traced) || mist > 0) {
    ProfileScope scope("đèn");
    assignLights(view);
  }
  if (photo) {
    drawPhoto(view);
    return;
  }
  if (traced) {
    drawLive(view);
    return;
  }
  assignDecals(view);
  if (bounceStrength > 0) {
    ProfileScope scope("sáng hắt");
    updateBounce(view);
  }

  {
    // chiếu sáng: chỉ tính cho mặt nhìn thấy được, chia từng dòng cho các nhân CPU
    ProfileScope scope("tô màu");
    parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
      for (int y = first; y < last; y++)
        for (int x = 0; x < frameBuffer.getWidth(); x++) {
          const Surface &surface = surfaces[static_cast<size_t>(y) * frameBuffer.getWidth() + x];
          uint8_t alpha;
          frameBuffer.set(x, y, surface.face == NO_FACE ? Pixel(sky.at(view.rayAt(x, y)), 0)
                                                        : shade(x, y, surface, view, alpha));
        }
    });
  }

  {
    ProfileScope scope("kính, hạt, nét");
    drawTranslucents(view);
  }
  lightMist(view);
  drawMist(view);
  ProfileScope scope("kính, hạt, nét");
  drawParticles(view);
  drawLines(lines, view);
  drawLines(debugLines, view);
}

bool Render::setLive(bool on) {
  if (!on) {
    live.reset();
    return true;
  }
  if (live)
    return true;
  auto fresh = std::make_unique<Live>();
  fresh->tracer = GpuTracer::create();
  if (!fresh->tracer)
    return false;
  live = std::move(fresh);
  return true;
}

bool Render::startLive() {
  ProfileScope scope("gửi cảnh cho card");
  live->world.update(scene, shader, sky, fogStart, fogEnd);
  live->tracer->setWorld(live->world);
  GpuView view = GpuView::from(*scene.get_camera(), frameBuffer.getWidth(), frameBuffer.getHeight());
  view.bounces = 4; // nảy thêm nữa thì khó nhận ra mà tốn tia
  view.smooth = liveSmooth;
  view.live = true;
  if (live->tracer->submit(view, 8.5f)) // cả khung hình có 16,7 ms, chừa phần cho CPU và đưa ra màn hình
    return true;
  Log::warn("Card màn hình gặp sự cố, quay về cách vẽ thường");
  live.reset();
  return false;
}

void Render::drawLive(const View &view) {
  lightMist(view); // card đang dò tia, CPU rảnh
  {
    ProfileScope scope("chờ card dò tia");
    live->tracer->fetch();
  }
  for (int y = 0; y < view.height; y++)
    for (int x = 0; x < view.width; x++) {
      const Color color = live->tracer->colorAt(x, y);
      const bool empty = surfaces[static_cast<size_t>(y) * view.width + x].face == NO_FACE;
      frameBuffer.set(x, y, Pixel(color, empty ? 0 : (std::max)({color.r, color.g, color.b, uint8_t{1}})));
    }
  drawMist(view);
  ProfileScope scope("kính, hạt, nét");
  drawParticles(view);
  drawLines(lines, view);
  drawLines(debugLines, view);
}

void Render::startPhoto(bool useGpu) {
  photo.emplace(useGpu);
  photo->setScene(scene, shader, sky, fogStart, fogEnd);
}

void Render::drawPhoto(const View &view) {
  lightMist(view);
  {
    ProfileScope scope("dò tia");
    // card làm việc trong lúc CPU lo chuyện khác, nên chỉ xin vừa đủ để còn kịp 60 hình/giây
    photo->trace(*scene.get_camera(), view.width, view.height, photo->isOnGpu() ? 10.0f : 25.0f);
  }
  for (int y = 0; y < view.height; y++)
    for (int x = 0; x < view.width; x++) {
      const Color color = photo->colorAt(x, y);
      const bool empty = surfaces[static_cast<size_t>(y) * view.width + x].face == NO_FACE;
      frameBuffer.set(x, y, Pixel(color, empty ? 0 : (std::max)({color.r, color.g, color.b, uint8_t{1}})));
    }
  drawMist(view);
  // lửa khói không phải tam giác nên vẽ đè lên như lúc chơi
  drawParticles(view);
}

Vec3 Render::lightAround(const Vec3 &position) const {
  const Vec3 up(0, 1, 0), down(0, -1, 0);
  Vec3 light = (shader.ambient(up) + shader.ambient(down)) * 0.5f;
  const Vec3 sun = shader.getDistantLight().getRadiance(position);
  if (sun.x > 0 || sun.y > 0 || sun.z > 0)
    light = light + sun * (0.5f * (shadow && shadowReady ? shadow->lightAt(position, up) : 1.0f));
  for (const PointLight *lamp : scene.get_lights())
    light = light + lamp->getRadiance(position) * 0.5f;
  return light;
}

// Lượt 5: hạt. Vẽ từ xa tới gần như kính, chỗ hạt chạm vào vật thì mờ dần chứ không cắt phựt.
void Render::drawParticles(const View &view) {
  sprites.clear();
  for (const Particles *cloud : scene.get_particles()) {
    const Particles::Settings &s = cloud->settings;
    for (const Particles::Particle &p : cloud->getParticles()) {
      const Vec3 d = p.position - view.position;
      const float distance = Vec3::multi(d, view.forward);
      if (distance <= view.zNear || distance > view.zFar)
        continue;
      const float t = p.age / p.life;
      const float size = s.sizeStart + (s.sizeEnd - s.sizeStart) * t;
      Sprite sprite;
      sprite.distance = distance;
      sprite.x = (Vec3::multi(d, view.right) / distance / view.halfWidth + 1) / 2 * view.width - 0.5f;
      sprite.y = (Vec3::multi(d, view.up) / distance / view.halfHeight + 1) / 2 * view.height - 0.5f;
      sprite.size = size;
      sprite.radius = (std::max)(0.6f, size / (distance * view.pixelSize)); // xa mấy cũng còn một chấm
      if (sprite.x + sprite.radius < 0 || sprite.y + sprite.radius < 0 ||
          sprite.x - sprite.radius > view.width || sprite.y - sprite.radius > view.height)
        continue;
      sprite.alpha = (s.alphaStart + (s.alphaEnd - s.alphaStart) * t) *
                     (s.fadeIn > 0 ? (std::min)(1.0f, t / s.fadeIn) : 1.0f);
      sprite.alpha *= std::clamp((distance - view.zNear) / (size * 2), 0.0f, 1.0f); // đi xuyên qua thì tan dần
      sprite.color = mixColor(s.colorStart, s.colorEnd, t);
      sprite.glow = s.glow;
      sprite.additive = s.additive;
      sprite.position = p.position;
      sprites.push_back(sprite);
    }
  }
  if (sprites.empty())
    return;
  std::sort(sprites.begin(), sprites.end(),
            [](const Sprite &a, const Sprite &b) { return a.distance > b.distance; });

  // hạt nhỏ nên cả hạt nhận ánh sáng và sương như nhau
  parallelFor(static_cast<int>(sprites.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      Sprite &sprite = sprites[i];
      const Vec3 light = sprite.glow < 1 ? lightAround(sprite.position) : Vec3();
      const auto lit = [&](uint8_t channel, float amount) {
        return static_cast<uint8_t>(channel * (std::min)(1.0f, amount + sprite.glow) + 0.5f);
      };
      sprite.color = {lit(sprite.color.r, light.x), lit(sprite.color.g, light.y),
                      lit(sprite.color.b, light.z)};
      if (fogEnd > fogStart) {
        const Vec3 d = sprite.position - view.position;
        const float fog = std::clamp((std::sqrt(Vec3::multi(d, d)) - fogStart) / (fogEnd - fogStart),
                                     0.0f, 1.0f);
        if (sprite.additive) // cộng thêm ánh sáng thì xa quá chỉ việc yếu đi
          sprite.alpha *= 1 - fog;
        else
          sprite.color = mixColor(sprite.color, sky.hazeAt(d), fog);
      }
    }
  });

  static const int BANDS = 12;
  parallelFor(BANDS, [&](int first, int last) {
    const int low = view.height * first / BANDS, high = view.height * last / BANDS;
    for (const Sprite &sprite : sprites) {
      const int left = (std::max)(0, static_cast<int>(std::ceil(sprite.x - sprite.radius)));
      const int right = (std::min)(view.width - 1, static_cast<int>(std::floor(sprite.x + sprite.radius)));
      const int bottom = (std::max)(low, static_cast<int>(std::ceil(sprite.y - sprite.radius)));
      const int top = (std::min)(high - 1, static_cast<int>(std::floor(sprite.y + sprite.radius)));
      for (int y = bottom; y <= top; y++)
        for (int x = left; x <= right; x++) {
          const float dx = (x - sprite.x) / sprite.radius, dy = (y - sprite.y) / sprite.radius;
          const float inside = 1 - dx * dx - dy * dy;
          if (inside <= 0)
            continue;
          const Surface &surface = surfaces[static_cast<size_t>(y) * view.width + x];
          float room = 1;
          if (surface.face != NO_FACE)
            room = (distanceAt(surface.depth, view) - sprite.distance) / sprite.size + 0.5f;
          if (room <= 0)
            continue; // nằm sau vật
          // hạt to thì mép nhòe như khói, hạt chỉ vài điểm ảnh thì để đặc cho rõ
          const float edge = sprite.radius > 2 ? inside : 1.0f;
          const int amount = static_cast<int>(
              std::clamp(sprite.alpha * edge * (std::min)(1.0f, room), 0.0f, 1.0f) * 256 + 0.5f);
          const Pixel &behind = frameBuffer.at(x, y);
          const auto over = [&](int front, int back) {
            const int sum = sprite.additive ? back * 256 + front * amount
                                            : front * amount + back * (256 - amount);
            return static_cast<uint8_t>((std::min)(255, (sum + 128) >> 8));
          };
          const Color &c = sprite.color;
          frameBuffer.set(x, y, Pixel({over(c.r, behind.r), over(c.g, behind.g), over(c.b, behind.b)},
                                      (std::max)(uint8_t{1}, over((std::max)({c.r, c.g, c.b}),
                                                                  behind.light))));
        }
    }
  });
}

Render::View Render::makeView() const {
  const Camera &camera = *scene.get_camera();
  View view;
  view.position = camera.pos;
  view.forward = camera.getForward();
  view.right = camera.getRight();
  view.up = camera.getUp();
  view.halfHeight = std::tan(camera.fovY * 0.5f);
  view.halfWidth = view.halfHeight * camera.aspect;
  view.zNear = camera.zNear;
  view.zFar = camera.zFar;
  view.width = frameBuffer.getWidth();
  view.height = frameBuffer.getHeight();
  view.pixelSize = 2 * view.halfHeight / view.height;
  // lùi nửa điểm để tọa độ nguyên rơi vào đúng tâm điểm ảnh
  view.viewport = Mat4::viewport(-0.5f, -0.5f, frameBuffer.getWidth(), frameBuffer.getHeight(), 0, 1);
  return view;
}

Vec3 Render::View::rayAt(int x, int y) const {
  return forward + right * (((x + 0.5f) * 2 / width - 1) * halfWidth) +
         up * (((y + 0.5f) * 2 / height - 1) * halfHeight);
}

bool Render::tilesOf(const Vec3 &center, float radius, const View &view, Tile &tiles) const {
  const Vec3 offset = center - view.position;
  const float ahead = Vec3::multi(offset, view.forward);
  if (ahead + radius < view.zNear)
    return false; // nằm hẳn sau lưng
  // khoảng điểm ảnh mà quả cầu có thể phủ lên, theo một trục
  const auto range = [&](float side, float half, int pixels, int &first, int &last) {
    first = 0;
    last = pixels - 1;
    const float closest = ahead - radius;
    if (closest <= view.zNear)
      return; // camera ở trong hoặc sát quả cầu: coi như phủ hết
    const float low = side - radius, high = side + radius;
    const float from = low / (low < 0 ? closest : ahead + radius) / half;
    const float to = high / (high > 0 ? closest : ahead + radius) / half;
    first = (std::max)(first, static_cast<int>(std::floor((from + 1) / 2 * pixels)));
    last = (std::min)(last, static_cast<int>(std::floor((to + 1) / 2 * pixels)));
  };
  int left, right, bottom, top;
  range(Vec3::multi(offset, view.right), view.halfWidth, view.width, left, right);
  range(Vec3::multi(offset, view.up), view.halfHeight, view.height, bottom, top);
  if (left > right || bottom > top)
    return false;
  tiles.left = left / TILE;
  tiles.right = right / TILE + 1;
  tiles.bottom = bottom / TILE;
  tiles.top = top / TILE + 1;
  return true;
}

void Render::assignDecals(const View &view) {
  decals = collectDecals(scene.get_decals(), view.position);
  const int columns = (view.width + TILE - 1) / TILE, rows = (view.height + TILE - 1) / TILE;
  tileDecals.resize(static_cast<size_t>(columns) * rows);
  for (auto &list : tileDecals)
    list.clear();
  Tile tiles;
  for (size_t i = 0; i < decals.size(); i++)
    if (tilesOf(decals[i].center, decals[i].radius, view, tiles))
      for (int row = tiles.bottom; row < tiles.top; row++)
        for (int column = tiles.left; column < tiles.right; column++)
          tileDecals[static_cast<size_t>(row) * columns + column].push_back(static_cast<uint16_t>(i));
}

// Ghi mỗi đèn vào những ô màn hình mà quả cầu sáng của nó phủ lên, rồi tính bóng cho đèn cần bóng
void Render::assignLights(const View &view) {
  const int columns = (view.width + TILE - 1) / TILE, rows = (view.height + TILE - 1) / TILE;
  tileLights.resize(static_cast<size_t>(columns) * rows);
  for (auto &lights : tileLights)
    lights.clear();

  const auto &lights = scene.get_lights();
  lampShadows.resize(lights.size()); // cố định địa chỉ trước khi các ô trỏ tới
  std::vector<int> shadowed;
  for (size_t number = 0; number < lights.size(); number++) {
    const PointLight *light = lights[number];
    const LampShadow *lampShadow = light->hasShadows() ? &lampShadows[number] : nullptr;
    if (lampShadow && bounceStrength > 0)
      shadowed.push_back(static_cast<int>(number)); // ngoài màn hình vẫn hắt sáng vào
    Tile tiles;
    if (!tilesOf(light->getPosition(), light->getRadius(), view, tiles))
      continue;
    if (lampShadow && bounceStrength <= 0)
      shadowed.push_back(static_cast<int>(number));
    for (int row = tiles.bottom; row < tiles.top; row++)
      for (int column = tiles.left; column < tiles.right; column++)
        tileLights[static_cast<size_t>(row) * columns + column].push_back({light, lampShadow});
  }

  // Mỗi việc là một mặt của một đèn. Chia nhỏ vậy thì đèn nặng không bắt các nhân khác ngồi chờ.
  struct Work {
    int light, side;
  };
  std::vector<Work> work;
  for (const int number : shadowed) {
    lampShadows[number].begin(*lights[number], bounceStrength > 0);
    for (int side = 0; side < lampShadows[number].getSideCount(); side++)
      work.push_back({number, side});
  }
  parallelFor(static_cast<int>(work.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const PointLight &light = *lights[work[i].light];
      LampShadow &map = lampShadows[work[i].light];
      for (const Posed &item : posed) {
        const Vec3 d = item.center - light.getPosition();
        const float limit = light.getRadius() + item.radius;
        if (Vec3::multi(d, d) > limit * limit || !map.sees(work[i].side, item.center, item.radius))
          continue; // ánh đèn không tới
        eachBlocker(item, 0, item.model->mesh->indices.size(),
                    [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                        const Texture *texture, const Vec2 *uv) {
          map.addTriangle(work[i].side, a, b, c, triangle, texture, uv);
        });
      }
    }
  });
}

float Render::distanceAt(float depth, const View &view) { return -view.zNear / depth; }

ScreenPoint Render::toScreen(const View &view, const Vec4 &position) {
  ScreenPoint point = Pipeline::toScreen(view.viewport, position);
  point.z = -view.zNear / position.w; // từ -1 ở mặt cắt gần tới sát 0 ở xa vô tận
  return point;
}

bool Render::isInView(const Vec3 &center, float radius, const View &view) {
  const Vec3 d = center - view.position;
  const float ahead = Vec3::multi(d, view.forward);
  if (ahead + radius < view.zNear || ahead - radius > view.zFar)
    return false;
  // khoảng cách tới mặt bên của khung nhìn, âm là nằm ngoài
  const auto outside = [&](const Vec3 &axis, float half) {
    return ahead * half - std::abs(Vec3::multi(d, axis)) < -radius * std::sqrt(1 + half * half);
  };
  return !outside(view.right, view.halfWidth) && !outside(view.up, view.halfHeight);
}

void Render::poseModels(const View &view) {
  posed.clear();
  uint32_t vertices = 0, triangles = 0;
  for (const Model *model : scene.get_models()) {
    if (!model->mesh || model->mesh->vertices.empty())
      continue; // model chưa có lưới thì không có gì để vẽ
    posed.push_back({model, vertices, triangles, Vec3(), 0, false, false});
    vertices += static_cast<uint32_t>(model->mesh->vertices.size());
    triangles += static_cast<uint32_t>(model->mesh->indices.size() / 3);
  }
  clipPositions.resize(vertices);
  normals.resize(vertices);
  worldVertices.resize(vertices);

  const auto &lights = scene.get_lights();
  if (shadow) {
    const Vec3 center = view.position + view.forward * (shadow->getRadius() * 0.7f);
    shadow->begin(shader.getDistantLight().getDir().normalize(), center, bounceStrength > 0);
  }
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();

  parallelFor(static_cast<int>(posed.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      Posed &item = posed[i];
      const Model &model = *item.model;
      const Mesh &mesh = *model.mesh;
      const Mat4 world = model.getWorldMatrix();

      // quả cầu bao quanh: đo hộp của lưới rồi đưa vào thế giới
      Vec3 low = mesh.vertices[0].positon, high = low;
      for (const Vertex &vertex : mesh.vertices) {
        const Vec3 &p = vertex.positon;
        low = Vec3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
        high = Vec3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
      }
      const auto move = [&](const Vec3 &p) {
        const Vec4 moved = world * Vec4(p.x, p.y, p.z, 1);
        return Vec3(moved.x, moved.y, moved.z);
      };
      item.center = move((low + high) * 0.5f);
      const Vec3 half = (high - low) * 0.5f;
      Vec3 scale = model.scale;
      if (model.getParent()) { // độ lớn thật là độ dài ba cột của ma trận
        const auto length = [&](int i) {
          return std::sqrt(world.m[0][i] * world.m[0][i] + world.m[1][i] * world.m[1][i] +
                           world.m[2][i] * world.m[2][i]);
        };
        scale = Vec3(length(0), length(1), length(2));
      }
      const Vec3 stretched(half.x * scale.x, half.y * scale.y, half.z * scale.z);
      item.radius = std::sqrt(Vec3::multi(stretched, stretched));

      item.seen = model.visible && isInView(item.center, item.radius, view);
      item.casts = shadow && shadow->reaches(item.center, item.radius);
      for (size_t k = 0; k < lights.size() && !item.casts; k++) {
        const Vec3 d = item.center - lights[k]->getPosition();
        const float limit = lights[k]->getRadius() + item.radius;
        item.casts = lights[k]->hasShadows() && Vec3::multi(d, d) <= limit * limit;
      }

      if (item.casts)
        for (size_t k = 0; k < mesh.vertices.size(); k++)
          worldVertices[item.firstVertex + k] = move(mesh.vertices[k].positon);
      if (item.seen) {
        // vertex shader: mỗi đỉnh một lần, các tam giác dùng chung
        const Mat4 mvp = viewProjection * world;
        for (size_t k = 0; k < mesh.vertices.size(); k++)
          clipPositions[item.firstVertex + k] = Pipeline::vertexShader(mesh.vertices[k].positon, mvp);
        if (mesh.smooth) {
          const Mat4 normalMatrix = model.getNormalMatrix();
          for (size_t k = 0; k < mesh.vertices.size(); k++) {
            const Vec3 &n = mesh.vertices[k].normalize;
            const Vec4 turned = normalMatrix * Vec4(n.x, n.y, n.z, 0.0f);
            normals[item.firstVertex + k] = Vec3(turned.x, turned.y, turned.z).normalize();
          }
        }
      }
    }
  });
}

void Render::makeBatches(bool Posed::*wanted) {
  static const uint32_t SIZE = 3 * 1024;
  batches.clear();
  for (uint32_t i = 0; i < posed.size(); i++) {
    if (!(posed[i].*wanted))
      continue;
    const uint32_t count = static_cast<uint32_t>(posed[i].model->mesh->indices.size() / 3 * 3);
    for (uint32_t first = 0; first < count; first += SIZE)
      batches.push_back({i, first, (std::min)(first + SIZE, count)});
  }
}

template <typename Draw>
void Render::eachBlocker(const Posed &item, size_t firstIndex, size_t lastIndex, Draw draw) const {
  const Mesh &mesh = *item.model->mesh;
  if (item.model->getLook().refraction > 0)
    return; // thủy tinh thì ánh sáng đi qua
  const Vec3 *vertices = &worldVertices[item.firstVertex];
  for (size_t k = firstIndex; k + 2 < lastIndex; k += 3) {
    const Texture *texture = item.model->getTexture(k / 3);
    if (texture && texture->getKind() == Texture::Kind::TRANSLUCENT)
      continue; // kính thì ánh sáng đi qua, không đổ bóng
    const bool cutout = texture && texture->getKind() == Texture::Kind::CUTOUT;
    draw(vertices[mesh.indices[k]], vertices[mesh.indices[k + 1]], vertices[mesh.indices[k + 2]],
         static_cast<uint32_t>(item.firstTriangle + k / 3), cutout ? texture : nullptr,
         cutout ? &mesh.cornerUVs[k] : nullptr);
  }
}

// Lượt 1: vẽ từ phía mặt trời để biết chỗ nào bị che nắng
void Render::drawSunShadow() {
  makeBatches(&Posed::casts);
  const int size = shadow->getSize();
  if (sunResults.size() < batches.size())
    sunResults.resize(batches.size());
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const Batch &batch = batches[i];
      SunResult &out = sunResults[i];
      out.triangles.clear();
      out.area = Tile::nothing();
      eachBlocker(posed[batch.item], batch.firstIndex, batch.lastIndex,
                  [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                      const Texture *texture, const Vec2 *uv) {
                    SunTriangle t{{shadow->project(a), shadow->project(b), shadow->project(c)},
                                  triangle, Tile(), texture, uv};
                    const ScreenPoint *p = t.points;
                    // quay lưng với mặt trời thì khỏi giữ lại. Nới một chút vì lúc tô mới làm tròn.
                    if ((p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x) < -1)
                      return;
                    t.area = Tile::around(p, size, size);
                    if (t.area.left >= t.area.right || t.area.bottom >= t.area.top)
                      return;
                    out.triangles.push_back(t);
                    out.area.include(t.area);
                  });
    }
  });

  static const int COLUMNS = 8, ROWS = 8;
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    for (int number = first; number < last; number++) {
      const Tile tile = Tile::part(number, COLUMNS, ROWS, size, size);
      for (size_t i = 0; i < batches.size(); i++) {
        if (!sunResults[i].area.touches(tile))
          continue;
        for (const SunTriangle &t : sunResults[i].triangles)
          if (t.area.touches(tile))
            shadow->addTriangle(t.points[0], t.points[1], t.points[2], t.triangle, t.texture, t.uv,
                                tile);
      }
    }
  });
}

// Gom mọi chỗ đang được chiếu sáng làm nguồn hắt
void Render::updateBounce(const View &view) {
  patches.clear();
  if (shadow)
    shadow->collectPatches(shader.getDistantLight().getRadiance(Vec3()), patches);
  const auto &lights = scene.get_lights();
  for (size_t i = 0; i < lights.size(); i++)
    if (lights[i]->hasShadows())
      lampShadows[i].collectPatches(patches);

  bounceSources.clear();
  for (const LitPatch &patch : patches) {
    // tam giác này của model nào
    const auto after = std::upper_bound(
        posed.begin(), posed.end(), patch.triangle,
        [](uint32_t number, const Posed &item) { return number < item.firstTriangle; });
    const Posed &item = after[-1];
    const Mesh &mesh = *item.model->mesh;
    const size_t triangle = patch.triangle - item.firstTriangle;
    const Vec3 *vertices = &worldVertices[item.firstVertex];
    const Vec3 &a = vertices[mesh.indices[triangle * 3]], &b = vertices[mesh.indices[triangle * 3 + 1]],
               &c = vertices[mesh.indices[triangle * 3 + 2]];
    const Color color = item.model->getColor(triangle);
    Vec3 albedo(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f);
    if (const Texture *texture = item.model->getTexture(triangle)) {
      const Color &average = texture->getAverage();
      albedo = Vec3(albedo.x * average.r / 255, albedo.y * average.g / 255, albedo.z * average.b / 255);
    }
    bounceSources.push_back({patch.position, ((b - a) * (c - b)).normalize(),
                             Vec3(patch.light.x * albedo.x, patch.light.y * albedo.y,
                                  patch.light.z * albedo.z),
                             patch.area});
  }
  bounce.update(bounceSources, view.position + view.forward * 7);
}

// Lượt 2: tìm xem mỗi điểm ảnh nhìn thấy mặt nào
void Render::drawSurfaces(const View &view) {
  makeBatches(&Posed::seen);
  if (results.size() < batches.size())
    results.resize(batches.size());
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++)
      prepareBatch(batches[i], view, results[i]);
  });

  // nối kết quả lại theo đúng thứ tự
  translucents.clear();
  uint32_t faceCount = 0;
  for (size_t i = 0; i < batches.size(); i++) {
    BatchResult &result = results[i];
    result.firstFace = faceCount;
    faceCount += static_cast<uint32_t>(result.faces.size());
    for (Translucent &item : result.translucents) {
      item.face += result.firstFace;
      translucents.push_back(item);
    }
  }

  if (faces.size() < faceCount)
    faces.resize(faceCount);
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++)
      std::copy(results[i].faces.begin(), results[i].faces.end(), faces.begin() + results[i].firstFace);
  });

  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    for (int i = first; i < last; i++)
      drawTile(Tile::part(i, COLUMNS, ROWS, width, height), view);
  });
}

// Ở xa, bản thu nhỏ của hàng rào chỉ còn "đục 25%". Ngưỡng cố định thì nó đặc hẳn hay biến mất, ngưỡng
// rải theo ô 4 x 4 thì cứ bốn điểm còn một điểm. Ảnh gốc chỉ có 0 và 255 nên ở gần không đổi gì.
static int holeLimit(int x, int y) {
  static const int BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  return BAYER[(y & 3) * 4 + (x & 3)] * 16 + 8;
}

void Render::drawTile(const Tile &tile, const View &view) {
  const int width = frameBuffer.getWidth();
  for (int y = tile.bottom; y < tile.top; y++)
    std::fill(surfaces.begin() + static_cast<size_t>(y) * width + tile.left,
              surfaces.begin() + static_cast<size_t>(y) * width + tile.right,
              Surface{100.0f, NO_FACE, 0.0f, 0.0f});

  for (size_t i = 0; i < batches.size(); i++) {
    if (!results[i].area.touches(tile))
      continue;
    for (const ScreenTriangle &t : results[i].triangles) {
      if (!t.area.touches(tile))
        continue;
      const uint32_t number = results[i].firstFace + t.face;
      const Face &face = faces[number];
      const bool hasHoles = face.texture && face.texture->getKind() == Texture::Kind::CUTOUT;
      // Trên màn hình chỉ có 1/w và (giá trị/w) là thay đổi đều, nên nội suy hai thứ đó
      // rồi chia lại, không thì mặt nghiêng sẽ bị méo.
      const float invP = t.inverseW[0], invQ = t.inverseW[1], invR = t.inverseW[2];
      const float bP = t.b[0], bQ = t.b[1], bR = t.b[2], cP = t.c[0], cQ = t.c[1], cR = t.c[2];
      rasterizeTriangle(t.points[0], t.points[1], t.points[2], tile,
                        [&](int x, int y, float z, float wq, float wr) {
                          Surface &nearest = surfaces[static_cast<size_t>(y) * width + x];
                          if (z >= nearest.depth)
                            return;
                          const float w = 1 / (invP + wq * (invQ - invP) + wr * (invR - invP));
                          const Surface surface{z, number, (bP + wq * (bQ - bP) + wr * (bR - bP)) * w,
                                                (cP + wq * (cQ - cP) + wr * (cR - cP)) * w};
                          if (hasHoles &&
                              texelAt(face, surface, distanceAt(z, view), 1, view).alpha < holeLimit(x, y))
                            return; // rơi trúng lỗ thủng, nhìn xuyên ra sau
                          nearest = surface;
                        });
    }
  }
}

// Bỏ tam giác không thấy, cắt phần thừa, tính sẵn những gì cả tam giác dùng chung
void Render::prepareBatch(const Batch &batch, const View &view, BatchResult &result) const {
  result.faces.clear();
  result.triangles.clear();
  result.translucents.clear();
  result.area = Tile::nothing();
  const Posed &item = posed[batch.item];
  const Model &model = *item.model;
  const Mesh &mesh = *model.mesh;
  const Vec4 *positions = &clipPositions[item.firstVertex];
  const Mat4 normalMatrix = model.getNormalMatrix();

  for (size_t k = batch.firstIndex; k < batch.lastIndex; k += 3) {
    const uint32_t i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
    if (!Pipeline::backFaceCull(positions[i0], positions[i1], positions[i2]))
      continue;
    ClipPolygon polygon(positions[i0], positions[i1], positions[i2]);
    if (!Pipeline::primitiveClipping(polygon))
      continue;

    // Độ sâu ghi theo 1/khoảng cách, chính xác đều cả gần lẫn xa: tranh dán sát tường không nhấp nháy
    ScreenPoint points[ClipPolygon::MAX_VERTICES];
    float inverse[ClipPolygon::MAX_VERTICES];
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    for (int i = 0; i < polygon.count; i++) {
      points[i] = toScreen(view, polygon.vertices[i].position);
      inverse[i] = 1 / polygon.vertices[i].position.w;
      left = (std::min)(left, points[i].x);
      right = (std::max)(right, points[i].x);
      bottom = (std::min)(bottom, points[i].y);
      top = (std::max)(top, points[i].y);
    }
    // Nằm lọt giữa các tâm điểm ảnh thì không tô được điểm nào. Vật nhiều tam giác ở xa hầu hết như vậy.
    static const float ROUNDING = 0.5f / SUBPIXELS;
    if (std::ceil(left - ROUNDING) > std::floor(right + ROUNDING) || std::ceil(bottom - ROUNDING) > std::floor(top + ROUNDING))
      continue;

    // Mặt phẳng và mặt trời ở xa vô tận nên cả tam giác nhận nắng như nhau.
    // Đèn nằm trong thế giới nên pháp tuyến cũng phải xoay theo vật.
    const Vec3 &a = mesh.vertices[i0].positon, &b = mesh.vertices[i1].positon,
               &c = mesh.vertices[i2].positon;
    const Vec3 local = (b - a) * (c - b);
    const Vec4 turned = normalMatrix * Vec4(local.x, local.y, local.z, 0.0f);
    const Vec3 cross(turned.x, turned.y, turned.z); // độ dài bằng hai lần diện tích
    const size_t triangle = k / 3;
    const uint32_t faceIndex = static_cast<uint32_t>(result.faces.size());
    Face &face = result.faces.emplace_back();
    face.normal = cross.normalize();
    face.direct = shader.direct(face.normal);
    face.color = model.getColor(triangle);
    face.model = &model;
    face.firstIndex = static_cast<uint32_t>(k);
    face.firstNormal = item.firstVertex;
    face.texture = item.model->getTexture(triangle);
    if (face.texture) {
      const Vec2 *uv = &mesh.cornerUVs[k];
      const float onImage = std::abs((uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) -
                                     (uv[1].y - uv[0].y) * (uv[2].x - uv[0].x));
      face.texelsPerUnit =
          face.texture->getSize() * model.getRepeat() * std::sqrt(onImage / std::sqrt(Vec3::multi(cross, cross)));

    }
    if (model.getLook().refraction > 0 || (face.texture && face.texture->getKind() == Texture::Kind::TRANSLUCENT)) {
      const float distance = (positions[i0].w + positions[i1].w + positions[i2].w) / 3;
      const ScreenPoint box[3] = {{left, bottom, 0}, {right, top, 0}, {left, top, 0}};
      result.translucents.push_back({distance, faceIndex, polygon, Tile::around(box, view.width, view.height)});
      continue;
    }

    for (int i = 1; i + 1 < polygon.count; i++) {
      ScreenTriangle t;
      const int corners[3] = {0, i, i + 1};
      for (int n = 0; n < 3; n++) {
        const int corner = corners[n];
        t.points[n] = points[corner];
        t.inverseW[n] = inverse[corner];
        t.b[n] = polygon.vertices[corner].b * inverse[corner];
        t.c[n] = polygon.vertices[corner].c * inverse[corner];
      }
      t.face = faceIndex;
      t.area = Tile::around(t.points, view.width, view.height);
      result.area.include(t.area);
      result.triangles.push_back(t);
    }
  }
}

template <typename Draw>
void Render::rasterizePolygon(const ClipPolygon &polygon, uint32_t face, const View &view, const Tile &tile,
                              Draw draw) {
  const int width = frameBuffer.getWidth();
  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++)
    points[i] = toScreen(view, polygon.vertices[i].position);

  for (int i = 1; i + 1 < polygon.count; i++) {
    // Trên màn hình chỉ có 1/w và (giá trị/w) là thay đổi đều, nên nội suy hai thứ đó
    // rồi chia lại, không thì mặt nghiêng sẽ bị méo.
    const ClipVertex &p = polygon.vertices[0], &q = polygon.vertices[i],
                     &r = polygon.vertices[i + 1];
    const float invP = 1 / p.position.w, invQ = 1 / q.position.w, invR = 1 / r.position.w;
    const float bP = p.b * invP, bQ = q.b * invQ, bR = r.b * invR;
    const float cP = p.c * invP, cQ = q.c * invQ, cR = r.c * invR;

    rasterizeTriangle(points[0], points[i], points[i + 1], tile,
                      [&](int x, int y, float z, float wq, float wr) {
                        if (z >= surfaces[static_cast<size_t>(y) * width + x].depth)
                          return;
                        const float w = 1 / (invP + wq * (invQ - invP) + wr * (invR - invP));
                        draw(x, y, Surface{z, face, (bP + wq * (bQ - bP) + wr * (bR - bP)) * w,
                                           (cP + wq * (cQ - cP) + wr * (cR - cP)) * w});
                      });
  }
}

const Texel &Render::texelAt(const Face &face, const Surface &surface, float distance,
                             float slant, const View &view) {
  const Vec2 *uv = &face.model->mesh->cornerUVs[face.firstIndex];
  const float repeat = face.model->getRepeat();
  const float u = uv[0].x + (uv[1].x - uv[0].x) * surface.b + (uv[2].x - uv[0].x) * surface.c;
  const float v = uv[0].y + (uv[1].y - uv[0].y) * surface.b + (uv[2].y - uv[0].y) * surface.c;
  // Một điểm ảnh phủ lên bao nhiêu điểm của ảnh dán: xa hơn hay nghiêng hơn thì phủ nhiều hơn.
  // Cứ gấp đôi thì dùng bản thu nhỏ kế tiếp.
  const float covered = face.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
  return face.texture->sample(u * repeat, v * repeat, std::ilogb((std::max)(1.0f, covered * 1.414f)));
}

// Lượt 3: tính màu cuối cùng cho một điểm ảnh
Pixel Render::shade(int x, int y, const Surface &surface, const View &view,
                    uint8_t &alpha) const {
  const Face &face = faces[surface.face];
  const Model &model = *face.model;
  const Look &look = model.getLook();
  const Mesh &mesh = *model.mesh;
  // giá trị tại điểm này, pha từ giá trị ở ba góc tam giác
  const auto blend = [&](const auto &v0, const auto &v1, const auto &v2) {
    return v0 + (v1 - v0) * surface.b + (v2 - v0) * surface.c;
  };

  // đi ngược từ độ sâu ra vị trí thật trong thế giới
  const float distance = distanceAt(surface.depth, view);
  const Vec3 ray = view.rayAt(x, y);
  const Vec3 position = view.position + ray * distance;

  float open = 1;
  if (!mesh.cornerOcclusion.empty()) {
    const float *corner = &mesh.cornerOcclusion[face.firstIndex];
    open = blend(corner[0], corner[1], corner[2]);
  }

  Vec3 normal = face.normal, direct = face.direct;
  if (mesh.smooth) {
    const uint32_t *corner = &mesh.indices[face.firstIndex];
    const Vec3 *first = &normals[face.firstNormal];
    normal = blend(first[corner[0]], first[corner[1]], first[corner[2]]).normalize();
    direct = shader.direct(normal);
  }

  Color color = face.color;
  alpha = 255;
  if (face.texture) {
    const float slant = std::abs(Vec3::multi(ray, face.normal)) / std::sqrt(Vec3::multi(ray, ray));
    const Texel &texel = texelAt(face, surface, distance, (std::max)(slant, 0.05f), view);
    const auto tint = [](int a, int b) { return static_cast<uint8_t>((a * b + 127) / 255); };
    color = {tint(color.r, texel.color.r), tint(color.g, texel.color.g),
             tint(color.b, texel.color.b)};
    alpha = texel.alpha;
  }
  const int columns = (frameBuffer.getWidth() + TILE - 1) / TILE;
  const size_t tile = static_cast<size_t>(y / TILE) * columns + x / TILE;
  if (!decals.empty() && model.takesDecals && look.refraction <= 0)
    for (const uint16_t number : tileDecals[tile]) {
      const DecalBox &decal = decals[number];
      const float slant = std::abs(Vec3::multi(ray, face.normal)) / std::sqrt(Vec3::multi(ray, ray));
      const float covered = decal.texelsPerUnit * view.pixelSize * distance / std::sqrt((std::max)(slant, 0.05f));
      Color paint;
      const float amount = decal.cover(position, normal, std::ilogb((std::max)(1.0f, covered * 1.414f)), paint);
      if (amount > 0)
        color = mixColor(color, paint, amount);
    }
  if (look.refraction > 0) { // nhìn thẳng thì trong, nhìn xiên ở mép thì đục dần
    const float across = 1 - std::abs(Vec3::multi(ray.normalize(), normal));
    alpha = static_cast<uint8_t>(alpha * (0.18f + 0.55f * across * across * across));
  }

  float sun = 1;
  if (shadow && (direct.x > 0 || direct.y > 0 || direct.z > 0))
    sun = shadow->lightAt(position, normal);

  // Đốm loáng: chỗ mà mặt bóng phản chiếu đèn thẳng vào mắt (Blinn-Phong)
  const auto shineFrom = [&](const Vec3 &toLight) {
    const Vec3 half = (toLight - ray.normalize()).normalize();
    const float facing = (std::max)(0.0f, Vec3::multi(normal, half));
    return std::pow(facing, 8 + 120 * look.gloss) * look.gloss;
  };

  Vec3 light = direct * sun;
  Vec3 shine;
  if (look.gloss > 0 && sun > 0 && (direct.x > 0 || direct.y > 0 || direct.z > 0)) {
    const DistantLight &distant = shader.getDistantLight();
    shine = distant.getRadiance(position) * (sun * shineFrom(distant.getDirection(position)));
  }

  for (const auto &[lamp, lampShadow] : tileLights[tile]) {
    const Vec3 radiance = lamp->getRadiance(position);
    if (radiance.x <= 0 && radiance.y <= 0 && radiance.z <= 0)
      continue; // ngoài tầm
    const Vec3 toLamp = lamp->getDirection(position);
    // cộng thêm một ít để mặt gần song song với tia sáng không bị tối đột ngột
    const float facing = Vec3::multi(normal, toLamp) * 0.75f + 0.25f;
    if (facing <= 0)
      continue;
    float reached = 1;
    if (lampShadow)
      reached = lampShadow->lightAt(position, normal);
    else if (lightBlocker && lightBlocker(position + normal * 0.03f, lamp->getPosition()))
      reached = 0;
    if (reached <= 0)
      continue;
    light = light + radiance * (facing * reached);
    if (look.gloss > 0)
      shine = shine + radiance * (shineFrom(toLamp) * reached);
  }
  if (bounceStrength > 0)
    light = light + bounce.at(position, normal) * bounceStrength;

  const Vec3 ambient = shader.ambient(normal);
  const auto total = [&](float light, float ambient) {
    return (std::min)(1.0f, (light + ambient) * open + look.glow);
  };
  const float r = total(light.x, ambient.x);
  const float g = total(light.y, ambient.y);
  const float b = total(light.z, ambient.z);
  const auto mix = [](uint8_t channel, float amount, float shine) {
    return static_cast<uint8_t>((std::min)(255.0f, channel * amount + shine * 255 + 0.5f));
  };
  color = {mix(color.r, r, shine.x), mix(color.g, g, shine.y), mix(color.b, b, shine.z)};
  float level = (r + g + b + shine.x + shine.y + shine.z) / 3.0f * 255.0f;

  if (fogEnd > fogStart) {
    const float length = distance * std::sqrt(Vec3::multi(ray, ray));
    const float fog = std::clamp((length - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
    if (fog > 0) {
      color = mixColor(color, sky.hazeAt(ray), fog);
      level *= 1 - fog;
    }
  }
  // giữ tối thiểu 1 vì 0 nghĩa là điểm nền
  return Pixel(color, static_cast<uint8_t>(std::clamp(level, 1.0f, 255.0f)));
}

// Lượt 4: kính và nước. Phải vẽ từ xa tới gần, vì tấm trước phủ màu lên tấm sau.
void Render::drawTranslucents(const View &view) {
  std::sort(translucents.begin(), translucents.end(),
            [](const Translucent &a, const Translucent &b) { return a.distance > b.distance; });
  // mỗi nhân làm vài ô, trong một ô thì vẫn đúng thứ tự xa trước gần sau
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const Tile tile = Tile::part(i, COLUMNS, ROWS, view.width, view.height);
      for (const Translucent &item : translucents) {
        if (!item.area.touches(tile))
          continue;
        rasterizePolygon(item.polygon, item.face, view, tile, [&](int x, int y, const Surface &surface) {
          uint8_t alpha;
          const Pixel front = shade(x, y, surface, view, alpha);
          const Pixel &behind = frameBuffer.at(x, y);
          const auto over = [&](int a, int b) {
            return static_cast<uint8_t>((a * alpha + b * (255 - alpha) + 127) / 255);
          };
          Pixel result({over(front.r, behind.r), over(front.g, behind.g), over(front.b, behind.b)},
                       (std::max)(uint8_t{1}, over(front.light, behind.light)));
          frameBuffer.set(x, y, result);
        });
      }
    }
  });
}

void Render::drawLines(const std::vector<Line> &lines, const View &view) {
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  for (const Line &line : lines) {
    // đổi sang hệ trục của camera: x sang phải, y lên trên, z về phía trước
    const auto toView = [&](const Vec3 &p) {
      const Vec3 d = p - view.position;
      return Vec3(Vec3::multi(d, view.right), Vec3::multi(d, view.up), Vec3::multi(d, view.forward));
    };
    Vec3 a = toView(line.from), b = toView(line.to);
    if (a.z > b.z)
      std::swap(a, b);
    if (b.z <= view.zNear)
      continue; // cả hai đầu ở sau lưng
    if (a.z < view.zNear)
      a = a + (b - a) * ((view.zNear - a.z) / (b.z - a.z));

    const auto screenX = [&](const Vec3 &p) { return (p.x / p.z / view.halfWidth + 1) / 2 * width - 0.5f; };
    const auto screenY = [&](const Vec3 &p) { return (p.y / p.z / view.halfHeight + 1) / 2 * height - 0.5f; };
    const float x0 = screenX(a), y0 = screenY(a), dx = screenX(b) - x0, dy = screenY(b) - y0;

    // chỉ đi phần nằm trong màn hình, không thì đoạn sát mắt dài tới hàng nghìn điểm
    float first = 0, last = 1;
    const auto limit = [&](float start, float delta, float size) {
      if (delta == 0) {
        if (start < -0.5f || start > size - 0.5f)
          last = -1;
        return;
      }
      const float t0 = (-0.5f - start) / delta, t1 = (size - 0.5f - start) / delta;
      first = (std::max)(first, (std::min)(t0, t1));
      last = (std::min)(last, (std::max)(t0, t1));
    };
    limit(x0, dx, static_cast<float>(width));
    limit(y0, dy, static_cast<float>(height));
    if (first > last)
      continue;

    const int steps = static_cast<int>(std::ceil(
        (std::max)(std::abs(dx), std::abs(dy)) * (last - first))) + 1;
    for (int i = 0; i <= steps; i++) {
      const float t = first + (last - first) * i / steps;
      const int x = static_cast<int>(std::floor(x0 + dx * t + 0.5f));
      const int y = static_cast<int>(std::floor(y0 + dy * t + 0.5f));
      if (x < 0 || y < 0 || x >= width || y >= height)
        continue;
      const float distance = 1 / (1 / a.z + (1 / b.z - 1 / a.z) * t);
      const Surface &surface = surfaces[static_cast<size_t>(y) * width + x];
      // nới 1% để đoạn thẳng nằm ngay trên mặt không bị chính mặt đó che lỗ chỗ
      if (surface.face == NO_FACE || distance * 0.99f < distanceAt(surface.depth, view))
        frameBuffer.set(x, y, Pixel(line.color, 255));
    }
  }
}

std::vector<Line> boxLines(const Vec3 &min, const Vec3 &max, const Color &color) {
  const auto corner = [&](int i) {
    return Vec3(i & 1 ? max.x : min.x, i & 2 ? max.y : min.y, i & 4 ? max.z : min.z);
  };
  std::vector<Line> lines;
  for (int i = 0; i < 8; i++)
    for (int axis : {1, 2, 4})
      if (!(i & axis)) // mỗi cạnh nối hai góc chỉ khác nhau ở một trục
        lines.push_back({corner(i), corner(i | axis), color});
  return lines;
}
