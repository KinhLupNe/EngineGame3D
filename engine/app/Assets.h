/**
 * @file Assets.h
 * @brief Kho tài nguyên: mỗi file chỉ đọc một lần rồi mọi nơi dùng chung
 * @detail Kho không giữ hộ. Còn ai dùng thì còn trong bộ nhớ, không ai dùng nữa thì tự giải phóng,
 * lần sau hỏi lại sẽ đọc lại. Tên file tính từ thư mục assets nằm cạnh file chạy.
 * Thiếu file hay file hỏng thì ném std::runtime_error.
 */
#ifndef ASSETS_H
#define ASSETS_H
#include "engine/anim/ModelFile.h"
#include "engine/audio/Audio.h"
#include "engine/draw/Font.h"
#include "engine/draw/Image.h"
#include <functional>
#include <map>
#include <vector>

class Assets {
private:
  std::filesystem::path folder;
  using Time = std::filesystem::file_time_type;

  struct Slot {
    std::weak_ptr<const void> item;
    // đọc lại từ file rồi ghi đè lên đúng chỗ cũ, nên mọi nơi đang dùng đều thấy bản mới
    std::function<void(const void *old)> reload;
  };
  // một file đang theo dõi. Chờ giờ sửa đứng yên qua hai lần xem rồi mới đọc, kẻo phần mềm vẽ
  // còn đang ghi dở.
  struct Watched {
    std::filesystem::path path;
    Time known{}, last{};
    // Một ảnh có thể vừa dán lên vật vừa vẽ lên màn hình, cả hai cùng phải đổi
    std::map<std::string, std::function<void()>> users;
  };

  std::map<std::string, Slot> kept;
  std::map<std::string, Watched> watched;
  Audio *audio = nullptr;
  int reloads = 0;

  template <typename T, typename Load>
  std::shared_ptr<const T> find(const std::string &key, const std::vector<std::filesystem::path> &files, Load load);

public:
  Assets();

  explicit Assets(std::filesystem::path folder);

  // .glb, .gltf
  std::shared_ptr<const ModelFile> model(const std::string &name);

  // ảnh dán lên vật, gán thẳng vào Mesh::textures
  std::shared_ptr<const std::vector<Texture>> texture(const std::string &name);

  // ảnh vẽ lên màn hình
  std::shared_ptr<const Image> image(const std::string &name);

  // .wav, .mp3, .flac
  std::shared_ptr<const Sound> sound(const std::string &name);

  // trong assets không có thì lấy phông của Windows, ví dụ font("tahoma.ttf", 11)
  std::shared_ptr<const Font> font(const std::string &name, float size);

  // ---------------- sửa file là thấy ngay ----------------

  // Engine tự gọi mỗi nửa giây: file nào vừa đổi thì nạp lại tại chỗ. Ảnh, mô hình, tiếng, vật liệu,
  // vật mẫu đều được. File hỏng thì ghi lỗi và giữ bản cũ.
  void refresh();

  // Theo dõi thêm một file, đổi thì gọi changed. Gọi lại cùng user thì thay hàm cũ.
  void watch(const std::filesystem::path &path, const std::string &user, std::function<void()> changed);

  // nạp lại mô hình này ngay, khỏi chờ
  void reload(const std::string &model);

  // chính mình vừa ghi file này, đừng nạp lại
  void noteSaved(const std::filesystem::path &path);

  // Tiếng đang phát ở luồng khác, nên nạp lại tiếng phải nhờ nó dừng tay một chút
  void setAudio(Audio *audio) { this->audio = audio; }

  // đã nạp lại bao nhiêu lần
  int getReloadCount() const { return reloads; }

  // đường dẫn đầy đủ, cho thứ không đi qua kho như nhạc nền
  std::filesystem::path path(const std::string &name) const { return folder / name; }
};
#endif
