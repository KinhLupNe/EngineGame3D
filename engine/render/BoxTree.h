/**
 * @file BoxTree.h
 * @brief Cây hộp bao: xếp các vật vào hộp lồng nhau, tia trượt hộp ngoài thì khỏi thử những gì ở trong
 */
#ifndef BOX_TREE_H
#define BOX_TREE_H
#include <cstdint>
#include <vector>

struct TreePoint {
  float x, y, z;
};

struct TreeBox {
  TreePoint low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};

  void include(const TreePoint &p);

  void include(const TreeBox &box);

  // nửa diện tích bề mặt, càng to thì tia càng dễ trúng
  float area() const;
};

// Đúng 32 byte. count > 0 là lá, gồm các mục từ first. Không thì hai con nằm ở first và first + 1.
// Con luôn đứng sau cha.
struct TreeNode {
  TreePoint low;
  uint32_t first;
  TreePoint high;
  uint32_t count;
};

// order: xếp lại các mục theo thứ tự này thì lá nào cũng gồm những mục đứng liền nhau
void buildTree(const std::vector<TreeBox> &boxes, std::vector<TreeNode> &nodes, std::vector<uint32_t> &order);
#endif
