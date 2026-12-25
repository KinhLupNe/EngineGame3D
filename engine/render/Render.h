/**
 * @file Render.h
 * @brief Vẽ cả cảnh vào FrameBuffer. Hiện lên đâu là việc của Display.
 * @detail Ba lượt: bóng đổ (nhìn từ mặt trời) -> bề mặt (điểm nào thấy mặt nào) ->
 * chiếu sáng. Chiếu sáng để sau cùng nên không tốn công cho chỗ bị che.
 */
#ifndef RENDER_H
#define RENDER_H
#include "engine/render/Bloom.h"
#include "engine/render/BounceLight.h"
#include "engine/render/FragmentShader.h"
#include "engine/render/FrameBuffer.h"
#include "engine/render/GpuTracer.h"
#include "engine/render/LampShadow.h"
#include "engine/render/Line.h"
#include "engine/render/PathTracer.h"
#include "engine/render/Pipeline.h"
#include "engine/render/Rasterization.h"
#include "engine/render/Reflector.h"
#include "engine/render/ShadowMap.h"
#include "engine/render/Sky.h"
#include "engine/render/SkyLight.h"
#include "engine/scene/Scene.h"
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

class Render {
private:
  // một tam giác nhìn thấy được trong khung này
  struct Face {
    Vec3 normal;
    Color color;
    const Model *model;
    uint32_t firstIndex;   // ba góc nằm ở đâu trong model->mesh->indices
    uint32_t firstNormal;  // pháp tuyến của lưới này bắt đầu ở đâu trong normals
    const Texture *texture; // nullptr là màu trơn
    float texelsPerUnit;    // một đơn vị trong thế giới trải trên bao nhiêu điểm của ảnh
    Vec3 imageRight, imageUp; // chiều của ảnh trên mặt này, chỉ có khi ảnh gồ ghề
  };

  // thứ nằm gần camera nhất tại một điểm ảnh
  struct Surface {
    float depth;
    uint32_t face; // số thứ tự trong faces
    float b, c;    // vị trí trong tam giác, xem ClipVertex
  };

  // tam giác trong suốt để dành, vẽ sau cùng từ xa tới gần
  struct Translucent {
    float distance;
    uint32_t face;
    ClipPolygon polygon;
    Tile area; // vùng màn hình nó chạm tới
    // 1/khoảng cách tại điểm ảnh (x, y) là a x + b y + c, nằm trong khoảng low tới high. Tấm kính hay mặt
    // hồ lớn thì mỗi chỗ xa gần một khác, phải biết để xếp thứ tự.
    float a, b, c, low, high;

    float distanceNear(float x, float y) const { return 1 / std::clamp(a * x + b * y + c, low, high); }
  };

  // Hình đã tô, để mặt gương, thủy tinh, mặt nước lấy lại mà soi. Chỉ soi được thứ đang nằm trong khung hình.
  struct Seen {
    std::vector<Vec3> light;
    std::vector<float> distance; // tính theo hướng nhìn thẳng, trời thì rất xa
  };

  // Lượng ánh sáng thật ở một điểm ảnh, chưa đổi ra màu màn hình. level: độ sáng cho chế độ ký tự, 0 là trời
  struct Glow {
    Vec3 light;
    float level;
  };

  // camera đã tính sẵn, để từ một điểm ảnh lần ngược ra vị trí trong thế giới
  struct View {
    Vec3 position, forward, right, up;
    float halfWidth, halfHeight;
    float zNear, zFar;
    float pixelSize; // một điểm ảnh rộng bao nhiêu ở khoảng cách 1
    int width, height;
    Mat4 viewport;

    // hướng nhìn qua tâm điểm ảnh, dài đúng 1 theo hướng nhìn thẳng
    Vec3 rayAt(int x, int y) const;
  };

  // model đã đặt vào thế giới, dùng chung cho bóng của mặt trời và của mọi đèn
  struct Posed {
    const Model *model;
    uint32_t firstVertex;   // đỉnh của nó bắt đầu ở đâu trong worldVertices
    uint32_t firstTriangle; // tam giác của nó bắt đầu từ số mấy trong cả cảnh
    Vec3 center;            // quả cầu bao quanh
    float radius;
    bool seen;  // có thể nằm trong khung hình
    bool casts; // có thể đổ bóng vào chỗ đang xét, nên cần tọa độ thế giới
    uint64_t stamp = 0, shape = 0; // xem stampModels
    bool still = false;            // đứng yên đã mấy khung, xem watchModels
  };

