#include "engine/render/BoxTree.h"
#include <algorithm>

void TreeBox::include(const TreePoint &p) {
  low = {(std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z)};
  high = {(std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z)};
}

void TreeBox::include(const TreeBox &box) {
  low = {(std::min)(low.x, box.low.x), (std::min)(low.y, box.low.y), (std::min)(low.z, box.low.z)};
  high = {(std::max)(high.x, box.high.x), (std::max)(high.y, box.high.y), (std::max)(high.z, box.high.z)};
}

float TreeBox::area() const {
  const float x = high.x - low.x, y = high.y - low.y, z = high.z - low.z;
  return x < 0 ? 0 : x * y + y * z + z * x;
}

static const uint32_t LARGEST_LEAF = 4;

static float part(const TreePoint &p, int axis) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; }

// Chia đôi dần, chọn chỗ chia sao cho tia ít phải thử nhất (SAH, 12 ngăn mỗi trục)
void buildTree(const std::vector<TreeBox> &boxes, std::vector<TreeNode> &nodes, std::vector<uint32_t> &order) {
  const uint32_t count = static_cast<uint32_t>(boxes.size());
  nodes.clear();
  order.resize(count);
  if (count == 0)
    return;
  std::vector<TreePoint> centers(count);
  for (uint32_t i = 0; i < count; i++) {
    const TreeBox &b = boxes[i];
    centers[i] = {(b.low.x + b.high.x) * 0.5f, (b.low.y + b.high.y) * 0.5f, (b.low.z + b.high.z) * 0.5f};
    order[i] = i;
  }
  nodes.reserve(static_cast<size_t>(count) * 2);
  nodes.push_back({{}, 0, {}, count});
  std::vector<uint32_t> todo{0};
  while (!todo.empty()) {
    const uint32_t number = todo.back();
    todo.pop_back();
    const uint32_t first = nodes[number].first, size = nodes[number].count;
    TreeBox bounds, middle;
    for (uint32_t i = first; i < first + size; i++) {
      bounds.include(boxes[order[i]]);
      middle.include(centers[order[i]]);
    }
    nodes[number].low = bounds.low;
    nodes[number].high = bounds.high;
    if (size <= 2)
      continue;

    static const int BINS = 12;
    float bestCost = bounds.area() * size;
    int bestAxis = -1, bestSplit = 0;
    for (int axis = 0; axis < 3; axis++) {
      const float start = part(middle.low, axis), length = part(middle.high, axis) - start;
      if (length < 1e-6f)
        continue;
      TreeBox bins[BINS];
      uint32_t amounts[BINS] = {};
      for (uint32_t i = first; i < first + size; i++) {
        const int bin = (std::min)(BINS - 1, static_cast<int>((part(centers[order[i]], axis) - start) / length * BINS));
        bins[bin].include(boxes[order[i]]);
        amounts[bin]++;
      }
      float rightCost[BINS];
      TreeBox side;
      uint32_t amount = 0;
      for (int i = BINS - 1; i > 0; i--) {
        side.include(bins[i]);
        amount += amounts[i];
        rightCost[i] = side.area() * amount;
      }
      side = TreeBox();
      amount = 0;
      for (int i = 1; i < BINS; i++) {
        side.include(bins[i - 1]);
        amount += amounts[i - 1];
        const float cost = side.area() * amount + rightCost[i] + bounds.area() * 0.5f;
        if (amount > 0 && amount < size && cost < bestCost) {
          bestCost = cost;
          bestAxis = axis;
          bestSplit = i;
        }
      }
    }
    auto border = order.begin() + first + size / 2;
    if (bestAxis >= 0) {
      const float start = part(middle.low, bestAxis), length = part(middle.high, bestAxis) - start;
      border = std::partition(order.begin() + first, order.begin() + first + size, [&](uint32_t i) {
        return (std::min)(BINS - 1, static_cast<int>((part(centers[i], bestAxis) - start) / length * BINS)) < bestSplit;
      });
    } else if (size > LARGEST_LEAF) {
      // Nhiều vật chồng khít một chỗ thì chia kiểu gì cũng vậy. Vẫn phải chia, theo số thứ tự để vật nào ra vật
      // nấy: gộp chung mà một vật dời đi là cái lá to ấy phình khắp cảnh, tia nào cũng phải thử hết.
      std::sort(order.begin() + first, order.begin() + first + size);
    } else {
      continue; // chia nữa cũng không lợi
    }
    const uint32_t left = static_cast<uint32_t>(border - order.begin()) - first;
    const uint32_t child = static_cast<uint32_t>(nodes.size());
    nodes[number].first = child;
    nodes[number].count = 0;
    nodes.push_back({{}, first, {}, left});
    nodes.push_back({{}, first + left, {}, size - left});
    todo.push_back(child);
    todo.push_back(child + 1);
  }
}
