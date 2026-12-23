// Dò tia bằng card màn hình. Phần bắn tia chép y theo PathTracer.cpp: cùng công thức, cùng dãy số
// ngẫu nhiên, nên hai bên phải ra cùng một hình. Sửa bên này thì sửa cả bên kia.
//
// Mỗi khung hình chạy bốn bước:
//   Trace  bắn vài tia mỗi điểm ảnh
//   Gather cộng vào kết quả các khung trước. Camera vừa nhúc nhích thì tìm xem chỗ này lúc trước
//          nằm ở điểm ảnh nào mà lấy lại, khỏi làm lại từ đầu
//   Smooth trộn với hàng xóm cùng bề mặt, chỗ nào còn nhiễu mới trộn mạnh
//   Finish đổi sang màu màn hình

struct Node {
  float3 low; uint first;
  float3 high; uint count;
};
struct Facet {
  float3 a; uint surface;
  float3 ab; float pad0;
  float3 ac; float pad1;
};
struct Surface {
  float3 normal; uint flags;
  float3 n0; int image;
  float3 n1; float gloss;
  float3 n2; float glow;
  float2 uv0, uv1;
  float2 uv2; float refraction; float pad0;
  float3 color; float pad1;
};
struct Lamp {
  float3 position; float radius;
  float3 color; float spot; // spot: 1 là đèn nón
  float3 aim; float edge;   // cos của mép ngoài
  float full; float3 pad;   // cos của mép trong
};
static const uint SMOOTH = 1, HIDDEN = 2, CUTOUT = 4, TRANSLUCENT = 8;
static const float FAR = 1e30;

cbuffer Frame : register(b0) {
  float3 eye; uint width;
  float3 forward; uint height;
  float3 right; uint seed;      // right, up đã nhân với nửa bề rộng, nửa bề cao của khung nhìn
  float3 up; uint samples;
  float3 lensRight; float aperture;
  float3 lensUp; float focus;
  float3 toSun; uint bounces;
  float3 sun; uint lampCount;
  float3 ambientUp; float fogStart;
  float3 ambientDown; float fogEnd;
  float3 horizon; float stars;
  float3 zenith; uint skyHasSun;
  float3 skySun; float vignette;
  float3 sunColor; uint nodeCount;
  float3 oldEye; uint mode;     // 0 làm lại, 1 camera đứng yên, 2 camera vừa dời
  float3 oldForward; uint smoothing;
  float3 oldRight; uint stride; // oldRight, oldUp đã CHIA cho nửa bề rộng, nửa bề cao
  float3 oldUp; float pixelSize;
};

StructuredBuffer<Node> nodes : register(t0);
StructuredBuffer<Facet> facets : register(t1);
StructuredBuffer<Surface> surfaces : register(t2);
StructuredBuffer<Lamp> lamps : register(t3);
StructuredBuffer<uint2> images : register(t4); // bắt đầu ở đâu trong texels, cạnh dài bao nhiêu
StructuredBuffer<uint> texels : register(t5);
StructuredBuffer<float> linearOf : register(t6); // 0 tới 255 của màn hình đổi sang độ sáng thật

// ---------------------------- số ngẫu nhiên ----------------------------
static uint state;

uint nextRandom() {
  state = state * 747796405u + 2891336453u;
  const uint word = ((state >> ((state >> 28) + 4)) ^ state) * 277803737u;
  return (word >> 22) ^ word;
}

float real() { return (nextRandom() >> 8) * (1.0 / 16777216.0); }

void startRandom(uint x, uint y, uint turn) {
  state = x * 1973u + y * 9277u + turn * 26699u + 1;
  nextRandom();
  nextRandom();
  nextRandom();
}

float3 inSphere() {
  float3 p = 0;
  [loop] for (int i = 0; i < 64; i++) {
    p.x = real() * 2 - 1;
    p.y = real() * 2 - 1;
    p.z = real() * 2 - 1;
    const float l = dot(p, p);
    if (l < 1 && l > 1e-6)
      break;
  }
  return p;
}

// ---------------------------- màu ----------------------------
float largest(float3 v) { return max(v.x, max(v.y, v.z)); }

float toLinear(float c) { return c <= 0.04045 ? max(0, c) / 12.92 : pow(abs(c + 0.055) / 1.055, 2.4); }

