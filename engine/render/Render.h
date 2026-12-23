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
    float open[3];   // độ thoáng ở ba góc
    bool smooth;     // mặt cong: dùng pháp tuyến ở ba góc thay cho normal và direct
    Vec3 corners[3]; // pháp tuyến ở ba góc
  };

  // thứ nằm gần camera nhất tại một điểm ảnh
  struct Surface {
    float depth;
    uint32_t face; // số thứ tự trong faces
    float b, c;    // vị trí trong tam giác, xem ClipVertex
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
  std::vector<ScreenPoint> shadowPoints;

  void drawShadows();

  void drawSurfaces();

  void drawModel(const Model &model, const Mat4 &viewProjection, const Mat4 &viewport);

  void light();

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
