/**
 * @file Track.h
 * @brief Đường đua: một dải uốn lượn khép kín, có nghiêng, có vòng lộn, có xoắn
 * @detail Mọi thứ trên đường tính theo hai số: s là đã đi bao nhiêu mét dọc đường, x là lệch khỏi tim đường bao
 * nhiêu mét sang phải. Nhờ vậy vòng lộn ngược hay dốc đứng thì tàu vẫn bám đường, luật chơi không phải lo.
 */
#ifndef LUOT_SANG_TRACK_H
#define LUOT_SANG_TRACK_H
#include "modules/craft/Shapes.h"
#include <string>
#include <vector>

inline constexpr float PI = 3.14159265f;

struct TrackPlan {
  struct Knot {
    enum Kind { POINT, LOOP, ROLL } kind;
    float x, y, z, width; // LOOP: x là bán kính, y là dạt sang bên. ROLL: x là xoắn bao nhiêu độ
  };
  const char *name;
  int world;
  std::vector<Knot> knots;
  float pit; // làn hồi khiên nằm ở đâu, tính theo phần của vòng đua
};

const std::vector<TrackPlan> &getPlans();

class Track {
public:
  struct Lane {
    Vec3 place, forward, right, up;
    float width = 20;
    float bend = 0;  // cong sang phải bao nhiêu radian mỗi mét, âm là sang trái
    float crest = 0; // gục xuống bao nhiêu radian mỗi mét: qua đỉnh dốc thì dương, dưới đáy và trong vòng lộn thì âm
  };

  enum class PadKind { BOOST, ITEM };
  struct Pad {
    PadKind kind;
    float s, x;
    float rest = 0; // ô vũ khí vừa bị lấy, bao lâu nữa mới hiện lại
  };

private:
  std::vector<Lane> lanes; // cách đều nhau
  std::vector<float> ideal, pace;
  float length = 0, step = 2;

  void findIdeal();

public:
  const TrackPlan &plan;
  std::vector<Pad> pads;
  float pitFrom = 0, pitTo = 0; // làn hồi khiên, nằm nửa bên phải
  std::vector<std::pair<float, float>> loops; // từ đâu tới đâu là vòng lộn

  explicit Track(const TrackPlan &plan);

  float getLength() const { return length; }

  float wrap(float s) const { return s - std::floor(s / length) * length; }

  // từ a tới b còn bao xa, đi đường ngắn hơn, âm là b ở sau lưng
  float gap(float a, float b) const { return std::remainder(b - a, length); }

  Lane at(float s) const;

  Vec3 pointAt(float s, float x, float up = 0) const {
    const Lane lane = at(s);
    return lane.place + lane.right * x + lane.up * up;
  }

  // đường chạy nhanh nhất: cắt sát mép trong của khúc cua
  float idealAt(float s) const;

  // đường đó ở đây cong cỡ nào (radian mỗi mét), để biết phải giảm tốc tới đâu
  float idealBendAt(float s) const;

  bool isInLoop(float s) const;

  bool isInPit(float s, float x) const;

  // cách mặt đường gần nhất bao xa tính theo phương ngang, để đặt nhà cửa cây cối không đè lên đường
  float distanceTo(const Vec3 &place) const;

  size_t getSampleCount() const { return lanes.size(); }
  const Lane &getSample(size_t i) const { return lanes[i % lanes.size()]; }
};
#endif