float3 linearLight(float3 light) {
  const float top = largest(light);
  return top <= 0 ? 0 : light * (toLinear(top) / top);
}

float3 linearColor(float3 color) { // color từ 0 tới 255
  return float3(linearOf[(uint)color.x], linearOf[(uint)color.y], linearOf[(uint)color.z]);
}

float3 mixColor(float3 a, float3 b, float t) { return floor(a + (b - a) * t + 0.5); }

float3 gradient(float3 way) {
  if (all(horizon == zenith))
    return horizon;
  return mixColor(horizon, zenith, floor(sqrt(max(0, way.y)) * 20 + 0.5) / 20);
}

bool inSquare(float3 way, float3 target, float size) {
  const float ahead = dot(way, target);
  if (ahead <= 0)
    return false;
  const float3 side = normalize(cross(float3(0, 0, 1), target));
  const float3 above = cross(target, side);
  return abs(dot(way, side)) < size * ahead && abs(dot(way, above)) < size * ahead;
}

float3 skyAt(float3 way) {
  const float3 base = gradient(way);
  if (!skyHasSun || way.y <= 0)
    return linearColor(base);
  if (inSquare(way, skySun, 0.06))
    return linearColor(sunColor);
  if (inSquare(way, -skySun, 0.045))
    return linearColor(float3(222, 228, 240));
  if (stars > 0 && way.y > 0.05) {
    const int x = (int)floor(way.x / (way.y + 0.4) * 90), z = (int)floor(way.z / (way.y + 0.4) * 90);
    uint h = (uint)x * 374761393u + (uint)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    if (h % 100 == 0)
      return linearColor(mixColor(base, 255, stars * (0.35 + ((h >> 8) % 64) / 100.0)));
  }
  return linearColor(base);
}

float3 ambientAt(float3 way) {
  return linearLight(lerp(ambientDown, ambientUp, way.y * 0.5 + 0.5)) * 1.7;
}

float4 texelAt(Surface s, float b, float c) {
  const float2 uv = s.uv0 * (1 - b - c) + s.uv1 * b + s.uv2 * c;
  const uint2 image = images[s.image];
  const int side = (int)image.y;
  const int x = (int)floor(uv.x * side) & (side - 1), y = (int)floor(uv.y * side) & (side - 1);
  const uint packed = texels[image.x + (side - 1 - y) * side + x];
  return float4(packed & 255, (packed >> 8) & 255, (packed >> 16) & 255, packed >> 24);
}

// ---------------------------- dò tia ----------------------------
struct Hit {
  float distance;
  uint facet;
  float b, c;
};

float enter(Node node, float3 from, float3 inverse, float limit) {
  const float3 t0 = (node.low - from) * inverse, t1 = (node.high - from) * inverse;
  const float3 near3 = min(t0, t1), far3 = max(t0, t1);
  const float into = max(max(near3.x, near3.y), max(near3.z, 0));
  const float outOf = min(min(far3.x, far3.y), far3.z) * 1.000001;
  return into <= outOf && into < limit ? into : FAR;
}

float strike(Facet t, float3 from, float3 way, out float b, out float c, out float facing) {
  const float3 p = cross(way, t.ac);
  facing = dot(t.ab, p);
  b = c = 0;
  if (abs(facing) < 1e-12)
    return -1;
  const float inverse = 1 / facing;
  const float3 d = from - t.a;
  b = dot(d, p) * inverse;
  if (b < 0 || b > 1)
    return -1;
  const float3 q = cross(d, t.ab);
  c = dot(way, q) * inverse;
  if (c < 0 || b + c > 1)
    return -1;
  return dot(t.ac, q) * inverse;
}

static uint stackNode[48];
static float stackDistance[48];

float flipOf(float v) { return 1 / (abs(v) < 1e-12 ? (v < 0 ? -1e-12 : 1e-12) : v); }

