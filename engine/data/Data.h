/**
 * @file Data.h
 * @brief Dữ liệu kiểu cây để lưu ván chơi, cài đặt, thông số. Ghi ra file JSON đọc được bằng mắt.
 * @detail
 *   Data save;
 *   save["player"]["health"] = 80;
 *   save["player"]["position"] = Vec3(1, 2, 3);
 *   saveData(savePath("van1.json"), save);
 * Đọc lại thì hỏi kèm giá trị dự phòng, thiếu mục nào cũng không lỗi:
 *   data["player"]["health"].number(100)
 */
#ifndef DATA_H
#define DATA_H
#include "engine/math/Math.h"
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

class Data {
public:
  using List = std::vector<Data>;
  using Map = std::vector<std::pair<std::string, Data>>; // giữ đúng thứ tự lúc ghi

private:
  std::variant<std::monostate, bool, double, std::string, List, Map> value;

public:
  Data() = default; // trống
  Data(bool value) : value(value) {}
  Data(int value) : value(static_cast<double>(value)) {}
  Data(unsigned value) : value(static_cast<double>(value)) {}
  Data(float value) : value(static_cast<double>(value)) {}
  Data(double value) : value(value) {}
  Data(const char *text) : value(std::string(text)) {}
  Data(std::string text) : value(std::move(text)) {}
  Data(List list) : value(std::move(list)) {}
  Data(const Vec3 &v) : value(List{v.x, v.y, v.z}) {}

  // Lấy để ghi: chưa có mục đó thì tạo. Đang là số hay chữ thì thành cây mới, giá trị cũ mất.
  Data &operator[](const std::string &key);

  // lấy để đọc: không có thì trả về dữ liệu trống
  const Data &operator[](const std::string &key) const;

  const Data &operator[](size_t index) const;

  // thêm vào cuối danh sách
  void push(Data item);

  // danh sách hay cây có bao nhiêu mục, thứ khác thì 0
  size_t size() const;

  bool isEmpty() const { return std::holds_alternative<std::monostate>(value); }

  // không đúng kiểu thì trả về giá trị dự phòng
  bool flag(bool fallback = false) const;
  float number(float fallback = 0) const { return static_cast<float>(precise(fallback)); }
  int whole(int fallback = 0) const;
  double precise(double fallback = 0) const;
  std::string text(const std::string &fallback = "") const;
  Vec3 vec3(const Vec3 &fallback = Vec3()) const;

  static Data fromMap(Map map);

  // trống nếu không phải cây
  const Map &entries() const;

  std::string toText() const;

  // sai cú pháp thì ném std::runtime_error, có ghi dòng nào
  static Data fromText(const std::string &text);
};

// Ghi ra file tạm rồi mới đổi tên, nên mất điện giữa chừng thì file cũ vẫn còn nguyên. File đang có mà
// lần đọc gần nhất bị lỗi thì được cất thành <tên>.cu trước, không cất được thì ném lỗi và không ghi.
void saveData(const std::filesystem::path &path, const Data &data);

// Lần saveData tới vào file này thì cất bản đang có trên đĩa sang bên trước. loadData tự gọi khi file hỏng.
void keepBeforeSaving(const std::filesystem::path &path);

// chưa có file thì trả về rỗng, có mà hỏng thì ném std::runtime_error
std::optional<Data> loadData(const std::filesystem::path &path);

// Chỗ để file lưu của game này: %APPDATA%\EngineGame3D\<tên>\<name>, tự tạo thư mục. <tên> lấy từ
// GameConfig::saveName, không có thì là tên file chạy.
std::filesystem::path savePath(const std::string &name);

// runGame tự gọi, trước mọi savePath
void setSaveName(const std::string &name);
#endif
