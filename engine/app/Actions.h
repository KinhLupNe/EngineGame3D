/**
 * @file Actions.h
 * @brief Tên hành động nối với phím, để người chơi tự đổi phím mà không phải sửa code của game
 * @detail Game khai một lần trong start rồi hỏi theo tên:
 *   engine.actions.add("nhảy", {Key::Space});
 *   if (engine.actions.isDown("nhảy")) ...
 * Người chơi đổi phím trong bảng Phím tắt của cửa sổ F12, lưu vào keys.json cạnh cài đặt.
 */
#ifndef ACTIONS_H
#define ACTIONS_H
#include "engine/data/Data.h"
#include "engine/platform/Input.h"
#include <map>

class Actions {
public:
  struct Action {
    std::string name;
    std::vector<Key> keys;     // phím đang dùng, bấm phím nào cũng được
    std::vector<Key> defaults; // phím game đặt sẵn
  };

private:
  const Input &input;
  std::vector<Action> actions; // theo thứ tự game khai
  std::map<std::string, std::vector<Key>> chosen; // phím người chơi đã đổi, kể cả của màn chưa mở

  const Action &get(const std::string &name) const;

  Action &get(const std::string &name) { return const_cast<Action &>(static_cast<const Actions &>(*this).get(name)); }

public:
  explicit Actions(const Input &input) : input(input) {}

  // khai một hành động. Người chơi từng đổi phím cho tên này thì dùng phím của họ.
  void add(const std::string &name, const std::vector<Key> &keys);

  // Hỏi tên chưa khai thì ném lỗi, vì gần như chắc chắn là gõ nhầm
  bool isDown(const std::string &name) const;

  bool wasPressed(const std::string &name) const;

  // 1 nếu đang giữ positive, -1 nếu đang giữ negative, 0 nếu không giữ hoặc giữ cả hai
  float axis(const std::string &positive, const std::string &negative) const;

  // ---------------- đổi phím ----------------

  void rebind(const std::string &name, const std::vector<Key> &keys);

  // về phím game đặt sẵn
  void reset(const std::string &name);

  // những hành động khác cũng đang dùng phím này
  std::vector<std::string> sharing(const std::string &name, Key key) const;

  const std::vector<Action> &getAll() const { return actions; }

  // sang màn khác thì khai lại từ đầu, phím người chơi đã đổi vẫn nhớ
  void clear() { actions.clear(); }

  // chỉ gồm những hành động đã đổi phím
  Data toData() const;

  void fromData(const Data &data);
};

// Tên phím để hiện ra và để ghi file, ví dụ "Dấu cách". Trống là phím engine không biết.
std::string nameOf(Key key);

// phím này đặt cho hành động được không: engine giữ riêng Esc và F1 tới F12
bool canBind(Key key);
#endif
