/**
 * @file Physics.h
 * @brief Hệ thống vật lý: vật rơi, nảy, lăn, đổ, chồng lên nhau, bản lề, nhân vật đi trên dốc
 * @detail Bên dưới dùng Jolt Physics, nhưng game chỉ gọi các hàm ở đây.
 */
#ifndef PHYSICS_H
#define PHYSICS_H
#include "engine/math/Math.h"
#include "engine/math/Quat.h"
#include "engine/render/Line.h"
#include "engine/scene/Model.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

using BodyId = uint32_t;
constexpr BodyId NO_BODY = 0xFFFFFFFF;

struct ShapePart;

// Hình dùng để tính va chạm, tâm nằm ở giữa. Hình trụ và viên nhộng đứng theo trục y.
struct Shape {
  enum class Kind { BOX, SPHERE, CYLINDER, CAPSULE, MESH, HULL, COMPOUND };
  Kind kind = Kind::BOX;
  Vec3 size;
  const Mesh *mesh = nullptr;
  std::shared_ptr<const std::vector<ShapePart>> parts; // cho COMPOUND

  static Shape box(const Vec3 &size) { return {Kind::BOX, size}; }

  static Shape sphere(float radius) { return {Kind::SPHERE, Vec3(radius, 0, 0)}; }

  static Shape cylinder(float radius, float height) {
    return {Kind::CYLINDER, Vec3(radius, height, 0)};
  }

  // height tính cả hai đầu tròn
  static Shape capsule(float radius, float height) {
    return {Kind::CAPSULE, Vec3(radius, height, 0)};
  }

  // hình bất kỳ theo từng tam giác, ví dụ địa hình. Chỉ dùng cho vật đứng yên.
  static Shape triangles(const Mesh &mesh) { return {Kind::MESH, Vec3(), &mesh}; }

  // Bọc kín mọi đỉnh của lưới như bọc giấy, chỗ lõm bị lấp. Rơi, lăn được: thùng, ghế, đá tải trên mạng.
  static Shape hull(const Mesh &mesh) { return {Kind::HULL, Vec3(), &mesh}; }

  // nhiều hình dính liền thành một vật, ví dụ cái bàn là một mặt và bốn chân
  static Shape compound(std::vector<ShapePart> parts);
};

struct ShapePart {
  Shape shape;
  Vec3 position; // so với gốc của vật
  Quat orientation;
};

inline Shape Shape::compound(std::vector<ShapePart> parts) {
  return {Kind::COMPOUND, Vec3(), nullptr, std::make_shared<const std::vector<ShapePart>>(std::move(parts))};
}

enum class Motion {
  FIXED,  // đứng yên mãi: sàn, tường
  FREE,   // chịu trọng lực và va đập
  GUIDED  // game tự lái, chở và đẩy được vật khác: thang máy, cửa tự động. Dời model đã attach, hoặc
          // gọi moveTo.
};

struct BodySettings {
  Motion motion = Motion::FREE;
  float mass = 0;        // kg, 0 là tự tính theo thể tích, nặng cỡ gỗ
  float friction = 0.6f; // 0 trơn như băng, 1 rất nhám
  float bounce = 0;      // 0 không nảy, 1 nảy mãi
  float floats = 1;      // nhân với sức nổi trong nước. 1 là theo nặng nhẹ thật, 0 là cứ chìm
  std::string group;     // tên nhóm va chạm, trống là nhóm chung. Xem PhysicsWorld::setCollision
};

class PhysicsWorld {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;
  friend class Character;

public:
  // gravity tính bằng m/s mỗi giây
  explicit PhysicsWorld(const Vec3 &gravity = Vec3(0, -9.81f, 0));

  ~PhysicsWorld();

  // chạy một bước, xong thì mọi model đã gắn tự nằm đúng chỗ
  void step(float seconds);

  // ---------------- vật thể ----------------

  BodyId add(const Shape &shape, const Vec3 &position, const Quat &orientation = {},
             const BodySettings &settings = {});

  // ---------------- nhóm va chạm ----------------

  // Hai nhóm này có đụng nhau không. Chưa nói gì thì mọi nhóm đều đụng nhau, kể cả với chính nó:
  //   world.setCollision("đạn", "người chơi", false);
  // Tên trống là nhóm chung. Tối đa 32 nhóm.
  void setCollision(const std::string &a, const std::string &b, bool collide);

