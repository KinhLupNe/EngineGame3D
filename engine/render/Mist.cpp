// Luồng sáng xuyên sương (god ray). Đi dọc tia nhìn từng đoạn một, mỗi đoạn hỏi bảng bóng xem nắng
// và đèn có tới được không, cộng phần sương hắt về mắt. Làm ở nửa độ phân giải, mỗi điểm bắt đầu
// lệch nhau một chút cho khỏi thành bậc, rồi làm mịn mà không lem qua mép vật.
#include "engine/platform/Parallel.h"
#include "engine/platform/Profiler.h"
#include "engine/render/Render.h"
#include <algorithm>
#include <cmath>

static const int SUN_STEPS = 16, LAMP_STEPS = 10;
static const float REACH = 32;     // xa hơn thì thôi, bảng bóng của nắng cũng chỉ tới chừng đó
static const float THICKNESS = 0.06f; // sương 1 thì mỗi đơn vị chặn bao nhiêu ánh sáng
// Đúng vật lý thì luồng sáng rất mờ, mắt người và máy ảnh tự tăng sáng nên mới thấy rõ. Ở đây tăng tay.
static const float SUN_GAIN = 3.5f, LAMP_GAIN = 3.5f;
static const float BRIGHTEST = 0.7f; // sương sáng nhất cũng chỉ tới chừng này
static const float FORWARD = 0.35f;   // sương hắt sáng tới trước nhiều hơn: nhìn về phía nắng thì rõ hơn

// Henyey-Greenstein, chia sao cho hắt đều mọi hướng thì bằng 1
static float phase(float cosine) {
  const float g = FORWARD, d = 1 + g * g - 2 * g * cosine;
  return 0.4f + 0.6f * (1 - g * g) / (d * std::sqrt(d)); // trộn thêm phần đều mọi hướng, quay lưng với nắng vẫn thấy
}

// interleaved gradient noise (Jimenez), hàng xóm nào cũng khác nhau nên làm mịn là sạch
static float scatter(int x, int y) {
  const float f = 0.06711056f * x + 0.00583715f * y;
  const float v = 52.9829189f * (f - std::floor(f));
  return v - std::floor(v);
}

// hai điểm cách mắt khác nhau nhiều thì là hai vật khác nhau, đừng trộn
static float alike(float a, float b) {
  const float x = (std::min)(a, REACH), y = (std::min)(b, REACH);
  return 1 / (0.02f + std::abs(x - y) / (std::min)(x + 0.5f, y + 0.5f));
}

// từ mắt tới vật ở điểm ảnh này
float Render::lengthAt(int x, int y, const View &view) const {
  const float depth = surfaces[static_cast<size_t>(y) * view.width + x].depth;
  const Vec3 ray = view.rayAt(x, y);
  return depth > 1 ? 1e6f : distanceAt(depth, view) * std::sqrt(Vec3::multi(ray, ray)); // trên 1 là trời
}

