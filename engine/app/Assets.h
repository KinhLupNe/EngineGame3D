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
#include <map>

class Assets {
private:
  std::filesystem::path folder;
  std::map<std::string, std::weak_ptr<const void>> kept;

  template <typename T, typename Load>
  std::shared_ptr<const T> find(const std::string &key, Load load);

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

  // đường dẫn đầy đủ, cho thứ không đi qua kho như nhạc nền
  std::filesystem::path path(const std::string &name) const { return folder / name; }
};
#endif
