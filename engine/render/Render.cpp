#include "engine/render/Render.h"
#include "engine/platform/Log.h"
#include "engine/platform/Profiler.h"
#include "engine/math/Math.h"
#include "engine/platform/Parallel.h"
#include "engine/render/LightMath.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static const uint32_t NO_FACE = 0xFFFFFFFF;
static const float INDOOR_GAIN = 1.8f;
static const float MIRROR = 0.6f; // bóng từ mức này trở lên thì soi được cảnh quanh nó
// Màn hình chia thành chừng này ô cho các nhân CPU tô. Chia ô vuông chứ không chia dải ngang, vì cảnh
// ngoài trời thì gần như mọi vật dồn vào mấy dòng quanh chân trời.
static const int COLUMNS = 10, ROWS = 12;

void Render::drawFrame(bool plain) {
  if (!scene.get_camera()) {
    Log::error("Chưa có camera nên không vẽ được, gọi scene.set_camera trước");
    frameBuffer.clear({40, 0, 40});
    return;
  }
  const View view = makeView();
  const bool traced = live && !photo && !plain && startLive();
  sunLight = LightMath::linearLight(shader.getDistantLight().getRadiance(Vec3()));
  {
    ProfileScope scope("đặt vật");
    poseModels(view);
  }
  shadowReady = shadow && (!traced || mist > 0); // lúc dò tia chỉ khói cần tới bóng này, bỏ đi cho nhẹ
  if (shadowReady) {
    ProfileScope scope("bóng nắng");
    watchModels();
    drawKeptShadow(*shadow, stillSun);
  }
  if (shadowReady && occlusion && !photo) {
    ProfileScope scope("trời che khuất");
    for (const int way : skyWays)
      drawKeptShadow(skyLight->getMap(way), stillSky[way]);
  }
  {
    ProfileScope scope("bề mặt");
    drawSurfaces(view);
  }
  if ((!photo && !traced) || mist > 0) {
    ProfileScope scope("đèn");
    assignLights(view, traced);
  }
  if (photo) {
    drawPhoto(view);
    return;
  }
  if (traced) {
    drawLive(view);
    return;
  }
  glassDepth.clear();
  assignDecals(view);
  {
    ProfileScope scope("trời che khuất");
    measureSky(view);
  }
  if (bounceStrength > 0) {
    ProfileScope scope("sáng hắt");
    updateBounce(view);
  }

  {
    // chiếu sáng: chỉ tính cho mặt nhìn thấy được, chia từng dòng cho các nhân CPU
    ProfileScope scope("tô màu");
    parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
      for (int y = first; y < last; y++)
        for (int x = 0; x < frameBuffer.getWidth(); x++) {
          const size_t cell = static_cast<size_t>(y) * frameBuffer.getWidth() + x;
          float alpha;
          glows[cell] = surfaces[cell].face == NO_FACE ? Glow{LightMath::linearOf(sky.at(view.rayAt(x, y))), 0}
                                                       : shade(x, y, surfaces[cell], view, false, alpha);
        }
    });
  }

  {
    // Mặt gương soi cảnh vừa tô xong, nên phải tô lại lượt nữa
    ProfileScope scope("phản chiếu");
    const auto isMirror = [&](const Surface &surface) { return surface.face != NO_FACE && faces[surface.face].model->getLook().gloss >= MIRROR; };
    if (std::any_of(surfaces.begin(), surfaces.end(), isMirror)) {
      remember(view);
      prepareMirrors();
      parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
        for (int y = first; y < last; y++)
          for (int x = 0; x < frameBuffer.getWidth(); x++)
            if (const size_t cell = static_cast<size_t>(y) * frameBuffer.getWidth() + x; isMirror(surfaces[cell])) {
              float alpha;
              glows[cell] = shade(x, y, surfaces[cell], view, false, alpha);
            }
      });
      canReflect = mirrorReady = false;
    }
  }

  drawAir(view);
  lightMist(view);
  drawMist(view);
  markMatters(view);
  outlineShapes(view);
  ProfileScope scope("kính, hạt, nét");
  if (!translucents.empty())
    remember(view);
  drawLayers(view, true);
  canReflect = false;
  finish();
  drawLines(lines, view);
  drawLines(debugLines, view);
}

void Render::remember(const View &view) {
  seen.light.resize(glows.size());
  seen.distance.resize(glows.size());
  parallelFor(view.height, [&](int first, int last) {
    for (size_t i = static_cast<size_t>(first) * view.width; i < static_cast<size_t>(last) * view.width; i++) {
      seen.light[i] = glows[i].light;
      seen.distance[i] = surfaces[i].face == NO_FACE ? 1e6f : distanceAt(surfaces[i].depth, view);
    }
  });
  canReflect = true;
}

Vec3 Render::lookFrom(const Vec3 &position, const Vec3 &way, const View &view, bool straight, float &sure) const {
  sure = 0;
  Vec3 found;
  // đi xa dần, mỗi bước gần gấp đôi, tới khi chui ra sau thứ gì đó trong hình
  float before = 0, far_ = straight ? 14.0f : 0.5f;
  while (far_ < 90) {
    const Vec3 d = position + way * far_ - view.position;
    const float ahead = Vec3::multi(d, view.forward);
    if (ahead < 0.1f)
      return sure = 0, found;
    const float sx = Vec3::multi(d, view.right) / (ahead * view.halfWidth), sy = Vec3::multi(d, view.up) / (ahead * view.halfHeight);
    const float edge = (std::max)(std::abs(sx), std::abs(sy));
    if (edge >= 1)
      return sure = 0, found; // ra khỏi khung hình rồi, không biết ngoài đó có gì
    const int x = std::clamp(static_cast<int>((sx + 1) * 0.5f * view.width), 0, view.width - 1);
    const int y = std::clamp(static_cast<int>((sy + 1) * 0.5f * view.height), 0, view.height - 1);
    const size_t cell = static_cast<size_t>(y) * view.width + x;
    const float there = seen.distance[cell];
    const bool sky = there > 1e5f;
    // sát mép hình thì pha dần sang cảnh áng chừng, để hình soi không bị cắt ngang
    const float trust = std::clamp((1 - edge) * 6, 0.0f, 1.0f);
    if (straight || (!sky && ahead > there && ahead - there < (far_ - before) * 1.5f + 0.3f)) {
      sure = trust;
      return seen.light[cell];
    }
    if (sky) { // chưa vướng gì, tạm coi là thấy trời
      found = seen.light[cell];
      sure = trust;
    } else {
      sure = 0;
    }
    before = far_;
    far_ *= 1.6f;
  }
  return found;
}

void Render::prepareMirrors() {
  const auto isTrue = [](const Model *model) { return model->mesh && model->getLook().mirror; };
  if (!reflector) {
    if (std::none_of(scene.get_models().begin(), scene.get_models().end(), isTrue))
      return;
    reflector = std::make_unique<Reflector>(); // dựng cây lần đầu mất cả trăm ms, nên làm ngay từ khung đầu tiên
  } else if (std::none_of(surfaces.begin(), surfaces.end(), [&](const Surface &s) { return s.face != NO_FACE && faces[s.face].model->getLook().mirror; })) {
    mirrorStale = true;
    return; // không tấm gương nào trong khung hình
  }
  // Cập nhật cả cảnh tốn hơn bắn tia, nên cách khung mới làm một lần. Hình trong gương chậm hơn một khung, không ai thấy.
  if (mirrorStale)
    reflector->update(scene, shader, sky);
  mirrorStale = !mirrorStale;
  litLamps.clear();
  const auto &lights = scene.get_lights();
  for (size_t i = 0; i < lights.size(); i++)
    if (lights[i]->getIntensity() > 0)
      litLamps.push_back({lights[i], lights[i]->hasShadows() && i < lampShadows.size() && lampShadows[i].signature != 0 ? &lampShadows[i] : nullptr});
  mirrorReady = true;
}

Vec3 Render::castMirror(Vec3 position, Vec3 way, int bounces, const View &view) const {
  Vec3 result, filter(1, 1, 1);
  const auto times = [](const Vec3 &a, const Vec3 &b) { return Vec3(a.x * b.x, a.y * b.y, a.z * b.z); };
  const Vec3 gone = position - view.position;
  float travelled = std::sqrt(Vec3::multi(gone, gone));
  for (int panes = 0; bounces > 0;) {
    Reflector::Hit hit;
    if (!reflector->cast(position, way, travelled, view.pixelSize, hit))
      return result + times(filter, LightMath::linearOf(sky.at(way)));
    travelled += hit.distance;
    // cùng công thức với shade, bỏ bớt những thứ khó nhận ra trong gương
    Vec3 light = LightMath::linearLight(shader.ambient(hit.normal * (2 / 3.0f)));
    const Vec3 toSun = shader.getDistantLight().getDirection(hit.position);
    if (const float facing = Vec3::multi(hit.normal, toSun); facing > 0)
      light = light + sunLight * (facing * (shadow ? shadow->lightAt(hit.position, hit.normal) : 1.0f));
    for (const Lamp &lamp : litLamps) {
      const Vec3 radiance = lamp.light->getRadiance(hit.position);
      if (radiance.x <= 0 && radiance.y <= 0 && radiance.z <= 0)
        continue;
      const float facing = Vec3::multi(hit.normal, lamp.light->getDirection(hit.position));
      if (facing > 0)
        light = light + LightMath::linearLight(radiance) * (facing * (lamp.shadow ? lamp.shadow->lightAt(hit.position, hit.normal) : 1.0f));
    }
    if (bounceStrength > 0)
      light = light + bounce.at(hit.position, hit.normal) * bounceStrength;
    Vec3 seenHere = times(hit.color, light) + hit.color * hit.glow;
    if (fogEnd > fogStart) {
      const float fog = std::clamp((travelled - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
      seenHere = seenHere * (1 - fog) + LightMath::linearOf(sky.hazeAt(way)) * fog;
    }
    if (hit.clear && panes < 3) { // nhìn xuyên qua, chỉ nhuộm màu
      panes++;
      result = result + times(filter, seenHere) * 0.25f;
      filter = times(filter, hit.color) * 0.75f;
      position = hit.position + way * 0.002f;
      continue;
    }
    if (hit.gloss < MIRROR)
      return result + times(filter, seenHere);
    const float share = LightMath::mirrorShare(-Vec3::multi(way, hit.normal), hit.gloss);
    result = result + times(filter, seenHere) * (1 - share);
    filter = times(filter, hit.color) * share;
    way = (way - hit.normal * (2 * Vec3::multi(way, hit.normal))).normalize();
    position = hit.position + hit.normal * 0.002f;
    if (--bounces == 0)
      return result + times(filter, surroundings(way, 1));
  }
  return result;
}

// Phủ không khí lên hình đã tô. Làm sau cùng, theo độ sâu từng điểm, nên vẽ thường hay dò tia đều dùng chung.
void Render::drawAir(const View &view) {
  const bool traced = live && !photo, fresh = traced && sky.hasExtras();
  if (lowFogDensity <= 0 && sunHaze <= 0 && !fresh)
    return;
  const Vec3 sunLinear = LightMath::linearOf(sky.sunColor);
  parallelFor(view.height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < view.width; x++) {
        const size_t cell = static_cast<size_t>(y) * view.width + x;
        const bool open = surfaces[cell].face == NO_FACE;
        const bool glassy = traced && !glassDepth.empty() && glassDepth[cell] < 1.5f;
        const Vec3 ray = view.rayAt(x, y);
        const float stretch = std::sqrt(Vec3::multi(ray, ray));
        const Vec3 way = ray * (1 / stretch);
        Glow &glow = glows[cell];
        if (fresh && open && !glassy) // card chỉ biết trời trơn, vẽ lại cho có mây
          glow.light = LightMath::linearOf(sky.at(way));
        const float far = open ? 4000.0f : distanceAt(surfaces[cell].depth, view) * stretch;
        const float toward = (std::max)(0.0f, Vec3::multi(way, sky.toSun));
        const float warm = sky.hasSun && sky.toSun.y > -0.1f ? sunHaze * toward * toward * toward * toward : 0;
        const Vec3 haze = LightMath::linearOf(sky.hazeAt(way));
        if (warm > 0 && fogEnd > fogStart && !open) {
          const float fog = std::clamp((far - fogStart * 0.4f) / (fogEnd - fogStart * 0.4f), 0.0f, 1.0f);
          glow.light = glow.light + sunLinear * (warm * fog * 0.55f);
        }
        if (lowFogDensity > 0) {
          // mật độ giảm theo cấp nhân khi lên cao, nên cộng dọc tia nhìn ra được bằng một công thức
          const float eye = std::exp(-std::clamp((view.position.y - lowFogBase) / lowFogThick, -1.0f, 30.0f)), k = way.y / lowFogThick;
          const float bend = std::clamp(-k * far, -40.0f, 6.0f);
          const float along = std::abs(k * far) < 1e-3f ? far : (1 - std::exp(bend)) / k;
          const float cover = 1 - std::exp(-lowFogDensity * eye * along);
          if (cover > 0.003f) {
            const Vec3 tone = haze + sunLinear * (warm * 0.8f);
            glow.light = glow.light * (1 - cover) + tone * cover;
            if (!open)
              glow.level = (std::max)(1.0f, glow.level * (1 - cover * 0.8f));
          }
        }
      }
  });
}

