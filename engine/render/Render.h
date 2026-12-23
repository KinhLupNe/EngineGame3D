/**
 * @file Render.h
 * @brief  khởi tạp mọi thông số của engine. pipeline đồ họa hoàn chỉnh
 */
#ifndef RENDER_H
#define RENDER_H
#include "engine/scene/Buffer.h"
#include "engine/render/FragmentShader.h"
#include "engine/render/Pipeline.h"
#include "engine/scene/Scene.h"
#include "engine/render/FrameBuffer.h"
#include <vector>
using namespace std;

// inout :scene
class Render {
private:
  vector<Buffer> buffers;
  vector<IndexBuffer> ibos;
  vector<VertexBuffer> vbos;
  Scene scene;
  int width;
  int height;
  FrameBuffer frameBuffer;
  FragmentShader shader;
  vector<Vec4> clipPositions; // dùng lại giữa các khung, khỏi xin bộ nhớ mới

public:
  //singleton
  Pipeline p;

  Render() = default;

  Render(const int &width, const int &height)
    : width(width), height(height), frameBuffer(width, height) {
  }

  ~Render() = default;

  // load các model vào buffer(vbo, ibo)
  void loadFromModel(const Model &model) {
    Buffer buffer;
    buffer.loadFromMesh(*model.mesh);
    ibos.push_back(buffer.getIBO());
    vbos.push_back(buffer.getVBO());
    buffers.push_back(buffer);
  }

  // ánh sáng chung của cả tam giác
  char shadeTriangle(const Vec3 &a, const Vec3 &b, const Vec3 &c);

  // vẽ đa giác đã cắt theo frustum
  void drawPolygon(const ClipPolygon &polygon, const Mat4 &viewport, char shade);

  // render
  void present();

  // ---------setter, gettter----------------
  vector<Buffer> &getBuffers() {
    return buffers;
  }

  void setBuffer(const vector<Buffer> &buffers) {
    this->buffers = buffers;
  }

  vector<IndexBuffer> &betIbos() {
    return ibos;
  }

  void setIbos(const vector<IndexBuffer> &ibos) {
    this->ibos = ibos;
  }

  vector<VertexBuffer> &getVbos() {
    return vbos;
  }

  void setVbos(const vector<VertexBuffer> &vbos) {
    this->vbos = vbos;
  }

  Scene &getScene() {
    return scene;
  }

  void setScene(const Scene &scene) {
    this->scene = scene;
  }

  int &getWidth() {
    return width;
  }

  void setWidth(int width) {
    this->width = width;
  }

  int &getHeight() {
    return height;
  }

  void setHeight(int height) {
    this->height = height;
  }

  FrameBuffer &getFrameBuffer() {
    return frameBuffer;
  }

  void setFrameBuffer(const FrameBuffer &frame_buffer) {
    frameBuffer = frame_buffer;
  }
};
#endif
