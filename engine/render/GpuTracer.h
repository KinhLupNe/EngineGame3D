/**
 * @file GpuTracer.h
 * @brief Dò tia bằng card màn hình (compute shader của Direct3D 11), chỉ PathTracer dùng
 * @detail Card nào từ khoảng 2010 trở đi cũng chạy được, không cần CUDA. Mã chạy trên card nằm ở
 * shaders/PathTracer.hlsl, được biên dịch sẵn lúc build.
 */
#ifndef GPU_TRACER_H
#define GPU_TRACER_H
#include "engine/render/GpuWorld.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct GpuView {
  TreePoint eye, forward, right, up; // right, up dài đúng 1
  float halfWidth, halfHeight;
  int width, height;
  int bounces = 6;
  float aperture = 0, focus = 5, vignette = 0;
  bool smooth = true; // khử nhiễu
  bool live = false;  // đang chơi, cảnh động đậy: nhớ ít khung thôi và bỏ ánh sáng đã cũ

  static GpuView from(const Camera &camera, int width, int height);

  // cùng chỗ đứng, cùng ống kính
  bool sameEye(const GpuView &other) const;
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

  // Gửi những gì vừa đổi lên card. world bị đánh dấu là đã gửi.
  void setWorld(GpuWorld &world);

  // Giao việc cho card rồi về ngay, card tính trong lúc CPU làm chuyện khác. Số tia tự chỉnh cho vừa
  // milliseconds của card, hoặc đúng fixedSamples tia mỗi điểm. false là card gặp sự cố.
  bool submit(const GpuView &view, float milliseconds, int fixedSamples = 0);

  // chờ card xong và lấy hình về
  bool fetch();

  // từ lúc camera đứng yên tới giờ mỗi điểm đã bắn bao nhiêu tia
  int getPasses() const;

  // khung vừa rồi mỗi điểm bắn mấy tia
  int getSamples() const;

  // lần gần nhất card làm mất bao lâu, mili giây
  float getMilliseconds() const;

  Color colorAt(int x, int y) const;

  static const std::string &getCardName();
};
#endif