// Kéo mép hình nhòe ra theo hướng từ giữa đi ra
void Render::rush() {
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  rushed.resize(glows.size());
  const float cx = width * 0.5f, cy = height * 0.56f, whole = std::sqrt(cx * cx + cy * cy);
  parallelFor(height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < width; x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, away = std::sqrt(dx * dx + dy * dy) / whole;
        const float reach = rushStrength * 0.13f * std::clamp((away - 0.28f) / 0.72f, 0.0f, 1.0f);
        const size_t cell = static_cast<size_t>(y) * width + x;
        const int steps = static_cast<int>((std::min)(9.0f, reach * away * whole + 1));
        if (steps < 2) {
          rushed[cell] = glows[cell].light;
          continue;
        }
        Vec3 sum;
        for (int i = 0; i < steps; i++) {
          const float back = 1 - reach * i / (steps - 1);
          const int px = std::clamp(static_cast<int>(cx + dx * back), 0, width - 1), py = std::clamp(static_cast<int>(cy + dy * back), 0, height - 1);
          sum = sum + glows[static_cast<size_t>(py) * width + px].light;
        }
        rushed[cell] = sum * (1.0f / steps);
      }
  });
  for (size_t i = 0; i < glows.size(); i++)
    glows[i].light = rushed[i];
}

Vec3 Render::surroundings(const Vec3 &way, float gloss) const {
  const Vec3 glowing = LightMath::linearLight(shader.ambient(way));
  const float above = std::clamp(way.y * 5 + 0.5f, 0.0f, 1.0f); // chân trời nhòe một chút
  const Color seen = sky.hasExtras() && gloss > 0.8f ? sky.at(way) : sky.hazeAt(way); // mặt nước, gương soi được cả mây
  const Vec3 high = sky.hasSun ? glowing + (LightMath::linearOf(seen) - glowing) * gloss : glowing;
  const Vec3 low = glowing + sunLight * 0.25f;
  return low + (high - low) * above;
}

// Hình đang sáng cỡ nào thì chỉnh cho gần mức vừa mắt. Lấy trung bình theo cấp nhân, nên một ngọn đèn chói không
// kéo cả hình tối sầm lại.
void Render::adaptEye() {
  if (eyeDarkest >= 1 && eyeBrightest <= 1) {
    exposure = 1;
    return;
  }
  double sum = 0, weights = 0;
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  for (int y = 0; y < height; y += 3)
    for (int x = 0; x < width; x += 3) {
      const Vec3 &light = glows[static_cast<size_t>(y) * width + x].light;
      const float dx = (x - width * 0.5f) / width, dy = (y - height * 0.5f) / height;
      const float weight = 1.2f - 1.6f * (dx * dx + dy * dy); // giữa hình đáng kể hơn
      sum += weight * std::log((std::max)(0.004f, light.x * 0.3f + light.y * 0.59f + light.z * 0.11f));
      weights += weight;
    }
  const float usual = static_cast<float>(std::exp(sum / weights));
  // chỉ bù một phần, không thì đêm cũng sáng như ngày
  const float wanted = std::clamp(std::pow(0.17f / usual, 0.45f), eyeDarkest, eyeBrightest);
  if (untilSeen < 0) {
    exposure = wanted;
  } else {
    const float seconds = wanted < exposure ? 0.45f : 1.4f; // ra chỗ sáng thì quen nhanh, vào chỗ tối thì lâu
    exposure += (wanted - exposure) * (1 - std::exp(-untilSeen / seconds));
  }
  untilSeen = 0;
}

void Render::outlineShapes(const View &view) {
  if (!matters || letterOutline <= 0)
    return;
  const auto reach = [&](int x, int y) {
    const Surface &surface = surfaces[static_cast<size_t>(y) * view.width + x];
    return surface.face == NO_FACE ? view.zFar : distanceAt(surface.depth, view);
  };
  parallelFor(view.height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < view.width; x++) {
        const float own = reach(x, y);
        float nearest = own;
        if (x > 0) nearest = (std::min)(nearest, reach(x - 1, y));
        if (x + 1 < view.width) nearest = (std::min)(nearest, reach(x + 1, y));
        if (y > 0) nearest = (std::min)(nearest, reach(x, y - 1));
        if (y + 1 < view.height) nearest = (std::min)(nearest, reach(x, y + 1));
        // vật càng gần thì viền càng đậm, rừng cây phía xa mà cũng kẻ viền thì rối mắt
        const float gap = std::clamp((own - nearest) / (own * 0.2f + 0.2f) - 0.35f, 0.0f, 1.0f);
        const float close = std::clamp((26 - nearest) / 18, 0.0f, 1.0f);
        if (gap > 0 && close > 0) {
          Glow &glow = glows[static_cast<size_t>(y) * view.width + x];
          glow.light = glow.light * (1 - 0.92f * letterOutline * gap * close);
        }
      }
  });
}

void Render::clarify() {
  if (!matters || letterContrast <= 0)
    return;
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  const int block = (std::max)(4, height / 9), columns = (width + block - 1) / block, rows = (height + block - 1) / block;
  levels.resize(glows.size());
  wideLevels.assign(static_cast<size_t>(columns) * rows, 0);
  std::vector<int> counts(wideLevels.size());
  double sum = 0;
  for (int y = 0; y < height; y++)
    for (int x = 0; x < width; x++) {
      const size_t i = static_cast<size_t>(y) * width + x;
      const Vec3 &light = glows[i].light;
      levels[i] = LightMath::toDisplay((std::min)(1.0f, LightMath::soften((std::max)({light.x, light.y, light.z}))));
      const size_t cell = static_cast<size_t>(y / block) * columns + x / block;
      wideLevels[cell] += levels[i];
      counts[cell]++;
      sum += levels[i];
    }
  for (size_t i = 0; i < wideLevels.size(); i++)
    wideLevels[i] /= counts[i];
  const float middle = static_cast<float>(sum / levels.size()); // của cả hình
  const float usual = middle + (std::clamp(middle, 0.38f, 0.55f) - middle) * letterContrast; // tối quá thì chữ nào cũng chỉ là dấu chấm
  const auto wideAt = [&](int x, int y) {
    const float u = std::clamp((x + 0.5f) / block - 0.5f, 0.0f, static_cast<float>(columns - 1));
    const float v = std::clamp((y + 0.5f) / block - 0.5f, 0.0f, static_cast<float>(rows - 1));
    const int left = static_cast<int>(u), low = static_cast<int>(v), right = (std::min)(left + 1, columns - 1), high = (std::min)(low + 1, rows - 1);
    const auto at = [&](int c, int r) { return wideLevels[static_cast<size_t>(r) * columns + c]; };
    return (at(left, low) * (1 - (u - left)) + at(right, low) * (u - left)) * (1 - (v - low)) + (at(left, high) * (1 - (u - left)) + at(right, high) * (u - left)) * (v - low);
  };
  parallelFor(height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < width; x++) {
        const size_t i = static_cast<size_t>(y) * width + x;
        const float own = levels[i], wide = wideAt(x, y);
        if (own <= 0.004f)
          continue;
        // chênh lệch giữa các vùng lớn thì ép bớt lại, để dành chỗ cho chênh lệch bên trong từng vùng
        const float wanted = std::clamp(usual + (wide - middle) * (1 - 0.35f * letterContrast) + (own - wide) * (1 + 1.5f * letterContrast), 0.02f, 1.0f);
        Vec3 &light = glows[i].light;
        light = light * (LightMath::toLinear(wanted) / LightMath::toLinear(own));
        const float grey = light.x * 0.3f + light.y * 0.59f + light.z * 0.11f, vivid = 1 + 0.4f * letterContrast; // màu cũng phải tươi hơn mới dễ phân biệt
        const auto push = [&](float c) { return (std::max)(0.0f, grey + (c - grey) * vivid); };
        light = Vec3(push(light.x), push(light.y), push(light.z));
      }
  });
}

void Render::finish() {
  if (rushStrength > 0.02f)
    rush();
  adaptEye();
  const int width = frameBuffer.getWidth();
  if (exposure != 1)
    for (Glow &glow : glows) {
      glow.light = glow.light * exposure;
      glow.level *= std::sqrt(exposure);
    }
  if (bloomStrength > 0) {
    ProfileScope scope("quầng sáng");
    bloom.build(width, frameBuffer.getHeight(), bloomThreshold, streakStrength > 0, [&](int x, int y) { return glows[static_cast<size_t>(y) * width + x].light; });
    parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
      for (int y = first; y < last; y++)
        for (int x = 0; x < width; x++) {
          Vec3 &light = glows[static_cast<size_t>(y) * width + x].light;
          light = light + bloom.at(x, y) * bloomStrength;
          if (streakStrength > 0)
            light = light + bloom.streakAt(x, y) * streakStrength;
        }
    });
  }
  if (vividness != 1 || punch != 1)
    parallelFor(static_cast<int>(glows.size()), [&](int first, int last) {
      for (int i = first; i < last; i++) {
        Vec3 &light = glows[i].light;
        float grey = light.x * 0.3f + light.y * 0.59f + light.z * 0.11f;
        if (grey <= 1e-5f)
          continue;
        if (punch != 1) { // xoay quanh mức xám giữa
          const float bent = 0.18f * std::pow(grey / 0.18f, punch);
          light = light * (bent / grey);
          grey = bent;
        }
        const auto push = [&](float c) { return (std::max)(0.0f, grey + (c - grey) * vividness); };
        light = Vec3(push(light.x), push(light.y), push(light.z));
      }
    });
  clarify();
  parallelFor(frameBuffer.getHeight(), [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < frameBuffer.getWidth(); x++) {
        const Glow &glow = glows[static_cast<size_t>(y) * frameBuffer.getWidth() + x];
        const auto channel = [](float light) { return LightMath::encode(LightMath::soften(light)); };
        frameBuffer.set(x, y, Pixel({channel(glow.light.x), channel(glow.light.y), channel(glow.light.z)},
                                    glow.level <= 0 ? uint8_t{0} : static_cast<uint8_t>(std::clamp(glow.level, 1.0f, 255.0f))));
      }
  });
}

