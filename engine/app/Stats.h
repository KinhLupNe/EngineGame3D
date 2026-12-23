/**
 * @file Stats.h
 * @brief Thông số riêng của game, hiện trong cửa sổ Log (F3)
 * @detail Gọi mỗi bước, gọi lại cùng tên thì thay số cũ:
 *   engine.stats.set("tốc độ", speed);
 *   engine.stats.set("đứng ở", player.getPosition());
 * Số thì được vẽ thành đường để thấy nó lên xuống ra sao.
 */
#ifndef STATS_H
#define STATS_H
#include "engine/math/Math.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <type_traits>
#include <vector>

class Stats {
public:
  struct Item {
    std::string name, text;
    bool numeric = false;
    float value = 0;
    std::deque<float> history; // mỗi khung hình một số
  };

private:
  std::vector<Item> items;

  Item &find(const std::string &name) {
    for (Item &item : items)
      if (item.name == name)
        return item;
    items.push_back({name});
    return items.back();
  }

  // khỏi hiện "-0.00"
  static double tidy(auto value) { return std::abs(static_cast<double>(value)) < 0.005 ? 0 : static_cast<double>(value); }

public:
  template <typename T> requires std::is_arithmetic_v<T>
  void set(const std::string &name, T value) {
    Item &item = find(name);
    if constexpr (std::is_same_v<T, bool>) {
      item.numeric = false;
      item.text = value ? "có" : "không";
    } else {
      char text[32];
      std::snprintf(text, sizeof(text), std::is_floating_point_v<T> ? "%.2f" : "%.0f", tidy(value));
      item.numeric = true;
      item.value = static_cast<float>(value);
      item.text = text;
    }
  }

  void set(const std::string &name, const std::string &text) {
    Item &item = find(name);
    item.numeric = false;
    item.text = text;
  }

  void set(const std::string &name, const char *text) { set(name, std::string(text)); }

  void set(const std::string &name, const Vec3 &v) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.2f   %.2f   %.2f", tidy(v.x), tidy(v.y), tidy(v.z));
    set(name, std::string(text));
  }

  // engine tự gọi mỗi khung hình
  void endFrame() {
    for (Item &item : items) {
      if (!item.numeric)
        continue;
      item.history.push_back(item.value);
      if (item.history.size() > 300)
        item.history.pop_front();
    }
  }

  void clear() { items.clear(); }

  const std::vector<Item> &getItems() const { return items; }
};
#endif