// anyHit: chỉ cần biết có bị chắn không, trúng cái nào cũng được
Hit walk(float3 from, float3 way, float limit, bool primary, bool anyHit) {
  Hit hit;
  hit.distance = FAR;
  hit.facet = 0;
  hit.b = hit.c = 0;
  const float3 inverse = float3(flipOf(way.x), flipOf(way.y), flipOf(way.z));
  if (nodeCount == 0 || enter(nodes[0], from, inverse, limit) >= FAR)
    return hit;
  uint current = 0;
  int waiting = 0;
  bool going = true;
  [loop] while (going) {
    const Node node = nodes[current];
    bool down = false;
    if (node.count > 0) {
      [loop] for (uint i = node.first; i < node.first + node.count; i++) {
        float b, c, facing;
        const Facet facet = facets[i];
        const float t = strike(facet, from, way, b, c, facing);
        if (t <= 1e-4 || t >= limit)
          continue;
        const Surface s = surfaces[facet.surface];
        if (anyHit) {
          if (s.glow > 0.5 || (s.flags & TRANSLUCENT) || s.refraction > 0)
            continue;
        } else if ((facing < 0 && s.refraction <= 0) || (primary && (s.flags & HIDDEN))) {
          continue;
        }
        if ((s.flags & CUTOUT) && texelAt(s, b, c).w < 128)
          continue;
        limit = t;
        hit.distance = t;
        hit.facet = i;
        hit.b = b;
        hit.c = c;
        if (anyHit)
          return hit;
      }
    } else {
      uint closer = node.first, further = node.first + 1;
      float a = enter(nodes[closer], from, inverse, limit), b = enter(nodes[further], from, inverse, limit);
      if (b < a) {
        const float t = a; a = b; b = t;
        const uint n = closer; closer = further; further = n;
      }
      if (b < FAR && waiting < 48) {
        stackNode[waiting] = further;
        stackDistance[waiting] = b;
        waiting++;
      }
      if (a < FAR) {
        current = closer;
        down = true;
      }
    }
    if (!down) {
      going = false;
      [loop] while (waiting > 0) {
        waiting--;
        if (stackDistance[waiting] < limit) {
          current = stackNode[waiting];
          going = true;
          break;
        }
      }
    }
  }
  return hit;
}

float3 radianceOf(Lamp lamp, float3 place) {
  const float3 d = lamp.position - place;
  const float left = 1 - dot(d, d) / (lamp.radius * lamp.radius);
  if (left <= 0)
    return 0;
  float strength = left * left;
  if (lamp.spot > 0) {
    const float ahead = -dot(normalize(d), lamp.aim);
    if (ahead <= lamp.edge)
      return 0;
    const float t = ahead >= lamp.full ? 1 : (ahead - lamp.edge) / (lamp.full - lamp.edge);
    strength *= t * t * (3 - 2 * t);
  }
  return linearLight(lamp.color * strength);
}

float3 directLight(float3 place, float3 normal) {
  float3 light = 0;
  if (largest(sun) > 0) {
    const float3 way = normalize(toSun + inSphere() * 0.02);
    const float facing = dot(way, normal);
    if (facing > 0 && walk(place, way, FAR, false, true).distance >= FAR)
      light += sun * facing;
  }
  float3 chosen = 0, position = 0;
  float total = 0, weight = 0;
  [loop] for (uint i = 0; i < lampCount; i++) {
    const Lamp lamp = lamps[i];
    const float3 radiance = radianceOf(lamp, place);
    const float power = largest(radiance) * max(0, dot(normalize(lamp.position - place), normal) + 0.05);
    if (power <= 0)
      continue;
    total += power;
    if (real() * total < power) {
      chosen = radiance;
      position = lamp.position;
      weight = power;
    }
  }
  if (weight > 0) {
    const float3 target = position + inSphere() * 0.08 - place;
    const float distance = length(target);
    const float3 way = target / max(1e-6, distance);
    const float facing = dot(way, normal);
    if (facing > 0 && walk(place, way, distance, false, true).distance >= FAR)
      light += chosen * (facing * total / weight);
  }
  return light;
}

float schlick(float cosine, float straight) {
  const float m = saturate(1 - cosine);
  return straight + (1 - straight) * m * m * m * m * m;
}