template <typename Tracer> void Render::takeTraced(const Tracer &tracer, const View &view) {
  for (int y = 0; y < view.height; y++)
    for (int x = 0; x < view.width; x++) {
      const Color color = tracer.colorAt(x, y);
      const size_t cell = static_cast<size_t>(y) * view.width + x;
      const Vec3 light = LightMath::linearOf(color);
      glows[cell] = {Vec3(LightMath::unsoften(light.x), LightMath::unsoften(light.y), LightMath::unsoften(light.z)),
                     surfaces[cell].face == NO_FACE ? 0.0f : static_cast<float>((std::max)({color.r, color.g, color.b, uint8_t{1}}))};
    }
}

bool Render::setLive(bool on) {
  if (!on) {
    live.reset();
    return true;
  }
  if (live)
    return true;
  auto fresh = std::make_unique<Live>();
  fresh->tracer = GpuTracer::create();
  if (!fresh->tracer)
    return false;
  live = std::move(fresh);
  return true;
}

bool Render::startLive() {
  ProfileScope scope("gửi cảnh cho card");
  live->world.update(scene, shader, sky, fogStart, fogEnd, true); // tấm trong mờ mà dò tia thì ra lốm đốm, để CPU phủ lên sau
  live->tracer->setWorld(live->world);
  GpuView view = GpuView::from(*scene.get_camera(), frameBuffer.getWidth(), frameBuffer.getHeight());
  view.bounces = 4; // nảy thêm nữa thì khó nhận ra mà tốn tia
  view.smooth = liveSmooth;
  view.live = true;
  if (live->tracer->submit(view, 8.5f, liveSamples)) // cả khung hình có 16,7 ms, chừa phần cho CPU và đưa ra màn hình
    return true;
  Log::warn("Card màn hình gặp sự cố, quay về cách vẽ thường");
  live.reset();
  return false;
}

void Render::drawLive(const View &view) {
  if (mist > 0 || sky.hasExtras() || lowFogDensity > 0)
    measureGlass(view);
  lightMist(view); // card đang dò tia, CPU rảnh
  {
    ProfileScope scope("chờ card dò tia");
    live->tracer->fetch();
  }
  takeTraced(*live->tracer, view);
  drawAir(view);
  drawMist(view);
  markMatters(view);
  outlineShapes(view);
  ProfileScope scope("kính, hạt, nét");
  drawLayers(view, false);
  finish();
  drawLines(lines, view);
  drawLines(debugLines, view);
}

void Render::startPhoto(bool useGpu) {
  photo.emplace(useGpu);
  photo->setScene(scene, shader, sky, fogStart, fogEnd);
}

void Render::drawPhoto(const View &view) {
  lightMist(view);
  {
    ProfileScope scope("dò tia");
    // card làm việc trong lúc CPU lo chuyện khác, nên chỉ xin vừa đủ để còn kịp 60 hình/giây
    photo->trace(*scene.get_camera(), view.width, view.height, photo->isOnGpu() ? 10.0f : 25.0f);
  }
  takeTraced(*photo, view);
  drawMist(view);
  markMatters(view);
  outlineShapes(view);
  // lửa khói không phải tam giác nên vẽ đè lên như lúc chơi
  drawLayers(view, false);
  finish();
}

Vec3 Render::lightAround(const Vec3 &position) const {
  const Vec3 up(0, 1, 0), down(0, -1, 0);
  const float open = skyLight ? skyLight->seenAt(position) : 1.0f;
  Vec3 light = LightMath::linearLight((shader.ambient(up) + shader.ambient(down)) * 0.5f) * open;
  if (sunLight.x > 0 || sunLight.y > 0 || sunLight.z > 0)
    light = light + sunLight * (0.5f * (shadow && shadowReady ? shadow->lightAt(position, up) : 1.0f));
  for (const PointLight *lamp : scene.get_lights())
    light = light + LightMath::linearLight(lamp->getRadiance(position)) * 0.5f;
  return light;
}

void Render::prepareSprites(const View &view) {
  sprites.clear();
  for (const Particles *cloud : scene.get_particles()) {
    const Particles::Settings &s = cloud->settings;
    for (const Particles::Particle &p : cloud->getParticles()) {
      const Vec3 d = p.position - view.position;
      const float distance = Vec3::multi(d, view.forward);
      if (distance <= view.zNear || distance > view.zFar)
        continue;
      const float t = p.age / p.life;
      const float size = s.sizeStart + (s.sizeEnd - s.sizeStart) * t;
      Sprite sprite;
      sprite.distance = distance;
      sprite.x = (Vec3::multi(d, view.right) / distance / view.halfWidth + 1) / 2 * view.width - 0.5f;
      sprite.y = (Vec3::multi(d, view.up) / distance / view.halfHeight + 1) / 2 * view.height - 0.5f;
      sprite.size = size;
      sprite.radius = (std::max)(0.6f, size / (distance * view.pixelSize)); // xa mấy cũng còn một chấm
      if (sprite.x + sprite.radius < 0 || sprite.y + sprite.radius < 0 ||
          sprite.x - sprite.radius > view.width || sprite.y - sprite.radius > view.height)
        continue;
      sprite.alpha = (s.alphaStart + (s.alphaEnd - s.alphaStart) * t) *
                     (s.fadeIn > 0 ? (std::min)(1.0f, t / s.fadeIn) : 1.0f);
      sprite.alpha *= std::clamp((distance - view.zNear) / (size * 2), 0.0f, 1.0f); // đi xuyên qua thì tan dần
      sprite.color = LightMath::linearOf(mixColor(s.colorStart, s.colorEnd, t));
      sprite.glow = s.glow;
      sprite.additive = s.additive;
      sprite.position = p.position;
      sprites.push_back(sprite);
    }
  }
  // hạt nhỏ nên cả hạt nhận ánh sáng và sương như nhau
  parallelFor(static_cast<int>(sprites.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      Sprite &sprite = sprites[i];
      const Vec3 light = sprite.glow < 1 ? lightAround(sprite.position) : Vec3();
      sprite.color = Vec3(sprite.color.x * (light.x + sprite.glow), sprite.color.y * (light.y + sprite.glow),
                          sprite.color.z * (light.z + sprite.glow));
      if (fogEnd > fogStart) {
        const Vec3 d = sprite.position - view.position;
        const float fog = std::clamp((std::sqrt(Vec3::multi(d, d)) - fogStart) / (fogEnd - fogStart),
                                     0.0f, 1.0f);
        if (sprite.additive) // cộng thêm ánh sáng thì xa quá chỉ việc yếu đi
          sprite.alpha *= 1 - fog;
        else
          sprite.color = sprite.color * (1 - fog) + LightMath::linearOf(sky.hazeAt(d)) * fog;
      }
    }
  });

}

// chỗ hạt chạm vào vật thì mờ dần chứ không cắt phựt
void Render::drawSprite(const Sprite &sprite, const View &view, const Tile &tile) {
  const int left = (std::max)(tile.left, static_cast<int>(std::ceil(sprite.x - sprite.radius)));
  const int right = (std::min)(tile.right - 1, static_cast<int>(std::floor(sprite.x + sprite.radius)));
  const int bottom = (std::max)(tile.bottom, static_cast<int>(std::ceil(sprite.y - sprite.radius)));
  const int top = (std::min)(tile.top - 1, static_cast<int>(std::floor(sprite.y + sprite.radius)));
  const float level = LightMath::toDisplay((std::min)(1.0f, (std::max)({sprite.color.x, sprite.color.y, sprite.color.z}))) * 255;
  for (int y = bottom; y <= top; y++)
    for (int x = left; x <= right; x++) {
      const float dx = (x - sprite.x) / sprite.radius, dy = (y - sprite.y) / sprite.radius;
      const float inside = 1 - dx * dx - dy * dy;
      if (inside <= 0)
        continue;
      const size_t cell = static_cast<size_t>(y) * view.width + x;
      const Surface &surface = surfaces[cell];
      float room = 1;
      if (surface.face != NO_FACE)
        room = (distanceAt(surface.depth, view) - sprite.distance) / sprite.size + 0.5f;
      if (room <= 0)
        continue; // nằm sau vật
      // hạt to thì mép nhòe như khói, hạt chỉ vài điểm ảnh thì để đặc cho rõ
      const float edge = sprite.radius > 2 ? inside : 1.0f;
      const float amount = std::clamp(sprite.alpha * edge * (std::min)(1.0f, room), 0.0f, 1.0f);
      if (matters && amount > 0.35f)
        frameBuffer.setMatter(x, y, sprite.glow > 0.45f ? Matter::LIGHT : Matter::SMOKE);
      Glow &glow = glows[cell];
      const float rest = sprite.additive ? 1.0f : 1 - amount;
      glow.light = glow.light * rest + sprite.color * amount;
      glow.level = (std::max)(1.0f, glow.level * rest + level * amount);
    }
}

Render::View Render::makeView() const {
  const Camera &camera = *scene.get_camera();
  View view;
  view.position = camera.pos;
  view.forward = camera.getForward();
  view.right = camera.getRight();
  view.up = camera.getUp();
  view.halfHeight = std::tan(camera.fovY * 0.5f);
  view.halfWidth = view.halfHeight * camera.aspect;
  view.zNear = camera.zNear;
  view.zFar = camera.zFar;
  view.width = frameBuffer.getWidth();
  view.height = frameBuffer.getHeight();
  view.pixelSize = 2 * view.halfHeight / view.height;
  // lùi nửa điểm để tọa độ nguyên rơi vào đúng tâm điểm ảnh
  view.viewport = Mat4::viewport(-0.5f, -0.5f, frameBuffer.getWidth(), frameBuffer.getHeight(), 0, 1);
  return view;
}

Vec3 Render::View::rayAt(int x, int y) const {
  return forward + right * (((x + 0.5f) * 2 / width - 1) * halfWidth) +
         up * (((y + 0.5f) * 2 / height - 1) * halfHeight);
}

bool Render::tilesOf(const Vec3 &center, float radius, const View &view, Tile &tiles) const {
  const Vec3 offset = center - view.position;
  const float ahead = Vec3::multi(offset, view.forward);
  if (ahead + radius < view.zNear)
    return false; // nằm hẳn sau lưng
  // khoảng điểm ảnh mà quả cầu có thể phủ lên, theo một trục
  const auto range = [&](float side, float half, int pixels, int &first, int &last) {
    first = 0;
    last = pixels - 1;
    const float closest = ahead - radius;
    if (closest <= view.zNear)
      return; // camera ở trong hoặc sát quả cầu: coi như phủ hết
    const float low = side - radius, high = side + radius;
    const float from = low / (low < 0 ? closest : ahead + radius) / half;
    const float to = high / (high > 0 ? closest : ahead + radius) / half;
    first = (std::max)(first, static_cast<int>(std::floor((from + 1) / 2 * pixels)));
    last = (std::min)(last, static_cast<int>(std::floor((to + 1) / 2 * pixels)));
  };
  int left, right, bottom, top;
  range(Vec3::multi(offset, view.right), view.halfWidth, view.width, left, right);
  range(Vec3::multi(offset, view.up), view.halfHeight, view.height, bottom, top);
  if (left > right || bottom > top)
    return false;
  tiles.left = left / TILE;
  tiles.right = right / TILE + 1;
  tiles.bottom = bottom / TILE;
  tiles.top = top / TILE + 1;
  return true;
}