  // Một phần tam giác của một model. Chia nhỏ để các nhân CPU làm đều nhau.
  struct Batch {
    uint32_t item; // số thứ tự trong posed
    uint32_t firstIndex, lastIndex;
  };

  // tam giác đã cắt xong, chờ tô
  struct ScreenTriangle {
    ScreenPoint points[3];
    float inverseW[3];
    float b[3], c[3]; // vị trí trong tam giác gốc, đã chia cho w
    uint32_t face;
    Tile area; // vùng màn hình nó chạm tới
  };

  // kết quả của một Batch, nối lại đúng thứ tự thì y như làm tuần tự
  struct BatchResult {
    std::vector<Face> faces;
    std::vector<ScreenTriangle> triangles;
    std::vector<Translucent> translucents;
    uint32_t firstFace = 0;
    Tile area; // vùng mà cả nhóm chạm tới, ô nào không liên quan thì bỏ qua cả nhóm
  };

  struct SunTriangle {
    ScreenPoint points[3];
    uint32_t triangle;
    Tile area;
    const Texture *texture;
    const Vec2 *uv;
  };

  struct SunResult {
    std::vector<SunTriangle> triangles;
    Tile area;
  };

  struct Lamp {
    const PointLight *light;
    const LampShadow *shadow; // nullptr là không đổ bóng
  };

  // một hạt đã tính ra chỗ trên màn hình
  struct Sprite {
    Vec3 position;
    float distance, x, y, radius; // radius tính bằng điểm ảnh
    float size;                   // bán kính thật trong thế giới
    float alpha, glow;
    Vec3 color; // lượng ánh sáng thật
    bool additive;
  };

  Scene scene;
  FrameBuffer frameBuffer;
  FragmentShader shader;
  std::optional<ShadowMap> shadow = ShadowMap(1024, 24.0f);

  // Bóng của những thứ đứng yên, giữ từ khung này sang khung khác, xem drawKeptShadow. Nắng một lớp, mỗi hướng
  // của bầu trời một lớp.
  struct StillShadow {
    struct Item {
      uint64_t shape = 0;
      Vec3 center; // lúc được vẽ vào
      float radius = 0;
      uint32_t base = 0;  // tam giác của nó trong lớp này bắt đầu từ số mấy
      uint32_t posed = 0; // số thứ tự trong posed ở lần vẽ gần nhất
      uint64_t turn = 0;  // lần vẽ gần nhất còn thấy nó
    };
    std::optional<ShadowMap> map; // trống là hướng đang đổi, chưa giữ gì
    Vec3 toSun;
    std::unordered_map<const Model *, Item> items;
    std::vector<std::pair<uint32_t, const Model *>> owners; // (base, vật), base tăng dần
    uint32_t triangles = 0;
    uint64_t turn = 0;
  };
  StillShadow stillSun;
  std::array<StillShadow, SkyLight::WAYS> stillSky;
  struct Watched {
    uint64_t shape = 0;
    int calm = 0; // đã đứng yên mấy khung liền
    uint64_t frame = 0;
  };
  std::unordered_map<const Model *, Watched> watched;
  uint64_t watchFrame = 0;
  static constexpr uint32_t STILL = 0x80000000u; // đánh dấu số tam giác thuộc lớp đứng yên
  Sky sky;
  float fogStart = 0, fogEnd = 0; // bằng nhau là không có sương
  std::function<bool(const Vec3 &from, const Vec3 &to)> lightBlocker;

  // dùng lại giữa các khung, khỏi xin bộ nhớ mới
  std::vector<Surface> surfaces;
  std::vector<Glow> glows;
  Seen seen;
  bool canReflect = false; // seen đang dùng được
  std::unique_ptr<Reflector> reflector; // có gương thật trong cảnh thì mới tạo
  std::vector<Lamp> litLamps;           // mọi đèn đang bật, cho cảnh soi trong gương
  bool mirrorReady = false, mirrorStale = true; // stale: khung này phải cập nhật cây cho gương
  std::vector<Face> faces;
  std::vector<Vec4> clipPositions;
  std::vector<Vec3> normals;
  std::vector<Translucent> translucents;
  // Màn hình chia thành ô TILE x TILE điểm, mỗi ô nhớ những đèn soi tới nó.
  // Nhờ vậy cảnh có trăm ngọn đuốc thì mỗi điểm cũng chỉ xét vài ngọn gần nhất.
  static const int TILE = 16;
  std::vector<std::vector<Lamp>> tileLights;
  std::vector<DecalBox> decals;
  std::vector<std::vector<uint16_t>> tileDecals; // số thứ tự trong decals
  std::vector<LampShadow> lampShadows;
  std::vector<Posed> posed;
  std::vector<Batch> batches;
  std::vector<BatchResult> results;
  std::vector<SunResult> sunResults;
  std::vector<Vec3> worldVertices;