void Render::lightMist(const View &view) {
  if (mist <= 0)
    return;
  ProfileScope scope("sương, luồng sáng");
  const int width = (view.width + 1) / 2, height = (view.height + 1) / 2;
  mistCells.resize(static_cast<size_t>(width) * height);
  mistSoft.resize(mistCells.size());
  const DistantLight &distant = shader.getDistantLight();
  const Vec3 sun = distant.getRadiance(Vec3()), toSun = distant.getDirection(Vec3()).normalize();
  const bool sunny = sun.x > 0 || sun.y > 0 || sun.z > 0;
  const Vec3 base = (shader.ambient(Vec3(0, 1, 0)) + shader.ambient(Vec3(0, -1, 0))) * 0.25f;
  const float thickness = mist * THICKNESS;
  const int columns = (view.width + TILE - 1) / TILE;

  parallelFor(height, [&](int first, int last) {
    for (int cy = first; cy < last; cy++)
      for (int cx = 0; cx < width; cx++) {
        const int x = (std::min)(cx * 2, view.width - 1), y = (std::min)(cy * 2, view.height - 1);
        const Vec3 ray = view.rayAt(x, y), way = ray.normalize();
        const float distance = lengthAt(x, y, view), end = (std::min)(distance, REACH);
        const float shift = scatter(cx, cy);
        const float through = std::exp(-thickness * end);
        Vec3 light = base * (1 - through);
        // sương trong một khúc dài step, cách mắt at, hắt về mắt được bao nhiêu
        const auto share = [&](float at, float step) { return std::exp(-thickness * at) * thickness * step; };
        if (sunny) {
          const float step = end / SUN_STEPS;
          float amount = 0;
          for (int i = 0; i < SUN_STEPS; i++) {
            const float at = (i + shift) * step;
            if (!shadow || shadow->isLit(view.position + way * at))
              amount += share(at, step);
          }
          light = light + sun * (amount * SUN_GAIN * phase(Vec3::multi(way, toSun)));
        }
        for (const auto &[lamp, lampShadow] : tileLights[static_cast<size_t>(y / TILE) * columns + x / TILE]) {
          // chỉ đi trong khúc nằm trong quả cầu sáng của đèn
          const Vec3 toLamp = lamp->getPosition() - view.position;
          const float closest = Vec3::multi(toLamp, way), radius = lamp->getRadius();
          const float inside = radius * radius - (Vec3::multi(toLamp, toLamp) - closest * closest);
          if (inside <= 0)
            continue;
          const float half = std::sqrt(inside);
          const float from = (std::max)(0.0f, closest - half), to = (std::min)(end, closest + half);
          const float step = (to - from) / LAMP_STEPS;
          if (step <= 0)
            continue;
          for (int i = 0; i < LAMP_STEPS; i++) {
            const float at = from + (i + shift) * step;
            const Vec3 place = view.position + way * at, radiance = lamp->getRadiance(place);
            if (radiance.x <= 0 && radiance.y <= 0 && radiance.z <= 0)
              continue;
            if (lampShadow ? !lampShadow->isLit(place) : lightBlocker && lightBlocker(place, lamp->getPosition()))
              continue;
            light = light + radiance * (share(at, step) * LAMP_GAIN * phase(Vec3::multi(way, lamp->getDirection(place))));
          }
        }
        // nhìn thẳng vào đèn thì ghìm lại cho khỏi trắng xóa, giữ nguyên sắc của đèn
        const float top = (std::max)({light.x, light.y, light.z});
        if (top > 1e-4f)
          light = light * ((1 - std::exp(-top)) * BRIGHTEST / top);
        mistCells[static_cast<size_t>(cy) * width + cx] = {light, through, distance};
      }
  });

  for (const auto &[dx, dy] : {std::pair(1, 0), std::pair(0, 1)}) { // ngang trước, dọc sau
    parallelFor(height, [&, dx = dx, dy = dy](int first, int last) {
      for (int y = first; y < last; y++)
        for (int x = 0; x < width; x++) {
          const MistCell &middle = mistCells[static_cast<size_t>(y) * width + x];
          Vec3 light;
          float through = 0, total = 0;
          for (int k = -2; k <= 2; k++) {
            const int nx = x + dx * k, ny = y + dy * k;
            if (nx < 0 || ny < 0 || nx >= width || ny >= height)
              continue;
            const MistCell &cell = mistCells[static_cast<size_t>(ny) * width + nx];
            const float weight = alike(cell.distance, middle.distance) * (3 - std::abs(k));
            light = light + cell.light * weight;
            through += cell.through * weight;
            total += weight;
          }
          mistSoft[static_cast<size_t>(y) * width + x] = {light * (1 / total), through / total, middle.distance};
        }
    });
    mistCells.swap(mistSoft);
  }
}

void Render::drawMist(const View &view) {
  if (mist <= 0)
    return;
  ProfileScope scope("sương, luồng sáng");
  const int width = (view.width + 1) / 2, height = (view.height + 1) / 2;
  parallelFor(view.height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < view.width; x++) {
        const float distance = lengthAt(x, y, view);
        Vec3 light;
        float through = 0, total = 0;
        for (int k = 0; k < 4; k++) {
          const int cx = (std::min)(x / 2 + (k & 1) * (x & 1), width - 1), cy = (std::min)(y / 2 + (k >> 1) * (y & 1), height - 1);
          const MistCell &cell = mistCells[static_cast<size_t>(cy) * width + cx];
          const float weight = alike(cell.distance, distance);
          light = light + cell.light * weight;
          through += cell.through * weight;
          total += weight;
        }
        light = light * (1 / total);
        through /= total;
        const Pixel &behind = frameBuffer.at(x, y);
        const auto over = [&](float value, float added) {
          return static_cast<uint8_t>((std::min)(255.0f, value * through + added * 255 + 0.5f));
        };
        const uint8_t level = behind.light == 0 ? uint8_t{0} // nền trời, chế độ ký tự tự lấy theo màu
                              : (std::max)(uint8_t{1}, over(behind.light, (light.x + light.y + light.z) / 3));
        frameBuffer.set(x, y, Pixel({over(behind.r, light.x), over(behind.g, light.y), over(behind.b, light.z)}, level));
      }
  });
}