void Render::assignDecals(const View &view) {
  decals = collectDecals(scene.get_decals(), view.position);
  const int columns = (view.width + TILE - 1) / TILE, rows = (view.height + TILE - 1) / TILE;
  tileDecals.resize(static_cast<size_t>(columns) * rows);
  for (auto &list : tileDecals)
    list.clear();
  Tile tiles;
  for (size_t i = 0; i < decals.size(); i++)
    if (tilesOf(decals[i].center, decals[i].radius, view, tiles))
      for (int row = tiles.bottom; row < tiles.top; row++)
        for (int column = tiles.left; column < tiles.right; column++)
          tileDecals[static_cast<size_t>(row) * columns + column].push_back(static_cast<uint16_t>(i));
}

// Ghi mỗi đèn vào những ô màn hình mà quả cầu sáng của nó phủ lên, rồi tính bóng cho đèn cần bóng
// FNV-1a nhưng nuốt tám byte một lần cho nhanh
static uint64_t stampOf(const void *data, size_t bytes, uint64_t stamp) {
  const char *at = static_cast<const char *>(data);
  for (; bytes > 0; at += 8, bytes -= (std::min)(bytes, size_t{8})) {
    uint64_t part = 0;
    std::memcpy(&part, at, (std::min)(bytes, size_t{8}));
    stamp = (stamp ^ part) * 0x9E3779B97F4A7C15ull;
    stamp ^= stamp >> 29;
  }
  return stamp;
}

// Mỗi vật một con số, đổi khi nó dời chỗ, đổi hình hay đổi thứ có thể chắn sáng
void Render::stampModels() {
  parallelFor(static_cast<int>(posed.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      Posed &item = posed[i];
      if (!item.casts)
        continue; // không đèn nào với tới
      const Mesh &mesh = *item.model->mesh;
      const Material *const material = item.model->material.get();
      const void *const parts[] = {item.model, &mesh, mesh.textures.get(), material ? material->texture.get() : nullptr};
      const Texture *const picture = item.model->getTexture(0); // file ảnh nạp lại thì số của nó đổi
      const uint64_t counts[] = {mesh.indices.size(), picture ? picture->getId() : 0, item.model->getLook().refraction > 0};
      item.shape = stampOf(parts, sizeof(parts), 7);
      item.shape = stampOf(counts, sizeof(counts), item.shape);
      item.shape = stampOf(&worldVertices[item.firstVertex], mesh.vertices.size() * sizeof(Vec3), item.shape);
      item.stamp = stampOf(&item.firstTriangle, sizeof(item.firstTriangle), item.shape);
    }
  });
}

void Render::assignLights(const View &view, bool traced) {
  const int columns = (view.width + TILE - 1) / TILE, rows = (view.height + TILE - 1) / TILE;
  tileLights.resize(static_cast<size_t>(columns) * rows);
  for (auto &lights : tileLights)
    lights.clear();

  // đang dò tia thì card tự tính sáng hắt, bóng ở đây chỉ còn dùng cho sương
  const bool bouncing = bounceStrength > 0 && !traced;
  const auto &lights = scene.get_lights();
  lampShadows.resize(lights.size()); // cố định địa chỉ trước khi các ô trỏ tới
  std::vector<int> shadowed;
  for (size_t number = 0; number < lights.size(); number++) {
    const PointLight *light = lights[number];
    if (light->getIntensity() <= 0)
      continue; // đèn đang tắt
    const LampShadow *lampShadow = light->hasShadows() ? &lampShadows[number] : nullptr;
    if (lampShadow && bouncing)
      shadowed.push_back(static_cast<int>(number)); // ngoài màn hình vẫn hắt sáng vào
    Tile tiles;
    if (!tilesOf(light->getPosition(), light->getRadius(), view, tiles))
      continue;
    if (lampShadow && !bouncing)
      shadowed.push_back(static_cast<int>(number));
    for (int row = tiles.bottom; row < tiles.top; row++)
      for (int column = tiles.left; column < tiles.right; column++)
        tileLights[static_cast<size_t>(row) * columns + column].push_back({light, lampShadow});
  }

  // Mỗi việc là một mặt của một đèn. Chia nhỏ vậy thì đèn nặng không bắt các nhân khác ngồi chờ.
  struct Work {
    int light, side;
  };
  std::vector<Work> work;
  if (!shadowed.empty())
    stampModels();
  for (const int number : shadowed) {
    const PointLight &light = *lights[number];
    LampShadow &map = lampShadows[number];
    uint64_t signature = bouncing ? 3 : 1;
    const Vec3 &place = light.getPosition(), aim = light.getAim();
    const PointLight *const address = &light;
    signature = stampOf(&address, sizeof(address), signature);
    for (const float value : {place.x, place.y, place.z, aim.x, aim.y, aim.z, light.getRadius(), light.getConeAngle()})
      signature = stampOf(&value, sizeof(value), signature);
    for (const Posed &item : posed) {
      const Vec3 d = item.center - place;
      const float limit = light.getRadius() + item.radius;
      if (item.casts && Vec3::multi(d, d) <= limit * limit)
        signature = stampOf(&item.stamp, sizeof(item.stamp), signature);
    }
    if (signature == map.signature)
      continue; // đèn đứng yên, quanh nó cũng không có gì động đậy
    map.signature = signature;
    map.begin(light, bouncing);
    for (int side = 0; side < lampShadows[number].getSideCount(); side++)
      work.push_back({number, side});
  }
  parallelFor(static_cast<int>(work.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const PointLight &light = *lights[work[i].light];
      LampShadow &map = lampShadows[work[i].light];
      for (const Posed &item : posed) {
        const Vec3 d = item.center - light.getPosition();
        const float limit = light.getRadius() + item.radius;
        if (!item.casts || Vec3::multi(d, d) > limit * limit || !map.sees(work[i].side, item.center, item.radius))
          continue; // ánh đèn không tới
        eachBlocker(item, 0, item.model->mesh->indices.size(),
                    [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                        const Texture *texture, const Vec2 *uv) {
          map.addTriangle(work[i].side, a, b, c, triangle, texture, uv);
        });
      }
    }
  });
}

float Render::distanceAt(float depth, const View &view) { return -view.zNear / depth; }

ScreenPoint Render::toScreen(const View &view, const Vec4 &position) {
  ScreenPoint point = Pipeline::toScreen(view.viewport, position);
  point.z = -view.zNear / position.w; // từ -1 ở mặt cắt gần tới sát 0 ở xa vô tận
  return point;
}

bool Render::isInView(const Vec3 &center, float radius, const View &view) {
  const Vec3 d = center - view.position;
  const float ahead = Vec3::multi(d, view.forward);
  if (ahead + radius < view.zNear || ahead - radius > view.zFar)
    return false;
  // khoảng cách tới mặt bên của khung nhìn, âm là nằm ngoài
  const auto outside = [&](const Vec3 &axis, float half) {
    return ahead * half - std::abs(Vec3::multi(d, axis)) < -radius * std::sqrt(1 + half * half);
  };
  return !outside(view.right, view.halfWidth) && !outside(view.up, view.halfHeight);
}

void Render::poseModels(const View &view) {
  posed.clear();
  uint32_t vertices = 0, triangles = 0;
  for (const Model *model : scene.get_models()) {
    if (!model->mesh || model->mesh->vertices.empty())
      continue; // model chưa có lưới thì không có gì để vẽ
    if (!model->visible && !model->castsShadow)
      continue; // không thấy, cũng không đổ bóng
    posed.push_back({model, vertices, triangles, Vec3(), 0, false, false});
    vertices += static_cast<uint32_t>(model->mesh->vertices.size());
    triangles += static_cast<uint32_t>(model->mesh->indices.size() / 3);
  }
  clipPositions.resize(vertices);
  normals.resize(vertices);
  worldVertices.resize(vertices);

  const auto &lights = scene.get_lights();
  skyWays.clear();
  if (shadow) {
    const Vec3 center = view.position + view.forward * (shadow->getRadius() * 0.7f);
    shadow->aim(shader.getDistantLight().getDir().normalize(), center, bounceStrength > 0);
    if (occlusion && !photo) {
      if (!skyLight)
        skyLight.emplace();
      skyWays = skyLight->begin(view.position);
    }
  } else {
    skyLight.reset();
  }
  const Mat4 viewProjection = scene.get_camera()->getProjectionMatrix() *
                              scene.get_camera()->getViewMatrix();

  parallelFor(static_cast<int>(posed.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      Posed &item = posed[i];
      const Model &model = *item.model;
      const Mesh &mesh = *model.mesh;
      const Mat4 world = model.getWorldMatrix();

      // quả cầu bao quanh: đo hộp của lưới rồi đưa vào thế giới
      Vec3 low = mesh.vertices[0].positon, high = low;
      for (const Vertex &vertex : mesh.vertices) {
        const Vec3 &p = vertex.positon;
        low = Vec3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
        high = Vec3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
      }
      const auto move = [&](const Vec3 &p) {
        const Vec4 moved = world * Vec4(p.x, p.y, p.z, 1);
        return Vec3(moved.x, moved.y, moved.z);
      };
      item.center = move((low + high) * 0.5f);
      const Vec3 half = (high - low) * 0.5f;
      Vec3 scale = model.scale;
      if (model.getParent()) { // độ lớn thật là độ dài ba cột của ma trận
        const auto length = [&](int i) {
          return std::sqrt(world.m[0][i] * world.m[0][i] + world.m[1][i] * world.m[1][i] +
                           world.m[2][i] * world.m[2][i]);
        };
        scale = Vec3(length(0), length(1), length(2));
      }
      const Vec3 stretched(half.x * scale.x, half.y * scale.y, half.z * scale.z);
      item.radius = std::sqrt(Vec3::multi(stretched, stretched));

      item.seen = model.visible && isInView(item.center, item.radius, view);
      item.casts = shadow && shadow->reaches(item.center, item.radius);
      for (size_t k = 0; k < skyWays.size() && !item.casts; k++)
        item.casts = skyLight->getMap(skyWays[k]).reaches(item.center, item.radius);
      for (size_t k = 0; k < lights.size() && !item.casts; k++) {
        const Vec3 d = item.center - lights[k]->getPosition();
        const float limit = lights[k]->getRadius() + item.radius;
        item.casts = lights[k]->hasShadows() && Vec3::multi(d, d) <= limit * limit;
      }

      item.casts = item.casts && model.castsShadow;
      if (item.casts)
        for (size_t k = 0; k < mesh.vertices.size(); k++)
          worldVertices[item.firstVertex + k] = move(mesh.vertices[k].positon);
      if (item.seen) {
        // vertex shader: mỗi đỉnh một lần, các tam giác dùng chung
        const Mat4 mvp = viewProjection * world;
        for (size_t k = 0; k < mesh.vertices.size(); k++)
          clipPositions[item.firstVertex + k] = Pipeline::vertexShader(mesh.vertices[k].positon, mvp);
        if (mesh.smooth) {
          const Mat4 normalMatrix = model.getNormalMatrix();
          for (size_t k = 0; k < mesh.vertices.size(); k++) {
            const Vec3 &n = mesh.vertices[k].normalize;
            const Vec4 turned = normalMatrix * Vec4(n.x, n.y, n.z, 0.0f);
            normals[item.firstVertex + k] = Vec3(turned.x, turned.y, turned.z).normalize();
          }
        }
      }
    }
  });
}

void Render::makeBatches(bool Posed::*wanted) {
  static const uint32_t SIZE = 3 * 1024;
  batches.clear();
  for (uint32_t i = 0; i < posed.size(); i++) {
    if (!(posed[i].*wanted))
      continue;
    const uint32_t count = static_cast<uint32_t>(posed[i].model->mesh->indices.size() / 3 * 3);
    for (uint32_t first = 0; first < count; first += SIZE)
      batches.push_back({i, first, (std::min)(first + SIZE, count)});
  }
}