// tint: màu của bề mặt đầu tiên, để lúc khử nhiễu tách hoa văn của ảnh ra khỏi ánh sáng. Không được
// phụ thuộc số ngẫu nhiên, không thì chính nó lại thành nhiễu.
float3 follow(float3 from, float3 way, out float3 tint) {
  float3 light = 0, strength = 1, haze = 0;
  bool sharp = true, primary = true;
  float fog = 0;
  int passed = 0;
  uint bounce = 0;
  tint = 1;
  [loop] while (bounce <= bounces) {
    const Hit hit = walk(from, way, FAR, primary, false);
    if (hit.distance >= FAR) {
      const float3 seen = sharp ? skyAt(way) : ambientAt(way);
      if (primary)
        tint = max(seen, 0.02); // trời coi như tấm ảnh được chiếu sáng vừa đủ
      light += strength * seen;
      break;
    }
    const Facet t = facets[hit.facet];
    const Surface s = surfaces[t.surface];
    const float3 place = from + way * hit.distance;
    if (primary && fogEnd > fogStart) {
      fog = saturate((hit.distance - fogStart) / (fogEnd - fogStart));
      haze = linearColor(gradient(way));
    }
    primary = false;

    float3 color = s.color;
    if (s.image >= 0) {
      const float4 texel = texelAt(s, hit.b, hit.c);
      color *= linearColor(texel.xyz);
      if ((s.flags & TRANSLUCENT) && real() * 255 >= texel.w) {
        if (++passed > 16)
          break;
        from = place + way * 1e-3;
        continue;
      }
    }
    const bool inside = dot(way, s.normal) > 0;
    float3 normal = s.normal;
    if (s.flags & SMOOTH) {
      normal = normalize(s.n0 * (1 - hit.b - hit.c) + s.n1 * hit.b + s.n2 * hit.c);
      if ((dot(way, normal) > 0) != inside)
        normal = s.normal;
    }
    bounce++;

    if (s.refraction > 0) {
      const float3 outside = inside ? -normal : normal;
      const float ratio = inside ? s.refraction : 1 / s.refraction;
      const float cosine = min(1, -dot(way, outside));
      const float sine = ratio * sqrt(max(0, 1 - cosine * cosine));
      const float straight = (1 - s.refraction) / (1 + s.refraction);
      float3 next;
      bool bounced = sine > 1;
      if (!bounced)
        bounced = real() < schlick(cosine, straight * straight);
      if (bounced) {
        next = way + outside * (2 * cosine);
      } else {
        const float3 across = (way + outside * cosine) * ratio;
        next = across - outside * sqrt(max(0, 1 - dot(across, across)));
        strength *= color;
      }
      way = normalize(next);
      from = place + s.normal * (dot(way, s.normal) > 0 ? 1e-3 : -1e-3);
      continue;
    }

    light += strength * color * s.glow;
    const float shine = s.gloss > 0 ? schlick(max(0, -dot(way, normal)), 0.04 + 0.86 * s.gloss * s.gloss) : 0;
    if (bounce == 1)
      tint = max(lerp(color, 1 + (color - 1) * s.gloss, shine), 0.02);
    if (s.gloss > 0) {
      if (real() < shine) {
        const float3 mirror = way - normal * (2 * dot(way, normal));
        const float3 next = normalize(mirror + inSphere() * ((1 - s.gloss) * 0.5));
        if (dot(next, s.normal) <= 0)
          break;
        strength *= 1 + (color - 1) * s.gloss;
        from = place + s.normal * 1e-3;
        way = next;
        continue;
      }
    }

    float3 start = place;
    if (s.flags & SMOOTH) {
      const float3 d0 = place - t.a, d1 = d0 - t.ab, d2 = d0 - t.ac;
      start -= s.n0 * (min(0, dot(d0, s.n0)) * (1 - hit.b - hit.c)) + s.n1 * (min(0, dot(d1, s.n1)) * hit.b) +
               s.n2 * (min(0, dot(d2, s.n2)) * hit.c);
    }
    start += s.normal * 1e-3;
    strength *= color * 0.95;
    float3 direct = strength * directLight(start, normal);
    if (bounce > 1)
      direct *= min(1, 3 / max(1e-6, largest(direct)));
    light += direct;

    if (bounce > 3) {
      const float keep = clamp(largest(strength), 0.05, 0.95);
      if (real() >= keep)
        break;
      strength /= keep;
    }
    const float3 next = normalize(normal + normalize(inSphere()) * 0.999);
    if (dot(next, s.normal) <= 0)
      break;
    from = start;
    way = next;
    sharp = false;
  }
  return light * (1 - fog) + haze * fog;
}

