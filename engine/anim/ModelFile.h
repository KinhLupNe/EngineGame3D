/**
 * @file ModelFile.h
 * @brief Mô hình có xương và động tác, đọc từ file glTF (.glb, .gltf)
 * @detail Chỉ là dữ liệu gốc, không đổi sau khi đọc. Một trăm con lính dùng chung một ModelFile,
 * mỗi con là một AnimatedModel riêng.
 */
#ifndef MODEL_FILE_H
#define MODEL_FILE_H
#include "engine/math/Quat.h"
#include "engine/scene/Mesh.h"
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Vị trí, hướng xoay, độ lớn của một xương so với xương cha
struct Pose {
  Vec3 move;
  Quat turn;
  Vec3 scale{1, 1, 1};
};

struct ModelFile {
  struct Bone {
    std::string name;
    int parent; // số thứ tự xương cha, luôn nhỏ hơn số của nó, -1 là gốc
    Pose rest;  // tư thế lúc không có động tác nào
  };

  // một đỉnh dính vào tối đa bốn xương, tổng độ dính bằng 1
  struct Glue {
    std::array<uint16_t, 4> joints{}; // số thứ tự trong Part::joints
    std::array<float, 4> weights{};
  };

  // một mảnh của mô hình: đầu, thân, thanh kiếm...
  struct Part {
    std::string name;
    Mesh mesh; // chưa bị xương kéo
    int bone;  // xương mà mảnh gắn vào, dùng khi glue trống (đồ cứng như kiếm, mũ)
    std::vector<Glue> glue;           // khớp với mesh.vertices
    std::vector<int> joints;          // xương nào
    std::vector<Mat4> toJoint;        // đưa đỉnh về hệ trục của xương lúc dán vào
  };

  struct Track {
    enum class Kind { MOVE, TURN, SCALE };
    int bone;
    Kind kind;
    bool stepped; // nhảy bậc thay vì pha dần
    std::vector<float> times;
    std::vector<Quat> values; // MOVE và SCALE chỉ dùng x, y, z
  };

  struct Clip {
    std::string name;
    float length;
    std::vector<Track> tracks;
  };

  std::vector<Bone> bones;
  std::vector<Part> parts;
  std::vector<Clip> clips;

  // -1 nếu không có
  int findBone(const std::string &name) const;

  int findClip(const std::string &name) const;
};

// Lỗi thì ném std::runtime_error, nói rõ file nào
std::shared_ptr<const ModelFile> loadModelFile(const std::filesystem::path &path);
#endif