template <typename Draw>
void Render::eachBlocker(const Posed &item, size_t firstIndex, size_t lastIndex, Draw draw) const {
  const Mesh &mesh = *item.model->mesh;
  if (item.model->getLook().refraction > 0)
    return; // thủy tinh thì ánh sáng đi qua
  const Vec3 *vertices = &worldVertices[item.firstVertex];
  for (size_t k = firstIndex; k + 2 < lastIndex; k += 3) {
    const Texture *texture = item.model->getTexture(k / 3);
    if (texture && texture->getKind() == Texture::Kind::TRANSLUCENT)
      continue; // kính thì ánh sáng đi qua, không đổ bóng
    const bool cutout = texture && texture->getKind() == Texture::Kind::CUTOUT;
    draw(vertices[mesh.indices[k]], vertices[mesh.indices[k + 1]], vertices[mesh.indices[k + 2]],
         static_cast<uint32_t>(item.firstTriangle + k / 3), cutout ? texture : nullptr,
         cutout ? &mesh.cornerUVs[k] : nullptr);
  }
}

// Lượt 1: vẽ từ phía mặt trời để biết chỗ nào bị che nắng, và từ các hướng của bầu trời
void Render::drawShadow(ShadowMap &map) {
  std::vector<uint32_t> all;
  for (uint32_t i = 0; i < posed.size(); i++)
    if (posed[i].casts)
      all.push_back(i);
  drawBlockers(map, all, {{0, 0, map.getSize(), map.getSize()}}, [&](uint32_t i) { return posed[i].firstTriangle; });
}

template <typename Number>
void Render::drawBlockers(ShadowMap &map, const std::vector<uint32_t> &items, const std::vector<Tile> &areas, Number numberOf) {
  static const uint32_t SIZE = 3 * 1024;
  const auto wanted = [&](const Tile &tile) { return std::any_of(areas.begin(), areas.end(), [&](const Tile &area) { return area.touches(tile); }); };
  const int size = map.getSize();
  batches.clear();
  for (const uint32_t i : items) {
    const Posed &item = posed[i];
    if (!map.reaches(item.center, item.radius) || !wanted(map.tileOf(item.center, item.radius)))
      continue;
    const uint32_t count = static_cast<uint32_t>(item.model->mesh->indices.size() / 3 * 3);
    for (uint32_t first = 0; first < count; first += SIZE)
      batches.push_back({i, first, (std::min)(first + SIZE, count)});
  }
  if (batches.empty())
    return;
  if (sunResults.size() < batches.size())
    sunResults.resize(batches.size());
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      const Batch &batch = batches[i];
      SunResult &out = sunResults[i];
      out.triangles.clear();
      out.area = Tile::nothing();
      const uint32_t number = numberOf(batch.item) - posed[batch.item].firstTriangle;
      eachBlocker(posed[batch.item], batch.firstIndex, batch.lastIndex,
                  [&](const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                      const Texture *texture, const Vec2 *uv) {
                    SunTriangle t{{map.project(a), map.project(b), map.project(c)},
                                  triangle + number, Tile(), texture, uv};
                    const ScreenPoint *p = t.points;
                    // quay lưng với mặt trời thì khỏi giữ lại. Nới một chút vì lúc tô mới làm tròn.
                    if ((p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x) < -1)
                      return;
                    t.area = Tile::around(p, size, size);
                    if (t.area.left >= t.area.right || t.area.bottom >= t.area.top || !wanted(t.area))
                      return;
                    // lọt giữa các tâm ô thì không ghi được gì
                    static const float ROUNDING = 0.5f / SUBPIXELS;
                    const auto [left, right] = std::minmax({p[0].x, p[1].x, p[2].x});
                    const auto [bottom, top] = std::minmax({p[0].y, p[1].y, p[2].y});
                    if (std::ceil(left - ROUNDING) > std::floor(right + ROUNDING) || std::ceil(bottom - ROUNDING) > std::floor(top + ROUNDING))
                      return;
                    out.triangles.push_back(t);
                    out.area.include(t.area);
                  });
    }
  });

  // Mỗi luồng giữ riêng một ô của lưới, nên hai vùng có đè lên nhau cũng không ai tranh chỗ của ai
  static const int COLUMNS = 8, ROWS = 8;
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    for (int number = first; number < last; number++) {
      const Tile cell = Tile::part(number, COLUMNS, ROWS, size, size);
      for (const Tile &area : areas) {
        if (!area.touches(cell))
          continue;
        const Tile tile{(std::max)(area.left, cell.left), (std::max)(area.bottom, cell.bottom), (std::min)(area.right, cell.right), (std::min)(area.top, cell.top)};
        for (size_t i = 0; i < batches.size(); i++) {
          if (!sunResults[i].area.touches(tile))
            continue;
          for (const SunTriangle &t : sunResults[i].triangles)
            if (t.area.touches(tile))
              map.addTriangle(t.points[0], t.points[1], t.points[2], t.triangle, t.texture, t.uv, tile);
        }
      }
    }
  });
}

void Render::watchModels() {
  stampModels();
  watchFrame++;
  for (Posed &item : posed) {
    if (!item.casts)
      continue;
    Watched &own = watched[item.model];
    own.calm = own.shape == item.shape ? own.calm + 1 : 0;
    own.shape = item.shape;
    own.frame = watchFrame;
    item.still = own.calm >= 3;
  }
  if (watched.size() > posed.size() * 2 + 64) // lâu lâu bỏ những vật không còn nữa
    std::erase_if(watched, [&](const auto &entry) { return entry.second.frame != watchFrame; });
}

// Cây cối, nhà cửa đứng yên thì bóng của chúng cũng đứng yên, vẽ lại mỗi khung là phí. Nên giữ riêng một lớp cho
// chúng: camera đi thì cả lớp trượt theo, chỉ vẽ thêm dải vừa lộ ra ở mép. Mỗi khung chép lớp đó ra rồi vẽ thêm
// những vật đang động đậy. Cách của Insomniac (Acton, CSM Scrolling, SIGGRAPH 2012).
void Render::drawKeptShadow(ShadowMap &map, StillShadow &kept) {
  if (!(kept.toSun == map.getToSun())) { // hướng đang đổi thì bóng nào cũng đổi, giữ lại cũng vô ích
    kept.toSun = map.getToSun();
    kept.map.reset();
    map.clear();
    drawShadow(map);
    return;
  }
  if (!kept.map) {
    kept.map.emplace(map.getSize(), map.getRadius());
    kept.items.clear();
    kept.owners.clear();
    kept.triangles = 0;
  }
  kept.turn++;
  ShadowMap &still = *kept.map;
  const Tile whole{0, 0, map.getSize(), map.getSize()};
  std::vector<Tile> areas = still.follow(map);
  const size_t strips = areas.size();
  const auto wipe = [&](const StillShadow::Item &gone) {
    const Tile area = still.tileOf(gone.center, gone.radius);
    if (area.left < area.right && area.bottom < area.top)
      areas.push_back(area);
  };

  std::vector<uint32_t> settled, fresh, moving;
  for (uint32_t i = 0; i < posed.size(); i++) {
    const Posed &item = posed[i];
    if (!item.model->castsShadow)
      continue; // nếu trước đó có bóng thì bên dưới sẽ xóa
    const auto found = kept.items.find(item.model);
    if (!item.casts) {
      if (found != kept.items.end())
        found->second.turn = kept.turn; // chỉ là ở xa, khi nào tới gần sẽ xét
      continue;
    }
    if (found != kept.items.end() && found->second.shape == item.shape) {
      found->second.turn = kept.turn;
      found->second.posed = i;
      settled.push_back(i);
      continue;
    }
    if (found != kept.items.end()) {
      wipe(found->second);
      kept.items.erase(found);
    }
    if (!item.still) {
      moving.push_back(i);
      continue;
    }
    kept.items[item.model] = {item.shape, item.center, item.radius, kept.triangles, i, kept.turn};
    kept.owners.emplace_back(kept.triangles, item.model);
    kept.triangles += static_cast<uint32_t>(item.model->mesh->indices.size() / 3);
    fresh.push_back(i);
  }
  std::erase_if(kept.items, [&](const auto &entry) {
    const bool gone = entry.second.turn != kept.turn;
    if (gone)
      wipe(entry.second);
    return gone;
  });

  int64_t wiped = 0;
  for (size_t i = strips; i < areas.size(); i++)
    wiped += static_cast<int64_t>(areas[i].right - areas[i].left) * (areas[i].top - areas[i].bottom);
  const bool redo = wiped > static_cast<int64_t>(whole.right) * whole.top / 2 || areas.size() > 40;
  if (redo)
    areas = {whole};
  for (size_t i = redo ? 0 : strips; i < areas.size(); i++)
    still.clear(areas[i]);
  const auto numberOf = [&](uint32_t i) { return STILL | kept.items.at(posed[i].model).base; };
  if (!areas.empty())
    drawBlockers(still, settled, areas, numberOf);
  if (!fresh.empty())
    drawBlockers(still, fresh, {whole}, numberOf);
  map.copyFrom(still);
  drawBlockers(map, moving, {whole}, [&](uint32_t i) { return posed[i].firstTriangle; });
  if (kept.triangles > STILL / 2)
    kept.map.reset(); // số tam giác sắp hết chỗ, lần sau đếm lại từ đầu
}

// Gom mọi chỗ đang được chiếu sáng làm nguồn hắt
void Render::updateBounce(const View &view) {
  patches.clear();
  if (shadow)
    shadow->collectPatches(sunLight, patches);
  const auto &lights = scene.get_lights();
  for (size_t i = 0; i < lights.size(); i++)
    if (lights[i]->hasShadows())
      lampShadows[i].collectPatches(patches);

  const auto openness = [&](const Vec3 &place) { return skyLight ? skyLight->seenAt(place) : 1.0f; };
  bounceSources.clear();
  for (const LitPatch &patch : patches) {
    // tam giác này của model nào
    const Posed *owner = nullptr;
    size_t triangle = 0;
    if (patch.triangle & STILL) {
      const uint32_t number = patch.triangle & ~STILL;
      const auto after = std::upper_bound(stillSun.owners.begin(), stillSun.owners.end(), number, [](uint32_t n, const auto &entry) { return n < entry.first; });
      const auto found = stillSun.items.find(after[-1].second);
      if (found == stillSun.items.end() || found->second.base != after[-1].first || !posed[found->second.posed].casts)
        continue;
      owner = &posed[found->second.posed];
      triangle = number - after[-1].first;
    } else {
      const auto after = std::upper_bound(
          posed.begin(), posed.end(), patch.triangle,
          [](uint32_t number, const Posed &item) { return number < item.firstTriangle; });
      owner = &after[-1];
      triangle = patch.triangle - owner->firstTriangle;
    }
    const Posed &item = *owner;
    const Mesh &mesh = *item.model->mesh;
    const Vec3 *vertices = &worldVertices[item.firstVertex];
    const Vec3 &a = vertices[mesh.indices[triangle * 3]], &b = vertices[mesh.indices[triangle * 3 + 1]],
               &c = vertices[mesh.indices[triangle * 3 + 2]];
    Vec3 albedo = LightMath::linearOf(item.model->getColor(triangle));
    if (const Texture *texture = item.model->getTexture(triangle)) {
      const Vec3 average = LightMath::linearOf(texture->getAverage());
      albedo = Vec3(albedo.x * average.x, albedo.y * average.y, albedo.z * average.z);
    }
    const Vec3 normal = ((b - a) * (c - b)).normalize();
    bounceSources.push_back({patch.position, normal,
                             Vec3(patch.light.x * albedo.x, patch.light.y * albedo.y,
                                  patch.light.z * albedo.z),
                             patch.area, openness(patch.position + normal * 0.3f)});
  }
  bounce.update(bounceSources, view.position + view.forward * 7, openness);
}

