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
public:
  // một động tác trong playMix: at là con số mà tại đó chỉ thấy động tác này
  struct MixPoint {
    std::string clip;
    float at;

    bool operator==(const MixPoint &) const = default;
  };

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

  // Đang trộn theo playMix. phase: đi được bao nhiêu phần của một vòng, chung cho mọi động tác,
  // nên chân trái của "đi" luôn khớp chân trái của "chạy".
  std::vector<MixPoint> mix;
  std::vector<int> mixClips;
  float mixValue = 0, phase = 0;

  std::vector<std::vector<ModelFile::Mark>> ownMarks; // mốc do code đặt, theo từng động tác
  std::vector<std::string> passed;
  int version = 0; // của file, khác thì file vừa được nạp lại
  std::vector<std::string> clipNames, partNames, boneNames; // tên cũ, để tìm lại sau khi nạp lại
  std::vector<Look> fileLooks; // mặt ngoài như trong file, khác đi là do game chỉnh
  Scene *shownIn = nullptr; // để nạp lại file thì thay hình trong đúng cảnh đó

  // động tác đè lên một phần cơ thể, ví dụ vừa chạy vừa chém
  Playing over;
  std::vector<bool> overBones;
  float overWeight = 0, overFade = 0.1f;
  bool overLeaving = false; // stopOver đã được gọi
  // Vừa đổi sang động tác đè khác, hay làm lại từ đầu: pha từ tư thế đang thấy cho khỏi giật
  std::vector<Pose> overBefore;
  std::vector<bool> overMoved;
  float overBlend = 1;

  std::vector<Pose> pose;
  std::vector<Mat4> bones; // xương trong hệ trục của nhân vật
  std::vector<Mat4> pulled; // xương lúc kéo lưới lần trước, y nguyên thì khỏi kéo lại
  std::map<int, Model> anchors; // chỉ có những xương mà game hỏi tới
  std::vector<std::map<int, Model>::node_type> lost; // xương mất sau khi nạp lại file

  void advance(Playing &playing, float seconds);

  // các mốc của động tác nằm từ from tới to, wrapped là đã qua cuối và vòng lại đầu
  void pass(int clip, float from, float to, bool wrapped, bool atEnd);

  void advanceMix(float seconds);

  // file vừa được nạp lại: lấy hình mới, giữ nguyên chỗ đứng và động tác đang làm
  void rebuild();

  void apply(int clip, float time, std::vector<Pose> &out) const;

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

  // Làm một lần từ đầu, kể cả khi đang làm hay vừa làm xong đúng động tác này, ví dụ trúng đòn liên
  // tiếp. speed âm thì làm ngược từ cuối về.
  void replay(const std::string &clip, float fadeSeconds = 0.1f, float speed = 1);

  // Làm một lần động tác này trên xương fromBone và mọi xương con của nó, phần còn lại vẫn làm
  // động tác toàn thân. Gọi lại thì làm lại từ đầu. loop: giữ mãi tới khi gọi stopOver, ví dụ giơ khiên.
  void playOver(const std::string &clip, const std::string &fromBone, float speed = 1, bool loop = false);

  // nhả động tác đè, về lại động tác toàn thân
  void stopOver(float fadeSeconds = 0.2f);

  // Trộn các động tác theo một con số, ví dụ đứng, đi, chạy theo tốc độ:
  //   knight.playMix({{"Idle", 0}, {"Walk", 1.5f}, {"Run", 4}}, speed);
  // Gọi mỗi bước với số mới. at phải tăng dần. Nhịp của các động tác được kéo cho khớp nhau, nên
  // chúng phải bắt đầu bằng cùng một chân. Số vượt quá mức cuối thì động tác cuối chạy nhanh lên.
  void playMix(const std::vector<MixPoint> &points, float value, float fadeSeconds = 0.2f);

  // ---------------- mốc: báo cho game đúng lúc ----------------

  // Đánh dấu một lúc trong động tác, tính bằng giây. Mốc đặt trong cửa sổ biên tập thì có sẵn rồi.
  void addMark(const std::string &clip, float time, const std::string &name);

  // Những mốc vừa đi qua trong lần update gần nhất, cả động tác toàn thân lẫn động tác đè
  const std::vector<std::string> &getMarks() const { return passed; }

  bool passedMark(const std::string &name) const;

  // đứng đúng tư thế của động tác này ở giây thứ time, để xem từng khung
  void showAt(const std::string &clip, float time);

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