// ---------------------------- bước 1: bắn tia ----------------------------
// fresh: ánh sáng trung bình của các tia vừa bắn, w là trung bình của độ sáng bình phương
// tints: màu bề mặt trung bình. guide: hướng mặt và khoảng cách của vật nằm giữa điểm ảnh
// guide.w: 0 là trời, âm là gương và thủy tinh
// bare: ánh sáng đã chia cho màu bề mặt, chia từng tia một. Chia sau khi đã trộn thì ở mép vật,
// chỗ một điểm ảnh chứa cả trời lẫn tường, sẽ ra số to vô lý và thành đốm trắng.
RWStructuredBuffer<float4> freshOut : register(u0);
RWStructuredBuffer<float4> tintOut : register(u1);
RWStructuredBuffer<float4> guideOut : register(u2);
RWStructuredBuffer<float4> bareOut : register(u3);

float brightness(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float3 rayThrough(float x, float y) { return forward + right * (x * 2 / width - 1) + up * (y * 2 / height - 1); }

[numthreads(8, 8, 1)] void Trace(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  float3 sum = 0, tints = 0, bares = 0;
  float squares = 0;
  [loop] for (uint i = 0; i < samples; i++) {
    startRandom(id.x, id.y, seed + i);
    const float sx = id.x + real(), sy = id.y + real();
    float3 way = rayThrough(sx, sy), origin = eye;
    if (aperture > 0) {
      const float angle = real() * 6.2831853;
      const float radius = sqrt(real()) * aperture / 2;
      const float3 lens = lensRight * (cos(angle) * radius) + lensUp * (sin(angle) * radius);
      origin += lens;
      way = way * focus - lens;
    }
    float3 tint;
    const float3 color = follow(origin, normalize(way), tint);
    sum += color;
    tints += tint;
    bares += color / tint;
    const float l = brightness(color / tint);
    squares += l * l;
  }
  freshOut[cell] = float4(sum, squares) / samples;
  tintOut[cell] = float4(tints / samples, 0);
  bareOut[cell] = float4(bares / samples, 0);

  const float3 way = normalize(rayThrough(id.x + 0.5, id.y + 0.5));
  const Hit hit = walk(eye, way, FAR, true, false);
  if (hit.distance >= FAR) {
    guideOut[cell] = 0;
    return;
  }
  const Surface s = surfaces[facets[hit.facet].surface];
  float3 normal = s.normal;
  if (s.flags & SMOOTH)
    normal = normalize(s.n0 * (1 - hit.b - hit.c) + s.n1 * hit.b + s.n2 * hit.c);
  // gương và thủy tinh đánh dấu bằng khoảng cách âm
  const bool shiny = s.refraction > 0 || s.gloss > 0.75 || (s.flags & TRANSLUCENT);
  guideOut[cell] = float4(normal, shiny ? -hit.distance : hit.distance);
}

// ---------------------------- bước 2: cộng dồn ----------------------------
// sums: xyz ánh sáng trung bình, w đã dồn bao nhiêu tia
// old...: của khung trước
StructuredBuffer<float4> fresh : register(t7);
StructuredBuffer<float4> tint : register(t8);
StructuredBuffer<float4> guide : register(t9);
StructuredBuffer<float4> oldSum : register(t10);
StructuredBuffer<float4> oldTint : register(t11);   // w: trung bình của độ sáng bình phương
StructuredBuffer<float4> oldGuide : register(t12);
StructuredBuffer<float4> bare : register(t0);
StructuredBuffer<float4> oldBare : register(t1);
RWStructuredBuffer<float4> sumOut : register(u0);
RWStructuredBuffer<float4> sumTintOut : register(u1);
RWStructuredBuffer<float4> sumBareOut : register(u2);

[numthreads(8, 8, 1)] void Gather(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  const float4 now = fresh[cell];
  const float3 nowTint = tint[cell].xyz;
  if (mode == 1) { // đứng yên: trung bình cộng thật sự, dồn mãi thì ra đúng kết quả
    const float count = oldSum[cell].w + samples, share = samples / count;
    sumOut[cell] = float4(lerp(oldSum[cell].xyz, now.xyz, share), count);
    sumTintOut[cell] = lerp(oldTint[cell], float4(nowTint, now.w), share);
    sumBareOut[cell] = lerp(oldBare[cell], bare[cell], share);
    return;
  }
  float3 light = 0;
  float squares = 0, count = 0, weight = 0;
  const float4 here = guide[cell];
  if (mode == 2 && here.w != 0) { // trời không có nhiễu, lấy lại chỉ tổ nhòe sao
    // chỗ này trong thế giới, khung trước nằm ở điểm ảnh nào
    const float3 way = normalize(rayThrough(id.x + 0.5, id.y + 0.5));
    const float3 d = eye + way * abs(here.w) - oldEye;
    const float ahead = dot(d, oldForward);
    if (ahead > 1e-4) {
      const float2 at = (float2(dot(d, oldRight), dot(d, oldUp)) / ahead * 0.5 + 0.5) * float2(width, height) - 0.5;
      const int2 base = (int2)floor(at);
      const float2 part = at - base;
      const float reach = length(d);
      for (int k = 0; k < 4; k++) {
        const int2 p = base + int2(k & 1, k >> 1);
        if (any(p < 0) || p.x >= (int)width || p.y >= (int)height)
          continue;
        const uint there = p.y * width + p.x;
        const float4 was = oldGuide[there];
        // phải đúng là bề mặt đó, không thì màu của vật này dính sang vật kia
        if (was.w == 0 || (was.w < 0) != (here.w < 0) || abs(abs(was.w) - reach) > reach * 0.04 ||
            dot(was.xyz, here.xyz) < 0.9)
          continue;
        const float w = ((k & 1) ? part.x : 1 - part.x) * ((k >> 1) ? part.y : 1 - part.y);
        light += oldBare[there].xyz * w;
        squares += oldTint[there].w * w;
        count += oldSum[there].w * w;
        weight += w;
      }
    }
  }
  if (weight > 0.05) {
    light /= weight;
    squares /= weight;
    // hình trong gương đổi theo chỗ đứng nên nhớ ít thôi, kẻo thành vệt
    count = min(count / weight, here.w < 0 ? 8 : 64);
    // Mép vật: một điểm ảnh chứa hai bề mặt, tỉ lệ mỗi khung một khác. Không cho sáng hơn hàng xóm,
    // kẻo thành viền trắng.
    float3 top = 0;
    bool border = false;
    for (int y = -1; y <= 1; y++)
      for (int x = -1; x <= 1; x++) {
        const int2 p = clamp((int2)id.xy + int2(x, y), 0, int2(width, height) - 1);
        const float4 beside = guide[p.y * width + p.x];
        top = max(top, fresh[p.y * width + p.x].xyz);
        border = border || (beside.w < 0) != (here.w < 0) || beside.w == 0 ||
                 abs(abs(beside.w) - abs(here.w)) > abs(here.w) * 0.05;
      }
    if (border)
      light = min(light, top / nowTint);
  } else {
    count = 0;
  }
  const float share = samples / (count + samples);
  // ghép ánh sáng cũ với hoa văn mới, nên hoa văn không bị nhòe
  sumOut[cell] = float4(lerp(light * nowTint, now.xyz, share), count + samples);
  sumBareOut[cell] = float4(lerp(light, bare[cell].xyz, share), 0);
  sumTintOut[cell] = float4(nowTint, lerp(squares, now.w, share));
}

// ---------------------------- bước 3: làm mịn ----------------------------
// xyz ánh sáng đã tách hoa văn, w phương sai: còn nhiễu bao nhiêu
StructuredBuffer<float4> sums : register(t10);
StructuredBuffer<float4> sumTints : register(t11);
StructuredBuffer<float4> sumBares : register(t12);
StructuredBuffer<float4> soft : register(t13);
RWStructuredBuffer<float4> softOut : register(u0);

// hình đang có còn nhiễu bao nhiêu (phương sai của trung bình)
float noiseAt(uint cell) {
  const float l = brightness(sumBares[cell].xyz), count = sums[cell].w;
  float variance = max(0, sumTints[cell].w - l * l);
  if (count < 12) // mới vài tia thì chưa đủ để biết nhiễu tới đâu, cứ coi như nhiều
    variance = max(variance, l * l * 0.6 + 0.0004);
  return variance / max(1, count);
}

[numthreads(8, 8, 1)] void Prepare(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  softOut[cell] = float4(sumBares[cell].xyz, noiseAt(cell));
}

[numthreads(8, 8, 1)] void Smooth(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  static const float KERNEL[3] = {0.375, 0.25, 0.0625};
  const uint cell = id.y * width + id.x;
  const float4 center = soft[cell], here = guide[cell];
  if (here.w == 0 || (here.w < 0 && stride > 2)) { // trời không nhiễu, hình trong gương thì mịn ít thôi
    softOut[cell] = center;
    return;
  }
  // độ nhiễu lấy trung bình 3x3, vì bản thân nó cũng nhiễu
  float noise = 0, amount = 0;
  int x, y;
  for (y = -1; y <= 1; y++)
    for (x = -1; x <= 1; x++) {
      const int2 p = (int2)id.xy + int2(x, y);
      if (any(p < 0) || p.x >= (int)width || p.y >= (int)height)
        continue;
      const float w = (x ? 0.5 : 1) * (y ? 0.5 : 1);
      noise += soft[p.y * width + p.x].w * w;
      amount += w;
    }
  const float sigma = (here.w < 0 ? 1.5 : 4) * sqrt(max(0, noise / amount)) + 1e-5;
  const float l = brightness(center.xyz);
  const float3 place = rayThrough(id.x + 0.5, id.y + 0.5);
  const float3 position = normalize(place) * abs(here.w);
  const float room = abs(here.w) * pixelSize * stride + 1e-4;
  const bool blurry = aperture > 0; // ảnh xóa phông thì mép vật vốn đã nhòe
  float3 light = center.xyz * KERNEL[0] * KERNEL[0];
  float variance = center.w * pow(KERNEL[0], 4), total = KERNEL[0] * KERNEL[0];
  for (y = -2; y <= 2; y++)
    for (x = -2; x <= 2; x++) {
      const int2 p = (int2)id.xy + int2(x, y) * (int)stride;
      if ((x == 0 && y == 0) || any(p < 0) || p.x >= (int)width || p.y >= (int)height)
        continue;
      const uint there = p.y * width + p.x;
      const float4 other = guide[there], value = soft[there];
      if (other.w == 0 || (other.w < 0) != (here.w < 0))
        continue;
      float w = KERNEL[abs(x)] * KERNEL[abs(y)] * exp(-abs(brightness(value.xyz) - l) / sigma);
      if (!blurry) {
        const float3 far3 = normalize(rayThrough(p.x + 0.5, p.y + 0.5)) * abs(other.w);
        w *= pow(saturate(dot(here.xyz, other.xyz)), 48) * exp(-abs(dot(here.xyz, far3 - position)) / room);
      }
      light += value.xyz * w;
      variance += value.w * w * w;
      total += w;
    }
  softOut[cell] = float4(light / total, variance / (total * total));
}

// ---------------------------- bước 4: ra màu màn hình ----------------------------
RWStructuredBuffer<uint> pictureOut : register(u0);

float toDisplay(float x) {
  if (x > 0.8)
    x = 0.8 + 0.2 * (1 - exp(-(x - 0.8) / 0.2));
  return x <= 0.0031308 ? 12.92 * max(0, x) : 1.055 * pow(abs(x), 1 / 2.4) - 0.055;
}

[numthreads(8, 8, 1)] void Finish(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  float3 color = sums[cell].xyz;
  if (smoothing) {
    // Hình đã làm mịn lệch khỏi hình thô nhiều hơn mức nhiễu gây ra được, nghĩa là nó đã xóa mất
    // chi tiết thật: hình trong gương, kẽ lá. Lệch càng quá mức thì trả lại càng nhiều.
    const float3 gap = sumBares[cell].xyz - soft[cell].xyz;
    const float keep = saturate(1 - 3 * noiseAt(cell) / max(1e-9, dot(gap, gap) / 3));
    // và dồn đủ lâu thì hình tự sạch, dùng hẳn hình thật
    // Chỉ cộng phần chênh do làm mịn. Lấy ánh sáng nhân lại với màu bề mặt thì sai ở chỗ một điểm
    // ảnh chứa nhiều bề mặt, vì trung bình của tích khác tích của trung bình.
    color = max(0, color - gap * sumTints[cell].xyz * (1 - max(keep, smoothstep(64, 400, sums[cell].w))));
  }
  if (vignette > 0) {
    const float c = max(0, dot(normalize(rayThrough(id.x + 0.5, id.y + 0.5)), forward));
    color *= max(0, 1 - vignette * (1 - c * c * c * c));
  }
  const uint3 shown = (uint3)(saturate(float3(toDisplay(color.x), toDisplay(color.y), toDisplay(color.z))) * 255 + 0.5);
  pictureOut[cell] = shown.x | shown.y << 8 | shown.z << 16 | (guide[cell].w == 0 ? 0u : 0xFF000000u);
}
