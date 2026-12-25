#include "games/luot_sang/Track.h"
#include <array>
#include <cmath>

const std::vector<TrackPlan> &getPlans() {
  using K = TrackPlan::Knot;
  static const std::vector<TrackPlan> plans = {
      {"Đại Lộ Đèn", 0,
        {
         {K::POINT, 0, 14, 0, 22}, {K::POINT, 0, 14, -160, 22}, {K::POINT, 0, 14, -320, 22}, {K::POINT, 0, 18, -470, 20}, {K::POINT, 80, 24, -570, 20}, {K::POINT, 220, 26, -560, 18},
         {K::POINT, 270, 24, -440, 18}, {K::POINT, 210, 20, -330, 18}, {K::POINT, 230, 18, -210, 18}, {K::POINT, 350, 20, -170, 20}, {K::POINT, 480, 28, -240, 20}, {K::POINT, 600, 38, -200, 20},
         {K::POINT, 640, 42, -70, 20}, {K::POINT, 560, 38, 60, 18}, {K::POINT, 420, 30, 90, 18}, {K::POINT, 360, 24, 200, 18}, {K::POINT, 420, 20, 320, 18}, {K::POINT, 350, 16, 430, 20},
         {K::POINT, 200, 14, 440, 20}, {K::POINT, 90, 14, 350, 20}, {K::POINT, 20, 14, 220, 22}},
       0.93f},
      {"Bến Kính", 0,
        {
         {K::POINT, 0, 8, 0, 22}, {K::POINT, 0, 8, -170, 22}, {K::POINT, -20, 10, -330, 20}, {K::POINT, -120, 18, -440, 18}, {K::POINT, -270, 24, -430, 18}, {K::POINT, -330, 22, -310, 18},
         {K::POINT, -250, 16, -210, 18}, {K::POINT, -270, 14, -90, 18}, {K::POINT, -400, 18, -50, 18}, {K::POINT, -520, 30, -130, 20}, {K::POINT, -660, 44, -120, 20}, {K::POINT, -720, 46, 20, 18},
         {K::POINT, -640, 40, 130, 18}, {K::POINT, -500, 34, 120, 18}, {K::POINT, -390, 30, 190, 18}, {K::POINT, -400, 32, 330, 18}, {K::POINT, -280, 34, 430, 20}, {K::POINT, -130, 36, 380, 20},
         {K::POINT, 20, 32, 420, 20}, {K::POINT, 140, 22, 340, 20}, {K::POINT, 130, 12, 190, 20}, {K::POINT, 40, 8, 110, 22}},
       0.94f},
      {"Khe Sâu", 1,
        {
         {K::POINT, 0, 60, 0, 20}, {K::POINT, 0, 58, -150, 20}, {K::POINT, 40, 50, -290, 18}, {K::POINT, 160, 38, -350, 16}, {K::POINT, 290, 34, -300, 16}, {K::POINT, 330, 36, -180, 16},
         {K::POINT, 440, 44, -120, 18}, {K::POINT, 570, 60, -170, 18}, {K::POINT, 690, 74, -90, 18}, {K::POINT, 680, 78, 60, 18}, {K::POINT, 560, 70, 130, 16}, {K::POINT, 530, 60, 250, 16},
         {K::POINT, 640, 54, 340, 18}, {K::POINT, 590, 52, 470, 18}, {K::POINT, 430, 50, 480, 18}, {K::POINT, 340, 44, 380, 16}, {K::POINT, 330, 38, 250, 16}, {K::POINT, 220, 36, 200, 16},
         {K::POINT, 130, 42, 290, 18}, {K::POINT, 40, 52, 400, 18}, {K::POINT, -90, 60, 360, 20}, {K::POINT, -90, 62, 200, 20}, {K::POINT, -30, 61, 100, 20}},
       0.95f},
      {"Cung Hoàng Hôn", 1,
        {
         {K::POINT, 0, 30, 0, 22}, {K::POINT, 0, 30, -140, 22}, {K::POINT, 0, 30, -280, 22}, {K::POINT, 0, 30, -420, 22}, {K::LOOP, 58, 30, 0, 0}, {K::POINT, 30, 30, -560, 22},
         {K::POINT, 30, 34, -700, 20}, {K::POINT, -40, 46, -830, 20}, {K::POINT, -190, 62, -870, 20}, {K::POINT, -320, 70, -790, 18}, {K::POINT, -310, 66, -650, 18}, {K::POINT, -200, 58, -560, 18},
         {K::POINT, -210, 50, -430, 18}, {K::POINT, -340, 46, -370, 18}, {K::POINT, -480, 54, -430, 20}, {K::POINT, -600, 60, -340, 20}, {K::POINT, -590, 56, -190, 18}, {K::POINT, -460, 46, -120, 18},
         {K::POINT, -420, 38, 10, 18}, {K::POINT, -500, 34, 130, 18}, {K::POINT, -420, 32, 250, 20}, {K::POINT, -260, 30, 260, 20}, {K::POINT, -120, 30, 210, 20}, {K::POINT, -30, 30, 120, 22}},
       0.95f},
      {"Vòng Quỹ Đạo", 2,
        {
         {K::POINT, 0, 0, 0, 22}, {K::POINT, 0, 0, -150, 22}, {K::POINT, 0, 0, -300, 22}, {K::POINT, 0, 0, -440, 22}, {K::LOOP, 66, 32, 0, 0}, {K::POINT, 32, 0, -600, 22},
         {K::POINT, 60, 20, -740, 20}, {K::POINT, 190, 60, -830, 20}, {K::POINT, 350, 90, -780, 20}, {K::POINT, 420, 90, -640, 18}, {K::POINT, 340, 70, -530, 18}, {K::POINT, 360, 50, -400, 18},
         {K::POINT, 490, 40, -340, 20}, {K::POINT, 620, 20, -240, 20}, {K::ROLL, 360, 0, 0, 0}, {K::POINT, 640, 0, -90, 20}, {K::POINT, 650, -10, 60, 20}, {K::POINT, 560, 0, 190, 18},
         {K::POINT, 410, 20, 190, 18}, {K::POINT, 320, 40, 80, 18}, {K::POINT, 200, 50, 60, 18}, {K::POINT, 170, 40, 190, 18}, {K::POINT, 230, 24, 320, 18}, {K::POINT, 150, 10, 430, 20},
         {K::POINT, 20, 2, 390, 20}, {K::POINT, -20, 0, 260, 22}, {K::POINT, 0, 0, 130, 22}},
       0.95f},
      {"Vành Sao", 2,
        {
         {K::POINT, 0, 0, 0, 22}, {K::POINT, 0, 0, -150, 22}, {K::POINT, -50, 20, -300, 20}, {K::POINT, -190, 60, -380, 20}, {K::POINT, -340, 90, -320, 18}, {K::POINT, -380, 90, -180, 18},
         {K::POINT, -280, 70, -90, 18}, {K::POINT, -300, 40, 40, 18}, {K::POINT, -440, 20, 80, 20}, {K::POINT, -580, 0, 10, 20}, {K::ROLL, -360, 0, 0, 0}, {K::POINT, -700, -30, -90, 20},
         {K::POINT, -840, -50, -60, 20}, {K::POINT, -880, -40, 90, 18}, {K::POINT, -780, -10, 190, 18}, {K::POINT, -640, 20, 200, 18}, {K::POINT, -560, 40, 320, 18}, {K::POINT, -620, 50, 460, 18},
         {K::POINT, -500, 50, 570, 20}, {K::POINT, -350, 40, 540, 20}, {K::LOOP, 62, 32, 0, 0}, {K::POINT, -200, 40, 500, 20}, {K::POINT, -60, 30, 440, 20}, {K::POINT, 40, 14, 320, 20},
         {K::POINT, 20, 4, 160, 22}},
       0.94f},
      {"Sống Băng", 3,
        {
         {K::POINT, 0, 60, 0, 22}, {K::POINT, 0, 64, -150, 22}, {K::POINT, 50, 76, -290, 18}, {K::POINT, 180, 96, -340, 18}, {K::POINT, 300, 112, -270, 16}, {K::POINT, 290, 116, -130, 16},
         {K::POINT, 380, 110, -30, 16}, {K::POINT, 520, 100, -80, 18}, {K::POINT, 660, 90, -160, 18}, {K::POINT, 800, 84, -90, 18}, {K::POINT, 810, 86, 60, 18}, {K::POINT, 690, 84, 140, 16},
         {K::POINT, 560, 78, 110, 16}, {K::POINT, 470, 72, 210, 16}, {K::POINT, 540, 68, 330, 18}, {K::POINT, 460, 66, 450, 18}, {K::POINT, 300, 62, 450, 18}, {K::POINT, 230, 58, 330, 18},
         {K::POINT, 110, 56, 280, 18}, {K::POINT, 10, 56, 370, 18}, {K::POINT, -110, 58, 310, 20}, {K::POINT, -90, 60, 160, 20}},
       0.95f},
      {"Hang Cực Quang", 3,
        {
         {K::POINT, 0, 50, 0, 22}, {K::POINT, 0, 50, -160, 22}, {K::POINT, -40, 48, -310, 20}, {K::POINT, -170, 40, -390, 18}, {K::POINT, -310, 34, -340, 16}, {K::POINT, -330, 32, -200, 16},
         {K::POINT, -220, 30, -110, 16}, {K::POINT, -240, 30, 20, 16}, {K::POINT, -380, 36, 60, 18}, {K::POINT, -520, 50, 0, 18}, {K::POINT, -660, 64, -60, 18}, {K::POINT, -780, 74, 30, 18},
         {K::POINT, -750, 78, 170, 16}, {K::POINT, -610, 74, 200, 16}, {K::POINT, -520, 66, 310, 16}, {K::POINT, -580, 60, 440, 18}, {K::POINT, -460, 56, 540, 18}, {K::POINT, -310, 56, 490, 18},
         {K::POINT, -280, 56, 350, 18}, {K::POINT, -160, 54, 290, 18}, {K::POINT, -40, 54, 370, 20}, {K::POINT, 80, 52, 290, 20}, {K::POINT, 60, 50, 140, 22}},
       0.94f}};
  return plans;
}

