/**
 * @file PathTracer.h
 * @brief Vẽ cảnh bằng cách bắn tia sáng nảy qua lại như thật: gương, thủy tinh, bóng mềm, sáng hắt
 * @detail Mỗi điểm ảnh bắn một tia ngẫu nhiên thì hình lốm đốm, nên phải dồn nhiều lượt rồi lấy
 * trung bình. Cảnh đứng yên càng lâu thì hình càng sạch, vì vậy chỉ hợp để chụp ảnh.
 * Vật liệu (nhám, kim loại, thủy tinh), ống kính và cách dồn lượt lấy từ dự án
 * https://github.com/KinhLupNe/Path-tracing-Render-CUDA, chuyển từ CUDA sang chạy trên CPU.
 */
#ifndef PATH_TRACER_H
#define PATH_TRACER_H
#include "engine/render/FragmentShader.h"
#include "engine/render/FrameBuffer.h"
#include "engine/render/Sky.h"
#include "engine/scene/Scene.h"
#include <memory>

class PathTracer {
public:
  struct Settings {
    int bounces = 6;      // tia nảy tối đa mấy lần
    float aperture = 0;   // đường kính ống kính, 0 là chỗ nào cũng nét
    float focus = 5;      // vật cách chừng này thì nét nhất
    float vignette = 0;   // 1 là tối góc đúng như ống kính thật (cos mũ 4)

    bool operator==(const Settings &) const = default;
  };

private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  PathTracer();
  ~PathTracer();
  PathTracer(PathTracer &&) noexcept;
  PathTracer &operator=(PathTracer &&) noexcept;

  Settings settings;

  // Ghi lại cảnh ngay lúc này. Từ đó tới khi vẽ xong, vật và đèn không được đổi hay bị hủy.
  void setScene(const Scene &scene, const FragmentShader &shader, const Sky &sky, float fogStart,
                float fogEnd);

  // Dồn thêm các lượt trong khoảng milliseconds, ít nhất một lượt. Camera, kích thước hay
  // settings khác lần trước thì tự làm lại từ đầu.
  void trace(const Camera &camera, int width, int height, float milliseconds);

  // đã dồn được bao nhiêu lượt
  int getPasses() const;

  // màu trung bình hiện giờ, y = 0 ở dưới cùng như FrameBuffer
  Color colorAt(int x, int y) const;

  // vật gần nhất theo hướng này cách bao xa, 0 là không trúng gì. Dùng để lấy nét.
  float distanceTo(const Vec3 &from, const Vec3 &direction) const;
};
#endif
