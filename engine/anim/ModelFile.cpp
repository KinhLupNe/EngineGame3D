#include "engine/anim/ModelFile.h"
#include "engine/data/Data.h"
#include "engine/platform/Log.h"
#include "engine/platform/ImageFile.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <unordered_map>

#define CGLTF_IMPLEMENTATION
#define _CRT_SECURE_NO_WARNINGS
#pragma warning(push, 0)
#include "third_party/cgltf/cgltf.h"
#pragma warning(pop)

int ModelFile::findBone(const std::string &name) const {
  for (size_t i = 0; i < bones.size(); i++)
    if (bones[i].name == name)
      return static_cast<int>(i);
  return -1;
}

int ModelFile::findClip(const std::string &name) const {
  for (size_t i = 0; i < clips.size(); i++)
    if (clips[i].name == name)
      return static_cast<int>(i);
  return -1;
}

static std::string textOf(const char *name) { return name ? name : ""; }

static Pose poseOf(const cgltf_node &node) {
  Pose pose;
  if (node.has_matrix) {
    // tách ma trận ra vị trí, độ lớn và hướng xoay. Ma trận glTF ghi theo cột.
    const float *m = node.matrix;
    const Vec3 x(m[0], m[1], m[2]), y(m[4], m[5], m[6]), z(m[8], m[9], m[10]);
    const auto length = [](const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); };
    pose.move = Vec3(m[12], m[13], m[14]);
    pose.scale = Vec3(length(x), length(y), length(z));
    pose.turn = Quat::fromAxes(x.normalize(), y.normalize(), z.normalize());
    return pose;
  }
  if (node.has_translation)
    pose.move = Vec3(node.translation[0], node.translation[1], node.translation[2]);
  if (node.has_rotation)
    pose.turn = Quat{node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]}.normalized();
  if (node.has_scale)
    pose.scale = Vec3(node.scale[0], node.scale[1], node.scale[2]);
  return pose;
}

// Lưới hở (áo choàng, tờ giấy) mà file ghi là nhìn được hai mặt thì thêm mặt sau. Lưới kín thì
// không cần, vì chẳng ai thấy bên trong.
static bool isOpen(const Mesh &mesh) {
  std::unordered_map<Vec3, uint32_t> places;
  const auto placeOf = [&](uint32_t vertex) {
    return places.emplace(mesh.vertices[vertex].positon, static_cast<uint32_t>(places.size()))
        .first->second;
  };
  std::unordered_map<uint64_t, int> edges;
  for (size_t k = 0; k < mesh.indices.size(); k += 3)
    for (int i = 0; i < 3; i++) {
      const uint64_t a = placeOf(mesh.indices[k + i]), b = placeOf(mesh.indices[k + (i + 1) % 3]);
      edges[a << 32 | b]++;
      edges[b << 32 | a]--;
    }
  return std::any_of(edges.begin(), edges.end(), [](const auto &edge) { return edge.second != 0; });
}

static void addBackSide(Mesh &mesh, std::vector<ModelFile::Glue> &glue) {
  const uint32_t count = static_cast<uint32_t>(mesh.vertices.size());
  for (uint32_t i = 0; i < count; i++) {
    const Vertex front = mesh.vertices[i];
    mesh.vertices.emplace_back(front.positon, front.normalize * -1);
  }
  const std::vector<ModelFile::Glue> front = glue;
  glue.insert(glue.end(), front.begin(), front.end());
  const size_t corners = mesh.indices.size();
  for (size_t k = 0; k < corners; k += 3)
    for (int i : {0, 2, 1}) {
      mesh.indices.push_back(mesh.indices[k + i] + count);
      if (!mesh.cornerUVs.empty())
        mesh.cornerUVs.push_back(Vec2(mesh.cornerUVs[k + i]));
    }
}

// đọc mọi số thực của một thuộc tính, mỗi đỉnh có width số
static std::vector<float> readFloats(const cgltf_accessor *accessor, int width) {
  std::vector<float> values(accessor->count * width);
  for (cgltf_size i = 0; i < accessor->count; i++)
    cgltf_accessor_read_float(accessor, i, &values[i * width], width);
  return values;
}

using TextureList = std::shared_ptr<const std::vector<Texture>>;

