#include "engine/anim/ModelFile.h"
#include "engine/data/Data.h"
#include "engine/platform/Log.h"
#include "engine/platform/ImageFile.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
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
    const float side = Vec3::multi(x * y, z) < 0 ? -1.0f : 1.0f; // lật gương thì coi như trục x âm
    pose.scale = Vec3(length(x) * side, length(y), length(z));
    pose.turn = Quat::fromAxes(x.normalize() * side, y.normalize(), z.normalize());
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
  const std::vector<Color> colors = mesh.triangleColors;
  mesh.triangleColors.insert(mesh.triangleColors.end(), colors.begin(), colors.end());
  for (size_t k = 0; k < corners; k += 3)
    for (int i : {0, 2, 1}) {
      mesh.indices.push_back(mesh.indices[k + i] + count);
      if (!mesh.cornerUVs.empty())
        mesh.cornerUVs.push_back(Vec2(mesh.cornerUVs[k + i]));
    }
}

// Đọc mọi số thực của một thuộc tính, mỗi đỉnh lấy width số, file có ít hơn thì điền missing
static std::vector<float> readFloats(const cgltf_accessor *accessor, size_t width, float missing = 0) {
  const size_t own = cgltf_num_components(accessor->type);
  std::vector<float> raw(accessor->count * own);
  cgltf_accessor_unpack_floats(accessor, raw.data(), raw.size());
  if (own == width)
    return raw;
  std::vector<float> values(accessor->count * width, missing);
  for (size_t i = 0; i < accessor->count; i++)
    std::copy_n(&raw[i * own], (std::min)(own, width), &values[i * width]);
  return values;
}

using TextureList = std::shared_ptr<const std::vector<Texture>>;

// glTF ghi màu theo lượng ánh sáng thật, engine và file ảnh ghi theo mắt nhìn (sRGB)
static uint8_t toChannel(float light) {
  light = std::clamp(light, 0.0f, 1.0f);
  const float seen = light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1 / 2.4f) - 0.055f;
  return static_cast<uint8_t>(seen * 255 + 0.5f);
}

// Mặt ngoài của một mảnh, đọc từ vật liệu trong file
struct Surface {
  Vec3 light{1, 1, 1}; // màu, theo lượng ánh sáng thật
  Look look;
  TextureList textures;
  bool clear = false; // trong mờ mà không có ảnh, textures khi đó là một điểm duy nhất
  bool bothSides = false;
  int uvSet = 0;
  cgltf_texture_transform place{{0, 0}, 0, {1, 1}};
};

class Importer {
private:
  const std::string &name;
  const std::filesystem::path &folder;
  std::map<const cgltf_image *, TextureList> images;
  // ảnh đã sửa độ trong theo vật liệu: (ảnh, kiểu, ngưỡng, độ trong)
  std::map<std::tuple<const cgltf_image *, int, int, int>, TextureList> variants;

  TextureList decode(const cgltf_image &image) {
    if (image.buffer_view)
      return std::make_shared<std::vector<Texture>>(
          1, loadTexture(cgltf_buffer_view_data(image.buffer_view), image.buffer_view->size, name + ": " + textOf(image.name)));
    std::string uri = textOf(image.uri);
    if (uri.starts_with("data:")) {
      const size_t comma = uri.find(',');
      if (comma == std::string::npos || uri.find(";base64") > comma)
        throw std::runtime_error("ảnh nhúng viết sai kiểu");
      size_t letters = uri.size() - comma - 1;
      while (letters > 0 && uri[comma + letters] == '=')
        letters--;
      const size_t size = letters * 3 / 4;
      const cgltf_options options{};
      void *bytes = nullptr;
      if (cgltf_load_buffer_base64(&options, size, uri.c_str() + comma + 1, &bytes) != cgltf_result_success)
        throw std::runtime_error("ảnh nhúng bị hỏng");
      const std::unique_ptr<void, decltype(&std::free)> holder(bytes, std::free);
      return std::make_shared<std::vector<Texture>>(1, loadTexture(bytes, size, name + ": " + textOf(image.name)));
    }
    uri.resize(cgltf_decode_uri(uri.data()));
    const auto path = folder / std::filesystem::path(std::u8string(uri.begin(), uri.end()));
    file.sources.push_back(path);
    return std::make_shared<std::vector<Texture>>(1, loadTexture(path));
  }