  float bounceStrength = 0;
  BounceLight bounce;
  std::vector<LitPatch> patches;
  std::vector<BounceLight::Source> bounceSources;
  std::vector<Line> lines, debugLines;
  std::vector<Sprite> sprites;
  std::optional<PathTracer> photo; // đang chụp ảnh bằng cách dò tia

  // dò tia ngay trong lúc chơi
  struct Live {
    GpuWorld world;
    std::unique_ptr<GpuTracer> tracer;
  };
  std::unique_ptr<Live> live;
  bool liveSmooth = true;
  int liveSamples = 0;
  bool shadowReady = false; // khung này có vẽ bóng nắng không

  // sương mỏng để thấy luồng sáng, tính ở nửa độ phân giải rồi phóng lên
  struct MistCell {
    Vec3 light;     // ánh sáng sương hắt về phía mắt
    float through;  // phần ánh sáng phía sau còn lọt qua
    float distance; // tới mặt vật
  };
  // phần trời nhìn thấy được, tính ở nửa độ phân giải
  struct OpenCell {
    float open;
    float distance;
    Vec3 normal;
  };
  std::optional<SkyLight> skyLight;
  bool occlusion = true;
  std::vector<int> skyWays; // những hướng vẽ lại trong khung này
  std::vector<OpenCell> openCells;
  Vec3 sunLight;            // nắng, lượng ánh sáng thật

  // không khí: sương đọng dưới thấp, và nắng nhuộm vào màn sương ở phía mặt trời
  float lowFogBase = 0, lowFogThick = 1, lowFogDensity = 0, sunHaze = 0;
  void drawAir(const View &view);

  float rushStrength = 0, streakStrength = 0, vividness = 1, punch = 1;
  std::vector<Vec3> rushed;
  void rush();

  float bloomStrength = 0, bloomThreshold = 1;
  Bloom bloom;
  float eyeDarkest = 1, eyeBrightest = 1; // bằng nhau và bằng 1 là mắt không tự chỉnh
  float exposure = 1, untilSeen = -1;     // untilSeen: bao nhiêu giây trong game đã trôi từ khung trước, âm là vừa vào cảnh
  void adaptEye();

  float mist = 0;
  float letterContrast = 0, letterOutline = 0;
  std::vector<float> levels, wideLevels; // độ sáng từng điểm, và trung bình cả vùng quanh nó

  // kiểu ký tự: viền tối quanh vật đứng trước, rồi tăng chênh lệch sáng tối trong từng vùng
  void outlineShapes(const View &view);

  void clarify();

  bool matters = false;
  std::vector<MistCell> mistCells, mistSoft;
  std::vector<float> glassDepth; // độ sâu tới mặt kính gần nhất, trống là không cần tới

  // tìm chỗ đứng và quả cầu bao quanh của mọi model, vật nào không cần tới thì bỏ sớm
  void poseModels(const View &view);

  void makeBatches(bool Posed::*wanted);

  // vẽ mọi vật chắn sáng vào một bản đồ bóng
  void drawShadow(ShadowMap &map);

  // Vẽ những vật này vào các vùng này của bản đồ. numberOf(vật thứ mấy) là số của tam giác đầu tiên của nó.
  template <typename Number>
  void drawBlockers(ShadowMap &map, const std::vector<uint32_t> &items, const std::vector<Tile> &areas, Number numberOf);

  // Như drawShadow, nhưng thứ gì đứng yên thì chỉ vẽ một lần rồi giữ lại, camera đi thì trượt theo
  void drawKeptShadow(ShadowMap &map, StillShadow &kept);

  // vật nào đứng yên, vật nào đang động đậy
  void watchModels();

  // mỗi chỗ trên màn hình thấy bao nhiêu phần trời
  void measureSky(const View &view);

  float openAt(int x, int y, float distance, const Vec3 &normal) const;