static ModelFile::Part readPart(const cgltf_node &node, const cgltf_primitive &primitive, int bone,
                                const std::unordered_map<const cgltf_node *, int> &numbers,
                                const std::unordered_map<const cgltf_image *, TextureList> &images) {
  ModelFile::Part part;
  part.name = textOf(node.name);
  part.bone = bone;
  Mesh &mesh = part.mesh;
  mesh.smooth = true;

  std::vector<float> normals, uvs, weights;
  const cgltf_accessor *joints = nullptr, *positions = nullptr;
  for (cgltf_size i = 0; i < primitive.attributes_count; i++) {
    const cgltf_attribute &attribute = primitive.attributes[i];
    if (attribute.type == cgltf_attribute_type_position)
      positions = attribute.data;
    else if (attribute.type == cgltf_attribute_type_normal)
      normals = readFloats(attribute.data, 3);
    else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0)
      uvs = readFloats(attribute.data, 2);
    else if (attribute.type == cgltf_attribute_type_joints && attribute.index == 0)
      joints = attribute.data;
    else if (attribute.type == cgltf_attribute_type_weights && attribute.index == 0)
      weights = readFloats(attribute.data, 4);
  }
  if (!positions)
    throw std::runtime_error("mesh without positions");
  const std::vector<float> places = readFloats(positions, 3);
  const size_t count = positions->count;
  for (size_t i = 0; i < count; i++)
    mesh.vertices.emplace_back(
        Vec3(places[i * 3], places[i * 3 + 1], places[i * 3 + 2]),
        normals.empty() ? Vec3() : Vec3(normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]));
  if (normals.empty())
    mesh.smooth = false;

  const size_t corners = primitive.indices ? primitive.indices->count : count;
  for (size_t i = 0; i < corners / 3 * 3; i++) {
    const uint32_t index = static_cast<uint32_t>(
        primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i);
    if (index >= count)
      throw std::runtime_error("mesh index out of range");
    mesh.indices.push_back(index);
    if (!uvs.empty()) // glTF tính v từ trên xuống, engine tính từ dưới lên
      mesh.cornerUVs.push_back(Vec2(uvs[index * 2], 1 - uvs[index * 2 + 1]));
  }

  Color color;
  bool bothSides = false;
  if (const cgltf_material *material = primitive.material) {
    bothSides = material->double_sided;
    const cgltf_float *c = material->pbr_metallic_roughness.base_color_factor;
    const auto channel = [](float v) {
      return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f);
    };
    color = {channel(c[0]), channel(c[1]), channel(c[2])};
    const cgltf_texture *texture = material->pbr_metallic_roughness.base_color_texture.texture;
    if (texture && images.count(texture->image) && !uvs.empty())
      mesh.textures = images.at(texture->image);
  }

  if (node.skin && joints && !weights.empty()) {
    for (cgltf_size i = 0; i < node.skin->joints_count; i++) {
      part.joints.push_back(numbers.at(node.skin->joints[i]));
      float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
      if (node.skin->inverse_bind_matrices)
        cgltf_accessor_read_float(node.skin->inverse_bind_matrices, i, m, 16);
      float rows[4][4];
      for (int row = 0; row < 4; row++)
        for (int column = 0; column < 4; column++)
          rows[row][column] = m[column * 4 + row];
      part.toJoint.emplace_back(rows);
    }
    for (size_t i = 0; i < count; i++) {
      ModelFile::Glue glue;
      cgltf_uint which[4] = {};
      cgltf_accessor_read_uint(joints, i, which, 4);
      float total = 0;
      for (int k = 0; k < 4; k++) {
        if (which[k] >= part.joints.size())
          throw std::runtime_error("skin joint out of range");
        glue.joints[k] = static_cast<uint16_t>(which[k]);
        glue.weights[k] = weights[i * 4 + k];
        total += glue.weights[k];
      }
      if (total > 0)
        for (float &weight : glue.weights)
          weight /= total;
      else
        glue.weights[0] = 1;
      part.glue.push_back(glue);
    }
  }
  if (bothSides && isOpen(mesh))
    addBackSide(mesh, part.glue);
  mesh.triangleColors.assign(mesh.indices.size() / 3, color);
  return part;
}

