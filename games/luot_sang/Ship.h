/**
 * @file Ship.h
 * @brief Tàu đua: thông số, cách lướt, và hình dáng
 * @detail Phần chạy (Ride) chỉ tính bằng số trên đường, không cần hình, nên máy và người dùng chung một luật.
 */
#ifndef LUOT_SANG_SHIP_H
#define LUOT_SANG_SHIP_H
#include "engine/app/Game.h"
#include "engine/scene/Particles.h"
#include "games/luot_sang/Track.h"
#include <array>
#include <memory>

inline Vec3 lightOf(const Color &color) { return Vec3(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f); }

struct ShipSpec {
  const char *name, *maker;
  float top;    // m/s ở hạng thấp nhất
  float push;   // lực đẩy
  float turn;   // radian mỗi giây
  float grip;   // bám đường, càng lớn càng ít trượt
  float shield;
  int price;
  int body;     // kiểu dáng
};

const std::vector<ShipSpec> &getShips();

// nâng cấp từng món, mỗi món từ 0 tới 5
struct Upgrades {
  std::array<int, 4> levels{}; // tốc độ, sức đẩy, lái, khiên
};

ShipSpec upgraded(const ShipSpec &spec, const Upgrades &upgrades);

struct Control {
  float steer = 0; // -1 trái, 1 phải
  bool gas = true, brake = false;
  bool airLeft = false, airRight = false; // cánh lái gió: bẻ gắt hơn mà mất ít tốc độ
  bool boost = false;                     // đốt khiên lấy tốc độ
  bool fire = false, absorb = false;
};

// Một chiếc tàu đang chạy, chưa nói gì tới hình
struct Ride {
  ShipSpec spec;
  float s = 0, x = 0;
  int laps = 0;       // đã qua vạch bao nhiêu lần
  float yaw = 0;      // mũi lệch khỏi hướng đường, dương là chếch sang phải
  float along = 0, across = 0; // vận tốc dọc đường và sang phải, m/s
  float height = 0, rise = 0;  // cao hơn chỗ lơ lửng bình thường bao nhiêu
  float shield = 100;
  float turbo = 0;    // còn được tăng tốc mấy giây
  float stun = 0;     // vừa trúng đạn, mất lái mấy giây
  float guard = 0;    // khiên tạm còn mấy giây
  float broken = 0;   // nổ rồi, bao lâu nữa mới hồi lại
  bool boosting = false;
  float lean = 0, scrape = 0; // để vẽ: nghiêng bao nhiêu, đang cọ thành đường mạnh cỡ nào
  float knock = 0;    // vừa đập vào thành mạnh cỡ nào, chỉ trong đúng bước đó
  bool landed = false;
  float airTime = 0;

  float getSpeed() const { return std::sqrt(along * along + across * across); }
  float getTop() const { return spec.top * pace; }
  float pace = 1; // hạng đua: 1 là chậm nhất

  void step(const Track &track, const Control &control, float seconds, float help = 1);

  void hurt(float damage);

  void respawn();
};

// phần nhìn thấy
class ShipBody {
private:
  Engine &engine;
  Scene &scene;
  Model hull, trimLight, glass, bubble;
  std::array<Model, 2> flames;
  Model ribbon;
  std::vector<std::pair<Vec3, Vec3>> path; // hai mép dải sáng, mới nhất nằm cuối
  PointLight light{Vec3(), 11, Vec3(1, 1, 1), 0};
  Particles sparks{Particles::sparks()}, smoke{Particles::smoke()};
  std::array<Vec3, 2> nozzles;
  Color paint;
  float clock = 0, shownLean = 0, shownPitch = 0;

public:
  Vec3 place;
  Quat turn;

  ShipBody(Engine &engine, int body, const Color &paint, const Color &glow);

  ~ShipBody();

  ShipBody(const ShipBody &) = delete;
  ShipBody &operator=(const ShipBody &) = delete;

  // đặt lên đường theo Ride
  void follow(const Track &track, const Ride &ride, float seconds, bool lit);

  // đặt đâu cũng được, cho gara và màn hình đầu
  void pose(const Vec3 &place, const Quat &turn, float seconds, float power);

  void setVisible(bool visible);

  void setGhost(); // bóng ma: chỉ còn là một lớp sáng mờ

  void burst(int count) { sparks.burst(count); }

  void clearTrail() { path.clear(); }
};

// hình thân tàu, để dùng riêng
std::shared_ptr<Mesh> makeHull(int body, const Color &paint, const Color &second);
#endif