// Lượt 2: tìm xem mỗi điểm ảnh nhìn thấy mặt nào
void Render::drawSurfaces(const View &view) {
  makeBatches(&Posed::seen);
  if (results.size() < batches.size())
    results.resize(batches.size());
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++)
      prepareBatch(batches[i], view, results[i]);
  });

  // nối kết quả lại theo đúng thứ tự
  translucents.clear();
  uint32_t faceCount = 0;
  for (size_t i = 0; i < batches.size(); i++) {
    BatchResult &result = results[i];
    result.firstFace = faceCount;
    faceCount += static_cast<uint32_t>(result.faces.size());
    for (Translucent &item : result.translucents) {
      item.face += result.firstFace;
      translucents.push_back(item);
    }
  }

  if (faces.size() < faceCount)
    faces.resize(faceCount);
  parallelFor(static_cast<int>(batches.size()), [&](int first, int last) {
    for (int i = first; i < last; i++)
      std::copy(results[i].faces.begin(), results[i].faces.end(), faces.begin() + results[i].firstFace);
  });

  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    for (int i = first; i < last; i++)
      drawTile(Tile::part(i, COLUMNS, ROWS, width, height), view);
  });
}

// Ở xa, bản thu nhỏ của hàng rào chỉ còn "đục 25%". Ngưỡng cố định thì nó đặc hẳn hay biến mất, ngưỡng
// rải theo ô 4 x 4 thì cứ bốn điểm còn một điểm. Ảnh gốc chỉ có 0 và 255 nên ở gần không đổi gì.
static int holeLimit(int x, int y) {
  static const int BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  return BAYER[(y & 3) * 4 + (x & 3)] * 16 + 8;
}

void Render::drawTile(const Tile &tile, const View &view) {
  const int width = frameBuffer.getWidth();
  for (int y = tile.bottom; y < tile.top; y++)
    std::fill(surfaces.begin() + static_cast<size_t>(y) * width + tile.left,
              surfaces.begin() + static_cast<size_t>(y) * width + tile.right,
              Surface{100.0f, NO_FACE, 0.0f, 0.0f});

  for (size_t i = 0; i < batches.size(); i++) {
    if (!results[i].area.touches(tile))
      continue;
    for (const ScreenTriangle &t : results[i].triangles) {
      if (!t.area.touches(tile))
        continue;
      const uint32_t number = results[i].firstFace + t.face;
      const Face &face = faces[number];
      const bool hasHoles = face.texture && face.texture->getKind() == Texture::Kind::CUTOUT;
      // Trên màn hình chỉ có 1/w và (giá trị/w) là thay đổi đều, nên nội suy hai thứ đó
      // rồi chia lại, không thì mặt nghiêng sẽ bị méo.
      const float invP = t.inverseW[0], invQ = t.inverseW[1], invR = t.inverseW[2];
      const float bP = t.b[0], bQ = t.b[1], bR = t.b[2], cP = t.c[0], cQ = t.c[1], cR = t.c[2];
      rasterizeTriangle(t.points[0], t.points[1], t.points[2], tile,
                        [&](int x, int y, float z, float wq, float wr) {
                          Surface &nearest = surfaces[static_cast<size_t>(y) * width + x];
                          if (z >= nearest.depth)
                            return;
                          const float w = 1 / (invP + wq * (invQ - invP) + wr * (invR - invP));
                          const Surface surface{z, number, (bP + wq * (bQ - bP) + wr * (bR - bP)) * w,
                                                (cP + wq * (cQ - cP) + wr * (cR - cP)) * w};
                          if (hasHoles &&
                              texelAt(face, surface, distanceAt(z, view), 1, view).alpha < holeLimit(x, y))
                            return; // rơi trúng lỗ thủng, nhìn xuyên ra sau
                          nearest = surface;
                        });
    }
  }
}

// Bỏ tam giác không thấy, cắt phần thừa, tính sẵn những gì cả tam giác dùng chung
void Render::prepareBatch(const Batch &batch, const View &view, BatchResult &result) const {
  result.faces.clear();
  result.triangles.clear();
  result.translucents.clear();
  result.area = Tile::nothing();
  const Posed &item = posed[batch.item];
  const Model &model = *item.model;
  const Mesh &mesh = *model.mesh;
  const Vec4 *positions = &clipPositions[item.firstVertex];
  const Mat4 normalMatrix = model.getNormalMatrix(), worldMatrix = model.getWorldMatrix();

  for (size_t k = batch.firstIndex; k < batch.lastIndex; k += 3) {
    const uint32_t i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
    if (!Pipeline::backFaceCull(positions[i0], positions[i1], positions[i2]))
      continue;
    ClipPolygon polygon(positions[i0], positions[i1], positions[i2]);
    if (!Pipeline::primitiveClipping(polygon))
      continue;

    // Độ sâu ghi theo 1/khoảng cách, chính xác đều cả gần lẫn xa: tranh dán sát tường không nhấp nháy
    ScreenPoint points[ClipPolygon::MAX_VERTICES];
    float inverse[ClipPolygon::MAX_VERTICES];
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    for (int i = 0; i < polygon.count; i++) {
      points[i] = toScreen(view, polygon.vertices[i].position);
      inverse[i] = 1 / polygon.vertices[i].position.w;
      left = (std::min)(left, points[i].x);
      right = (std::max)(right, points[i].x);
      bottom = (std::min)(bottom, points[i].y);
      top = (std::max)(top, points[i].y);
    }
    // Nằm lọt giữa các tâm điểm ảnh thì không tô được điểm nào. Vật nhiều tam giác ở xa hầu hết như vậy.
    static const float ROUNDING = 0.5f / SUBPIXELS;
    if (std::ceil(left - ROUNDING) > std::floor(right + ROUNDING) || std::ceil(bottom - ROUNDING) > std::floor(top + ROUNDING))
      continue;

    // Mặt phẳng và mặt trời ở xa vô tận nên cả tam giác nhận nắng như nhau.
    // Đèn nằm trong thế giới nên pháp tuyến cũng phải xoay theo vật.
    const Vec3 &a = mesh.vertices[i0].positon, &b = mesh.vertices[i1].positon,
               &c = mesh.vertices[i2].positon;
    const Vec3 local = (b - a) * (c - b);
    const Vec4 turned = normalMatrix * Vec4(local.x, local.y, local.z, 0.0f);
    const Vec3 cross(turned.x, turned.y, turned.z); // độ dài bằng hai lần diện tích
    const size_t triangle = k / 3;
    const uint32_t faceIndex = static_cast<uint32_t>(result.faces.size());
    Face &face = result.faces.emplace_back();
    face.normal = cross.normalize();
    face.color = model.getColor(triangle);
    face.model = &model;
    face.firstIndex = static_cast<uint32_t>(k);
    face.firstNormal = item.firstVertex;
    face.texture = item.model->getTexture(triangle);
    if (face.texture) {
      const Vec2 *uv = &mesh.cornerUVs[k];
      const float onImage = std::abs((uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) -
                                     (uv[1].y - uv[0].y) * (uv[2].x - uv[0].x));
      face.texelsPerUnit =
          face.texture->getSize() * model.getRepeat() * std::sqrt(onImage / std::sqrt(Vec3::multi(cross, cross)));
      if (face.texture->hasRelief()) {
        const auto turn = [&](const Vec3 &v) {
          const Vec4 w = worldMatrix * Vec4(v.x, v.y, v.z, 0.0f);
          return Vec3(w.x, w.y, w.z);
        };
        LightMath::imageAxes(turn(b - a), turn(c - a), uv[1].x - uv[0].x, uv[1].y - uv[0].y, uv[2].x - uv[0].x, uv[2].y - uv[0].y,
                             face.imageRight, face.imageUp);
      }
    }
    if (model.getLook().refraction > 0 || (face.texture && face.texture->getKind() == Texture::Kind::TRANSLUCENT)) {
      const float distance = (positions[i0].w + positions[i1].w + positions[i2].w) / 3;
      const ScreenPoint box[3] = {{left, bottom, 0}, {right, top, 0}, {left, top, 0}};
      Translucent &glass = result.translucents.emplace_back(Translucent{distance, faceIndex, polygon, Tile::around(box, view.width, view.height)});
      const auto [low, high] = std::minmax_element(inverse, inverse + polygon.count);
      glass.low = *low;
      glass.high = *high;
      glass.a = glass.b = 0;
      glass.c = 1 / distance;
      float largest = 1; // đa giác nhỏ hơn một điểm ảnh thì khỏi, lấy khoảng cách trung bình
      for (int i = 1; i + 1 < polygon.count; i++) {
        const ScreenPoint &p = points[0], &q = points[i], &r = points[i + 1];
        const float qx = q.x - p.x, qy = q.y - p.y, rx = r.x - p.x, ry = r.y - p.y, area = qx * ry - qy * rx;
        if (area <= largest)
          continue;
        largest = area;
        const float dq = inverse[i] - inverse[0], dr = inverse[i + 1] - inverse[0];
        glass.a = (dq * ry - dr * qy) / area;
        glass.b = (dr * qx - dq * rx) / area;
        glass.c = inverse[0] - glass.a * p.x - glass.b * p.y;
      }
      continue;
    }

    for (int i = 1; i + 1 < polygon.count; i++) {
      ScreenTriangle t;
      const int corners[3] = {0, i, i + 1};
      for (int n = 0; n < 3; n++) {
        const int corner = corners[n];
        t.points[n] = points[corner];
        t.inverseW[n] = inverse[corner];
        t.b[n] = polygon.vertices[corner].b * inverse[corner];
        t.c[n] = polygon.vertices[corner].c * inverse[corner];
      }
      t.face = faceIndex;
      t.area = Tile::around(t.points, view.width, view.height);
      result.area.include(t.area);
      result.triangles.push_back(t);
    }
  }
}

template <typename Draw>
void Render::rasterizePolygon(const ClipPolygon &polygon, uint32_t face, const View &view, const Tile &tile,
                              Draw draw) {
  const int width = frameBuffer.getWidth();
  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++)
    points[i] = toScreen(view, polygon.vertices[i].position);

  for (int i = 1; i + 1 < polygon.count; i++) {
    // Trên màn hình chỉ có 1/w và (giá trị/w) là thay đổi đều, nên nội suy hai thứ đó
    // rồi chia lại, không thì mặt nghiêng sẽ bị méo.
    const ClipVertex &p = polygon.vertices[0], &q = polygon.vertices[i],
                     &r = polygon.vertices[i + 1];
    const float invP = 1 / p.position.w, invQ = 1 / q.position.w, invR = 1 / r.position.w;
    const float bP = p.b * invP, bQ = q.b * invQ, bR = r.b * invR;
    const float cP = p.c * invP, cQ = q.c * invQ, cR = r.c * invR;

    rasterizeTriangle(points[0], points[i], points[i + 1], tile,
                      [&](int x, int y, float z, float wq, float wr) {
                        if (z >= surfaces[static_cast<size_t>(y) * width + x].depth)
                          return;
                        const float w = 1 / (invP + wq * (invQ - invP) + wr * (invR - invP));
                        draw(x, y, Surface{z, face, (bP + wq * (bQ - bP) + wr * (bR - bP)) * w,
                                           (cP + wq * (cQ - cP) + wr * (cR - cP)) * w});
                      });
  }
}

