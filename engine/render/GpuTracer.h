/**
 * @file GpuTracer.h
 * @brief Dò tia bằng card màn hình (compute shader của Direct3D 11), chỉ PathTracer dùng
 * @detail Card nào từ khoảng 2010 trở đi cũng chạy được, không cần CUDA. Mã chạy trên card nằm ở
 * shaders/PathTracer.hlsl, được biên dịch sẵn lúc build.
 */
#ifndef GPU_TRACER_H
#define GPU_TRACER_H
#include "engine/render/Color.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Cảnh ở dạng card đọc được. Thứ tự và kích thước phải khớp từng byte với file .hlsl.
struct GpuScene {
  struct Float3 {
    float x, y, z;
  };
  struct Node {
    Float3 low;
    uint32_t first;
    Float3 high;
    uint32_t count;
  };
  struct Facet {
    Float3 a;
    uint32_t surface;
    Float3 ab;
    float pad0;
    Float3 ac;
    float pad1;
  };
  struct Surface {
    Float3 normal;
    uint32_t flags; // 1 mặt cong, 2 ẩn với mắt, 4 đục lỗ, 8 trong mờ
    Float3 n0;
    int32_t image; // -1 là không có ảnh
    Float3 n1;
    float gloss;
    Float3 n2;
    float glow;
    float uv[6];
    float refraction, pad0;
    Float3 color;
    float pad1;
  };
  struct Lamp {
    Float3 position;
    float radius;
    Float3 color;
    float spot;
    Float3 aim;
    float edge;
    float full;
    Float3 pad;
  };
  struct Image {
    uint32_t first, side;
  };

  std::vector<Node> nodes;
  std::vector<Facet> facets;
  std::vector<Surface> surfaces;
  std::vector<Lamp> lamps;
  std::vector<Image> images;
  std::vector<uint32_t> texels;

  Float3 toSun, sun, ambientUp, ambientDown, horizon, zenith, skySun, sunColor;
  float fogStart = 0, fogEnd = 0, stars = 0;
  bool skyHasSun = false;
};

struct GpuView {
  GpuScene::Float3 eye, forward, right, up; // right, up dài đúng 1
  float halfWidth, halfHeight;
  int width, height;
  int bounces;
  float aperture, focus, vignette;
  bool smooth; // khử nhiễu

  bool operator==(const GpuView &other) const;
};

class GpuTracer {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;

  GpuTracer();

public:
  // nullptr nếu máy không có card phù hợp, lý do ghi trong nhật ký
  static std::unique_ptr<GpuTracer> create();

  ~GpuTracer();

  void setScene(const GpuScene &scene);

  // Bắn thêm tia trong khoảng milliseconds của card. Hình lấy về là của lần gọi trước, để CPU
  // khỏi đứng chờ card. wait thì chờ lấy đúng hình vừa vẽ. fixedSamples > 0 thì bắn đúng chừng đó
  // tia mỗi điểm. Trả về false nếu card gặp sự cố.
  bool trace(const GpuView &view, float milliseconds, bool wait = false, int fixedSamples = 0);

  // từ lúc camera đứng yên tới giờ mỗi điểm đã bắn bao nhiêu tia
  int getPasses() const;

  // lần gần nhất card làm mất bao lâu, mili giây
  float getMilliseconds() const;

  Color colorAt(int x, int y) const;

  static const std::string &getCardName();
};
#endif