namespace {
struct Control { // một điểm kéo đường cong về phía nó
  Vec3 place, up;
  float width;
  float roll; // tổng số radian đã xoắn thêm tính tới đây
  bool looping = false;
};
} // namespace

// đổi vòng lộn, đoạn xoắn thành những điểm thường
static std::vector<Control> expand(const TrackPlan &plan) {
  using K = TrackPlan::Knot;
  std::vector<Control> out;
  float roll = 0;
  for (size_t i = 0; i < plan.knots.size(); i++) {
    const K &knot = plan.knots[i];
    if (knot.kind == K::POINT) {
      out.push_back({Vec3(knot.x, knot.y, knot.z), Vec3(0, 1, 0), knot.width, roll});
    } else if (knot.kind == K::ROLL) {
      roll += knot.x * PI / 180;
    } else {
      const Control before = out.back();
      size_t next = i + 1;
      while (plan.knots[next % plan.knots.size()].kind != K::POINT)
        next++;
      const K &after = plan.knots[next % plan.knots.size()];
      const Vec3 along(after.x - before.place.x, 0, after.z - before.place.z), ahead = along.normalize(), up(0, 1, 0), side = ahead * up;
      const Vec3 entry = before.place + along * 0.5f;
      for (int k = 0; k <= 8; k++) {
        const float turn = k * PI / 4, share = k / 8.0f - 0.5f;
        out.push_back({entry + ahead * (knot.x * std::sin(turn)) + up * (knot.x * (1 - std::cos(turn))) + side * (knot.y * share),
                       ahead * -std::sin(turn) + up * std::cos(turn), before.width, roll, true});
      }
    }
  }
  return out;
}

