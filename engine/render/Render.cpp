#include "engine/render/Render.h"
#include "engine/math/Math.h"
#include "engine/platform/Parallel.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>

static const uint32_t NO_FACE = 0xFFFFFFFF;

void Render::drawFrame() {
  const View view = makeView();
  const bool needPosed =
      shadow || std::any_of(scene.get_lights().begin(), scene.get_lights().end(),
                            [](const PointLight *light) { return light->hasShadows(); });
  // nhìn từ mặt trời và nhìn từ camera là hai việc riêng, làm cùng lúc
  parallelFor(2, [&](int first, int last) {
    for (int job = first; job < last; job++) {
      if (job == 0) {
        drawSurfaces(view);
      } else if (needPosed) {
        poseModels();
        if (shadow)
          drawSunShadow();
      }
    }
  });
  assignLights(view);
  if (bounceStrength > 0)
    updateBounce(view);

  // chiếu sáng: chỉ tính cho mặt nhìn thấy được, chia từng dòng cho các nhân CPU
  parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < frameBuffer.getWidth(); x++) {
        const Surface &surface = surfaces[static_cast<size_t>(y) * frameBuffer.getWidth() + x];
        uint8_t alpha;
        frameBuffer.set(x, y, surface.face == NO_FACE ? Pixel(sky.at(view.rayAt(x, y)), 0)
                                                      : shade(x, y, surface, view, alpha));
      }
  });

  drawTranslucents(view);
  drawLines(view);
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

// Ghi mỗi đèn vào những ô màn hình mà quả cầu sáng của nó phủ lên, rồi tính bóng cho đèn cần bóng
void Render::assignLights(const View &view) {
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  const int columns = (width + TILE - 1) / TILE, rows = (height + TILE - 1) / TILE;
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
    const Vec3 offset = light->getPosition() - view.position;
    const float radius = light->getRadius(), ahead = Vec3::multi(offset, view.forward);
    if (ahead + radius < view.zNear)
      continue; // nằm hẳn sau lưng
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
    range(Vec3::multi(offset, view.right), view.halfWidth, width, left, right);
    range(Vec3::multi(offset, view.up), view.halfHeight, height, bottom, top);
    if (left > right || bottom > top)
      continue;
    if (lampShadow && bounceStrength <= 0)
      shadowed.push_back(static_cast<int>(number));
    for (int row = bottom / TILE; row <= top / TILE; row++)
      for (int column = left / TILE; column <= right / TILE; column++)
        tileLights[static_cast<size_t>(row) * columns + column].push_back({light, lampShadow});
  }

  // mỗi đèn một bản đồ bóng riêng, nên mỗi nhân CPU lo vài đèn
  parallelFor(static_cast<int>(shadowed.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const PointLight &light = *lights[shadowed[i]];
      LampShadow &map = lampShadows[shadowed[i]];
      map.begin(light, bounceStrength > 0);
      for (const Posed &item : posed) {
        const Vec3 d = item.center - light.getPosition();
        const float limit = light.getRadius() + item.radius;
        if (Vec3::multi(d, d) > limit * limit)
          continue; // ánh đèn không tới
        eachBlocker(item, [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                              const Texture *texture, const Vec2 *uv) {
          map.addTriangle(a, b, c, triangle, texture, uv);
        });
      }
    }
  });
}

float Render::distanceAt(float depth, const View &view) {
  return 2 * view.zFar * view.zNear /
         (view.zFar + view.zNear - (depth * 2 - 1) * (view.zFar - view.zNear));
}

// ảnh nào dán lên tam giác thứ mấy, nullptr nếu lưới không có ảnh
static const Texture *textureOf(const Mesh &mesh, size_t triangle) {
  if (!mesh.textures || mesh.cornerUVs.size() != mesh.indices.size())
    return nullptr;
  return &(*mesh.textures)[mesh.triangleTextures.empty() ? 0 : mesh.triangleTextures[triangle]];
}

// Đưa mọi đỉnh vào thế giới một lần, mặt trời và các đèn cùng dùng
void Render::poseModels() {
  posed.clear();
  worldVertices.clear();
  uint32_t triangles = 0;
  for (const Model *model : scene.get_models()) {
    if (!model->mesh || model->mesh->vertices.empty())
      continue;
    const Mat4 world = model->getWorldMatrix();
    Posed item{model, static_cast<uint32_t>(worldVertices.size()), triangles, Vec3(), 0};
    Vec3 low(1e9f, 1e9f, 1e9f), high(-1e9f, -1e9f, -1e9f);
    for (const Vertex &vertex : model->mesh->vertices) {
      const Vec3 &p = vertex.positon;
      const Vec4 moved = world * Vec4(p.x, p.y, p.z, 1);
      worldVertices.emplace_back(moved.x, moved.y, moved.z);
      low = Vec3((std::min)(low.x, moved.x), (std::min)(low.y, moved.y), (std::min)(low.z, moved.z));
      high = Vec3((std::max)(high.x, moved.x), (std::max)(high.y, moved.y), (std::max)(high.z, moved.z));
    }
    item.center = (low + high) * 0.5f;
    const Vec3 half = (high - low) * 0.5f;
    item.radius = std::sqrt(Vec3::multi(half, half));
    posed.push_back(item);
    triangles += static_cast<uint32_t>(model->mesh->indices.size() / 3);
  }
}

