// Dò tia bằng card màn hình. Phần bắn tia chép y theo PathTracer.cpp: cùng công thức, cùng dãy số
// ngẫu nhiên, nên hai bên phải ra cùng một hình. Sửa bên này thì sửa cả bên kia.
//
// Mỗi khung hình chạy bốn bước:
//   Trace  bắn vài tia mỗi điểm ảnh. Lúc đang chơi thì dùng TraceLive, cách đi khác hẳn.
//   Gather cộng vào kết quả các khung trước. Camera vừa nhúc nhích thì tìm xem chỗ này lúc trước
//          nằm ở điểm ảnh nào mà lấy lại, khỏi làm lại từ đầu. Vật dời đi thì tìm theo vật.
//   Smooth trộn với hàng xóm cùng bề mặt, chỗ nào còn nhiễu mới trộn mạnh
//   Finish đổi sang màu màn hình

struct Node {
  float3 low; uint first;
  float3 high; uint count;
};
struct Facet {
  float3 a; int image;
  float3 ab; uint color;
  float3 ac; uint owner;
};
struct Detail {
  float3 n0; float u0;
  float3 n1; float v0;
  float3 n2; float u1;
  float v1, u2, v2, pad;
};
struct Look { // bề mặt của một vật
  float3 color; float gloss;
  float glow, refraction, repeat; uint flags;
  int image; float translucency; uint2 pad;
};
struct Lamp {
  float3 position; float radius;
  float3 color; float spot; // spot: 1 là đèn nón
  float3 aim; float edge;   // cos của mép ngoài
  float full; float3 pad;   // cos của mép trong
};
struct Decal { // vết dán: ảnh chiếu lên mọi thứ nằm trong một cái hộp
  float4 x, y, z; // đưa một điểm về hệ trục của hộp, trong hộp là từ -0,5 tới 0,5
  float3 up; float alpha;
  float3 color; int image;
};
static const uint SMOOTH = 1, HIDDEN = 2, OWN_COLORS = 4, TINTED = 8, CLEAN = 16; // Look.flags
static const uint CUTOUT = 1, TRANSLUCENT = 2, RELIEF = 4, SOFT = 8;  // loại ảnh, hai cái sau cộng thêm vào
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
  uint live, extraRoot, decalCount; // live: đang chơi, cảnh động đậy, đừng nhớ lâu
  uint thin; // card đuối: mỗi khung chỉ dò đủ một nửa số điểm ảnh, xen kẽ như bàn cờ
};

StructuredBuffer<Node> nodes : register(t0);
StructuredBuffer<Facet> facets : register(t1);
StructuredBuffer<Detail> details : register(t2);
StructuredBuffer<Lamp> lamps : register(t3);
StructuredBuffer<uint4> images : register(t4); // bắt đầu ở đâu trong texels, cạnh dài bao nhiêu, loại
StructuredBuffer<uint> texels : register(t5);
StructuredBuffer<float> linearOf : register(t6); // 0 tới 255 của màn hình đổi sang độ sáng thật
StructuredBuffer<Look> looks : register(t7);
StructuredBuffer<Facet> oldFacets : register(t8); // y như facets, nhưng của khung trước

StructuredBuffer<Decal> decals : register(t9);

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

float awayFrom(float3 way, float3 target) {
  const float ahead = dot(way, target);
  return ahead <= 0 ? 1 : sqrt(max(0, 1 - ahead * ahead));
}

float haloAt(float away, float reach, float strength) {
  const float t = max(0, 1 - away / reach);
  return floor(t * t * t * strength * 24 + 0.5) / 24;
}

float3 skyAt(float3 way) {
  const float3 base = gradient(way);
  if (!skyHasSun)
    return linearColor(base);
  const float3 moon = float3(222, 228, 240);
  const float sunAway = awayFrom(way, skySun), moonAway = awayFrom(way, -skySun);
  if (way.y > 0 && sunAway < 0.07)
    return linearColor(sunColor);
  if (way.y > 0 && moonAway < 0.05)
    return linearColor(moon);
  const float halo = skySun.y > 0 ? haloAt(sunAway, 0.8, 0.8) : haloAt(moonAway, 0.5, 0.35);
  if (halo > 0)
    return linearColor(mixColor(base, skySun.y > 0 ? sunColor : moon, halo));
  if (way.y <= 0)
    return linearColor(base);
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
  return linearLight(lerp(ambientDown, ambientUp, way.y * 0.5 + 0.5));
}

// ảnh nào dán lên tam giác này, -1 là không có
int imageOf(int own, int mesh) { return own == -2 ? mesh : own; }

// level: dùng bản thu nhỏ thứ mấy
float4 texelAt(int image, float repeat, uint facet, float b, float c, uint level = 0) {
  const Detail d = details[facet];
  const float a = 1 - b - c;
  const float2 uv = float2(d.u0 * a + d.u1 * b + d.u2 * c, d.v0 * a + d.v1 * b + d.v2 * c) * repeat;
  const uint4 where = images[image];
  int side = (int)where.y;
  uint start = where.x;
  [loop] for (uint i = min(level, where.w - 1); i > 0; i--) {
    start += side * side;
    side >>= 1;
  }
  if (where.z & SOFT) { // pha giữa bốn điểm
    const float2 place = uv * side - 0.5, corner = floor(place), f = place - corner;
    float4 sum = 0;
    [loop] for (uint k = 0; k < 4; k++) {
      const int2 p = (int2)corner + int2(k & 1, k >> 1);
      const uint four = texels[start + (side - 1 - (p.y & (side - 1))) * side + (p.x & (side - 1))];
      sum += float4(four & 255, (four >> 8) & 255, (four >> 16) & 255, four >> 24) * ((k & 1) ? f.x : 1 - f.x) * ((k >> 1) ? f.y : 1 - f.y);
    }
    return floor(sum + 0.5);
  }
  const int x = (int)floor(uv.x * side) & (side - 1), y = (int)floor(uv.y * side) & (side - 1);
  const uint packed = texels[start + (side - 1 - y) * side + x];
  return float4(packed & 255, (packed >> 8) & 255, (packed >> 16) & 255, packed >> 24);
}

