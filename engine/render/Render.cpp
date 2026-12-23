#include "engine/render/Render.h"
#include "engine/math/Math.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>

static const uint32_t NO_FACE = 0xFFFFFFFF;

void Render::drawFrame() {
  if (shadow)
    drawShadows();

  const View view = makeView();
  drawSurfaces(view);

  // chiếu sáng: chỉ tính cho mặt nhìn thấy được
  for (int y = 0; y < frameBuffer.getHeight(); y++)
    for (int x = 0; x < frameBuffer.getWidth(); x++) {
      const Surface &surface = surfaces[static_cast<size_t>(y) * frameBuffer.getWidth() + x];
      uint8_t alpha;
      frameBuffer.set(x, y, surface.face == NO_FACE ? Pixel(background, 0)
                                                    : shade(x, y, surface, view, alpha));
    }

  drawTranslucents(view);
}

Render::View Render::makeView() const {
  const Camera &camera = *scene.get_camera();
  View view;
  view.position = camera.pos;
  view.forward = camera.getForward();
  view.right = (view.forward * Vec3(0, 1, 0)).normalize();
  view.up = view.right * view.forward;
  view.halfHeight = std::tan(camera.fovY * 0.5f);
  view.halfWidth = view.halfHeight * camera.aspect;
  view.zNear = camera.zNear;
  view.zFar = camera.zFar;
  view.pixelSize = 2 * view.halfHeight / frameBuffer.getHeight();
  // lùi nửa điểm để tọa độ nguyên rơi vào đúng tâm điểm ảnh
  view.viewport = Mat4::viewport(-0.5f, -0.5f, frameBuffer.getWidth(), frameBuffer.getHeight(), 0, 1);
  return view;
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

// Lượt 1: vẽ từ phía mặt trời để biết chỗ nào bị che nắng
void Render::drawShadows() {
  const Camera &camera = *scene.get_camera();
  const Vec3 center = camera.pos + camera.getForward() * (shadow->getRadius() * 0.7f);
  shadow->begin(shader.getDistantLight().getDir().normalize(), center);

  for (const Model *model : scene.get_models()) {
    if (!model->mesh)
      continue;
    const Mat4 world = model->getWorldMatrix();
    shadowPoints.clear();
    for (const Vertex &vertex : model->mesh->vertices) {
      const Vec3 &p = vertex.positon;
      const Vec4 moved = world * Vec4(p.x, p.y, p.z, 1);
      shadowPoints.push_back(shadow->project(Vec3(moved.x, moved.y, moved.z)));
    }
    const auto &indices = model->mesh->indices;
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
      const ScreenPoint &a = shadowPoints[indices[k]], &b = shadowPoints[indices[k + 1]],
                        &c = shadowPoints[indices[k + 2]];
      const Texture *texture = textureOf(*model->mesh, k / 3);
      if (!texture || texture->getKind() == Texture::Kind::SOLID)
        shadow->addTriangle(a, b, c);
      else if (texture->getKind() == Texture::Kind::CUTOUT)
        shadow->addTriangle(a, b, c, *texture, &model->mesh->cornerUVs[k]);
      // kính thì nắng đi qua, không đổ bóng
    }
  }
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
    if (model->mesh) // model chưa có lưới thì không có gì để vẽ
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
    face.mesh = &mesh;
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
  const Vec2 *uv = &face.mesh->cornerUVs[face.firstIndex];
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
  const Mesh &mesh = *face.mesh;
  // giá trị tại điểm này, pha từ giá trị ở ba góc tam giác
  const auto blend = [&](const auto &v0, const auto &v1, const auto &v2) {
    return v0 + (v1 - v0) * surface.b + (v2 - v0) * surface.c;
  };

  // đi ngược từ độ sâu ra vị trí thật trong thế giới
  const float distance = distanceAt(surface.depth, view);
  const Vec3 ray = view.forward +
                   view.right * (((x + 0.5f) * 2 / frameBuffer.getWidth() - 1) * view.halfWidth) +
                   view.up * (((y + 0.5f) * 2 / frameBuffer.getHeight() - 1) * view.halfHeight);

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
    sun = shadow->lightAt(view.position + ray * distance, normal);

  const Vec3 ambient = shader.ambient();
  const auto total = [&](float direct, float ambient) {
    return (std::min)(1.0f, (direct * sun + ambient) * open);
  };
  const float r = total(direct.x, ambient.x);
  const float g = total(direct.y, ambient.y);
  const float b = total(direct.z, ambient.z);
  const auto mix = [](uint8_t channel, float amount) {
    return static_cast<uint8_t>(channel * amount + 0.5f);
  };
  // giữ tối thiểu 1 vì 0 nghĩa là điểm nền
  const float level = (std::max)(1.0f, (r + g + b) / 3.0f * 255.0f);
  return Pixel({mix(color.r, r), mix(color.g, g), mix(color.b, b)}, static_cast<uint8_t>(level));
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