  // chép hình đang có vào seen
  void remember(const View &view);

  // Từ position nhìn theo way thì thấy gì trong seen. sure: chắc tới đâu, 0 là chỗ đó không có trong khung hình.
  // straight: khỏi dò xem vướng gì, cứ lấy cảnh ở xa, cho tia đi xuyên thủy tinh.
  Vec3 lookFrom(const Vec3 &position, const Vec3 &way, const View &view, bool straight, float &sure) const;

  void prepareMirrors();

  // Dò tia từ mặt gương thật, thấy gương khác thì soi tiếp, nhiều nhất là bounces lần
  Vec3 castMirror(Vec3 position, Vec3 way, int bounces, const View &view) const;

  // cảnh xung quanh ở hướng này khi không soi được gì: trời, và phần dưới chân trời lấy áng chừng
  Vec3 surroundings(const Vec3 &way, float gloss) const;

  // màu cuối cùng: từ ánh sáng thật ra màu màn hình
  void finish();

  // gọi draw(a, b, c, số thứ tự tam giác, ảnh đục lỗ hoặc nullptr, uv) cho mọi tam giác chắn sáng
  template <typename Draw>
  void eachBlocker(const Posed &item, size_t firstIndex, size_t lastIndex, Draw draw) const;

  void updateBounce(const View &view);

  void drawSurfaces(const View &view);

  void drawTile(const Tile &tile, const View &view);

  void prepareBatch(const Batch &batch, const View &view, BatchResult &result) const;

  // Kính, nước, khói, lửa: vẽ chung một lượt từ xa tới gần. glass: có vẽ kính không, lúc dò tia thì kính đã
  // nằm trong hình rồi, chỉ còn các tấm trong mờ.
  void drawLayers(const View &view, bool glass);

  // ánh sáng rơi vào một điểm từ mọi phía, cho thứ không có mặt phẳng như khói
  Vec3 lightAround(const Vec3 &position) const;

  // tính chỗ đứng trên màn hình và ánh sáng của mọi hạt
  void prepareSprites(const View &view);

  void drawSprite(const Sprite &sprite, const View &view, const Tile &tile);

  // hình đã dò tia xong thành nền để vẽ thêm lên
  template <typename Tracer> void takeTraced(const Tracer &tracer, const View &view);

  void drawPhoto(const View &view);

  // gửi cảnh cho card rồi về ngay, card làm trong lúc CPU lo phần còn lại
  bool startLive();

  void drawLive(const View &view);

  void drawLines(const std::vector<Line> &lines, const View &view);

  View makeView() const;

  void assignLights(const View &view, bool traced);

  void stampModels();

  void markMatters(const View &view);

  void assignDecals(const View &view);

  // quả cầu này phủ lên những ô màn hình nào, trả về false nếu không ô nào
  bool tilesOf(const Vec3 &center, float radius, const View &view, Tile &tiles) const;

  // Luồng sáng xuyên sương, xem Mist.cpp. lightMist chỉ cần độ sâu, drawMist phủ kết quả lên hình.
  void lightMist(const View &view);

  void drawMist(const View &view);

  // Lúc dò tia, kính đã nằm sẵn trong hình, nên sương chỉ được phủ từ mắt tới mặt kính
  void measureGlass(const View &view);

  float lengthAt(int x, int y, const View &view) const;

  // gọi draw(x, y, surface) cho mọi điểm của đa giác nằm trong tile
  template <typename Draw>
  void rasterizePolygon(const ClipPolygon &polygon, uint32_t face, const View &view, const Tile &tile, Draw draw);

  // khoảng cách tính theo hướng nhìn thẳng
  static float distanceAt(float depth, const View &view);

  static ScreenPoint toScreen(const View &view, const Vec4 &position);

  // màu của ảnh dán tại điểm này, slant là độ nghiêng của mặt: 1 là nhìn thẳng, 0 là nhìn ngang
  static const Texel &texelAt(const Face &face, const Surface &surface, float distance,
                              float slant, const View &view);

  // như texelAt cộng slopeAt, cho ảnh đã setSoft
  static Texel softAt(const Face &face, const Surface &surface, float distance, float slant, const View &view, float &tiltRight, float &tiltUp);

  // chỗ này của ảnh nghiêng về đâu, chọn bản thu nhỏ y như texelAt
  static Slope slopeAt(const Face &face, const Surface &surface, float distance, float slant, const View &view);