static std::shared_ptr<ModelFile> convert(const cgltf_data &data, const std::string &name,
                                                const std::filesystem::path &folder) {
  auto file = std::make_shared<ModelFile>();

  // đánh số sao cho cha luôn đứng trước con, tính tư thế thì chỉ cần đi một lượt
  std::unordered_map<const cgltf_node *, int> numbers;
  const auto add = [&](const auto &self, const cgltf_node *node, int parent) -> void {
    const int number = static_cast<int>(file->bones.size());
    numbers[node] = number;
    file->bones.push_back({textOf(node->name), parent, poseOf(*node)});
    for (cgltf_size i = 0; i < node->children_count; i++)
      self(self, node->children[i], number);
  };
  for (cgltf_size i = 0; i < data.nodes_count; i++)
    if (!data.nodes[i].parent)
      add(add, &data.nodes[i], -1);

  std::unordered_map<const cgltf_image *, TextureList> images;
  for (cgltf_size i = 0; i < data.images_count; i++) {
    const cgltf_image &image = data.images[i];
    if (!image.buffer_view) {
      if (image.uri && std::string(image.uri).rfind("data:", 0) != 0) { // ảnh nằm cạnh file
        std::string uri = image.uri;
        uri.resize(cgltf_decode_uri(uri.data()));
        images[&image] = std::make_shared<std::vector<Texture>>(
            1, loadTexture(folder / std::filesystem::path(std::u8string(uri.begin(), uri.end()))));
      }
      continue;
    }
    const uint8_t *bytes = cgltf_buffer_view_data(image.buffer_view);
    images[&image] = std::make_shared<std::vector<Texture>>(
        1, loadTexture(bytes, image.buffer_view->size, name + ": " + textOf(image.name)));
  }

  for (const auto &[node, number] : numbers)
    if (node->mesh)
      for (cgltf_size i = 0; i < node->mesh->primitives_count; i++)
        if (node->mesh->primitives[i].type == cgltf_primitive_type_triangles)
          file->parts.push_back(readPart(*node, node->mesh->primitives[i], number, numbers, images));
  std::stable_sort(file->parts.begin(), file->parts.end(),
                   [](const auto &a, const auto &b) { return a.bone < b.bone; });

  for (cgltf_size i = 0; i < data.animations_count; i++) {
    const cgltf_animation &animation = data.animations[i];
    ModelFile::Clip clip{textOf(animation.name), 0, {}, {}};
    for (cgltf_size k = 0; k < animation.channels_count; k++) {
      const cgltf_animation_channel &channel = animation.channels[k];
      const cgltf_animation_sampler &sampler = *channel.sampler;
      if (!channel.target_node || channel.target_path == cgltf_animation_path_type_weights ||
          channel.target_path == cgltf_animation_path_type_invalid)
        continue;
      ModelFile::Track track;
      track.bone = numbers.at(channel.target_node);
      track.stepped = sampler.interpolation == cgltf_interpolation_type_step;
      const bool turn = channel.target_path == cgltf_animation_path_type_rotation;
      track.kind = turn ? ModelFile::Track::Kind::TURN
                   : channel.target_path == cgltf_animation_path_type_scale
                       ? ModelFile::Track::Kind::SCALE
                       : ModelFile::Track::Kind::MOVE;
      track.times = readFloats(sampler.input, 1);
      const std::vector<float> values = readFloats(sampler.output, turn ? 4 : 3);
      const int width = turn ? 4 : 3;
      // đường cong bậc ba ghi ba số cho mỗi mốc, số giữa là giá trị thật
      const bool cubic = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
      for (size_t n = 0; n < track.times.size(); n++) {
        const size_t at = (cubic ? n * 3 + 1 : n) * width;
        if (at + width > values.size())
          throw std::runtime_error("animation data too short");
        const float *v = &values[at];
        track.values.push_back(turn ? Quat{v[0], v[1], v[2], v[3]}.normalized()
                                    : Quat{v[0], v[1], v[2], 0});
      }
      if (track.times.empty())
        continue;
      clip.length = (std::max)(clip.length, track.times.back());
      clip.tracks.push_back(std::move(track));
    }
    file->clips.push_back(std::move(clip));
  }
  return file;
}

std::filesystem::path marksPath(const std::filesystem::path &model) {
  std::filesystem::path path = model;
  return path.replace_extension(".marks.json");
}

static void loadMarks(ModelFile &file, const std::filesystem::path &path) {
  try {
    const auto data = loadData(path);
    if (!data)
      return;
    for (ModelFile::Clip &clip : file.clips) {
      const Data &list = (*data)[clip.name];
      for (size_t i = 0; i < list.size(); i++)
        clip.marks.push_back({list[i]["time"].number(), list[i]["name"].text()});
      std::stable_sort(clip.marks.begin(), clip.marks.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
    }
  } catch (const std::exception &error) {
    Log::error("Không đọc được mốc động tác " + path.filename().string() + ": " + error.what());
  }
}

void saveMarks(const ModelFile &file, const std::filesystem::path &model) {
  Data all{Data::fromMap({})};
  for (const ModelFile::Clip &clip : file.clips)
    for (const ModelFile::Mark &mark : clip.marks) {
      Data item;
      item["time"] = mark.time;
      item["name"] = mark.name;
      if (all[clip.name].isEmpty())
        all[clip.name] = Data::List{};
      all[clip.name].push(item);
    }
  saveData(marksPath(model), all);
}

std::shared_ptr<ModelFile> loadModelFile(const std::filesystem::path &path) {
  const std::string name = path.filename().string();
  std::ifstream stream(path, std::ios::binary);
  if (!stream)
    throw std::runtime_error("Could not open file: " + path.string());
  const std::vector<char> bytes((std::istreambuf_iterator<char>(stream)),
                                std::istreambuf_iterator<char>());

  cgltf_options options{};
  cgltf_data *raw = nullptr;
  cgltf_result result = cgltf_parse(&options, bytes.data(), bytes.size(), &raw);
  const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
  if (result == cgltf_result_success)
    result = cgltf_load_buffers(&options, raw, path.string().c_str());
  if (result == cgltf_result_success)
    result = cgltf_validate(raw);
  if (result != cgltf_result_success)
    throw std::runtime_error("Not a usable glTF file: " + path.string());
  try {
    auto file = convert(*data, name, path.parent_path());
    loadMarks(*file, marksPath(path));
    return file;
  } catch (const std::exception &error) {
    throw std::runtime_error(path.string() + ": " + error.what());
  }
}
