/**
 * @file Tuning.h
 * @brief Những con số chỉnh được ngay lúc đang chơi, khỏi phải build lại
 * @detail Trong code thay số viết chết bằng:
 *   const float jump = engine.tune("lực nhảy", 5, 0, 15);
 * Nó hiện thành thanh trượt trong bảng Chỉnh số của cửa sổ Log (F3). Số nào đã kéo thì lưu vào
 * assets/chinh-so.json, lần sau vẫn vậy, bản đóng gói cũng dùng số đó.
 */
#ifndef TUNING_H
#define TUNING_H
#include "engine/data/Data.h"
#include <algorithm>
#include <string>
#include <vector>

class Tuning {
public:
  struct Item {
    std::string name;
    float value, normal, low, high; // normal: số viết trong code
  };

private:
  std::vector<Item> items; // theo thứ tự game hỏi tới lần đầu
  Data kept;               // đọc từ file: những số khác với trong code
  bool dirty = false;

public:
  float get(const std::string &name, float normal, float low, float high) {
    for (Item &item : items)
      if (item.name == name) {
        if (item.normal != normal) { // vừa sửa trong code rồi build lại, hay hai chỗ ghi khác nhau
          if (item.value == item.normal)
            item.value = normal;
          item.normal = normal;
        }
        return item.value;
      }
    const float value = std::clamp(std::as_const(kept)[name].number(normal), low, high);
    items.push_back({name, value, normal, low, high});
    return value;
  }

  void set(const std::string &name, float value) {
    for (Item &item : items)
      if (item.name == name && item.value != value) {
        item.value = value;
        dirty = true;
      }
  }

  const std::vector<Item> &getItems() const { return items; }

  // có số vừa đổi mà chưa ghi ra file
  bool isDirty() const { return dirty; }

  Data toData() {
    Data::Map map;
    for (const auto &[name, value] : kept.entries()) // số của màn khác chưa hỏi tới thì giữ nguyên
      if (std::none_of(items.begin(), items.end(), [&](const Item &item) { return item.name == name; }))
        map.emplace_back(name, value);
    for (const Item &item : items)
      if (item.value != item.normal)
        map.emplace_back(item.name, item.value);
    kept = Data::fromMap(std::move(map));
    dirty = false;
    return kept;
  }

  void fromData(Data data) {
    kept = std::move(data);
    for (Item &item : items)
      item.value = std::clamp(std::as_const(kept)[item.name].number(item.normal), item.low, item.high);
    dirty = false;
  }
};
#endif
