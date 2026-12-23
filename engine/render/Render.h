/**
 * @file Render.h
 * @brief Vẽ cả cảnh vào FrameBuffer. Hiện lên đâu là việc của Display.
 */
#ifndef RENDER_H
#define RENDER_H
#include "engine/render/FragmentShader.h"
#include "engine/render/FrameBuffer.h"
#include "engine/render/Pipeline.h"
#include "engine/scene/Scene.h"
#include <vector>

class Render {
private:
  Scene scene;
  FrameBuffer frameBuffer;
  FragmentShader shader;
  Color background{0, 0, 0};
  std::vector<Vec4> clipPositions; // dùng lại giữa các khung, khỏi xin bộ nhớ mới

  // màu của cả tam giác sau khi chiếu sáng
  Pixel shadeTriangle(const Vec3 &a, const Vec3 &b, const Vec3 &c,
                      const Mat4 &normalMatrix, const Color &color);

  // vẽ đa giác đã cắt theo frustum
  void drawPolygon(const ClipPolygon &polygon, const Mat4 &viewport,
                   const Pixel &pixel);

public:
  Render() = default;

  Render(int width, int height) : frameBuffer(width, height) {}

  // vẽ cảnh hiện tại vào khung hình
  void drawFrame();

  // ---------setter, getter----------------
  Scene &getScene() { return scene; }

  FragmentShader &getShader() { return shader; }

  const FrameBuffer &getFrameBuffer() const { return frameBuffer; }

  void setBackground(const Color &color) { background = color; }
};
#endif