  bool getCollision(const std::string &a, const std::string &b) const;

  // chuyển vật sang nhóm khác
  void setGroup(BodyId body, const std::string &group);

  std::string getGroup(BodyId body) const;

  // ---------------- vùng cảm ứng ----------------

  // Vùng vô hình, không chắn gì, chỉ báo có vật đi vào hay đi ra. Bắt được vật FREE, GUIDED và
  // nhân vật, kể cả khi chúng nằm im; không bắt tường, sàn và vùng khác. Nhóm quyết định nó để ý
  // tới ai. Dời, gỡ như vật thường. Lưới tam giác thì không làm vùng được.
  BodyId addZone(const Shape &shape, const Vec3 &position, const Quat &orientation = {},
                 const std::string &group = "");

  struct ZoneEvent {
    BodyId zone, body;
    bool entered; // false là vừa đi ra. Vật bị gỡ khi đang ở trong thì cũng tính là đi ra.
  };

  // những lần ra vào trong bước vừa rồi
  const std::vector<ZoneEvent> &getZoneEvents() const;

  // những vật đang ở trong vùng này
  std::vector<BodyId> getInside(BodyId zone) const;

  // gỡ luôn các khớp nối với nó. Vật đang nằm lên nó thì thức dậy mà rơi.
  void remove(BodyId body);

  // Model đi theo vật từ giờ trở đi. Dời model bằng tay thì vật cũng dời theo ở bước sau: vật GUIDED
  // thì đi tới đó và chở theo mọi thứ đứng trên, loại khác thì nhảy cái vèo. Model bị hủy thì vật tự
  // thôi ghi vào nó.
  void attach(BodyId body, Model &model);

  // vật này còn trong thế giới không
  bool has(BodyId body) const;

  Vec3 getPosition(BodyId body) const;

  Quat getOrientation(BodyId body) const;

  Vec3 getVelocity(BodyId body) const;

  // đặt sang chỗ khác ngay, không quét qua quãng ở giữa
  void setPosition(BodyId body, const Vec3 &position, const Quat &orientation);

  Motion getMotion(BodyId body) const;

  void setVelocity(BodyId body, const Vec3 &velocity);

  // đẩy một phát, impulse = khối lượng x vận tốc muốn thêm
  void push(BodyId body, const Vec3 &impulse);

  // đẩy vào một điểm trên vật, lệch tâm thì vật xoay
  void push(BodyId body, const Vec3 &impulse, const Vec3 &point);

  // Chỉ cho vật GUIDED: đi tới đó trong đúng seconds giây rồi dừng, gọi một lần là đủ. seconds = 0 là
  // tới nơi ngay trong bước kế tiếp.
  void moveTo(BodyId body, const Vec3 &position, const Quat &orientation, float seconds);

  // ---------------- khớp nối, a = NO_BODY là nối vào thế giới ----------------

  // bản lề: b xoay quanh trục axis đi qua điểm point, như cánh cửa
  void addHinge(BodyId a, BodyId b, const Vec3 &point, const Vec3 &axis);

  // khớp cầu: b đung đưa tự do quanh point, như quả lắc
  void addBallJoint(BodyId a, BodyId b, const Vec3 &point);

  // ---------------- nước ----------------

  // Một khối nước hình hộp, mặt trên là mặt nước. Vật FREE nhẹ hơn nước thì nổi bồng bềnh, nặng hơn thì
  // chìm từ từ; nhân vật thì bơi. flow: nước chảy về đâu, m/s, cuốn đồ theo. Hình thì game tự vẽ.
  void addWater(const Vec3 &center, const Vec3 &size, const Vec3 &flow = Vec3());

  // điểm này nằm dưới mặt nước bao nhiêu mét, 0 là chỗ khô
  float getWaterDepth(const Vec3 &point) const;

  // ---------------- hỏi thế giới ----------------

  struct RayResult {
    BodyId body;
    Vec3 point, normal;
    float distance;
  };

  // direction phải dài 1, ignore là vật mà tia đi xuyên qua. as: tia coi như thuộc nhóm này nên bỏ
  // qua những nhóm không đụng nó. Tia luôn xuyên qua vùng cảm ứng.
  std::optional<RayResult> castRay(const Vec3 &origin, const Vec3 &direction, float maxDistance,
                                   BodyId ignore = NO_BODY, const std::string &as = "") const;

