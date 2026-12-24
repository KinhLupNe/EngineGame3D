/**
 * @file MaterialLibrary.h
 * @brief Kho vật liệu của game, lưu trong assets/materials.json
 */
#ifndef MATERIAL_LIBRARY_H
#define MATERIAL_LIBRARY_H
#include "engine/app/Assets.h"
#include "engine/data/Data.h"
#include "engine/scene/Material.h"

class MaterialLibrary {
private:
  Assets &assets;
  std::vector<std::shared_ptr<Material>> materials;
  // Vật đang đòi tên này mà kho không có. Giữ đúng tên để lưu màn không mất, có lại thì hiện đúng luôn.
  std::map<std::string, std::shared_ptr<Material>> wanted;
  std::string saved = "[]"; // chữ của lần đọc hay ghi gần nhất

  std::shared_ptr<Material> makeNamed(const std::string &name);

public:
  explicit MaterialLibrary(Assets &assets) : assets(assets) {}

  // tên trùng thì tự thêm số phía sau
  std::shared_ptr<Material> create(const std::string &name, const Look &look = {});

  // nullptr nếu không có
  std::shared_ptr<Material> find(const std::string &name) const;

  // Không có thì ghi lỗi và trả về vật liệu màu hồng chói, để nhìn là biết ngay
  std::shared_ptr<Material> get(const std::string &name);

  // vật đang dùng nó vẫn giữ được hình, chỉ là nó không còn trong kho
  void remove(const std::shared_ptr<Material> &material);

  // tên chưa ai dùng, gần giống tên muốn đặt
  std::string freeName(const std::string &wanted, const Material *self = nullptr) const;

  // đổi ảnh dán, trống là bỏ ảnh. Không đọc được thì ghi lỗi và giữ màu trơn.
  void setImage(Material &material, const std::string &image);

  const std::vector<std::shared_ptr<Material>> &getAll() const { return materials; }

  Data toData() const;

  // thay cả kho. Vật liệu trùng tên thì sửa tại chỗ, nên vật đang dùng nó đổi theo ngay.
  void fromData(const Data &data);

  // không có gì đổi từ lần đọc trước thì không ghi
  void save(const std::filesystem::path &path);

  // chưa có file thì thôi
  void load(const std::filesystem::path &path);
};

// màu lưu dạng "#ffcc00"
Data colorData(const Color &color);

Color colorFrom(const Data &data, const Color &fallback);

Matter matterFrom(const Data &data);

const char *matterKey(Matter matter);
#endif
