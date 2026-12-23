/**
 * @file Render.h
 * @brief Vẽ cả cảnh vào FrameBuffer. Hiện lên đâu là việc của Display.
 * @detail Ba lượt: bóng đổ (nhìn từ mặt trời) -> bề mặt (điểm nào thấy mặt nào) ->
 * chiếu sáng. Chiếu sáng để sau cùng nên không tốn công cho chỗ bị che.
 */
#ifndef RENDER_H
#define RENDER_H
#include "engine/render/FragmentShader.h"
#include "engine/render/FrameBuffer.h"
#include "engine/render/Pipeline.h"
#include "engine/render/ShadowMap.h"
#include "engine/scene/Scene.h"
#include <optional>
#include <vector>

class Render {
private:
  // một tam giác nhìn thấy được trong khung này
  struct Face {
    Vec3 normal;
    Vec3 direct; // nắng rơi lên mặt phẳng, chưa tính bóng đổ
    Color color;
    const Mesh *mesh;
    uint32_t firstIndex;   // ba góc nằm ở đâu trong mesh->indices
    uint32_t firstNormal;  // pháp tuyến của lưới này bắt đầu ở đâu trong normals
    const Texture *texture; // nullptr là màu trơn
    float texelsPerUnit;    // một đơn vị trong thế giới trải trên bao nhiêu điểm của ảnh
  };

  // thứ nằm gần camera nhất tại một điểm ảnh
  struct Surface {
    float depth;
    uint32_t face; // số thứ tự trong faces
    float b, c;    // vị trí trong tam giác, xem ClipVertex
  };

  // tam giác trong suốt để dành, vẽ sau cùng từ xa tới gần
  struct Translucent {
    float distance;
    uint32_t face;
    ClipPolygon polygon;
  };

  // camera đã tính sẵn, để từ một điểm ảnh lần ngược ra vị trí trong thế giới
  struct View {
    Vec3 position, forward, right, up;
    float halfWidth, halfHeight;
    float zNear, zFar;
    float pixelSize; // một điểm ảnh rộng bao nhiêu ở khoảng cách 1
    Mat4 viewport;
  };

  Scene scene;
  FrameBuffer frameBuffer;
  FragmentShader shader;
  std::optional<ShadowMap> shadow = ShadowMap(1024, 24.0f);
  Color background{0, 0, 0};

  // dùng lại giữa các khung, khỏi xin bộ nhớ mới
  std::vector<Surface> surfaces;
  std::vector<Face> faces;
  std::vector<Vec4> clipPositions;
  std::vector<Vec3> normals;
  std::vector<Translucent> translucents;
  std::vector<ScreenPoint> shadowPoints;

  void drawShadows();

  void drawSurfaces(const View &view);

  void drawModel(const Model &model, const Mat4 &viewProjection, const View &view);

  void drawTranslucents(const View &view);

  View makeView() const;

  // gọi draw(x, y, surface) cho mọi điểm của đa giác
  template <typename Draw>
  void rasterizePolygon(const ClipPolygon &polygon, uint32_t face, const View &view, Draw draw);

  // khoảng cách tính theo hướng nhìn thẳng
  static float distanceAt(float depth, const View &view);

  // màu của ảnh dán tại điểm này, slant là độ nghiêng của mặt: 1 là nhìn thẳng, 0 là nhìn ngang
  const Texel &texelAt(const Face &face, const Surface &surface, float distance, float slant,
                       const View &view) const;

  // màu sau khi chiếu sáng, alpha cho biết đục tới đâu
  Pixel shade(int x, int y, const Surface &surface, const View &view, uint8_t &alpha) const;

public:
  Render() = default;

  Render(int width, int height)
    : frameBuffer(width, height), surfaces(static_cast<size_t>(width) * height) {
  }

  // vẽ cảnh hiện tại vào khung hình
  void drawFrame();

  // size: độ mịn của bóng, radius: bóng có trong bán kính bao nhiêu quanh camera
  void setShadows(int size, float radius) { shadow.emplace(size, radius); }

  void disableShadows() { shadow.reset(); }

  // ---------setter, getter----------------
  Scene &getScene() { return scene; }

  FragmentShader &getShader() { return shader; }

  const FrameBuffer &getFrameBuffer() const { return frameBuffer; }

  void setBackground(const Color &color) { background = color; }
};
#endif