  // nullptr nếu không đọc được: thiếu một tấm ảnh thì vẫn nên thấy mô hình
  TextureList find(const cgltf_image &image) {
    const auto [slot, added] = images.try_emplace(&image);
    if (added)
      try {
        slot->second = decode(image);
      } catch (const std::exception &error) {
        Log::error("Mô hình " + name + " thiếu ảnh: " + error.what());
      }
    return slot->second;
  }

  // file nói ảnh kín, thủng hay trong mờ thì ảnh phải đúng như vậy
  TextureList withAlpha(const cgltf_image &image, const cgltf_material &material, float alpha) {
    const TextureList source = find(image);
    if (!source)
      return nullptr;
    const Texture &texture = source->front();
    const auto mode = material.alpha_mode;
    const int cutoff = static_cast<int>(material.alpha_cutoff * 255 + 0.5f), factor = static_cast<int>(alpha * 255 + 0.5f);
    if (mode == cgltf_alpha_mode_blend ? factor == 255 : texture.getKind() == Texture::Kind::SOLID && (mode == cgltf_alpha_mode_opaque || factor >= cutoff))
      return source;
    TextureList &made = variants[{&image, mode, mode == cgltf_alpha_mode_mask ? cutoff : 0, factor}];
    if (made)
      return made;
    std::vector<Texel> texels = texture.getTexels();
    for (Texel &texel : texels) {
      const int own = texel.alpha * factor / 255;
      texel.alpha = static_cast<uint8_t>(mode == cgltf_alpha_mode_opaque ? 255 : mode == cgltf_alpha_mode_blend ? own : own >= cutoff ? 255 : 0);
    }
    return made = std::make_shared<std::vector<Texture>>(1, Texture(texture.getSize(), std::move(texels)));
  }

  // Ảnh màu kèm thêm độ gồ ghề. color trống thì là ảnh trắng, chỉ lấy độ gồ ghề.
  std::map<std::pair<const Texture *, const cgltf_image *>, TextureList> rough;

  TextureList withRelief(const TextureList &color, const cgltf_image &image, float strength) {
    const TextureList source = find(image);
    if (!source)
      return color;
    TextureList &made = rough[{color ? &color->front() : nullptr, &image}];
    if (made)
      return made;
    const Texture &bumps = source->front();
    const int size = color ? color->front().getSize() : bumps.getSize();
    std::vector<Slope> slopes;
    slopes.reserve(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++) {
        const int from = bumps.getSize();
        const Color &c = bumps.getTexels()[static_cast<size_t>(y * from / size) * from + x * from / size].color;
        const float right = (c.r / 127.5f - 1) * strength, up = (c.g / 127.5f - 1) * strength;
        const float whole = 127 / (std::max)(1.0f, std::sqrt(right * right + up * up));
        slopes.push_back({static_cast<int8_t>(std::lround(right * whole)), static_cast<int8_t>(std::lround(up * whole))});
      }
    Texture picture = color ? color->front() : Texture(size, std::vector<Texel>(slopes.size()));
    picture.setSlopes(std::move(slopes));
    return made = std::make_shared<std::vector<Texture>>(1, std::move(picture));
  }

public:
  ModelFile &file;
  std::set<std::string> ignored; // có trong file mà engine chưa vẽ được

  Importer(const std::string &name, const std::filesystem::path &folder, ModelFile &file)
    : name(name), folder(folder), file(file) {
  }

