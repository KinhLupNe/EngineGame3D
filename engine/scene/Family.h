/**
 * @file Family.h
 * @brief Quan hệ cha con giữa các vật: con đi theo cha
 */
#ifndef FAMILY_H
#define FAMILY_H
#include <algorithm>
#include <stdexcept>
#include <vector>

template <typename T> class Family {
private:
  T *parent = nullptr;
  std::vector<T *> children;

  T *self() { return static_cast<T *>(this); }

  static Family &of(T *member) { return *member; }

public:
  Family() = default;

  // bản sao cùng cha với bản gốc, con của bản gốc thì vẫn theo bản gốc
  Family(const Family &other) {
    if (other.parent)
      attachTo(*other.parent);
  }

  Family(Family &&other) noexcept : parent(other.parent), children(std::move(other.children)) {
    other.parent = nullptr;
    other.children.clear();
    if (parent)
      std::replace(of(parent).children.begin(), of(parent).children.end(), other.self(), self());
    for (T *child : children)
      of(child).parent = self();
  }

  // chép giá trị thì họ hàng giữ nguyên
  Family &operator=(const Family &) { return *this; }

  ~Family() {
    detach();
    for (T *child : children)
      of(child).parent = nullptr;
  }

  // Từ giờ vị trí, góc xoay và độ lớn của vật này tính theo cha. Cha bị hủy thì tự rời ra.
  void attachTo(T &newParent) {
    for (T *above = &newParent; above; above = of(above).parent)
      if (above == self())
        throw std::invalid_argument("A model cannot be attached to itself or its children");
    detach();
    parent = &newParent;
    of(parent).children.push_back(self());
  }

  void detach() {
    if (parent)
      std::erase(of(parent).children, self());
    parent = nullptr;
  }

  T *getParent() const { return parent; }

  const std::vector<T *> &getChildren() const { return children; }
};
#endif
