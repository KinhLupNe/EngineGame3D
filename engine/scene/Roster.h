/**
 * @file Roster.h
 * @brief Danh sách tự biết khi một thành viên biến mất
 * @detail Cảnh chỉ giữ địa chỉ của vật. Vật bị hủy thì tự rút tên khỏi mọi danh sách, vật bị dời
 * chỗ (std::vector nới ra) thì tự sửa địa chỉ, danh sách mất trước thì vật cũng biết. Nhờ vậy
 * game quên gỡ cũng không bao giờ còn địa chỉ chết.
 */
#ifndef ROSTER_H
#define ROSTER_H
#include <algorithm>
#include <vector>

template <typename T> class Roster;

// T kế thừa Listed<T> thì vào được Roster<T>
template <typename T> class Listed {
private:
  friend class Roster<T>;
  mutable std::vector<Roster<T> *> lists;

  void forget(Roster<T> *list) const { std::erase(lists, list); }

public:
  Listed() = default;

  // bản sao là vật khác, chưa vào danh sách nào
  Listed(const Listed &) {}

  Listed(Listed &&other) noexcept {
    lists.swap(other.lists);
    for (Roster<T> *list : lists)
      list->replace(static_cast<T *>(&other), static_cast<T *>(this));
  }

  // chép giá trị thì chỗ đứng trong danh sách giữ nguyên
  Listed &operator=(const Listed &) { return *this; }

  ~Listed() {
    for (Roster<T> *list : lists)
      list->drop(static_cast<T *>(this));
  }
};

template <typename T> class Roster {
private:
  friend class Listed<T>;
  std::vector<T *> members;

  void replace(T *from, T *to) {
    std::replace(members.begin(), members.end(), from, to);
  }

  // vật mới thêm thường bị gỡ trước, nên tìm từ cuối lên
  void drop(T *member) {
    const auto it = std::find(members.rbegin(), members.rend(), member);
    if (it != members.rend())
      members.erase(std::next(it).base());
  }

public:
  Roster() = default;
  Roster(const Roster &) = delete;
  Roster &operator=(const Roster &) = delete;

  ~Roster() { clear(); }

  // đã có rồi thì thôi
  void add(T *member) {
    const Listed<T> &listed = *member;
    if (std::find(listed.lists.begin(), listed.lists.end(), this) != listed.lists.end())
      return;
    listed.lists.push_back(this);
    members.push_back(member);
  }

  void remove(T *member) {
    const Listed<T> &listed = *member;
    if (std::find(listed.lists.begin(), listed.lists.end(), this) == listed.lists.end())
      return;
    listed.forget(this);
    drop(member);
  }

  void clear() {
    for (T *member : members)
      static_cast<Listed<T> &>(*member).forget(this);
    members.clear();
  }

  const std::vector<T *> &getMembers() const { return members; }
};
#endif
