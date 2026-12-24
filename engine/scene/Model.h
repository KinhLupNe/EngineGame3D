#ifndef MODEL_H
#define MODEL_H
#include "engine/math/Quat.h"
#include "engine/scene/Family.h"
#include "engine/scene/Material.h"
#include "engine/scene/Mesh.h"
#include "engine/scene/Roster.h"
#include <memory>
#include <string>

class Model : public Listed<Model>, public Family<Model>, public Look {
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
  // false: không đổ bóng khi vẽ kiểu thường. Cho mặt nước, vật phát sáng bay quanh... vốn chẳng che gì ai,
  // để đèn gần đó khỏi phải tính lại bóng mỗi khi nó động đậy. Dò tia thì vẫn tính theo hình thật.
  bool castsShadow = true;
  bool takesDecals = true; // false: vết dán không dính lên vật này
  // Bề mặt: gán material thì dùng nó, không thì dùng color, gloss, glow, refraction của riêng vật
  std::shared_ptr<Material> material;

  std::string name; // để nhận ra trong cửa sổ biên tập, không cần thì bỏ trống

  const Look &getLook() const { return material ? static_cast<const Look &>(*material) : *this; }

  // màu của tam giác thứ mấy, chưa nhân màu ảnh
  Color getColor(size_t triangle) const;

  // ảnh dán lên tam giác thứ mấy, nullptr là không có
  const Texture *getTexture(size_t triangle) const;

  float getRepeat() const { return material && material->texture ? material->repeat : 1; }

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