  // Như castRay nhưng là một quả cầu bay đi, distance là quãng đường tâm cầu đi được.
  // fixedOnly: chỉ tính tường, sàn, bỏ qua đồ vật di chuyển được.
  std::optional<RayResult> castSphere(const Vec3 &origin, const Vec3 &direction, float radius,
                                      float maxDistance, BodyId ignore = NO_BODY,
                                      bool fixedOnly = false, const std::string &as = "") const;

  struct Contact {
    BodyId a, b;
    Vec3 point;
    float speed; // hai vật lao vào nhau nhanh cỡ nào, dùng để chọn tiếng va to nhỏ
    Vec3 normal; // vuông góc với mặt chạm, đi từ b sang a
  };

  // những cú chạm mới xảy ra trong bước vừa rồi, mạnh trước nhẹ sau, không kể vùng cảm ứng
  const std::vector<Contact> &getContacts() const;

  // Cho vật ngủ ngay, hoặc gọi dậy. Màn chơi dài thì cho đồ ở xa ngủ cho nhẹ, tới gần mới gọi.
  void setAwake(BodyId body, bool awake);
  bool isAwake(BodyId body) const;

  // số vật còn đang động đậy, vật nằm yên thì gần như không tốn gì
  int getAwakeCount() const;

  // Khung va chạm của mọi vật ở gần center, để nhìn xem có khớp với hình không. Xám là đứng yên,
  // xanh lá là đang chuyển động, xanh dương là đã ngủ, vàng là do game lái, tím là vùng cảm ứng, cam là khớp nối.
  //   if (engine.debug) engine.render.setDebugLines(physics->debugLines(camera.pos, 30));
  std::vector<Line> debugLines(const Vec3 &center, float radius) const;
};

// Nhân vật do người chơi điều khiển: không ngã, leo được bậc thấp và dốc vừa,
// đẩy được đồ vật. Phải bị hủy trước PhysicsWorld.
class Character {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  struct Settings {
    float radius = 0.3f;
    float height = 1.8f;
    float mass = 70;
    float maxSlope = 0.87f;  // dốc hơn góc này (radian) thì trượt xuống, mặc định 50 độ
    float stepHeight = 0.4f; // bậc cao tới đây thì tự bước lên
    float strength = 200;    // đẩy đồ vật mạnh cỡ nào, tính bằng newton
    std::string group;       // nhóm va chạm, trống là nhóm chung
  };

  // position là điểm giữa hai bàn chân
  Character(PhysicsWorld &world, const Vec3 &position, const Settings &settings);

  Character(PhysicsWorld &world, const Vec3 &position) : Character(world, position, Settings()) {}

  ~Character();

  // walk: vận tốc muốn đi, chỉ tính x và z. jump: vận tốc bật lên, 0 là không nhảy.
  // Trọng lực được tính sẵn bên trong.
  void move(const Vec3 &walk, float jump, float seconds);

  void teleport(const Vec3 &position);

  // Đổi ngay tốc độ lên xuống, kể cả khi đang ở trên không: nhảy lần hai, bệ nhún, bị hất tung. Nhả nút
  // nhảy sớm thì gọi với số nhỏ hơn để nhảy thấp.
  void launch(float rise);

  Vec3 getPosition() const;

  // Vận tốc thật của bước vừa rồi: đẩy vào tường thì là 0, đứng trên bệ đang chạy thì là của bệ.
  Vec3 getVelocity() const;

  // mặt đang đứng chạy nhanh cỡ nào, không đứng trên gì thì là 0. Lấy getVelocity trừ đi thì ra tốc độ
  // bước chân.
  Vec3 getGroundVelocity() const;

  bool isOnGround() const;

  // Nước ngập tới ngực thì tự bơi: nổi lên mặt nước, move với jump lớn hơn 0 thì ngoi lên nhanh hơn.
  // Bơi thẳng vào bờ thì tự trèo lên, miễn bờ không cao hơn mặt nước quá nửa mét.
  bool isSwimming() const;

  // thân của nhân vật trong thế giới, đưa vào castRay để tia không trúng chính mình
  BodyId getBody() const;
};
#endif
