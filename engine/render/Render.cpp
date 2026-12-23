#include "engine/render/Render.h"
#include "engine/math/Math.h"
#include "engine/render/Rasterization.h"
#include <algorithm>

/**
 * @brief ánh sáng của cả tam giác
 * @detail mặt phẳng và đèn chiếu từ một hướng cố định nên mọi điểm sáng như nhau,
 * chỉ cần tính một lần
 */
Pixel Render::shadeTriangle(const Vec3 &a, const Vec3 &b, const Vec3 &c,
                            const Mat4 &normalMatrix, const Color &color) {
  // đèn nằm trong thế giới nên pháp tuyến cũng phải xoay theo vật
  const Vec3 local = (b - a) * (c - b);
  const Vec4 world = normalMatrix * Vec4(local.x, local.y, local.z, 0.0f);
  const Vec3 normal = Vec3(world.x, world.y, world.z).normalize();
  shader.getFragmentPayLoad() =
      FragmentPayLoad(normal, 0, a, Vec3(1.0f, 1.0f, 1.0f));
  const Vec3 light = shader.shade();
  const auto mix = [](uint8_t channel, float amount) {
    return static_cast<uint8_t>(channel * amount + 0.5f);
  };
  // giữ tối thiểu 1 vì 0 nghĩa là điểm nền
  const float level = (light.x + light.y + light.z) / 3.0f * 255.0f;
  return Pixel({mix(color.r, light.x), mix(color.g, light.y), mix(color.b, light.z)},
               static_cast<uint8_t>((std::max)(1.0f, level)));
}

/**
 * @brief vẽ tam giác đã cắt xong (có thể thành đa giác tới 9 đỉnh)
 */
void Render::drawPolygon(const ClipPolygon &polygon, const Mat4 &viewport,
                         const Pixel &pixel) {
  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++)
    points[i] = Pipeline::toScreen(viewport, polygon.vertices[i]);

  for (int i = 1; i + 1 < polygon.count; i++) {
    rasterizeTriangle(points[0], points[i], points[i + 1],
                      frameBuffer.getWidth(), frameBuffer.getHeight(),
                      [&](int x, int y, float z) { frameBuffer.plot(x, y, z, pixel); });
  }
}

void Render::drawFrame() {
  frameBuffer.clear(background);
  // Những thứ không đổi trong cả khung hình: tính một lần ở đây
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();
  // lùi nửa điểm để tọa độ nguyên rơi vào đúng tâm điểm ảnh
  const Mat4 viewport = Mat4::viewport(-0.5f, -0.5f, frameBuffer.getWidth(),
                                       frameBuffer.getHeight(), 0, 1);

  for (Model *model : scene.get_models()) {
    if (!model->mesh)
      continue; // model chưa có lưới thì không có gì để vẽ
    // vertex shader: mỗi đỉnh một lần, các tam giác dùng chung
    const Mat4 mvp = viewProjection * model->getWorldMatrix();
    const Mat4 normalMatrix = model->getNormalMatrix();
    const auto &vertices = model->mesh->vertices;
    clipPositions.clear(); // giữ lại vùng nhớ của khung trước
    for (const auto &vertex : vertices)
      clipPositions.push_back(Pipeline::vertexShader(vertex.positon, mvp));

    const auto &indices = model->mesh->indices;
    const auto &colors = model->mesh->triangleColors;
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
      const uint32_t i0 = indices[k], i1 = indices[k + 1], i2 = indices[k + 2];
      ClipPolygon polygon;
      polygon.vertices[0] = clipPositions[i0];
      polygon.vertices[1] = clipPositions[i1];
      polygon.vertices[2] = clipPositions[i2];
      polygon.count = 3;

      if (!Pipeline::backFaceCull(polygon.vertices[0], polygon.vertices[1],
                                  polygon.vertices[2]))
        continue;
      if (!Pipeline::primitiveClipping(polygon))
        continue;
      const size_t triangle = k / 3;
      const Color &color =
          triangle < colors.size() ? colors[triangle] : model->color;
      drawPolygon(polygon, viewport,
                  shadeTriangle(vertices[i0].positon, vertices[i1].positon,
                                vertices[i2].positon, normalMatrix, color));
    }
  }
}
