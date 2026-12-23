/**
 * @file CameraRig.h
 * @brief Người quay phim: điều khiển Camera theo một mục tiêu
 * @detail distance = 0 là góc nhìn thứ nhất, lớn hơn 0 là đứng sau lưng mục tiêu.
 * Muốn xoay quanh một vật đứng yên thì cho mục tiêu là vật đó rồi gọi turn đều đặn.
 */
#ifndef CAMERA_RIG_H
#define CAMERA_RIG_H
#include "engine/scene/Camera.h"
#include <functional>

// Trả về từ from đi theo direction được bao xa trước khi đụng tường, nhiều nhất là distance.
// PhysicsWorld::castSphere làm được việc này.
using FreePath = std::function<float(const Vec3 &from, const Vec3 &direction, float distance)>;

class CameraRig {
private:
  // Đuổi theo đích như lò xo, êm và không lố qua. Tính bằng công thức chính xác nên
  // máy nhanh hay chậm thì đường đi vẫn như nhau.
  struct Spring {
    float value = 0;
    float speed = 0;

    void follow(float target, float time, float seconds);

    void jump(float target) {
      value = target;
      speed = 0;
    }
  };

  Spring x, y, z;
  Spring back, lens{1, 0};
  float shownBack = 0; // khoảng cách đang hiện, có thể ngắn hơn vì vướng tường
  float trauma = 0;    // còn rung mạnh cỡ nào, từ 0 tới 1
  float shakeClock = 0;
  bool placed = false;

public:
  // ---------------- game chỉnh lúc nào cũng được ----------------

  float yaw = 0;
  float pitch = 0;
  float distance = 0;       // muốn đứng cách mục tiêu bao xa
  Vec3 shoulder;            // lệch khỏi mục tiêu khi nhìn từ sau: x sang phải, y lên trên
  float zoom = 1;           // 2 là to gấp đôi, như ống nhòm
  float fieldOfView = 1.05f; // góc nhìn theo chiều dọc khi chưa phóng to (radian)

  float followTime = 0.12f; // chậm hơn mục tiêu khoảng bao nhiêu giây, 0 là dính chặt
  float zoomTime = 0.10f;   // đổi khoảng cách, đổi độ phóng to mất khoảng bao lâu
  float returnSpeed = 6;    // hết vướng tường thì lùi ra nhanh cỡ nào (đơn vị mỗi giây)
  float maxPitch = 1.5f;
  float shakeTime = 0.6f;     // rung mạnh nhất thì bao lâu mới hết
  float shakeAngle = 0.07f;   // rung mạnh nhất thì lệch bao nhiêu (radian)

  // xoay hướng nhìn, đang phóng to thì tự xoay chậm lại cho dễ ngắm
  void turn(float yawChange, float pitchChange);

  // hướng thẳng về một điểm, tính từ vị trí from
  void lookAt(const Vec3 &from, const Vec3 &point);

  // strength từ 0 tới 1, nhiều cú dồn dập thì cộng thêm
  void shake(float strength);

  // cắt cảnh: lần update tới camera nhảy ngay tới chỗ mới, không lướt từ chỗ cũ
  void cut() { placed = false; }

  // tính vị trí mới cho camera. target thường là mắt hoặc vai của nhân vật.
  void update(Camera &camera, const Vec3 &target, float seconds, const FreePath &freePath = nullptr);

  // camera đang cách mục tiêu bao xa, gần quá thì nên ẩn nhân vật
  float getShownDistance() const { return shownBack; }
};
#endif
