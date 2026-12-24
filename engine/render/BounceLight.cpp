#include "engine/render/BounceLight.h"
#include "engine/platform/Parallel.h"
#include <algorithm>
#include <cmath>

static const float PI = 3.14159265f;

void BounceLight::update(const std::vector<Source> &sources, const Vec3 &center, const std::function<float(const Vec3 &)> &openAt) {
  const int x0 = static_cast<int>(std::floor(center.x / SPACING)) - WIDTH / 2;
  const int y0 = static_cast<int>(std::floor(center.y / SPACING)) - HEIGHT / 2;
  const int z0 = static_cast<int>(std::floor(center.z / SPACING)) - WIDTH / 2;
  const int dx = x0 - originX, dy = y0 - originY, dz = z0 - originZ;
  fresh.resize(static_cast<size_t>(WIDTH) * HEIGHT * WIDTH);

  parallelFor(static_cast<int>(fresh.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const int x = i % WIDTH, y = i / WIDTH % HEIGHT, z = i / WIDTH / HEIGHT;
      const Vec3 here((x0 + x) * SPACING, (y0 + y) * SPACING, (z0 + z) * SPACING);
      float sum[6][3] = {};
      // điểm đo có thể chìm dưới sàn, nhích lên thì mới biết căn phòng ra sao
      const float open = (std::max)(openAt(here), openAt(here + Vec3(0, SPACING * 0.5f, 0)));
      for (const Source &source : sources) {
        const float px = source.position.x - here.x, py = source.position.y - here.y,
                    pz = source.position.z - here.z;
        // mảnh sáng chỉ hắt về phía trước mặt nó
        const float leaving = -(source.normal.x * px + source.normal.y * py + source.normal.z * pz);
        const float square = px * px + py * py + pz * pz;
        if (leaving <= 0 || square > 400)
          continue;
        // Công thức truyền nhiệt giữa hai mặt: cos x cos / (pi d^2). Cộng thêm diện tích để
        // đứng sát mảnh sáng không ra vô cùng.
        // Mảnh sáng ở ngoài trời mà điểm đo không thấy tí trời nào thì gần như chắc có tường ở giữa. Còn
        // vệt nắng lọt qua cửa sổ cũng nằm chỗ kín, nên vẫn hắt sáng cho cả phòng.
        const float outdoor = std::clamp((source.open - 0.25f) * 4, 0.0f, 1.0f);
        const float reach = 1 - outdoor * (1 - (std::min)(1.0f, open * 8));
        const float scale = reach * leaving / (square * (PI * square + source.area));
        const float along[3] = {px, py, pz};
        for (int axis = 0; axis < 3; axis++) {
          float *side = sum[axis * 2 + (along[axis] < 0)];
          const float share = std::abs(along[axis]) * scale;
          side[0] += source.power.x * share;
          side[1] += source.power.y * share;
          side[2] += source.power.z * share;
        }
      }
      Probe &probe = fresh[i];
      for (int k = 0; k < 6; k++)
        probe.side[k] = Vec3(sum[k][0], sum[k][1], sum[k][2]);

      // Pha dần với khung trước cho khỏi nhấp nháy. Lưới đi theo camera nên phải tìm đúng chỗ cũ.
      const int ox = x + dx, oy = y + dy, oz = z + dz;
      if (!probes.empty() && ox >= 0 && oy >= 0 && oz >= 0 && ox < WIDTH && oy < HEIGHT && oz < WIDTH) {
        const Probe &old = probes[indexOf(ox, oy, oz)];
        for (int k = 0; k < 6; k++)
          probe.side[k] = old.side[k] + (probe.side[k] - old.side[k]) * 0.15f;
      }
    }
  });
  probes.swap(fresh);
  originX = x0;
  originY = y0;
  originZ = z0;
}

Vec3 BounceLight::at(const Vec3 &position, const Vec3 &normal) const {
  if (probes.empty())
    return Vec3();
  // Đo ở phía trước mặt một chút: điểm đo nằm trong tường không biết gì về căn phòng
  const Vec3 p = (position + normal * (SPACING * 0.5f)) * (1 / SPACING);
  const float gx = p.x - originX, gy = p.y - originY, gz = p.z - originZ;
  if (gx < 0 || gy < 0 || gz < 0 || gx >= WIDTH - 1 || gy >= HEIGHT - 1 || gz >= WIDTH - 1)
    return Vec3();
  const int x = static_cast<int>(gx), y = static_cast<int>(gy), z = static_cast<int>(gz);
  const float fx = gx - x, fy = gy - y, fz = gz - z;

  // bình phương từng thành phần của pháp tuyến cộng lại bằng 1, vừa đúng làm tỉ lệ pha
  const int sides[3] = {normal.x < 0, 2 + (normal.y < 0), 4 + (normal.z < 0)};
  const float share[3] = {normal.x * normal.x, normal.y * normal.y, normal.z * normal.z};
  float red = 0, green = 0, blue = 0;
  for (int corner = 0; corner < 8; corner++) {
    const int cx = corner & 1, cy = corner >> 1 & 1, cz = corner >> 2;
    const float weight = (cx ? fx : 1 - fx) * (cy ? fy : 1 - fy) * (cz ? fz : 1 - fz);
    const Probe &probe = probes[indexOf(x + cx, y + cy, z + cz)];
    for (int k = 0; k < 3; k++) {
      const Vec3 &light = probe.side[sides[k]];
      const float part = weight * share[k];
      red += light.x * part;
      green += light.y * part;
      blue += light.z * part;
    }
  }
  // gần mép lưới thì nhạt dần, không cắt cụt
  const float edge = (std::min)({gx, gz, WIDTH - 1 - gx, WIDTH - 1 - gz, gy, HEIGHT - 1 - gy, 1.0f});
  return Vec3(red, green, blue) * edge;
}