  // ánh sáng tới mắt, alpha cho biết đục tới đâu. isGlass: đang tô một lớp kính
  Glow shade(int x, int y, const Surface &surface, const View &view, bool isGlass, float &alpha) const;

  // vật nằm trong quả cầu này có thể lọt vào khung hình không
  static bool isInView(const Vec3 &center, float radius, const View &view);

public:
  Render() = default;

  Render(int width, int height)
    : frameBuffer(width, height), surfaces(static_cast<size_t>(width) * height), glows(surfaces.size()) {
  }

  // đổi độ phân giải, cảnh và đèn giữ nguyên
  void resize(int width, int height) {
    frameBuffer = FrameBuffer(width, height);
    surfaces.resize(static_cast<size_t>(width) * height);
    glows.resize(surfaces.size());
  }

  // Vẽ cảnh hiện tại vào khung hình. plain: vẽ kiểu thường dù đang bật dò tia, cho những góc nhìn
  // phụ, vì bộ khử nhiễu chỉ theo được một góc nhìn.
  void drawFrame(bool plain = false);

  // Ghi thêm chất của từng điểm ảnh vào khung hình, cho terminal vẽ bằng ký tự. Không ai cần thì đừng bật.
  void setMatters(bool on) { matters = on; }

  // đang có terminal vẽ bằng ký tự: game nên bớt sương, bớt những thứ mờ mờ
  bool drawsLetters() const { return matters; }

  // Dò tia ngay trong lúc chơi: gương, thủy tinh, bóng mềm, sáng hắt thật. Cần card màn hình, không
  // có thì trả về false và vẫn vẽ kiểu thường.
  bool setLive(bool on);

  bool isLive() const { return live != nullptr; }

  void setLiveSmooth(bool smooth) { liveSmooth = smooth; }

  // Mỗi điểm đúng chừng này tia mỗi khung, mặc kệ card chạy bao lâu, để xuất phim. 0 là tự chỉnh cho mượt.
  void setLiveSamples(int samples) { liveSamples = samples; }

  // đang dò tia thì mỗi điểm bao nhiêu tia mỗi khung, và card mất mấy ms
  const GpuTracer *getLiveTracer() const { return live ? live->tracer.get() : nullptr; }

  // Từ giờ vẽ bằng cách dò tia, camera đứng yên càng lâu thì hình càng sạch. Trong lúc đó vật và
  // đèn phải đứng yên và không được hủy, đổi gì thì gọi lại startPhoto.
  void startPhoto(bool useGpu = true);

  void stopPhoto() { photo.reset(); }

  // để chỉnh ống kính và hỏi số lượt, nullptr nếu không ở chế độ này
  PathTracer *getPhoto() { return photo ? &*photo : nullptr; }

  // size: độ mịn của bóng, radius: bóng có trong bán kính bao nhiêu quanh camera
  void setShadows(int size, float radius) {
    shadow.emplace(size, radius);
    stillSun.map.reset();
  }

  void disableShadows() { shadow.reset(); }

  // Ánh sáng nền có bị che không: trong nhà tối, gầm bàn sẫm. Tắt thì chỗ nào cũng nhận đủ ánh trời.
  void setSkyOcclusion(bool on) {
    occlusion = on;
    if (!on)
      skyLight.reset();
  }

  // Ánh sáng hắt giữa các vật. 1 là đúng vật lý, 0 là tắt. Nguồn hắt là mọi chỗ có nắng và
  // chỗ được chiếu bởi các đèn có bật đổ bóng.
  void setBounce(float strength) {
    bounceStrength = strength;
    bounce = BounceLight();
  }

  // ---------setter, getter----------------
  Scene &getScene() { return scene; }

  FragmentShader &getShader() { return shader; }

  const FrameBuffer &getFrameBuffer() const { return frameBuffer; }

  // để vẽ chữ và ảnh đè lên, xem Canvas
  FrameBuffer &getFrameBuffer() { return frameBuffer; }

  // trời một màu, không có mặt trời
  void setBackground(const Color &color) {
    sky = Sky();
    sky.horizon = sky.zenith = color;
  }

  void setSky(const Sky &sky) { this->sky = sky; }

  const Sky &getSky() const { return sky; }

  // vật mờ dần vào màu trời, từ khoảng cách start tới end thì mất hẳn
  void setFog(float start, float end) {
    fogStart = start;
    fogEnd = end;
  }

