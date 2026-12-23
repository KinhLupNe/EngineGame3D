
#include "engine/render/Render.h"
#include "engine/math/Math.h"
#include "engine/render/FragmentShader.h"
#include "engine/render/Rasterization.h"

/**
 * @brief ánh sáng của cả tam giác
 * @detail mặt phẳng và đèn chiếu từ một hướng cố định nên mọi điểm sáng như nhau,
 * chỉ cần tính một lần
 */
char Render::shadeTriangle(const Vec3 &a, const Vec3 &b, const Vec3 &c) {
  const Vec3 normal = ((b - a) * (c - b)).normalize();
  shader.getFragmentPayLoad() =
      FragmentPayLoad(normal, 0, a, Vec3(1.0f, 1.0f, 1.0f));
  return shader.shade();
}

/**
 * @brief vẽ tam giác đã cắt xong (có thể thành đa giác tới 9 đỉnh)
 */
void Render::drawPolygon(const ClipPolygon &polygon, const Mat4 &viewport,
                         char shade) {
  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++)
    points[i] = Pipeline::toScreen(viewport, polygon.vertices[i]);

  auto &zBuffer = frameBuffer.getZBuffer();
  auto &tBuffer = frameBuffer.t_buffer();
  for (int i = 1; i + 1 < polygon.count; i++) {
    rasterizeTriangle(points[0], points[i], points[i + 1], width, height,
                      [&](int x, int y, float z) {
                        if (z < zBuffer[y][x]) {
                          zBuffer[y][x] = z;
                          tBuffer[y][x] = shade;
                        }
                      });
  }
}

// render
void Render::present() {
  frameBuffer.clear();
  // Những thứ không đổi trong cả khung hình: tính một lần ở đây
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();
  const Mat4 viewport = Mat4::viewport(2, 2, width, height, 0, 1);

  const auto &models = scene.get_models();
  for (size_t i = 0; i < models.size(); i++) {
    // vertex shader: mỗi đỉnh một lần, các tam giác dùng chung
    const Mat4 mvp = viewProjection * models[i]->getWorldMatrix();
    const auto &vertices = vbos[i].getData();
    clipPositions.clear(); // giữ lại vùng nhớ của khung trước
    for (const auto &vertex : vertices)
      clipPositions.push_back(Pipeline::vertexShader(vertex.positon, mvp));

    const auto &indices = ibos[i].getData();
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
      const char shade = shadeTriangle(vertices[i0].positon, vertices[i1].positon,
                                       vertices[i2].positon);
      drawPolygon(polygon, viewport, shade);
    }
  }
  // system("pause");
  frameBuffer.display();
}