template <typename Draw> void Render::eachBlocker(const Posed &item, Draw draw) const {
  const Mesh &mesh = *item.model->mesh;
  const Vec3 *vertices = &worldVertices[item.firstVertex];
  for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
    const Texture *texture = textureOf(mesh, k / 3);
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
  const Camera &camera = *scene.get_camera();
  const Vec3 center = camera.pos + camera.getForward() * (shadow->getRadius() * 0.7f);
  shadow->begin(shader.getDistantLight().getDir().normalize(), center, bounceStrength > 0);
  for (const Posed &item : posed)
    eachBlocker(item, [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                          const Texture *texture, const Vec2 *uv) {
      const ScreenPoint p = shadow->project(a), q = shadow->project(b), r = shadow->project(c);
      if (texture)
        shadow->addTriangle(p, q, r, triangle, *texture, uv);
      else
        shadow->addTriangle(p, q, r, triangle);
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
    const Color &color = triangle < mesh.triangleColors.size() ? mesh.triangleColors[triangle]
                                                               : item.model->color;
    Vec3 albedo(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f);
    if (const Texture *texture = textureOf(mesh, triangle)) {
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
  std::fill(surfaces.begin(), surfaces.end(), Surface{100.0f, NO_FACE, 0.0f, 0.0f});
  faces.clear();
  normals.clear();
  translucents.clear();
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();
  for (const Model *model : scene.get_models())
    if (model->mesh && model->visible) // model chưa có lưới thì không có gì để vẽ
      drawModel(*model, viewProjection, view);
}

void Render::drawModel(const Model &model, const Mat4 &viewProjection, const View &view) {
  // vertex shader: mỗi đỉnh một lần, các tam giác dùng chung
  const Mat4 mvp = viewProjection * model.getWorldMatrix();
  const Mat4 normalMatrix = model.getNormalMatrix();
  const Mesh &mesh = *model.mesh;
  clipPositions.clear();
  for (const Vertex &vertex : mesh.vertices)
    clipPositions.push_back(Pipeline::vertexShader(vertex.positon, mvp));
  // đèn nằm trong thế giới nên pháp tuyến cũng phải xoay theo vật
  const auto toWorld = [&](const Vec3 &local) {
    const Vec4 world = normalMatrix * Vec4(local.x, local.y, local.z, 0.0f);
    return Vec3(world.x, world.y, world.z);
  };
  const uint32_t firstNormal = static_cast<uint32_t>(normals.size());
  if (mesh.smooth)
    for (const Vertex &vertex : mesh.vertices)
      normals.push_back(toWorld(vertex.normalize).normalize());

  for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
    const uint32_t i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
    if (!Pipeline::backFaceCull(clipPositions[i0], clipPositions[i1], clipPositions[i2]))
      continue;
    ClipPolygon polygon(clipPositions[i0], clipPositions[i1], clipPositions[i2]);
    if (!Pipeline::primitiveClipping(polygon))
      continue;

    // Mặt phẳng và mặt trời ở xa vô tận nên cả tam giác nhận nắng như nhau.
    const Vec3 &a = mesh.vertices[i0].positon, &b = mesh.vertices[i1].positon,
               &c = mesh.vertices[i2].positon;
    const Vec3 cross = toWorld((b - a) * (c - b)); // độ dài bằng hai lần diện tích
    const size_t triangle = k / 3;
    const uint32_t faceIndex = static_cast<uint32_t>(faces.size());
    Face &face = faces.emplace_back();
    face.normal = cross.normalize();
    face.direct = shader.direct(face.normal);
    face.color = triangle < mesh.triangleColors.size() ? mesh.triangleColors[triangle]
                                                       : model.color;
    face.model = &model;
    face.firstIndex = static_cast<uint32_t>(k);
    face.firstNormal = firstNormal;
    face.texture = textureOf(mesh, triangle);
    if (face.texture) {
      const Vec2 *uv = &mesh.cornerUVs[k];
      const float onImage = std::abs((uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) -
                                     (uv[1].y - uv[0].y) * (uv[2].x - uv[0].x));
      face.texelsPerUnit =
          face.texture->getSize() * std::sqrt(onImage / std::sqrt(Vec3::multi(cross, cross)));

      if (face.texture->getKind() == Texture::Kind::TRANSLUCENT) {
        const float distance = (clipPositions[i0].w + clipPositions[i1].w + clipPositions[i2].w) / 3;
        translucents.push_back({distance, faceIndex, polygon});
        continue;
      }
    }

    const bool hasHoles = face.texture && face.texture->getKind() == Texture::Kind::CUTOUT;
    rasterizePolygon(polygon, faceIndex, view, [&](int x, int y, const Surface &surface) {
      if (hasHoles &&
          texelAt(face, surface, distanceAt(surface.depth, view), 1, view).alpha < 128)
        return; // rơi trúng lỗ thủng, nhìn xuyên ra sau
      surfaces[static_cast<size_t>(y) * frameBuffer.getWidth() + x] = surface;
    });
  }
}

template <typename Draw>
void Render::rasterizePolygon(const ClipPolygon &polygon, uint32_t face, const View &view,
                              Draw draw) {
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++)
    points[i] = Pipeline::toScreen(view.viewport, polygon.vertices[i].position);

  for (int i = 1; i + 1 < polygon.count; i++) {
    // Trên màn hình chỉ có 1/w và (giá trị/w) là thay đổi đều, nên nội suy hai thứ đó
    // rồi chia lại, không thì mặt nghiêng sẽ bị méo.
    const ClipVertex &p = polygon.vertices[0], &q = polygon.vertices[i],
                     &r = polygon.vertices[i + 1];
    const float invP = 1 / p.position.w, invQ = 1 / q.position.w, invR = 1 / r.position.w;
    const float bP = p.b * invP, bQ = q.b * invQ, bR = r.b * invR;
    const float cP = p.c * invP, cQ = q.c * invQ, cR = r.c * invR;

    rasterizeTriangle(points[0], points[i], points[i + 1], width, height,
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
                             float slant, const View &view) const {
  const Vec2 *uv = &face.model->mesh->cornerUVs[face.firstIndex];
  const float u = uv[0].x + (uv[1].x - uv[0].x) * surface.b + (uv[2].x - uv[0].x) * surface.c;
  const float v = uv[0].y + (uv[1].y - uv[0].y) * surface.b + (uv[2].y - uv[0].y) * surface.c;
  // Một điểm ảnh phủ lên bao nhiêu điểm của ảnh dán: xa hơn hay nghiêng hơn thì phủ nhiều hơn.
  // Cứ gấp đôi thì dùng bản thu nhỏ kế tiếp.
  const float covered = face.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
  return face.texture->sample(u, v, std::ilogb((std::max)(1.0f, covered * 1.414f)));
}

// Lượt 3: tính màu cuối cùng cho một điểm ảnh
Pixel Render::shade(int x, int y, const Surface &surface, const View &view,
                    uint8_t &alpha) const {
  const Face &face = faces[surface.face];
  const Model &model = *face.model;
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

  float sun = 1;
  if (shadow && (direct.x > 0 || direct.y > 0 || direct.z > 0))
    sun = shadow->lightAt(position, normal);

  // Đốm loáng: chỗ mà mặt bóng phản chiếu đèn thẳng vào mắt (Blinn-Phong)
  const auto shineFrom = [&](const Vec3 &toLight) {
    const Vec3 half = (toLight - ray.normalize()).normalize();
    const float facing = (std::max)(0.0f, Vec3::multi(normal, half));
    return std::pow(facing, 8 + 120 * model.gloss) * model.gloss;
  };

  Vec3 light = direct * sun;
  Vec3 shine;
  if (model.gloss > 0 && sun > 0 && (direct.x > 0 || direct.y > 0 || direct.z > 0)) {
    const DistantLight &distant = shader.getDistantLight();
    shine = distant.getRadiance(position) * (sun * shineFrom(distant.getDirection(position)));
  }

  const int columns = (frameBuffer.getWidth() + TILE - 1) / TILE;
  for (const auto &[lamp, lampShadow] : tileLights[static_cast<size_t>(y / TILE) * columns + x / TILE]) {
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
    if (model.gloss > 0)
      shine = shine + radiance * (shineFrom(toLamp) * reached);
  }
  if (bounceStrength > 0)
    light = light + bounce.at(position, normal) * bounceStrength;

  const Vec3 ambient = shader.ambient(normal);
  const auto total = [&](float light, float ambient) {
    return (std::min)(1.0f, (light + ambient) * open + model.glow);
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
  for (const Translucent &item : translucents)
    rasterizePolygon(item.polygon, item.face, view, [&](int x, int y, const Surface &surface) {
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

void Render::drawLines(const View &view) {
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