  Surface surfaceOf(const cgltf_material &material) {
    Surface surface;
    surface.bothSides = material.double_sided;
    const cgltf_pbr_metallic_roughness &base = material.pbr_metallic_roughness;
    surface.light = Vec3(base.base_color_factor[0], base.base_color_factor[1], base.base_color_factor[2]);
    const float alpha = material.alpha_mode == cgltf_alpha_mode_blend || material.alpha_mode == cgltf_alpha_mode_mask
                            ? std::clamp(base.base_color_factor[3], 0.0f, 1.0f) : 1.0f;
    if (const cgltf_texture *texture = base.base_color_texture.texture) {
      const cgltf_image *image = texture->image ? texture->image : texture->webp_image;
      if (image)
        surface.textures = withAlpha(*image, material, alpha);
      else
        ignored.insert("ảnh nén KTX2");
      surface.uvSet = base.base_color_texture.texcoord;
      if (base.base_color_texture.has_transform) {
        surface.place = base.base_color_texture.transform;
        if (surface.place.has_texcoord)
          surface.uvSet = surface.place.texcoord;
      }
    }
    if (!surface.textures && material.alpha_mode == cgltf_alpha_mode_blend && alpha < 1) {
      const Texel texel{{255, 255, 255}, static_cast<uint8_t>((std::max)(1.0f, alpha * 255))};
      surface.textures = std::make_shared<std::vector<Texture>>(1, Texture(1, {texel}));
      surface.clear = true;
    }

    // Engine chỉ có một mức bóng: kim loại nhẵn là 1, đồ nhựa nhẵn chừng một phần ba, từ nhám vừa
    // (0.5, mức mặc định của Blender) trở lên thì coi như lì.
    const float smooth = 1 - std::clamp(base.roughness_factor, 0.0f, 1.0f), metal = std::clamp(base.metallic_factor, 0.0f, 1.0f);
    surface.look.gloss = metal * smooth + (1 - metal) * (std::max)(0.0f, smooth - 0.5f) * 0.7f;
    if (material.has_transmission && material.transmission.transmission_factor >= 0.5f)
      surface.look.refraction = std::clamp(material.has_ior ? material.ior.ior : 1.5f, 1.01f, 2.5f);

    const Vec3 glow(material.emissive_factor[0], material.emissive_factor[1], material.emissive_factor[2]);
    const float brightest = (std::max)({glow.x, glow.y, glow.z});
    if (material.emissive_texture.texture && brightest > 0) {
      ignored.insert("ảnh phát sáng");
    } else if (brightest > 0) {
      const float strength = material.has_emissive_strength ? material.emissive_strength.emissive_strength : 1;
      surface.look.glow = (std::min)(brightest * strength, 4.0f);
      if (!surface.textures) // bóng đèn đỏ thường ghi thân đen, sáng đỏ
        surface.light = surface.light + glow;
    }
    if (material.unlit)
      surface.look.glow = 1;

    if (const cgltf_texture *texture = material.normal_texture.texture) {
      const cgltf_image *image = texture->image ? texture->image : texture->webp_image;
      if (!surface.textures)
        surface.uvSet = material.normal_texture.texcoord;
      // Engine chỉ có một bộ toạ độ cho mọi ảnh
      if (image && !surface.clear && material.normal_texture.texcoord == surface.uvSet)
        surface.textures = withRelief(surface.textures, *image, material.normal_texture.scale);
      else
        ignored.insert("ảnh gồ ghề");
    }
    if (base.metallic_roughness_texture.texture)
      ignored.insert("ảnh độ bóng");
    return surface;
  }
};

