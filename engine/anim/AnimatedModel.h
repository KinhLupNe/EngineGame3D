/**
 * @file AnimatedModel.h
 * @brief Một nhân vật đang đứng trong cảnh, biết làm các động tác có trong ModelFile
 */
#ifndef ANIMATED_MODEL_H
#define ANIMATED_MODEL_H
#include "engine/anim/ModelFile.h"
#include "engine/scene/Scene.h"
#include <map>
#include <vector>

class AnimatedModel {
private:
  // một động tác đang chạy
  struct Playing {
    int clip = -1;
    float time = 0;
    float speed = 1;
    bool loop = true;
  };

  std::shared_ptr<const ModelFile> file;
  std::vector<Model> models; // mỗi mảnh một model, lưới riêng vì bị xương kéo khác nhau

  Playing current;
  std::vector<Pose> before; // tư thế lúc đổi động tác, để pha dần sang cái mới
  float fade = 1, fadeTime = 0;

  // động tác đè lên một phần cơ thể, ví dụ vừa chạy vừa chém
  Playing over;
  std::vector<bool> overBones;
  float overWeight = 0, overFade = 0.1f;

  std::vector<Pose> pose;
  std::vector<Mat4> bones; // xương trong hệ trục của nhân vật
  std::map<int, Model> anchors; // chỉ có những xương mà game hỏi tới

  void advance(Playing &playing, float seconds) const;

  void apply(const Playing &playing, std::vector<Pose> &out) const;

  void pullMeshes();

  void placeAnchor(int bone, Model &anchor) const;

public:
  Vec3 position;
  Quat orientation;
  float scale = 1;

  explicit AnimatedModel(std::shared_ptr<const ModelFile> file);

  AnimatedModel(const AnimatedModel &) = delete;
  AnimatedModel &operator=(const AnimatedModel &) = delete;

  // cảnh giữ địa chỉ các mảnh, nên phải removeFrom trước khi hủy
  void addTo(Scene &scene);

  void removeFrom(Scene &scene);

  // Đổi động tác toàn thân, pha dần trong fadeSeconds. Đang làm đúng động tác đó rồi thì chỉ
  // đổi tốc độ chứ không làm lại từ đầu, nên gọi mỗi bước cũng được.
  void play(const std::string &clip, float fadeSeconds = 0.2f, bool loop = true, float speed = 1);

  // Làm một lần động tác này trên xương fromBone và mọi xương con của nó, phần còn lại vẫn làm
  // động tác toàn thân. Gọi lại thì làm lại từ đầu.
  void playOver(const std::string &clip, const std::string &fromBone, float speed = 1);

  // động tác toàn thân không lặp đã làm xong chưa
  bool isFinished() const;

  bool isPlayingOver() const { return over.clip >= 0; }

  // động tác đè đã làm được bao nhiêu giây, để biết lúc nào kiếm chạm mục tiêu
  float getOverTime() const { return over.time; }

  // hiện hay giấu một mảnh, ví dụ cất kiếm. Tên lấy trong ModelFile::parts.
  void showPart(const std::string &name, bool shown);

  void setVisible(bool visible);

  // phủ một vật liệu lên mọi mảnh, nullptr là trả về như cũ
  void setMaterial(const std::shared_ptr<Material> &material);

  std::vector<Model> &getParts() { return models; }

  const ModelFile &getFile() const { return *file; }

  // một mảnh, để chỉnh độ bóng, độ sáng. Vị trí và lưới thì update tự ghi đè.
  Model &getPart(const std::string &name);

  // gọi mỗi bước, sau khi đã đặt position và orientation
  void update(float seconds);

  // Một vật không có hình, luôn nằm đúng chỗ của xương. Gắn đồ vào tay thì:
  //   hammer.attachTo(knight.getBone("handslot.r"));
  Model &getBone(const std::string &name);

  // xương này đang ở đâu trong thế giới
  Vec3 getBonePosition(const std::string &name) const;
};
#endif
