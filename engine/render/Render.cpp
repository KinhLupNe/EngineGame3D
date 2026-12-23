#include "engine/render/Render.h"
#include "engine/math/Math.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>

static const uint32_t NO_FACE = 0xFFFFFFFF;

void Render::drawFrame() {
  if (shadow)
    drawShadows();
  drawSurfaces();
  light();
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
    for (size_t k = 0; k + 2 < indices.size(); k += 3)
      shadow->addTriangle(shadowPoints[indices[k]], shadowPoints[indices[k + 1]],
                          shadowPoints[indices[k + 2]]);
  }
}

// Lượt 2: tìm xem mỗi điểm ảnh nhìn thấy mặt nào
void Render::drawSurfaces() {
  std::fill(surfaces.begin(), surfaces.end(), Surface{100.0f, NO_FACE, 0.0f, 0.0f});
  faces.clear();
  // Những thứ không đổi trong cả khung hình: tính một lần ở đây
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();
  // lùi nửa điểm để tọa độ nguyên rơi vào đúng tâm điểm ảnh
  const Mat4 viewport = Mat4::viewport(-0.5f, -0.5f, frameBuffer.getWidth(),
                                       frameBuffer.getHeight(), 0, 1);
  for (const Model *model : scene.get_models())
    if (model->mesh) // model chưa có lưới thì không có gì để vẽ
      drawModel(*model, viewProjection, viewport);
}

void Render::drawModel(const Model &model, const Mat4 &viewProjection, const Mat4 &viewport) {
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
    return Vec3(world.x, world.y, world.z).normalize();
  };
  normals.clear();
  if (mesh.smooth)
    for (const Vertex &vertex : mesh.vertices)
      normals.push_back(toWorld(vertex.normalize));

  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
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
    const size_t triangle = k / 3;
    const uint32_t faceIndex = static_cast<uint32_t>(faces.size());
    Face &face = faces.emplace_back();
    face.normal = toWorld((b - a) * (c - b));
    face.direct = shader.direct(face.normal);
    face.color = triangle < mesh.triangleColors.size() ? mesh.triangleColors[triangle]
                                                       : model.color;
    face.smooth = mesh.smooth;
    const uint32_t corner[3] = {i0, i1, i2};
    for (int i = 0; i < 3; i++) {
      face.open[i] = mesh.cornerOcclusion.empty() ? 1.0f : mesh.cornerOcclusion[k + i];
      if (mesh.smooth)
        face.corners[i] = normals[corner[i]];
    }

    ScreenPoint points[ClipPolygon::MAX_VERTICES];
    for (int i = 0; i < polygon.count; i++)
      points[i] = Pipeline::toScreen(viewport, polygon.vertices[i].position);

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
                          Surface &surface = surfaces[static_cast<size_t>(y) * width + x];
                          if (z >= surface.depth)
                            return;
                          const float w = 1 / (invP + wq * (invQ - invP) + wr * (invR - invP));
                          surface = {z, faceIndex, (bP + wq * (bQ - bP) + wr * (bR - bP)) * w,
                                     (cP + wq * (cQ - cP) + wr * (cR - cP)) * w};
                        });
    }
  }
}

// Lượt 3: tính màu cuối cùng cho từng điểm ảnh
void Render::light() {
  const Camera &camera = *scene.get_camera();
  const Vec3 forward = camera.getForward();
  const Vec3 right = (forward * Vec3(0, 1, 0)).normalize();
  const Vec3 up = right * forward;
  const float halfHeight = std::tan(camera.fovY * 0.5f);
  const float halfWidth = halfHeight * camera.aspect;
  const float zNear = camera.zNear, zFar = camera.zFar;

  const Vec3 ambient = shader.ambient();
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  for (int y = 0; y < height; y++) {
    const Vec3 rowDirection = forward + up * (((y + 0.5f) * 2 / height - 1) * halfHeight);
    for (int x = 0; x < width; x++) {
      const Surface &surface = surfaces[static_cast<size_t>(y) * width + x];
      if (surface.face == NO_FACE) {
        frameBuffer.set(x, y, Pixel(background, 0));
        continue;
      }
      const Face &face = faces[surface.face];
      // giá trị tại điểm này, pha từ giá trị ở ba góc tam giác
      const auto blend = [&](const auto &v) {
        return v[0] + (v[1] - v[0]) * surface.b + (v[2] - v[0]) * surface.c;
      };
      const float open = blend(face.open);
      const Vec3 normal = face.smooth ? blend(face.corners).normalize() : face.normal;
      const Vec3 direct = face.smooth ? shader.direct(normal) : face.direct;

      float sun = 1;
      if (shadow && (direct.x > 0 || direct.y > 0 || direct.z > 0)) {
        // đi ngược từ độ sâu ra vị trí thật trong thế giới
        const float distance =
            2 * zFar * zNear / (zFar + zNear - (surface.depth * 2 - 1) * (zFar - zNear));
        const Vec3 direction = rowDirection + right * (((x + 0.5f) * 2 / width - 1) * halfWidth);
        sun = shadow->lightAt(camera.pos + direction * distance, normal);
      }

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
      frameBuffer.set(x, y, Pixel({mix(face.color.r, r), mix(face.color.g, g),
                                   mix(face.color.b, b)}, static_cast<uint8_t>(level)));
    }
  }
}
