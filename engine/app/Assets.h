/**
 * @file Assets.h
 * @brief Kho tài nguyên: mỗi file chỉ đọc một lần rồi mọi nơi dùng chung
 * @detail Kho giữ hộ tới khi sang màn: Engine::change dựng xong màn mới thì thứ gì không ai dùng mới bị
 * bỏ, thứ cả hai màn cùng dùng thì khỏi đọc lại. Nên cứ hỏi thẳng lúc cần, ví dụ
 * playAt(engine.assets.sound("boom.wav"), ...). Tên file tính từ thư mục assets nằm cạnh file chạy.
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
    std::shared_ptr<const void> item;
    // đọc lại từ file rồi ghi đè lên đúng chỗ cũ, nên mọi nơi đang dùng đều thấy bản mới
    std::function<void()> reload;
  };
  struct User {
    std::function<void()> changed;
    bool always; // không thì sang màn là thôi theo dõi
  };
  // một file đang theo dõi. Chờ giờ sửa đứng yên qua hai lần xem rồi mới đọc, kẻo phần mềm vẽ
  // còn đang ghi dở.
  struct Watched {
    std::filesystem::path path;
    Time known{}, last{};
    // Một ảnh có thể vừa dán lên vật vừa vẽ lên màn hình, cả hai cùng phải đổi
    std::map<std::string, User> users;
  };

  std::map<std::string, Slot> kept;
  std::map<std::string, Watched> watched;
  Audio *audio = nullptr;
  int reloads = 0;

  void forgetUser(const std::string &user);

  // mô hình .gltf lấy thêm dữ liệu từ file nằm cạnh, đổi file nào cũng phải đọc lại
  void watchSources(const std::string &key, const ModelFile &file);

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

  // Theo dõi thêm một file, đổi thì gọi changed. Gọi lại cùng user thì thay hàm cũ. Sang màn khác thì
  // tự thôi, trừ khi always.
  void watch(const std::filesystem::path &path, const std::string &user, std::function<void()> changed,
             bool always = false);

  void unwatch(const std::filesystem::path &path, const std::string &user);

  // engine tự gọi trước khi hủy màn cũ
  void forgetSceneWatches();

  // Bỏ những thứ không ai dùng nữa. Engine tự gọi sau khi Engine::change dựng xong màn mới. Game tự
  // đổi màn bằng stage.load thì gọi sau khi mở xong, nếu thấy tốn bộ nhớ.
  void releaseUnused();

  size_t getCount() const { return kept.size(); }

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