  // Sương mỏng trong không khí: thấy được tia nắng qua khe cửa, luồng đèn pin, quầng sáng quanh đèn.
  // 0 là không có, 0,3 là nhìn rõ luồng sáng, 1 là dày. Bóng cắt đúng chỗ với đèn có bật đổ bóng.
  void setMist(float amount) { mist = (std::max)(0.0f, amount); }

  float getMist() const { return mist; }

  // Chỉ có tác dụng khi terminal đang vẽ bằng ký tự. Chữ chỉ có chừng mười mức mực nên cảnh nhiều sương hay
  // cùng một tông màu thì bệt lại. contrast: chỗ sáng chỗ tối gần nhau tách ra rõ cỡ nào. outline: viền tối quanh
  // vật đứng trước đậm cỡ nào. Cả hai từ 0 (tắt) tới 1.
  void setLetterClarity(float contrast, float outline) {
    letterContrast = contrast;
    letterOutline = outline;
  }

  // Sương đọng dưới thấp: thung lũng, mặt hồ. Đặc nhất từ độ cao base trở xuống, lên cao thêm thick mét thì còn
  // chừng một phần ba. density: mỗi mét đường nhìn che bao nhiêu, 0,01 là vừa, 0 là tắt.
  void setLowFog(float base, float thick, float density) {
    lowFogBase = base;
    lowFogThick = (std::max)(0.1f, thick);
    lowFogDensity = density;
  }

  // Nhìn về phía mặt trời thì sương ngả màu nắng. 0 là tắt, 1 là rực.
  void setSunHaze(float amount) { sunHaze = amount; }

  // Chỉnh màu cả hình: vivid lớn hơn 1 là màu tươi hơn, contrast lớn hơn 1 là chỗ sáng chỗ tối cách nhau xa hơn
  void setGrade(float vivid, float contrast) {
    vividness = vivid;
    punch = contrast;
  }

  // Lao nhanh: mép hình nhòe ra theo hướng chạy, giữa hình vẫn nét. 0 là đứng yên, 1 là hết cỡ.
  void setRush(float amount) { rushStrength = std::clamp(amount, 0.0f, 1.0f); }

  // Đèn chói kéo thành vệt ngang như ống kính phim. 0 là tắt.
  void setStreaks(float amount) { streakStrength = (std::max)(0.0f, amount); }

  // Quầng sáng quanh đèn, lửa, đốm loáng, mặt trời. strength 0 là tắt, 0,5 là rõ, 1 là mơ màng.
  // threshold: sáng cỡ nào mới tỏa, 1 là trắng hết cỡ.
  void setBloom(float strength, float threshold = 0.9f) {
    bloomStrength = (std::max)(0.0f, strength);
    bloomThreshold = threshold;
  }

  // Mắt quen dần: ở chỗ tối lâu thì thấy rõ hơn, bước ra nắng thì chói rồi dịu lại. Hình được nhân sáng trong
  // khoảng từ darkest tới brightest lần. Để cả hai bằng 1 là tắt.
  void setEyeAdaptation(float darkest, float brightest) {
    eyeDarkest = darkest;
    eyeBrightest = brightest;
    exposure = std::clamp(exposure, darkest, brightest);
  }

  // Cắt cảnh, dịch chuyển: mắt quen ngay với chỗ mới, khỏi chờ
  void resetEye() { untilSeen = -1; }

  float getExposure() const { return exposure; }

  // engine tự gọi mỗi bước, để mắt quen nhanh chậm theo giờ trong game chứ không theo số khung hình
  void passTime(float seconds) {
    if (untilSeen >= 0)
      untilSeen += seconds;
  }

  // các đoạn thẳng vẽ đè lên cảnh, giữ nguyên tới lần gọi sau
  void setLines(std::vector<Line> lines) { this->lines = std::move(lines); }

  // như setLines nhưng để riêng cho việc soi lỗi, không đụng tới nét vẽ của game
  void setDebugLines(std::vector<Line> lines) { debugLines = std::move(lines); }

  // Hàm trả về true nếu giữa hai điểm có vật cản. Có nó thì ánh đuốc không xuyên tường.
  // Chỉ dùng cho đèn không bật đổ bóng. Hàm bị gọi từ nhiều luồng cùng lúc.
  void setLightBlocker(std::function<bool(const Vec3 &from, const Vec3 &to)> blocker) {
    lightBlocker = std::move(blocker);
  }
};
#endif
