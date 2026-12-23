#ifndef MODEL_H
#define MODEL_H
#include "engine/math/Quat.h"
#include "engine/scene/Family.h"
#include "engine/scene/Mesh.h"
#include "engine/scene/Roster.h"
#include <memory>

class Model : public Listed<Model>, public Family<Model> {
public:
  // Nhiều model dùng chung một lưới được, lưới tự hủy khi không còn ai dùng.
  std::shared_ptr<Mesh> mesh;
  // Ba thứ dưới đây tính theo thế giới, hoặc theo cha nếu đã attachTo
  Vec3 position;
  Vec3 rotation{0, 0, 0};
  Quat orientation; // xoay thêm sau rotation, hệ thống vật lý ghi vào đây
  Vec3 scale{1, 1, 1};
  // false: camera không thấy nhưng vẫn đổ bóng, ví dụ thân mình khi nhìn góc thứ nhất
  bool visible = true;
  float gloss = 0; // 0 là lì như đất, 1 là bóng loáng như kim loại
  float glow = 0;  // tự phát sáng, 1 là sáng hết cỡ dù ở trong bóng tối
  // Lớn hơn 0 là thủy tinh, số này là mức bẻ cong ánh sáng: nước 1.33, thủy tinh 1.5, kim cương
  // 2.4. Lúc chơi chỉ thấy trong mờ, chế độ chụp ảnh (F4) mới thấy ánh sáng gãy thật.
  float refraction = 0;
  Color color;     // dùng cho tam giác nào lưới không ghi màu riêng

  Model() = default;

  Model(std::shared_ptr<Mesh> m);
  Model(const Vec3 &pos);
  Model(const Vec3 &pos, std::shared_ptr<Mesh> m);

  // đã nhân với cha, ông, cụ
  Mat4 getWorldMatrix() const;

  Vec3 getWorldPosition() const;

  // đưa pháp tuyến từ không gian vật sang thế giới, đúng cả khi scale lệch trục
  Mat4 getNormalMatrix() const;
};
#endif