static ModelFile::Part readPart(const cgltf_node &node, const cgltf_primitive &primitive, int bone,
                                const std::unordered_map<const cgltf_node *, int> &numbers, Importer &importer) {
  ModelFile::Part part;
  part.name = textOf(node.name);
  part.bone = bone;
  Mesh &mesh = part.mesh;
  mesh.smooth = true;
  const Surface surface = primitive.material ? importer.surfaceOf(*primitive.material) : Surface();

  std::vector<float> normals, uvs, weights, colors;
  const cgltf_accessor *joints = nullptr, *positions = nullptr;
  for (cgltf_size i = 0; i < primitive.attributes_count; i++) {
    const cgltf_attribute &attribute = primitive.attributes[i];
    if (attribute.type == cgltf_attribute_type_position)
      positions = attribute.data;
    else if (attribute.type == cgltf_attribute_type_normal)
      normals = readFloats(attribute.data, 3);
    else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == surface.uvSet)
      uvs = readFloats(attribute.data, 2);
    else if (attribute.type == cgltf_attribute_type_color && attribute.index == 0)
      colors = readFloats(attribute.data, 3);
    else if (attribute.type == cgltf_attribute_type_joints && attribute.index == 0)
      joints = attribute.data;
    else if (attribute.type == cgltf_attribute_type_weights && attribute.index == 0)
      weights = readFloats(attribute.data, 4);
  }
  if (primitive.targets_count > 0)
    importer.ignored.insert("biến hình (shape key)");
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

  if (surface.textures && (surface.clear || !uvs.empty()))
    mesh.textures = surface.textures;
  const cgltf_texture_transform &place = surface.place;
  const float turnCos = std::cos(place.rotation), turnSin = std::sin(place.rotation);
  const size_t corners = primitive.indices ? primitive.indices->count : count;
  for (size_t i = 0; i < corners / 3 * 3; i++) {
    const uint32_t index = static_cast<uint32_t>(
        primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i);
    if (index >= count)
      throw std::runtime_error("mesh index out of range");
    mesh.indices.push_back(index);
    if (surface.clear) {
      mesh.cornerUVs.push_back(Vec2(0, 0));
    } else if (!uvs.empty()) { // glTF tính v từ trên xuống, engine tính từ dưới lên
      const float u = uvs[index * 2] * place.scale[0], v = uvs[index * 2 + 1] * place.scale[1];
      mesh.cornerUVs.push_back(Vec2(turnCos * u + turnSin * v + place.offset[0],
                                    1 - (turnCos * v - turnSin * u + place.offset[1])));
    }
  }

  // màu tô ở đỉnh nhân với màu vật liệu, mỗi tam giác lấy trung bình ba góc
  const auto colorOf = [](const Vec3 &light) { return Color{toChannel(light.x), toChannel(light.y), toChannel(light.z)}; };
  part.look = surface.look;
  part.look.color = colorOf(surface.light);
  mesh.triangleColors.assign(mesh.indices.size() / 3, part.look.color);
  if (!colors.empty())
    for (size_t k = 0; k < mesh.triangleColors.size(); k++) {
      Vec3 sum;
      for (int i = 0; i < 3; i++) {
        const float *own = &colors[mesh.indices[k * 3 + i] * size_t{3}];
        sum = sum + Vec3(own[0], own[1], own[2]);
      }
      const Vec3 &base = surface.light;
      mesh.triangleColors[k] = colorOf(Vec3(sum.x / 3 * base.x, sum.y / 3 * base.y, sum.z / 3 * base.z));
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
  // Vật bị lật gương (Mirror trong Blender mà chưa Apply) thì mặt trước hóa mặt sau, phải đổi chiều lại
  bool mirrored = false;
  for (const cgltf_node *above = &node; above && !node.skin; above = above->parent) {
    const Vec3 s = poseOf(*above).scale;
    mirrored = mirrored != (s.x * s.y * s.z < 0);
  }
  if (mirrored)
    for (size_t k = 0; k < mesh.indices.size(); k += 3) {
      std::swap(mesh.indices[k + 1], mesh.indices[k + 2]);
      if (!mesh.cornerUVs.empty())
        std::swap(mesh.cornerUVs[k + 1], mesh.cornerUVs[k + 2]);
    }
  if (surface.bothSides && isOpen(mesh))
    addBackSide(mesh, part.glue);
  return part;
}

// Có những kiểu nén mà không giải ra thì lưới chỉ là một điểm, thà báo ngay
static void refuseCompressed(const cgltf_data &data) {
  for (cgltf_size i = 0; i < data.extensions_required_count; i++) {
    const std::string extension = data.extensions_required[i];
    if (extension.find("draco") != std::string::npos || extension.find("meshopt") != std::string::npos)
      throw std::runtime_error("lưới bị nén kiểu " + std::string(extension.find("draco") != std::string::npos ? "Draco" : "meshopt") +
                               ", engine không đọc được. Mở bằng Blender rồi xuất lại, bỏ dấu ở mục Compression.");
  }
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

  Importer importer(name, folder, *file);
  for (cgltf_size i = 0; i < data.buffers_count; i++)
    if (std::string uri = textOf(data.buffers[i].uri); !uri.empty() && !uri.starts_with("data:")) {
      uri.resize(cgltf_decode_uri(uri.data()));
      file->sources.push_back(folder / std::filesystem::path(std::u8string(uri.begin(), uri.end())));
    }
  for (const auto &[node, number] : numbers) {
    if (node->has_mesh_gpu_instancing)
      importer.ignored.insert("nhân bản hàng loạt");
    if (node->mesh)
      for (cgltf_size i = 0; i < node->mesh->primitives_count; i++)
        if (node->mesh->primitives[i].type == cgltf_primitive_type_triangles)
          file->parts.push_back(readPart(*node, node->mesh->primitives[i], number, numbers, importer));
        else
          importer.ignored.insert("nét, điểm hay dải tam giác");
  }
  std::string ignored;
  for (const std::string &item : importer.ignored)
    ignored += (ignored.empty() ? "" : ", ") + item;
  if (!ignored.empty())
    Log::warn("Mô hình " + name + " có những thứ engine chưa vẽ được nên bỏ qua: " + ignored);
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
    refuseCompressed(*data);
    auto file = convert(*data, name, path.parent_path());
    loadMarks(*file, marksPath(path));
    return file;
  } catch (const std::exception &error) {
    throw std::runtime_error(path.string() + ": " + error.what());
  }
}