// Ngả pháp tuyến theo chỗ lồi lõm của ảnh, như LightMath::imageAxes và LightMath::tilt
float3 roughen(float3 normal, int image, float repeat, uint number, Facet facet, float b, float c, uint level) {
  const uint4 where = images[image];
  if (!(where.z & RELIEF))
    return normal;
  const Detail d = details[number];
  const float u1 = d.u1 - d.u0, v1 = d.v1 - d.v0, u2 = d.u2 - d.u0, v2 = d.v2 - d.v0;
  const float area = u1 * v2 - u2 * v1;
  if (abs(area) < 1e-12)
    return normal;
  const float side = area < 0 ? -1 : 1;
  float3 right = normalize((facet.ab * v2 - facet.ac * v1) * side), up = normalize((facet.ac * u1 - facet.ab * u2) * side);
  right -= normal * dot(right, normal);
  up -= normal * dot(up, normal);
  // độ nghiêng nằm sau mọi mức của ảnh màu
  int wide = (int)where.y;
  uint start = where.x + (4 * where.y * where.y - 1) / 3;
  [loop] for (uint i = min(level, where.w - 1); i > 0; i--) {
    start += wide * wide;
    wide >>= 1;
  }
  const float a = 1 - b - c;
  const float2 uv = float2(d.u0 * a + d.u1 * b + d.u2 * c, d.v0 * a + d.v1 * b + d.v2 * c) * repeat;
  float2 lean = 0;
  if (where.z & SOFT) {
    const float2 place = uv * wide - 0.5, low = floor(place), f = place - low;
    [loop] for (uint k = 0; k < 4; k++) {
      const int2 p = (int2)low + int2(k & 1, k >> 1);
      const uint four = texels[start + (wide - 1 - (p.y & (wide - 1))) * wide + (p.x & (wide - 1))];
      lean += float2((int)(four & 255) - 128, (int)((four >> 8) & 255) - 128) / 127.0 * ((k & 1) ? f.x : 1 - f.x) * ((k >> 1) ? f.y : 1 - f.y);
    }
  } else {
    const int x = (int)floor(uv.x * wide) & (wide - 1), y = (int)floor(uv.y * wide) & (wide - 1);
    const uint packed = texels[start + (wide - 1 - y) * wide + x];
    lean = float2((int)(packed & 255) - 128, (int)((packed >> 8) & 255) - 128) / 127.0;
  }
  return normalize(normal * sqrt(max(0.05, 1 - dot(lean, lean))) + right * lean.x + up * lean.y);
}

// tô các vết dán lên màu của bề mặt, vết sau đè lên vết trước. Như DecalBox::cover trong Decal.cpp.
float3 stick(float3 color, float3 place, float3 normal) {
  [loop] for (uint i = 0; i < decalCount; i++) {
    const Decal decal = decals[i];
    const float4 p = float4(place, 1);
    const float3 local = float3(dot(p, decal.x), dot(p, decal.y), dot(p, decal.z));
    if (any(abs(local) >= 0.5))
      continue;
    const float facing = saturate((dot(normal, decal.up) - 0.15) / 0.35);
    if (facing <= 0)
      continue;
    const uint4 where = images[decal.image];
    const int side = (int)where.y;
    const int x = (int)floor((local.x + 0.5) * side) & (side - 1), y = (int)floor((0.5 - local.z) * side) & (side - 1);
    const uint packed = texels[where.x + (side - 1 - y) * side + x];
    const float3 paint = float3(packed & 255, (packed >> 8) & 255, (packed >> 16) & 255);
    color = lerp(color, linearColor(paint) * linearColor(decal.color), (packed >> 24) / 255.0 * decal.alpha * facing);
  }
  return color;
}