Track::Track(const TrackPlan &plan) : plan(plan) {
  const std::vector<Control> controls = expand(plan);
  const int count = static_cast<int>(controls.size());
  const float wholeRoll = [&] {
    float sum = 0;
    for (const auto &knot : plan.knots)
      if (knot.kind == TrackPlan::Knot::ROLL)
        sum += knot.x * PI / 180;
    return sum;
  }();
  // Đường cong B bậc ba: không đi qua đúng các điểm nhưng độ cong đổi đều, tàu chạy nhanh không bị giật
  struct Raw {
    Vec3 place, up;
    float width, roll;
    bool looping;
  };
  std::vector<Raw> raw;
  const int FINE = 60;
  for (int i = 0; i < count; i++) {
    const std::array<const Control *, 4> near = {&controls[(i + count - 1) % count], &controls[i], &controls[(i + 1) % count], &controls[(i + 2) % count]};
    for (int j = 0; j < FINE; j++) {
      const float t = static_cast<float>(j) / FINE, u = 1 - t;
      const float w[4] = {u * u * u / 6, (3 * t * t * t - 6 * t * t + 4) / 6, (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6, t * t * t / 6};
      Raw one{Vec3(), Vec3(), 0, 0, controls[i].looping && controls[(i + 1) % count].looping};
      for (int k = 0; k < 4; k++) {
        one.place = one.place + near[k]->place * w[k];
        one.up = one.up + near[k]->up * w[k];
        one.width += near[k]->width * w[k];
      }
      const float next = i + 1 < count ? controls[i + 1].roll : wholeRoll;
      one.roll = controls[i].roll + (next - controls[i].roll) * smoothStep(t);
      raw.push_back(one);
    }
  }
  std::vector<float> marks(raw.size() + 1, 0);
  for (size_t i = 0; i < raw.size(); i++)
    marks[i + 1] = marks[i] + lengthOf(raw[(i + 1) % raw.size()].place - raw[i].place);
  length = marks.back();
  const size_t samples = static_cast<size_t>(length / 2);
  step = length / samples;

  // chia lại cho cách đều nhau
  std::vector<Raw> even(samples);
  size_t from = 0;
  for (size_t i = 0; i < samples; i++) {
    const float s = i * step;
    while (marks[from + 1] < s)
      from++;
    const float t = (s - marks[from]) / (std::max)(1e-5f, marks[from + 1] - marks[from]);
    const Raw &a = raw[from], &b = raw[(from + 1) % raw.size()];
    even[i] = {blend(a.place, b.place, t), blend(a.up, b.up, t), a.width + (b.width - a.width) * t, a.roll + (from + 1 < raw.size() ? (b.roll - a.roll) * t : 0), a.looping};
  }
  lanes.resize(samples);
  const auto wrapped = [&](long long i) { return static_cast<size_t>((i % static_cast<long long>(samples) + samples) % samples); };
  std::vector<float> bends(samples);
  for (size_t i = 0; i < samples; i++) {
    Lane &lane = lanes[i];
    lane.place = even[i].place;
    lane.width = even[i].width;
    lane.forward = (even[wrapped(i + 1)].place - even[wrapped(static_cast<long long>(i) - 1)].place).normalize();
    lane.up = (even[i].up - lane.forward * Vec3::multi(even[i].up, lane.forward)).normalize();
  }
  for (size_t i = 0; i < samples; i++) { // cong ngang tính trên khung chưa nghiêng
    const Vec3 change = (lanes[wrapped(i + 2)].forward - lanes[wrapped(static_cast<long long>(i) - 2)].forward) * (1 / (4 * step));
    bends[i] = Vec3::multi(change, lanes[i].forward * lanes[i].up);
  }
  for (size_t i = 0; i < samples; i++) { // vào cua thì mặt đường nghiêng theo, đổi từ từ
    float sum = 0;
    const int reach = 14;
    for (int k = -reach; k <= reach; k++)
      sum += bends[wrapped(static_cast<long long>(i) + k)];
    const float bank = even[i].looping ? 0 : std::clamp(sum / (2 * reach + 1) * 46, -0.62f, 0.62f);
    const Quat turn = Quat::around(lanes[i].forward, bank + even[i].roll);
    lanes[i].up = turn.rotate(lanes[i].up);
    lanes[i].right = lanes[i].forward * lanes[i].up;
  }
  for (size_t i = 0; i < samples; i++) {
    const Vec3 change = (lanes[wrapped(i + 2)].forward - lanes[wrapped(static_cast<long long>(i) - 2)].forward) * (1 / (4 * step));
    lanes[i].bend = Vec3::multi(change, lanes[i].right);
    lanes[i].crest = -Vec3::multi(change, lanes[i].up);
  }
  for (size_t i = 0; i < samples; i++)
    if (even[i].looping && !even[wrapped(static_cast<long long>(i) - 1)].looping) {
      size_t k = i;
      while (even[wrapped(k)].looping)
        k++;
      loops.emplace_back(i * step, k * step);
    }
  findIdeal();

  pitFrom = plan.pit * length - 110;
  pitTo = plan.pit * length + 110;
  // Ô tăng tốc đặt ngay trên đường chạy đẹp, ô vũ khí xếp thành hàng ba. Né vòng lộn, đoạn xoắn và khúc cua gắt.
  const auto calm = [&](float s) {
    const Lane lane = at(s);
    return !isInLoop(s) && !isInLoop(s - 60) && std::abs(lane.bend) < 0.006f && lane.up.y > 0.7f;
  };
  float last = -400;
  int number = 0;
  for (float s = 160; s < length - 260; s += 10)
    if (calm(s) && s - last > 215) {
      last = s;
      if (number++ % 2 == 0) {
        for (const float x : {-0.28f, 0.0f, 0.28f})
          pads.push_back({PadKind::ITEM, s, x * at(s).width});
      } else {
        pads.push_back({PadKind::BOOST, s, std::clamp(idealAt(s), -6.0f, 6.0f)});
      }
    }
  for (const auto &[start, end] : loops) // trước vòng lộn luôn có đà
    for (const float x : {-4.5f, 4.5f})
      pads.push_back({PadKind::BOOST, start - 95, x});
}

Track::Lane Track::at(float s) const {
  const float place = wrap(s) / step;
  const size_t i = static_cast<size_t>(place) % lanes.size(), j = (i + 1) % lanes.size();
  const float t = place - std::floor(place);
  const Lane &a = lanes[i], &b = lanes[j];
  Lane out;
  out.place = blend(a.place, b.place, t);
  out.forward = blend(a.forward, b.forward, t).normalize();
  out.up = blend(a.up, b.up, t);
  out.up = (out.up - out.forward * Vec3::multi(out.up, out.forward)).normalize();
  out.right = out.forward * out.up;
  out.width = a.width + (b.width - a.width) * t;
  out.bend = a.bend + (b.bend - a.bend) * t;
  out.crest = a.crest + (b.crest - a.crest) * t;
  return out;
}

// Căng một sợi dây dọc theo đường: mỗi điểm nhích về giữa hai điểm bên cạnh nhưng không được ra khỏi mặt đường.
// Kéo mãi thì sợi dây thẳng ra hết mức có thể, chính là đường chạy nhanh.
void Track::findIdeal() {
  const int stride = 4, count = static_cast<int>(lanes.size()) / stride;
  std::vector<float> x(count, 0);
  const auto lane = [&](int i) -> const Lane & { return lanes[static_cast<size_t>((i + count) % count) * stride]; };
  for (int round = 0; round < 900; round++)
    for (int i = 0; i < count; i++) {
      const Lane &own = lane(i);
      const auto place = [&](int k) { return lane(k).place + lane(k).right * x[(k + count) % count]; };
      const Vec3 middle = (place(i - 1) + place(i + 1)) * 0.5f;
      const float wanted = Vec3::multi(middle - own.place, own.right), limit = own.width / 2 - 3.6f;
      x[i] = std::clamp(x[i] + (wanted - x[i]) * 0.9f, -limit, limit);
    }
  ideal.assign(count, 0);
  for (int i = 0; i < count; i++) // làm mượt thêm một chút
    ideal[i] = (x[(i + count - 1) % count] + x[i] * 2 + x[(i + 1) % count]) / 4;
  pace.assign(count, 0);
  for (int i = 0; i < count; i++) {
    const auto place = [&](int k) { return lane(k).place + lane(k).right * ideal[(k + count) % count]; };
    const Vec3 a = place(i - 3), b = place(i), c = place(i + 3);
    const Vec3 in = (b - a).normalize(), out = (c - b).normalize();
    pace[i] = Vec3::multi(out - in, lane(i).right) / (lengthOf(c - a) / 2);
  }
}

float Track::idealAt(float s) const {
  const float place = wrap(s) / (step * 4);
  const size_t i = static_cast<size_t>(place) % ideal.size();
  const float t = place - std::floor(place);
  return ideal[i] + (ideal[(i + 1) % ideal.size()] - ideal[i]) * t;
}

float Track::idealBendAt(float s) const {
  const float place = wrap(s) / (step * 4);
  const size_t i = static_cast<size_t>(place) % pace.size();
  const float t = place - std::floor(place);
  return pace[i] + (pace[(i + 1) % pace.size()] - pace[i]) * t;
}

bool Track::isInLoop(float s) const {
  s = wrap(s);
  for (const auto &[from, to] : loops)
    if (s > from - 30 && s < to + 30)
      return true;
  return false;
}

bool Track::isInPit(float s, float x) const {
  s = wrap(s);
  return s > pitFrom && s < pitTo && x > at(s).width * 0.12f;
}

float Track::distanceTo(const Vec3 &place) const {
  float best = 1e18f;
  for (size_t i = 0; i < lanes.size(); i += 4) {
    const Vec3 d = lanes[i].place - place;
    best = (std::min)(best, d.x * d.x + d.z * d.z);
  }
  return std::sqrt(best);
}