void Render::measureGlass(const View &view) {
  glassDepth.assign(surfaces.size(), 2);
  const Tile whole = Tile::part(0, 1, 1, view.width, view.height);
  for (const Translucent &item : translucents)
    if (!GpuWorld::isVeil(*faces[item.face].model))
      rasterizePolygon(item.polygon, item.face, view, whole, [&](int x, int y, const Surface &surface) {
        float &nearest = glassDepth[static_cast<size_t>(y) * view.width + x];
        nearest = (std::min)(nearest, surface.depth);
      });
}

const Texel &Render::texelAt(const Face &face, const Surface &surface, float distance,
                             float slant, const View &view) {
  const Vec2 *uv = &face.model->mesh->cornerUVs[face.firstIndex];
  const float repeat = face.model->getRepeat();
  const float u = uv[0].x + (uv[1].x - uv[0].x) * surface.b + (uv[2].x - uv[0].x) * surface.c;
  const float v = uv[0].y + (uv[1].y - uv[0].y) * surface.b + (uv[2].y - uv[0].y) * surface.c;
  // Một điểm ảnh phủ lên bao nhiêu điểm của ảnh dán: xa hơn hay nghiêng hơn thì phủ nhiều hơn.
  // Cứ gấp đôi thì dùng bản thu nhỏ kế tiếp.
  const float covered = face.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
  return face.texture->sample(u * repeat, v * repeat, std::ilogb((std::max)(1.0f, covered * 1.414f)));
}

Texel Render::softAt(const Face &face, const Surface &surface, float distance, float slant, const View &view, float &tiltRight, float &tiltUp) {
  const Vec2 *uv = &face.model->mesh->cornerUVs[face.firstIndex];
  const float repeat = face.model->getRepeat();
  const float u = uv[0].x + (uv[1].x - uv[0].x) * surface.b + (uv[2].x - uv[0].x) * surface.c;
  const float v = uv[0].y + (uv[1].y - uv[0].y) * surface.b + (uv[2].y - uv[0].y) * surface.c;
  const float covered = face.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
  return face.texture->sampleSoft(u * repeat, v * repeat, std::ilogb((std::max)(1.0f, covered * 1.414f)), tiltRight, tiltUp);
}

Slope Render::slopeAt(const Face &face, const Surface &surface, float distance, float slant, const View &view) {
  const Vec2 *uv = &face.model->mesh->cornerUVs[face.firstIndex];
  const float repeat = face.model->getRepeat();
  const float u = uv[0].x + (uv[1].x - uv[0].x) * surface.b + (uv[2].x - uv[0].x) * surface.c;
  const float v = uv[0].y + (uv[1].y - uv[0].y) * surface.b + (uv[2].y - uv[0].y) * surface.c;
  const float covered = face.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
  return face.texture->slopeAt(u * repeat, v * repeat, std::ilogb((std::max)(1.0f, covered * 1.414f)));
}

void Render::measureSky(const View &view) {
  if (!skyLight || !shadowReady)
    return;
  const int width = (view.width + 1) / 2, height = (view.height + 1) / 2;
  openCells.resize(static_cast<size_t>(width) * height);
  parallelFor(height, [&](int first, int last) {
    for (int cy = first; cy < last; cy++)
      for (int cx = 0; cx < width; cx++) {
        const int x = (std::min)(cx * 2, view.width - 1), y = (std::min)(cy * 2, view.height - 1);
        const Surface &surface = surfaces[static_cast<size_t>(y) * view.width + x];
        OpenCell &cell = openCells[static_cast<size_t>(cy) * width + cx];
        if (surface.face == NO_FACE) {
          cell = {1, 1e6f, Vec3()};
          continue;
        }
        const float distance = distanceAt(surface.depth, view);
        const Vec3 &normal = faces[surface.face].normal;
        cell = {skyLight->seenFrom(view.position + view.rayAt(x, y) * distance, normal), distance, normal};
      }
  });
}

float Render::openAt(int x, int y, float distance, const Vec3 &normal) const {
  if (!skyLight || !shadowReady)
    return 1;
  // pha bốn ô gần nhất, ô nào thuộc mặt khác thì không tính, kẻo tối lem qua mép vật
  const int width = (frameBuffer.getWidth() + 1) / 2, height = (frameBuffer.getHeight() + 1) / 2;
  float open = 0, total = 0;
  for (int k = 0; k < 4; k++) {
    const int cx = (std::min)(x / 2 + (k & 1) * (x & 1), width - 1), cy = (std::min)(y / 2 + (k >> 1) * (y & 1), height - 1);
    const OpenCell &cell = openCells[static_cast<size_t>(cy) * width + cx];
    const float same = (std::max)(0.0f, Vec3::multi(cell.normal, normal));
    const float weight = same * same / (0.02f + std::abs(cell.distance - distance) / distance);
    open += cell.open * weight;
    total += weight;
  }
  return total > 1 ? open / total : -1;
}

// Lượt 3: tính ánh sáng tới mắt cho một điểm ảnh
Render::Glow Render::shade(int x, int y, const Surface &surface, const View &view, bool isGlass, float &alpha) const {
  const Face &face = faces[surface.face];
  const Model &model = *face.model;
  const Look &look = model.getLook();
  const Mesh &mesh = *model.mesh;
  // giá trị tại điểm này, pha từ giá trị ở ba góc tam giác
  const auto blend = [&](const auto &v0, const auto &v1, const auto &v2) {
    return v0 + (v1 - v0) * surface.b + (v2 - v0) * surface.c;
  };

  // đi ngược từ độ sâu ra vị trí thật trong thế giới
  const float distance = distanceAt(surface.depth, view);
  const Vec3 ray = view.rayAt(x, y), way = ray.normalize();
  const Vec3 position = view.position + ray * distance;

  float corner = 1;
  if (!mesh.cornerOcclusion.empty()) {
    const float *own = &mesh.cornerOcclusion[face.firstIndex];
    corner = blend(own[0], own[1], own[2]);
  }

  Vec3 normal = face.normal;
  if (mesh.smooth) {
    const uint32_t *index = &mesh.indices[face.firstIndex];
    const Vec3 *first = &normals[face.firstNormal];
    normal = blend(first[index[0]], first[index[1]], first[index[2]]).normalize();
  }

  Vec3 color = LightMath::linearOf(face.color);
  const auto tint = [&](const Vec3 &by) { color = Vec3(color.x * by.x, color.y * by.y, color.z * by.z); };
  const float slant = (std::max)(0.05f, std::abs(Vec3::multi(way, face.normal)));
  alpha = 1;
  if (face.texture) {
    float tiltRight = 0, tiltUp = 0;
    const Texel texel = face.texture->isSoft() ? softAt(face, surface, distance, slant, view, tiltRight, tiltUp) : texelAt(face, surface, distance, slant, view);
    tint(LightMath::linearOf(texel.color));
    alpha = texel.alpha / 255.0f;
    if (face.texture->hasRelief()) {
      if (!face.texture->isSoft()) {
        const Slope slope = slopeAt(face, surface, distance, slant, view);
        tiltRight = slope.right / 127.0f, tiltUp = slope.up / 127.0f;
      }
      const Vec3 rough = LightMath::tilt(normal, face.imageRight, face.imageUp, tiltRight, tiltUp);
      if (Vec3::multi(way, rough) < 0) // gờ khuất sau lưng thì giữ mặt phẳng
        normal = rough;
    }
  }
  const int columns = (frameBuffer.getWidth() + TILE - 1) / TILE;
  const size_t tile = static_cast<size_t>(y / TILE) * columns + x / TILE;
  if (!decals.empty() && model.takesDecals && look.refraction <= 0)
    for (const uint16_t number : tileDecals[tile]) {
      const DecalBox &decal = decals[number];
      const float covered = decal.texelsPerUnit * view.pixelSize * distance / std::sqrt(slant);
      Color paint;
      const float amount = decal.cover(position, normal, std::ilogb((std::max)(1.0f, covered * 1.414f)), paint);
      if (amount > 0)
        color = color * (1 - amount) + LightMath::linearOf(paint) * amount;
    }
  if (look.refraction > 0) { // nhìn thẳng thì trong, nhìn xiên ở mép thì đục dần
    const float across = 1 - std::abs(Vec3::multi(way, normal));
    alpha *= 0.18f + 0.55f * across * across * across;
  }

  // Mỗi ngọn đèn: phần tản đều ra mọi phía, và đốm loáng nếu mặt bóng
  Vec3 light, shine;
  const auto add = [&](const Vec3 &radiance, const Vec3 &toLight, float facing) {
    light = light + radiance * facing;
    if (const float gloss = isGlass && look.refraction > 0 ? (std::max)(look.gloss, 0.8f) : look.gloss; gloss > 0)
      shine = shine + radiance * LightMath::highlight(Vec3::multi(normal, (toLight - way).normalize()), facing, gloss);
  };
  float sun = 0;
  const Vec3 toSun = shader.getDistantLight().getDirection(position);
  const float sunFacing = Vec3::multi(normal, toSun);
  if (sunFacing > 0 && (sunLight.x > 0 || sunLight.y > 0 || sunLight.z > 0)) {
    sun = shadow ? shadow->lightAt(position, normal) : 1.0f;
    if (sun > 0)
      add(sunLight * sun, toSun, sunFacing);
  }
  if (look.translucency > 0) { // nắng lọt qua lá, nhìn ngược nắng thì rực nhất
    const float through = (std::max)(0.0f, Vec3::multi(way, toSun)), rim = 0.25f + 1.1f * through * through * through;
    light = light + sunLight * (look.translucency * rim * (shadow ? 0.35f + 0.65f * shadow->lightAt(position + toSun * 0.35f, toSun) : 1.0f));
  }
  for (const auto &[lamp, lampShadow] : tileLights[tile]) {
    const Vec3 radiance = lamp->getRadiance(position);
    if (radiance.x <= 0 && radiance.y <= 0 && radiance.z <= 0)
      continue; // ngoài tầm
    const Vec3 toLamp = lamp->getDirection(position);
    const float facing = Vec3::multi(normal, toLamp);
    if (facing <= 0)
      continue;
    float reached = 1;
    if (lampShadow)
      reached = lampShadow->lightAt(position, normal);
    else if (lightBlocker && lightBlocker(position + normal * 0.03f, lamp->getPosition()))
      reached = 0;
    if (reached > 0)
      add(LightMath::linearLight(radiance) * reached, toLamp, facing);
  }

  float open = -1;
  if (!isGlass)
    open = openAt(x, y, distance, face.normal);
  if (open < 0) // mép vật, hay lớp kính: không có ô nào đo sẵn
    open = skyLight && shadowReady ? skyLight->seenAt(position + normal * 0.3f) : 1.0f;
  // ánh nền tới từ khắp nửa vòm trước mặt, trung bình ứng với hướng nghiêng hai phần ba
  light = light + LightMath::linearLight(shader.ambient(normal * (2 / 3.0f))) * open;
  // Ở đây chỉ tính ánh sáng nảy một lần. Trong nhà thì nó còn nảy qua nảy lại giữa các bức tường, ngoài
  // trời thì nảy lên trời là mất, nên càng kín càng được cộng thêm.
  const float bounced = bounceStrength * (1 + INDOOR_GAIN * (1 - open));
  if (bounceStrength > 0)
    light = light + bounce.at(position, normal) * bounced;
  light = light * corner;

  Vec3 result(color.x * light.x, color.y * light.y, color.z * light.z);
  if (look.gloss > 0) {
    // Phần bật lại như gương: đốm loáng của đèn, và cảnh xung quanh. Cảnh nào không có trong khung hình thì
    // chỉ có bầu trời là thật, phần dưới chân trời lấy áng chừng.
    const float mirrored = LightMath::mirrorShare(-Vec3::multi(way, normal), look.gloss);
    const Vec3 back = way - normal * (2 * Vec3::multi(way, normal));
    Vec3 around = surroundings(back, look.gloss) * open;
    if (bounceStrength > 0)
      around = around + bounce.at(position, back) * bounced;
    if (mirrorReady && look.mirror) {
      around = castMirror(position + normal * 0.002f, back, 3, view);
    } else if (canReflect && look.gloss >= MIRROR) {
      float sure;
      const Vec3 image = lookFrom(position, back, view, false, sure);
      sure *= (look.gloss - MIRROR) / (1 - MIRROR); // mặt chưa bóng hẳn thì hình soi nhòe, trộn với cảnh chung
      around = around * (1 - sure) + image * sure;
    }
    const Vec3 seen = (shine + around) * (mirrored * corner);
    const auto metal = [&](float own) { return 1 + (own - 1) * look.gloss; }; // kim loại thì nhuộm màu của nó
    result = result * (1 - mirrored) + Vec3(seen.x * metal(color.x), seen.y * metal(color.y), seen.z * metal(color.z));
  }
  // Thủy tinh dày và mặt nước. Kính mỏng chỉ là một lớp màu, tính như trên là đủ.
  const Matter matter = look.matter != Matter::AUTO ? look.matter : guessMatter({}, 0, look.glow, look.refraction);
  const bool water = isGlass && look.refraction > 0 && matter == Matter::WATER;
  if (canReflect && isGlass && (water || look.refraction >= 1.4f)) {
    const float facing = std::clamp(-Vec3::multi(way, normal), 0.0f, 1.0f);
    const Vec3 back = way - normal * (2 * Vec3::multi(way, normal));
    float sure;
    Vec3 image = lookFrom(position, back, view, false, sure);
    image = surroundings(back, 1) * (1 - sure) + image * sure;
    const float mirrored = LightMath::schlick(facing, 0.04f);
    // đốm nắng, đốm đèn trên mặt
    const Vec3 glints = shine * (water ? 0.05f : 0.35f);
    if (water) {
      const float whole = alpha + mirrored - alpha * mirrored;
      result = (result * (alpha * (1 - mirrored)) + image * mirrored + glints) * (1 / whole);
      alpha = whole;
    } else {
      // Tia gãy lúc vào rồi gãy lần nữa lúc ra, tính như với quả cầu, nên cảnh sau lưng hiện ra lộn ngược
      const float thin = 1 / look.refraction, turn = std::sqrt((std::max)(0.0f, 1 - thin * thin * (1 - facing * facing)));
      const Vec3 inside = way * thin + normal * (thin * facing - turn);
      const Vec3 exit = normal - inside * (2 * Vec3::multi(normal, inside));
      const Vec3 out = inside * look.refraction + exit * (facing - look.refraction * turn);
      Vec3 through = lookFrom(position, out.normalize(), view, true, sure);
      through = surroundings(out.normalize(), 1) * (1 - sure) + through * sure;
      // màu ngấm vào ánh sáng đi qua, chỗ dày ở giữa thì đậm hơn. Đèn rọi vào thì cả khối ửng lên.
      const auto stain = [&](float own, float passing, float lit) { return passing * std::pow(own, 0.6f + 0.9f * turn) + own * lit * 0.12f; };
      result = Vec3(stain(color.x, through.x, light.x), stain(color.y, through.y, light.y), stain(color.z, through.z, light.z)) * (1 - mirrored) +
               image * mirrored + glints;
      alpha = 1;
    }
  }
  result = result + color * look.glow;
  const float bright = (light.x + light.y + light.z + (shine.x + shine.y + shine.z) * look.gloss) / 3 + look.glow;
  float level = LightMath::toDisplay((std::min)(1.0f, bright)) * 255;

  if (fogEnd > fogStart) {
    const float length = distance * std::sqrt(Vec3::multi(ray, ray));
    const float fog = std::clamp((length - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
    if (fog > 0) {
      result = result * (1 - fog) + LightMath::linearOf(sky.hazeAt(ray)) * fog;
      level *= 1 - fog;
    }
  }
  return {result, (std::max)(1.0f, level)}; // tối thiểu 1, vì 0 nghĩa là trời
}

// Điểm ảnh nào là chất gì, cho chế độ ký tự
void Render::markMatters(const View &view) {
  if (!matters)
    return;
  const auto matterOf = [&](int x, int y, const Surface &surface) {
    const Face &face = faces[surface.face];
    const Look &look = face.model->getLook();
    if (look.matter != Matter::AUTO)
      return look.matter;
    Color color = face.color;
    if (face.texture) {
      const float distance = distanceAt(surface.depth, view);
      const Color own = texelAt(face, surface, distance, 1, view).color;
      color = {static_cast<uint8_t>(color.r * own.r / 255), static_cast<uint8_t>(color.g * own.g / 255), static_cast<uint8_t>(color.b * own.b / 255)};
    }
    return guessMatter(color, look.gloss, look.glow, look.refraction);
  };
  parallelFor(view.height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < view.width; x++) {
        const Surface &surface = surfaces[static_cast<size_t>(y) * view.width + x];
        frameBuffer.setMatter(x, y, surface.face != NO_FACE ? matterOf(x, y, surface) : sky.hitsDisc(view.rayAt(x, y)) ? Matter::LIGHT : Matter::SKY);
      }
  });
  const Tile whole = Tile::part(0, 1, 1, view.width, view.height);
  for (const Translucent &item : translucents)
    rasterizePolygon(item.polygon, item.face, view, whole, [&](int x, int y, const Surface &surface) {
      const Look &look = faces[surface.face].model->getLook();
      frameBuffer.setMatter(x, y, look.matter != Matter::AUTO ? look.matter : look.refraction > 0 ? guessMatter({}, 0, look.glow, look.refraction) : Matter::GLASS);
    });
}

