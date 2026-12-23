/**
 * @file Pick.h
 * @brief Chỉ chuột vào màn hình thì trúng vật nào
 */
#ifndef PICK_H
#define PICK_H
#include "engine/scene/Scene.h"
#include <optional>

struct Picked {
  Model *model;
  float distance;
  Vec3 point, normal; // chỗ trúng, và mặt ở đó hướng về đâu
};

// Vật gần nhất bị tia này đâm trúng, tính theo từng tam giác. Bỏ qua vật đang ẩn.
std::optional<Picked> pickModel(const Scene &scene, const Vec3 &from, const Vec3 &direction);

// hướng nhìn qua một điểm của khung hình, x và y từ -1 tới 1, y hướng lên
Vec3 rayThrough(const Camera &camera, float x, float y);

struct Bounds {
  Vec3 min, max;
};

// hộp bao của lưới trong hệ trục của vật, trống nếu vật không có lưới
std::optional<Bounds> boundsOf(const Model &model);
#endif