// ---------------------------- dò tia ----------------------------
struct Hit {
  float distance;
  uint facet;    // số thứ tự trong facets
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

static uint stackNode[64];
static float stackDistance[64];

float flipOf(float v) { return 1 / (abs(v) < 1e-12 ? (v < 0 ? -1e-12 : 1e-12) : v); }

float3 flips(float3 way) { return float3(flipOf(way.x), flipOf(way.y), flipOf(way.z)); }

// anyHit: chỉ cần biết có bị chắn không, trúng cái nào cũng được
Hit walk(float3 from, float3 way, float limit, bool primary, bool anyHit) {
  Hit hit;
  hit.distance = FAR;
  hit.facet = 0;
  hit.b = hit.c = 0;
  if (nodeCount == 0)
    return hit;
  const float3 inverse = flips(way);
  int waiting = 0;
  if (extraRoot > 0) { // cây nhỏ của những vật mới thêm
    const float t = enter(nodes[extraRoot], from, inverse, limit);
    if (t < FAR) {
      stackNode[0] = extraRoot;
      stackDistance[0] = t;
      waiting = 1;
    }
  }
  uint current = 0;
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
        const Look look = looks[facet.owner];
        const int image = imageOf(look.image, facet.image);
        const uint kind = image >= 0 ? images[image].z & 3 : 0;
        if (anyHit) {
          if (look.glow > 0.5 || kind == TRANSLUCENT || look.refraction > 0)
            continue;
        } else if ((facing < 0 && look.refraction <= 0) || (primary && (look.flags & HIDDEN))) {
          continue;
        }
        if (kind == CUTOUT && texelAt(image, look.repeat, i, b, c).w < 128)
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
      if (b < FAR && waiting < 64) {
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

// mọi thứ cần biết về chỗ vừa trúng
struct Place {
  float3 flat;   // hướng của mặt phẳng tam giác
  float3 normal; // hướng của mặt cong
  float3 color;  // từ 0 tới 255, chưa nhân màu ảnh
  int image;
};

Place placeAt(Hit hit, Facet facet, Look look) {
  Place place;
  place.flat = normalize(cross(facet.ab, facet.ac));
  place.normal = place.flat;
  if (look.flags & SMOOTH) {
    const Detail d = details[hit.facet];
    place.normal = normalize(d.n0 * (1 - hit.b - hit.c) + d.n1 * hit.b + d.n2 * hit.c);
  }
  place.color = look.color;
  if (look.flags & OWN_COLORS) {
    const float3 own = float3(facet.color & 255, (facet.color >> 8) & 255, (facet.color >> 16) & 255);
    place.color = (look.flags & TINTED) ? floor((own * place.color + 127) / 255) : own;
  }
  place.image = imageOf(look.image, facet.image);
  return place;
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

// đốm loáng, như LightMath::highlight
float highlight(float nh, float nl, float gloss) {
  const float power = 8 + 500 * gloss * gloss;
  return nh <= 0 || nl <= 0 ? 0 : (power + 8) / 8 * pow(saturate(nh), power) * nl;
}

// phải y hệt PathTracer.cpp
float3 directLight(float3 place, float3 normal, float3 view, float gloss, out float3 shine) {
  float3 light = 0;
  shine = 0;
  float3 sunLight = 0, sunWay = 0;
  float sunFacing = 0;
  if (largest(sun) > 0) {
    sunLight = linearLight(sun);
    sunWay = normalize(toSun + inSphere() * 0.02);
    sunFacing = dot(sunWay, normal);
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
  // hai việc cần dò: 0 là nắng, 1 là đèn
  float3 ways[2] = {sunWay, float3(0, 1, 0)}, brights[2] = {sunLight, float3(0, 0, 0)};
  float facings[2] = {sunFacing, 0}, limits[2] = {FAR, FAR};
  if (weight > 0) {
    const float3 target = position + inSphere() * 0.08 - place;
    limits[1] = length(target);
    ways[1] = target / max(1e-6, limits[1]);
    facings[1] = dot(ways[1], normal);
    brights[1] = chosen * (total / weight);
  }
  uint first = facings[0] > 0 ? 0 : 1, last = facings[1] > 0 ? 1 : 0;
  // Chỉ một chỗ gọi walk: cả nhóm điểm ảnh cùng dò một lượt, điểm này dò nắng điểm kia dò đèn cũng được
  [loop] for (uint k = first; k <= last; k++) {
    if (walk(place, ways[k], limits[k], false, true).distance < FAR)
      continue;
    light += brights[k] * facings[k];
    if (gloss > 0)
      shine += brights[k] * highlight(dot(normal, normalize(ways[k] - view)), facings[k], gloss);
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
    const Facet facet = facets[hit.facet];
    const Look look = looks[facet.owner];
    const Place s = placeAt(hit, facet, look);
    const float gloss = look.gloss, refraction = look.refraction;
    const float3 place = from + way * hit.distance;
    if (primary && fogEnd > fogStart) {
      fog = saturate((hit.distance - fogStart) / (fogEnd - fogStart));
      haze = linearColor(gradient(way));
    }
    primary = false;

    float3 color = linearColor(s.color);
    if (s.image >= 0) {
      const float4 texel = texelAt(s.image, look.repeat, hit.facet, hit.b, hit.c);
      color *= linearColor(texel.xyz);
      const bool pane = (images[s.image].z & 3) == TRANSLUCENT;
      // kính mờ: tia lọt qua hay dừng lại
      if (pane && real() * 255 >= texel.w) {
        if (++passed > 16)
          break;
        from = place + way * 1e-3;
        continue;
      }
    }
    const bool inside = dot(way, s.flat) > 0;
    float3 normal = s.normal;
    if ((dot(way, normal) > 0) != inside)
      normal = s.flat;
    if (sharp && s.image >= 0) {
      const float3 rough = roughen(normal, s.image, look.repeat, hit.facet, facet, hit.b, hit.c, 0);
      if ((dot(way, rough) > 0) == inside)
        normal = rough;
    }
    if (sharp && refraction <= 0 && !(look.flags & CLEAN)) // tia đã tản thì vết nhỏ không còn thấy được
      color = stick(color, place, normal);
    bounce++;

    if (refraction > 0) {
      const float3 outside = inside ? -normal : normal;
      const float ratio = inside ? refraction : 1 / refraction;
      const float cosine = min(1, -dot(way, outside));
      const float sine = ratio * sqrt(max(0, 1 - cosine * cosine));
      const float straight = (1 - refraction) / (1 + refraction);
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
      from = place + s.flat * (dot(way, s.flat) > 0 ? 1e-3 : -1e-3);
      continue;
    }

    light += strength * color * look.glow;
    const float mirrored = gloss > 0 ? schlick(max(0, -dot(way, normal)), 0.04 + 0.86 * gloss * gloss) : 0;
    if (bounce == 1)
      tint = max(lerp(color, 1 + (color - 1) * gloss, mirrored), 0.02);
    float3 start = place;
    if (look.flags & SMOOTH) {
      const Detail d = details[hit.facet];
      const float3 d0 = place - facet.a, d1 = d0 - facet.ab, d2 = d0 - facet.ac;
      start -= d.n0 * (min(0, dot(d0, d.n0)) * (1 - hit.b - hit.c)) + d.n1 * (min(0, dot(d1, d.n1)) * hit.b) +
               d.n2 * (min(0, dot(d2, d.n2)) * hit.c);
    }
    start += s.flat * 1e-3;
    float3 shine;
    const float3 lit = directLight(start, normal, way, gloss, shine);
    if (gloss > 0) {
      const float3 metal = 1 + (color - 1) * gloss;
      float3 spot = strength * metal * shine * mirrored;
      if (bounce > 1)
        spot *= min(1, 3 / max(1e-6, largest(spot)));
      light += spot;
      if (real() < mirrored) {
        const float3 mirror = way - normal * (2 * dot(way, normal));
        const float3 next = normalize(mirror + inSphere() * ((1 - gloss) * 0.5));
        if (dot(next, s.flat) <= 0)
          break;
        strength *= metal;
        from = place + s.flat * 1e-3;
        way = next;
        continue;
      }
    }
    strength *= color * 0.95;
    float3 direct = strength * lit;
    if (bounce > 1)
      direct *= min(1, 3 / max(1e-6, largest(direct)));
    light += direct;

    // tia càng yếu càng dễ cho dừng, tia còn lại thì mạnh lên bù vào, nên trung bình vẫn đúng
    if (bounce > 3) {
      const float keep = clamp(largest(strength), 0.05, 0.95);
      if (real() >= keep)
        break;
      strength /= keep;
    }
    const float3 next = normalize(normal + normalize(inSphere()) * 0.999);
    if (dot(next, s.flat) <= 0)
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
// chỗ đang nhìn thấy, khung trước nằm ở đâu trong thế giới
RWStructuredBuffer<float4> wasOut : register(u4);

float brightness(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float3 rayThrough(float x, float y) { return forward + right * (x * 2 / width - 1) + up * (y * 2 / height - 1); }

// dò đủ cho một điểm ảnh
void traceFully(uint2 id) {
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
}

// vật nằm giữa điểm ảnh này là gì
void sightOf(uint2 id) {
  const uint cell = id.y * width + id.x;
  const float3 way = normalize(rayThrough(id.x + 0.5, id.y + 0.5));
  const Hit hit = walk(eye, way, FAR, true, false);
  if (hit.distance >= FAR) {
    guideOut[cell] = 0;
    wasOut[cell] = 0;
    return;
  }
  const Facet facet = facets[hit.facet];
  const Look look = looks[facet.owner];
  const Place s = placeAt(hit, facet, look);
  // gương và thủy tinh đánh dấu bằng khoảng cách âm
  const bool shiny = look.refraction > 0 || look.gloss > 0.75 || (s.image >= 0 && (images[s.image].z & 3) == TRANSLUCENT);
  guideOut[cell] = float4(s.normal, shiny ? -hit.distance : hit.distance);
  // vật có thể vừa dời chỗ, nhân vật có thể vừa cử động: tìm lại đúng điểm này của khung trước
  const Facet old = oldFacets[hit.facet];
  wasOut[cell] = float4(old.a + old.ab * hit.b + old.ac * hit.c, 1);
}

// ---------------------------- bước 1 lúc đang chơi ----------------------------
// Mỗi khung chỉ kịp vài tia, nên cái gì tính chắc được thì không bốc ngẫu nhiên:
//   - Mọi ngọn đèn đều cộng đủ bằng công thức. Tia chỉ để hỏi bóng của nắng và của ngọn đèn mạnh nhất tại đó
//     (Heitz, Hill, McGuire 2018: phần sáng tính bằng công thức, chỉ phần bóng là ngẫu nhiên).
//   - Gương, thủy tinh: đi đúng đường tia tới vật thật rồi coi vật đó là bề mặt chính, đi cả nhánh dội lẫn nhánh
//     xuyên (primary surface replacement trong Quake II RTX).
// Phần chắc chắn ghi thẳng vào clean, không bao giờ bị làm mịn. Chỉ bóng mềm và ánh sáng hắt là còn nhiễu, và chúng
// vốn mềm nên làm mịn không mất gì.
RWStructuredBuffer<float4> cleanOut : register(u5);

struct Lit {
  float3 light, shine;                       // của mọi đèn trừ ngọn mạnh nhất
  float3 chief, chiefPlace; float chiefFacing; // ngọn mạnh nhất
};

// Một điểm ảnh phủ lên bao nhiêu chấm của ảnh dán thì dùng bản thu nhỏ tương ứng, không thì vân ở xa đứt nét, lấp lánh.
// Như Render::texelAt.
uint levelAt(int image, float repeat, uint number, Facet facet, float3 way, float distance) {
  const Detail d = details[number];
  const float3 across = cross(facet.ab, facet.ac);
  const float area = max(1e-9, length(across));
  const float onImage = abs((d.u1 - d.u0) * (d.v2 - d.v0) - (d.v1 - d.v0) * (d.u2 - d.u0));
  const float slant = max(0.05, abs(dot(way, across)) / area);
  const float covered = images[image].y * repeat * sqrt(onImage / area) * pixelSize * distance / sqrt(slant);
  return (uint)max(0, floor(log2(max(1, covered * 1.414))));
}

Lit lampsAt(float3 place, float3 normal, float3 view, float gloss) {
  Lit lit = (Lit)0;
  float best = 0;
  float3 chiefShine = 0;
  [loop] for (uint i = 0; i < lampCount; i++) {
    const Lamp lamp = lamps[i];
    const float3 d = lamp.position - place;
    if (dot(d, d) >= lamp.radius * lamp.radius)
      continue;
    const float3 to = normalize(d);
    const float facing = dot(to, normal);
    if (facing <= 0)
      continue;
    const float3 radiance = radianceOf(lamp, place);
    const float power = largest(radiance) * facing;
    if (power <= 0)
      continue;
    lit.light += radiance * facing;
    if (gloss > 0)
      lit.shine += radiance * highlight(dot(normal, normalize(to - view)), facing, gloss);
    if (power > best) {
      best = power;
      lit.chief = radiance;
      lit.chiefPlace = lamp.position;
      lit.chiefFacing = facing;
    }
  }
  lit.light -= lit.chief * lit.chiefFacing;
  return lit;
}

float3x3 mirroring(float3 n) {
  return float3x3(1 - 2 * n.x * n.x, -2 * n.x * n.y, -2 * n.x * n.z, -2 * n.x * n.y, 1 - 2 * n.y * n.y, -2 * n.y * n.z,
                  -2 * n.x * n.z, -2 * n.y * n.z, 1 - 2 * n.z * n.z);
}

// việc của tia đang bắn
static const uint PATH = 0, SUN = 1, CHIEF = 2, INDIRECT = 3, INDIRECT_SUN = 4, SIDE_SUN = 5;

[numthreads(8, 8, 1)] void TraceLive(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  // thin: card đuối thì phần nhiễu chỉ dò cho một nửa, hay một phần tư số điểm, xen kẽ nhau qua các khung
  const bool rest = thin == 1 ? ((id.x + id.y + seed) & 1) != 0 : thin > 1 ? ((id.x + 2 * id.y + seed) & 3) != 0 : false;
  startRandom(id.x, id.y, seed);
  const float3 primary = normalize(rayThrough(id.x + 0.5, id.y + 0.5)); // không rung, vì phần này không cộng dồn
  const float3 sunLight = linearLight(sun);
  const bool sunny = largest(sun) > 0;

  float3 clean = 0, tint = 0, bare = 0, once = 0;
  float squares = 0;
  float4 guideHere = 0, wasHere = 0;
  bool settled = false; // đã có bề mặt chính cho phần nhiễu

  // những nhánh còn phải đi
  float3 laterFrom[4], laterWay[4], laterStrength[4];
  uint later = 0;
  float3 from = eye, way = primary, strength = 1;
  float limit = FAR, travelled = 0, fog = 0;
  uint depth = 0, job = PATH, taken = 0;
  bool main = true, first = true, carry = false; // carry: nhánh vừa cất là phần tiếp của đường chính
  float3x3 unfold = float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1);
  // bề mặt đang chờ hỏi bóng
  float3 start = 0, facingUp = 0, weight = 0, chief = 0, chiefPlace = 0;
  float chiefFacing = 0, sunFacing = 0;
  float3 hitColor = 0;

  // Chỉ một chỗ gọi walk cho mọi loại tia: cả nhóm điểm ảnh cùng đi một lượt, mỗi điểm làm việc riêng của mình
  const uint most = 9 + samples * 4;
  [loop] for (uint turn = 0; turn < most; turn++) {
    const bool asking = job == SUN || job == CHIEF || job == INDIRECT_SUN || job == SIDE_SUN;
    const Hit hit = walk(from, way, limit, first, asking);
    const bool missed = hit.distance >= FAR;
    first = false;
    bool finished = false; // hết nhánh này, lấy nhánh khác
    uint next = job;

    if (job == PATH) {
      if (missed) {
        clean += strength * skyAt(way);
        finished = true;
      } else {
        const Facet facet = facets[hit.facet];
        const Look look = looks[facet.owner];
        const Place s = placeAt(hit, facet, look);
        const float gloss = look.gloss, refraction = look.refraction;
        const float3 place = from + way * hit.distance;
        if (main)
          travelled += hit.distance;
        if (turn == 0) {
          if (fogEnd > fogStart) {
            fog = saturate((hit.distance - fogStart) / (fogEnd - fogStart));
            clean += linearColor(gradient(way)) * fog;
            strength *= 1 - fog;
          }
          guideHere = float4(s.normal, -hit.distance);
          wasHere = float4(place, 1);
        }
        float3 color = linearColor(s.color);
        float solid = 1;
        uint level = 0;
        if (s.image >= 0) {
          const float reach = main ? travelled : length(place - eye) + 2;
          level = levelAt(s.image, look.repeat, hit.facet, facet, way, reach);
          const float4 texel = texelAt(s.image, look.repeat, hit.facet, hit.b, hit.c, level);
          color *= linearColor(texel.xyz);
          if ((images[s.image].z & 3) == TRANSLUCENT)
            solid = texel.w / 255;
        }
        const bool inside = dot(way, s.flat) > 0;
        float3 normal = s.normal;
        if ((dot(way, normal) > 0) != inside)
          normal = s.flat;
        if (s.image >= 0) {
          const float3 rough = roughen(normal, s.image, look.repeat, hit.facet, facet, hit.b, hit.c, level + (gloss > 0.6 ? 2 : 0)); // mặt soi gương mà gờ li ti thì hình phản chiếu vỡ thành hạt
          if ((dot(way, rough) > 0) == inside)
            normal = rough;
        }
        if (solid < 1) { // tấm trong mờ: phủ một lớp rồi đi tiếp
          clean += strength * color * solid * (look.glow + 0.3);
          strength *= 1 - solid;
          from = place + way * 1e-3;
        } else if (refraction > 0) {
          const float3 outside = inside ? -normal : normal;
          const float ratio = inside ? refraction : 1 / refraction;
          const float cosine = min(1, -dot(way, outside));
          const float sine = ratio * sqrt(max(0, 1 - cosine * cosine));
          const float straight = (1 - refraction) / (1 + refraction);
          const float bounced = sine > 1 ? 1 : schlick(cosine, straight * straight);
          const float3 back = normalize(way + outside * (2 * cosine));
          if (!inside) { // đốm đèn, đốm nắng trên mặt kính
            const Lit lit = lampsAt(place, normal, way, 0.8);
            const float glint = refraction > 1.28 && refraction < 1.38 ? 0.05 : 0.35; // mặt nước rộng, để cao thì chói trắng
            clean += strength * lit.shine * glint;
            if (sunny)
              clean += strength * sunLight * highlight(dot(normal, normalize(toSun - way)), max(0, dot(toSun, normal)), 0.8) * glint;
          }
          if (bounced >= 1) {
            way = back;
            from = place + outside * 1e-3;
          } else {
            if (!inside && later < 4 && depth < 4 && largest(strength) * bounced > 0.015) {
              laterFrom[later] = place + outside * 1e-3;
              laterWay[later] = back;
              laterStrength[later++] = strength * bounced;
            }
            const float3 across = (way + outside * cosine) * ratio;
            way = normalize(across - outside * sqrt(max(0, 1 - dot(across, across))));
            from = place - outside * 1e-3;
            strength *= color * (1 - bounced);
          }
          if (++depth > 6 || largest(strength) < 0.01)
            finished = true;
        } else {
          if (main && !(look.flags & CLEAN))
            color = stick(color, place, normal);
          start = place;
          if (look.flags & SMOOTH) {
            const Detail d = details[hit.facet];
            const float3 d0 = place - facet.a, d1 = d0 - facet.ab, d2 = d0 - facet.ac;
            start -= d.n0 * (min(0, dot(d0, d.n0)) * (1 - hit.b - hit.c)) + d.n1 * (min(0, dot(d1, d.n1)) * hit.b) +
                     d.n2 * (min(0, dot(d2, d.n2)) * hit.c);
          }
          start += s.flat * 1e-3;
          facingUp = normal;
          const Lit lit = lampsAt(place, normal, way, gloss);
          const float mirrored = gloss > 0 ? schlick(max(0, -dot(way, normal)), 0.04 + 0.86 * gloss * gloss) : 0;
          const float3 metal = 1 + (color - 1) * gloss;
          const float3 back = normalize(way - normal * (2 * dot(way, normal)));
          clean += strength * color * look.glow;
          if (look.translucency > 0 && sunny) { // nắng lọt qua lá, như trong Render::shade nhưng không hỏi bóng, nên lấy bớt đi
            const float through = max(0, dot(way, toSun));
            clean += strength * color * sunLight * (look.translucency * (0.25 + 1.1 * through * through * through) * 0.6);
          }
          sunFacing = sunny ? dot(toSun, normal) : 0;
          if (gloss > 0) {
            clean += strength * metal * lit.shine * mirrored;
            if (sunFacing > 0)
              clean += strength * metal * mirrored * sunLight * highlight(dot(normal, normalize(toSun - way)), sunFacing, gloss);
          }
          weight = strength * color * 0.95 * (1 - mirrored);
          clean += weight * lit.light;
          chief = lit.chief;
          chiefPlace = lit.chiefPlace;
          chiefFacing = lit.chiefFacing;
          const bool reflects = gloss > 0.6 && depth < 5 && dot(back, s.flat) > 0;
          if (gloss > 0 && !reflects) // bóng mờ: soi chung chung bầu trời
            clean += strength * metal * mirrored * ambientAt(back);
          if (main && !settled && !reflects) {
            settled = true;
            tint = weight;
            guideHere = float4(mul(unfold, normal), depth > 0 ? -travelled : travelled);
            if (depth > 0) { // hình trong gương đứng yên ở phía sau gương, đúng bằng quãng đường tia đã đi
              wasHere = float4(eye + primary * travelled, 1);
            } else {
              const Facet old = oldFacets[hit.facet];
              wasHere = float4(old.a + old.ab * hit.b + old.ac * hit.c, 1);
            }
            if (rest || largest(weight) < 0.004)
              finished = true;
            else
              next = SUN;
          } else {
            clean += weight * (chief * chiefFacing + ambientAt(normal * (2 / 3.0)));
            if (reflects && later < 4) {
              if (main && !settled) { // gương là đường chính, đi tiếp ngay sau khi xong mặt này
                unfold = mul(unfold, mirroring(normal));
                carry = true;
              }
              laterFrom[later] = start;
              laterWay[later] = back;
              laterStrength[later++] = strength * metal * mirrored;
              depth++;
            }
            if (sunFacing > 0 && largest(weight) > 0.05)
              next = SIDE_SUN;
            else
              finished = true;
          }
        }
      }
    } else if (job == SIDE_SUN) {
      if (missed)
        clean += weight * sunLight * sunFacing;
      finished = true;
    } else if (job == SUN) {
      if (missed && dot(way, facingUp) > 0)
        once += sunLight * dot(way, facingUp);
      next = CHIEF;
    } else if (job == CHIEF) {
      if (missed)
        once += chief * chiefFacing;
      next = INDIRECT;
    } else {
      if (job == INDIRECT) {
        if (missed) {
          once += ambientAt(way);
        } else {
          const Facet facet = facets[hit.facet];
          const Look look = looks[facet.owner];
          const Place s = placeAt(hit, facet, look);
          hitColor = linearColor(s.color);
          if (s.image >= 0)
            hitColor *= linearColor(texelAt(s.image, look.repeat, hit.facet, hit.b, hit.c, 4).xyz); // ánh hắt chỉ cần màu chung
          const float3 place = from + way * hit.distance;
          const Lit lit = lampsAt(place, s.normal, way, 0);
          // chỗ này còn nhận ánh sáng nảy từ nơi khác nữa, lấy áng chừng nửa ánh trời
          once += min(4, hitColor * (look.glow + lit.light + lit.chief * lit.chiefFacing + ambientAt(s.normal * (2 / 3.0)) * 0.5));
          const float reached = sunny ? dot(toSun, s.normal) : 0;
          if (reached > 0.02) {
            hitColor *= reached;
            from = place + s.flat * 1e-3;
            way = toSun;
            limit = FAR;
            next = INDIRECT_SUN;
          }
        }
      } else if (missed) {
        once += min(4, hitColor * sunLight);
      }
      if (next != INDIRECT_SUN || job == INDIRECT_SUN) { // xong một lượt
        bare += once;
        const float l = brightness(once);
        squares += l * l;
        once = 0;
        if (++taken < samples)
          next = SUN;
        else
          finished = true;
      }
    }

    // soạn tia kế tiếp
    if (next == SUN && !finished) {
      if (sunFacing <= -0.03) {
        next = CHIEF;
      } else {
        from = start;
        way = normalize(toSun + inSphere() * 0.02); // mặt trời có bề rộng nên bóng mềm dần
        limit = FAR;
      }
    }
    if (next == CHIEF && !finished) {
      if (chiefFacing <= 0) {
        next = INDIRECT;
      } else {
        const float3 target = chiefPlace + inSphere() * 0.08 - start;
        from = start;
        const float whole = length(target);
        way = target / max(1e-6, whole);
        limit = max(0.01, whole - 0.15); // đèn hay nằm lọt trong bóng đèn, chụp đèn, đừng để chính chúng che nó
      }
    }
    if (next == INDIRECT && job != INDIRECT && !finished) {
      from = start;
      way = normalize(facingUp + normalize(inSphere()) * 0.999);
      limit = FAR;
    }
    if (next == SIDE_SUN && !finished) {
      from = start;
      way = toSun;
      limit = FAR;
    }
    job = next;
    if (finished) {
      if (later == 0)
        break;
      later--;
      from = laterFrom[later];
      way = laterWay[later];
      strength = laterStrength[later];
      limit = FAR;
      job = PATH;
      settled = settled || !carry;
      main = carry;
      carry = false;
      if (!main)
        depth = max(depth, 3); // nhánh phụ thì đi ngắn thôi
    }
  }
  tint = max(tint, 1e-3);
  bare /= max(1, taken);
  cleanOut[cell] = float4(clean, 0);
  tintOut[cell] = float4(tint, 0);
  bareOut[cell] = float4(bare, 0);
  freshOut[cell] = float4(bare * tint, settled && taken == 0 ? -1 : squares / max(1, taken));
  guideOut[cell] = guideHere;
  wasOut[cell] = wasHere;
}

[numthreads(8, 8, 1)] void Trace(uint3 id : SV_DispatchThreadID) {
  if (id.x < width && id.y < height) {
    sightOf(id.xy);
    traceFully(id.xy);
  }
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
StructuredBuffer<float4> was : register(t2);
RWStructuredBuffer<float4> sumOut : register(u0);
RWStructuredBuffer<float4> sumTintOut : register(u1);
RWStructuredBuffer<float4> sumBareOut : register(u2);

[numthreads(8, 8, 1)] void Gather(uint3 id : SV_DispatchThreadID) {
  if (id.x >= width || id.y >= height)
    return;
  const uint cell = id.y * width + id.x;
  float4 now = fresh[cell];
  const float3 nowTint = tint[cell].xyz;
  float3 nowBare = bare[cell].xyz;
  float taken = samples;
  if (now.w < 0) { // khung này chưa dò: mượn ánh sáng của mấy điểm sát bên, miễn là cùng bề mặt
    if (mode == 1 && oldSum[cell].w > 0) { // cảnh đứng yên thì chỉ cần giữ nguyên, khung sau tới lượt
      sumOut[cell] = oldSum[cell];
      sumTintOut[cell] = oldTint[cell];
      sumBareOut[cell] = oldBare[cell];
      return;
    }
    const float4 own = guide[cell];
    float total = 0;
    float4 close = 0, near4 = 0;
    float nearTotal = 0;
    for (int k = 0; k < 9; k++) {
      const int2 p = (int2)id.xy + int2(k % 3 - 1, k / 3 - 1);
      if (any(p < 0) || p.x >= (int)width || p.y >= (int)height)
        continue;
      const uint there = p.y * width + p.x;
      if (fresh[there].w < 0)
        continue;
      const float4 borrowed = float4(bare[there].xyz, fresh[there].w);
      near4 += borrowed;
      nearTotal++;
      if (guide[there].w != 0 && (guide[there].w < 0) == (own.w < 0) && dot(guide[there].xyz, own.xyz) > 0.8 && abs(abs(guide[there].w) - abs(own.w)) < abs(own.w) * 0.06) {
        close += borrowed;
        total++;
      }
    }
    const float4 lent = total > 0 ? close / total : near4 / max(1, nearTotal);
    nowBare = lent.xyz;
    now = float4(nowBare * nowTint, lent.w);
    taken = samples * (total > 0 ? 0.5 : 0.1);
  }
  if (mode == 1) { // đứng yên: trung bình cộng thật sự, dồn mãi thì ra đúng kết quả
    const float count = oldSum[cell].w + samples, share = samples / count;
    sumOut[cell] = float4(lerp(oldSum[cell].xyz, now.xyz, share), count);
    sumTintOut[cell] = lerp(oldTint[cell], float4(nowTint, now.w), share);
    sumBareOut[cell] = lerp(oldBare[cell], float4(nowBare, 0), share);
    return;
  }
  float3 light = 0;
  float squares = 0, count = 0, weight = 0;
  const float4 here = guide[cell];
  if (mode == 2 && here.w != 0) { // trời không có nhiễu, lấy lại chỉ tổ nhòe sao
    // chỗ này trong thế giới, khung trước nằm ở điểm ảnh nào
    const float3 d = was[cell].xyz - oldEye;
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
        const float4 past = oldGuide[there];
        // phải đúng là bề mặt đó, không thì màu của vật này dính sang vật kia
        if (past.w == 0 || (past.w < 0) != (here.w < 0) || abs(abs(past.w) - reach) > reach * 0.04 ||
            dot(past.xyz, here.xyz) < 0.9)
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
    count = min(count / weight, live ? (here.w < 0 ? 24 : 40) : here.w < 0 ? 8 : 64);
    if (live) {
      // Bóng dời đi, lửa bập bùng thì ánh sáng cũ không còn đúng. So với các tia vừa bắn quanh đây,
      // lệch quá mức thì kéo về, không thì bóng cũ kéo thành vệt.
      float3 mean = 0, square = 0;
      float amount = 0;
      for (int v = -2; v <= 2; v++)
        for (int u = -2; u <= 2; u++) {
          const int2 p = clamp((int2)id.xy + int2(u, v), 0, int2(width, height) - 1);
          const uint there = p.y * width + p.x;
          if (fresh[there].w < 0 || guide[there].w == 0 || (guide[there].w < 0) != (here.w < 0) || dot(guide[there].xyz, here.xyz) < 0.8)
            continue;
          mean += bare[there].xyz;
          square += bare[there].xyz * bare[there].xyz;
          amount++;
        }
      mean /= max(1, amount);
      const float3 spread = sqrt(max(0, square / max(1, amount) - mean * mean)) * 1.25 + 0.01;
      light = clamp(light, mean - spread, mean + spread);
    }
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
  const float share = taken / (count + taken);
  // ghép ánh sáng cũ với hoa văn mới, nên hoa văn không bị nhòe
  sumOut[cell] = float4(lerp(light * nowTint, now.xyz, share), count + taken);
  sumBareOut[cell] = float4(lerp(light, nowBare, share), 0);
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
    variance = max(variance, l * l * (live ? 0.12 : 0.6) + 0.0004);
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
  if (here.w == 0 || (here.w < 0 && stride > 2 && !live)) { // trời không nhiễu, hình trong gương thì mịn ít thôi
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
  const float sigma = (live ? 2.5 : here.w < 0 ? 1.5 : 4) * sqrt(max(0, noise / amount)) + 1e-5;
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
StructuredBuffer<float4> clean : register(t7); // chỉ có lúc đang chơi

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
  if (live) {
    color = clean[cell].xyz + (smoothing ? soft[cell].xyz : sumBares[cell].xyz) * sumTints[cell].xyz;
  } else if (smoothing) {
    // Hình đã làm mịn lệch khỏi hình thô nhiều hơn mức nhiễu gây ra được, nghĩa là nó đã xóa mất
    // chi tiết thật: hình trong gương, kẽ lá. Lệch càng quá mức thì trả lại càng nhiều.
    const float3 gap = sumBares[cell].xyz - soft[cell].xyz;
    const float keep = saturate(1 - 3 * noiseAt(cell) / max(1e-9, dot(gap, gap) / 3));
    // và dồn đủ lâu thì hình tự sạch, dùng hẳn hình thật
    // Chỉ cộng phần chênh do làm mịn. Lấy ánh sáng nhân lại với màu bề mặt thì sai ở chỗ một điểm
    // ảnh chứa nhiều bề mặt, vì trung bình của tích khác tích của trung bình.
    const float3 plain = color, multiplied = soft[cell].xyz * sumTints[cell].xyz;
    color -= gap * sumTints[cell].xyz * (1 - max(keep, smoothstep(64, 400, sums[cell].w)));
    // ở mép vật phép trừ này có thể quá tay thành chấm đen, nên giữ trong khoảng của hai cách tính
    color = clamp(color, min(plain, multiplied), max(plain, multiplied));
  }
  if (vignette > 0) {
    const float c = max(0, dot(normalize(rayThrough(id.x + 0.5, id.y + 0.5)), forward));
    color *= max(0, 1 - vignette * (1 - c * c * c * c));
  }
  const uint3 shown = (uint3)(saturate(float3(toDisplay(color.x), toDisplay(color.y), toDisplay(color.z))) * 255 + 0.5);
  pictureOut[cell] = shown.x | shown.y << 8 | shown.z << 16 | (guide[cell].w == 0 ? 0u : 0xFF000000u);
}