// Lượt 4: kính, nước, khói, lửa. Phải vẽ từ xa tới gần, vì lớp trước phủ lên lớp sau.
void Render::drawLayers(const View &view, bool glass) {
  prepareSprites(view);
  if (sprites.empty() && translucents.empty())
    return;
  // Mỗi nhân làm vài ô. Trong từng ô mới xếp thứ tự, theo khoảng cách ngay tại ô đó: mặt hồ trải từ gần
  // tới xa thì không có một khoảng cách chung nào đúng.
  parallelFor(COLUMNS * ROWS, [&](int first, int last) {
    struct Layer {
      float distance;
      int index;
      bool sprite;
    };
    std::vector<Layer> layers;
    for (int number = first; number < last; number++) {
      const Tile tile = Tile::part(number, COLUMNS, ROWS, view.width, view.height);
      const float x = (tile.left + tile.right) * 0.5f, y = (tile.bottom + tile.top) * 0.5f;
      layers.clear();
      for (size_t i = 0; i < translucents.size(); i++)
        if (translucents[i].area.touches(tile) && (glass || (live && !photo && GpuWorld::isVeil(*faces[translucents[i].face].model))))
          layers.push_back({translucents[i].distanceNear(x, y), static_cast<int>(i), false});
      for (size_t i = 0; i < sprites.size(); i++) {
        const Sprite &s = sprites[i];
        if (s.x + s.radius >= tile.left && s.x - s.radius < tile.right && s.y + s.radius >= tile.bottom && s.y - s.radius < tile.top)
          layers.push_back({s.distance, static_cast<int>(i), true});
      }
      std::stable_sort(layers.begin(), layers.end(), [](const Layer &a, const Layer &b) { return a.distance > b.distance; });
      for (const Layer &layer : layers) {
        if (layer.sprite) {
          drawSprite(sprites[layer.index], view, tile);
          continue;
        }
        const Translucent &item = translucents[layer.index];
        rasterizePolygon(item.polygon, item.face, view, tile, [&](int px, int py, const Surface &surface) {
          float alpha;
          const Glow front = shade(px, py, surface, view, true, alpha);
          Glow &behind = glows[static_cast<size_t>(py) * view.width + px];
          behind.light = behind.light * (1 - alpha) + front.light * alpha;
          behind.level = (std::max)(1.0f, behind.level * (1 - alpha) + front.level * alpha);
        });
      }
    }
  });
}

void Render::drawLines(const std::vector<Line> &lines, const View &view) {
  const int width = frameBuffer.getWidth(), height = frameBuffer.getHeight();
  for (const Line &line : lines) {
    // đổi sang hệ trục của camera: x sang phải, y lên trên, z về phía trước
    const auto toView = [&](const Vec3 &p) {
      const Vec3 d = p - view.position;
      return Vec3(Vec3::multi(d, view.right), Vec3::multi(d, view.up), Vec3::multi(d, view.forward));
    };
    Vec3 a = toView(line.from), b = toView(line.to);
    if (a.z > b.z)
      std::swap(a, b);
    if (b.z <= view.zNear)
      continue; // cả hai đầu ở sau lưng
    if (a.z < view.zNear)
      a = a + (b - a) * ((view.zNear - a.z) / (b.z - a.z));

    const auto screenX = [&](const Vec3 &p) { return (p.x / p.z / view.halfWidth + 1) / 2 * width - 0.5f; };
    const auto screenY = [&](const Vec3 &p) { return (p.y / p.z / view.halfHeight + 1) / 2 * height - 0.5f; };
    const float x0 = screenX(a), y0 = screenY(a), dx = screenX(b) - x0, dy = screenY(b) - y0;

    // chỉ đi phần nằm trong màn hình, không thì đoạn sát mắt dài tới hàng nghìn điểm
    float first = 0, last = 1;
    const auto limit = [&](float start, float delta, float size) {
      if (delta == 0) {
        if (start < -0.5f || start > size - 0.5f)
          last = -1;
        return;
      }
      const float t0 = (-0.5f - start) / delta, t1 = (size - 0.5f - start) / delta;
      first = (std::max)(first, (std::min)(t0, t1));
      last = (std::min)(last, (std::max)(t0, t1));
    };
    limit(x0, dx, static_cast<float>(width));
    limit(y0, dy, static_cast<float>(height));
    if (first > last)
      continue;

    const int steps = static_cast<int>(std::ceil(
        (std::max)(std::abs(dx), std::abs(dy)) * (last - first))) + 1;
    for (int i = 0; i <= steps; i++) {
      const float t = first + (last - first) * i / steps;
      const int x = static_cast<int>(std::floor(x0 + dx * t + 0.5f));
      const int y = static_cast<int>(std::floor(y0 + dy * t + 0.5f));
      if (x < 0 || y < 0 || x >= width || y >= height)
        continue;
      const float distance = 1 / (1 / a.z + (1 / b.z - 1 / a.z) * t);
      const Surface &surface = surfaces[static_cast<size_t>(y) * width + x];
      // nới 1% để đoạn thẳng nằm ngay trên mặt không bị chính mặt đó che lỗ chỗ
      if (surface.face == NO_FACE || distance * 0.99f < distanceAt(surface.depth, view))
        frameBuffer.set(x, y, Pixel(line.color, 255));
    }
  }
}

std::vector<Line> boxLines(const Vec3 &min, const Vec3 &max, const Color &color) {
  const auto corner = [&](int i) {
    return Vec3(i & 1 ? max.x : min.x, i & 2 ? max.y : min.y, i & 4 ? max.z : min.z);
  };
  std::vector<Line> lines;
  for (int i = 0; i < 8; i++)
    for (int axis : {1, 2, 4})
      if (!(i & axis)) // mỗi cạnh nối hai góc chỉ khác nhau ở một trục
        lines.push_back({corner(i), corner(i | axis), color});
  return lines;
}
