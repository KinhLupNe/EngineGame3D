#include "engine/render/GpuWorld.h"
#include "engine/platform/Parallel.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static_assert(sizeof(TreeNode) == 32 && sizeof(GpuFacet) == 48 && sizeof(GpuDetail) == 64 &&
              sizeof(GpuLook) == 48 && sizeof(GpuLamp) == 64 && sizeof(GpuImage) == 16 && sizeof(GpuDecal) == 80);

static const size_t SMALL_OBJECT = 1000; // vật nhiều tam giác hơn thì dựng lại mỗi khung quá nặng
static const uint32_t CLUMP = 128; // đánh dấu thay đổi theo cụm, khỏi gửi hàng nghìn mẩu lẻ
static const TreePoint NOWHERE{1e30f, 1e30f, 1e30f};

static TreePoint point(const Vec3 &v) { return {v.x, v.y, v.z}; }

template <typename T> static bool sameBytes(const std::vector<T> &a, const std::vector<T> &b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

// thay cả mảng, trả về true nếu có gì khác
template <typename T> static bool replace(GpuWorld::Part<T> &part, std::vector<T> &&fresh) {
  if (sameBytes(part.items, fresh))
    return false;
  part.items = std::move(fresh);
  part.all = true;
  return true;
}

GpuWorld::~GpuWorld() = default; // job sinh từ std::async nên lúc hủy tự chờ luồng kia làm xong

int GpuWorld::numberOf(const std::shared_ptr<const std::vector<Texture>> &owner, const Texture &texture) {
  const auto [found, added] = imageNumbers.try_emplace(texture.getId(), static_cast<int>(images.items.size()));
  if (added) {
    keptTextures.push_back(owner);
    const uint32_t kind = texture.getKind() == Texture::Kind::CUTOUT        ? 1
                          : texture.getKind() == Texture::Kind::TRANSLUCENT ? 2 : 0;
    const uint32_t relief = texture.hasRelief() ? 4 : 0, soft = texture.isSoft() ? 8 : 0;
    images.items.push_back({static_cast<uint32_t>(texels.items.size()), static_cast<uint32_t>(texture.getSize()), kind | relief | soft,
                            static_cast<uint32_t>(texture.getLevelCount())});
    for (int level = 0; level < texture.getLevelCount(); level++)
      for (const Texel &texel : texture.getLevel(level))
        texels.items.push_back(texel.color.r | texel.color.g << 8 | texel.color.b << 16 |
                               static_cast<uint32_t>(texel.alpha) << 24);
    if (relief) // độ nghiêng nằm ngay sau mọi mức của ảnh màu, cũng đủ từng ấy mức
      for (int level = 0; level < texture.getLevelCount(); level++)
        for (const Slope &slope : texture.getReliefLevel(level))
          texels.items.push_back(static_cast<uint32_t>(slope.right + 128) | static_cast<uint32_t>(slope.up + 128) << 8);
    images.all = texels.all = true;
  }
  return found->second;
}

// so lưới với bản chép của khung trước
void GpuWorld::look(Watch &watch) {
  const Mesh &mesh = *watch.mesh;
  watch.wasMoved = watch.moved;
  watch.moved = false;
  if (watch.wasMoved)
    watch.oldVertices = watch.vertices;
  const uint64_t textureId = mesh.textures && !mesh.textures->empty() ? mesh.textures->front().getId() : 0;
  const bool same = watch.shape > 0 && watch.textureId == textureId && watch.vertices.size() == mesh.vertices.size() && watch.textures == mesh.textures &&
                    sameBytes(watch.indices, mesh.indices) && sameBytes(watch.colors, mesh.triangleColors) &&
                    sameBytes(watch.uvs, mesh.cornerUVs) && sameBytes(watch.imageNumbers, mesh.triangleTextures);
  if (same && sameBytes(watch.vertices, mesh.vertices))
    return;
  if (same) {
    watch.moved = true;
    watch.oldVertices = std::move(watch.vertices);
    watch.vertices = mesh.vertices;
    return;
  }
  watch.shape++;
  watch.vertices = watch.oldVertices = mesh.vertices;
  watch.indices = mesh.indices;
  watch.colors = mesh.triangleColors;
  watch.uvs = mesh.cornerUVs;
  watch.imageNumbers = mesh.triangleTextures;
  watch.textures = mesh.textures;
  watch.textureId = textureId;
}

static TreePoint moved(const Mat4 &matrix, const Vec3 &p) {
  const auto &m = matrix.m;
  return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3], m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
          m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
}

static TreePoint minus(const TreePoint &a, const TreePoint &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

// Đã đi quá xa chỗ của nó lúc cây bắt đầu dựng. Để nó ở lại cây thì mọi hộp chứa nó kéo dài từ chỗ cũ tới chỗ
// mới, tia nào cũng vướng vào, chậm gấp mười.
bool GpuWorld::hasStrayed(const Object &object) const {
  const auto &now = object.matrix.m;
  const float x = now[0][3] - object.planted.x, y = now[1][3] - object.planted.y, z = now[2][3] - object.planted.z;
  return x * x + y * y + z * z > 9 && object.watch->indices.size() / 3 <= SMALL_OBJECT;
}

GpuFacet GpuWorld::facetOf(const Object &object, uint32_t triangle, bool old) const {
  const Watch &watch = *object.watch;
  const std::vector<Vertex> &vertices = old && (watch.moved || watch.wasMoved) ? watch.oldVertices : watch.vertices;
  const Mat4 &matrix = old ? object.oldMatrix : object.matrix;
  const uint32_t *corner = &watch.indices[static_cast<size_t>(triangle) * 3];
  const TreePoint a = moved(matrix, vertices[corner[0]].positon);
  GpuFacet facet{a, -1, minus(moved(matrix, vertices[corner[1]].positon), a), 0xFFFFFF,
                 minus(moved(matrix, vertices[corner[2]].positon), a), object.owner};
  if (triangle < watch.colors.size())
    facet.color = watch.colors[triangle].r | watch.colors[triangle].g << 8 | watch.colors[triangle].b << 16;
  if (watch.textures && !watch.textures->empty() && watch.uvs.size() == watch.indices.size())
    facet.image = imageNumbers.at((*watch.textures)[watch.imageNumbers.empty() ? 0 : watch.imageNumbers[triangle]].getId());
  return facet;
}

void GpuWorld::write(const Object &object, uint32_t triangle, uint32_t slot, bool withOld) {
  const Watch &watch = *object.watch;
  facets.items[slot] = facetOf(object, triangle, false);
  if (withOld)
    oldFacets.items[slot] = facetOf(object, triangle, true);
  const size_t k = static_cast<size_t>(triangle) * 3;
  const auto normal = [&](int corner) {
    const Vec3 &n = watch.vertices[watch.indices[k + corner]].normalize;
    const auto &m = object.normalMatrix.m;
    const TreePoint v{m[0][0] * n.x + m[0][1] * n.y + m[0][2] * n.z, m[1][0] * n.x + m[1][1] * n.y + m[1][2] * n.z,
                      m[2][0] * n.x + m[2][1] * n.y + m[2][2] * n.z};
    const float s = 1 / std::sqrt((std::max)(1e-20f, v.x * v.x + v.y * v.y + v.z * v.z));
    return TreePoint{v.x * s, v.y * s, v.z * s};
  };
  GpuDetail &detail = details.items[slot];
  detail = {normal(0), 0, normal(1), 0, normal(2), 0, 0, 0, 0, 0};
  if (watch.uvs.size() == watch.indices.size()) {
    const Vec2 *uv = &watch.uvs[k];
    detail.u0 = uv[0].x, detail.v0 = uv[0].y, detail.u1 = uv[1].x;
    detail.v1 = uv[1].y, detail.u2 = uv[2].x, detail.v2 = uv[2].y;
  }
}

static TreeBox boxOf(const GpuFacet &facet) {
  TreeBox box;
  if (facet.a.x >= 1e29f)
    return box; // chỗ trống
  const auto corner = [&](const TreePoint &d) { return TreePoint{facet.a.x + d.x, facet.a.y + d.y, facet.a.z + d.z}; };
  box.include(facet.a);
  box.include(corner(facet.ab));
  box.include(corner(facet.ac));
  return box;
}

// vật không còn: để trống chỗ của nó, lần dựng cây sau sẽ dọn
void GpuWorld::clearSlots(Object &object) {
  for (const uint32_t slot : object.slots) {
    facets.items[slot] = {NOWHERE, -1, {}, 0, {}, 0};
    dirtyFacets[slot / CLUMP] = 1;
    dirtyNodes[leafOf[slot]] = 1;
  }
  object.slots.clear();
}

// Gọi work(vật, tam giác) cho mọi tam giác đang có chỗ trong cây. Gom hết rồi mới chia cho các nhân: vật nhỏ thì nhiều,
// gọi các nhân dậy cho từng vật rất phí.
template <typename Work> void GpuWorld::eachTriangle(const std::vector<Object *> &list, Work work) {
  std::vector<uint32_t> starts{0};
  for (const Object *object : list)
    starts.push_back(starts.back() + static_cast<uint32_t>(object->slots.size()));
  parallelFor(static_cast<int>(starts.back()), [&](int first, int last) {
    size_t number = std::upper_bound(starts.begin(), starts.end(), static_cast<uint32_t>(first)) - starts.begin() - 1;
    for (int i = first; i < last; i++) {
      while (static_cast<uint32_t>(i) >= starts[number + 1])
        number++;
      work(*list[number], i - starts[number]);
    }
  });
}

// tám nút từ first trở đi không nút nào bị đánh dấu
bool GpuWorld::allClean(uint32_t first) const {
  uint64_t marks;
  if (first + 8 > dirtyNodes.size())
    return false;
  std::memcpy(&marks, &dirtyNodes[first], 8);
  return marks == 0;
}

// Tính lại hộp từ dưới lên. Con luôn đứng sau cha nên đi ngược mảng là đúng thứ tự.
void GpuWorld::refit(bool everything) {
  for (uint32_t i = mainNodes; i-- > 0;) {
    if (!everything && i % 8 == 7 && allClean(i - 7)) {
      i -= 7; // thường cả trăm nghìn nút chỉ vài nghìn nút đổi, nên bỏ qua từng tám nút một
      continue;
    }
    if (!everything && !dirtyNodes[i])
      continue;
    TreeNode &node = nodes.items[i];
    TreeBox box;
    if (node.count > 0) {
      for (uint32_t k = node.first; k < node.first + node.count; k++)
        box.include(boxOf(facets.items[k]));
    } else {
      for (const uint32_t k : {node.first, node.first + 1})
        if (nodes.items[k].low.x < 1e29f) {
          box.include(nodes.items[k].low);
          box.include(nodes.items[k].high);
        }
    }
    const bool empty = box.low.x > box.high.x;
    node.low = empty ? NOWHERE : box.low;
    node.high = empty ? NOWHERE : box.high;
    if (i > 0)
      dirtyNodes[parents[i]] = 1;
  }
}

std::unique_ptr<GpuWorld::Job> GpuWorld::collect() {
  for (const auto &[model, object] : objects)
    object->planted = {object->matrix.m[0][3], object->matrix.m[1][3], object->matrix.m[2][3]};
  auto fresh = std::make_unique<Job>();
  for (const auto &[model, object] : objects)
    for (uint32_t i = 0; i < object->watch->indices.size() / 3; i++)
      fresh->items.push_back({object->number, i});
  fresh->boxes.resize(fresh->items.size());
  std::vector<const Object *> owners;
  std::vector<uint32_t> starts{0};
  for (const auto &[model, object] : objects) {
    owners.push_back(object.get());
    starts.push_back(starts.back() + static_cast<uint32_t>(object->watch->indices.size() / 3));
  }
  parallelFor(static_cast<int>(starts.back()), [&](int first, int last) {
    size_t number = std::upper_bound(starts.begin(), starts.end(), static_cast<uint32_t>(first)) - starts.begin() - 1;
    for (int i = first; i < last; i++) {
      while (static_cast<uint32_t>(i) >= starts[number + 1])
        number++;
      fresh->boxes[i] = boxOf(facetOf(*owners[number], i - starts[number], false));
    }
  });
  return fresh;
}

// Thay cây chính bằng cây vừa dựng. Trong lúc nó dựng thì có vật đã dời, đã mất, nên mọi tam giác
// đều ghi lại theo chỗ hiện giờ.
void GpuWorld::adopt(Job &done) {
  lastAdopt = turn;
  std::unordered_map<uint64_t, Object *> byNumber;
  for (const auto &[model, object] : objects) {
    object->slots.clear();
    byNumber[object->number] = object.get();
  }
  mainNodes = static_cast<uint32_t>(done.nodes.size());
  mainFacets = static_cast<uint32_t>(done.items.size());
  nodes.items = std::move(done.nodes);
  facets.items.assign(mainFacets, {NOWHERE, -1, {}, 0, {}, 0});
  oldFacets.items = facets.items;
  details.items.assign(mainFacets, {});
  for (uint32_t slot = 0; slot < mainFacets; slot++) {
    const auto found = byNumber.find(done.items[done.order[slot]].object);
    if (found == byNumber.end() || hasStrayed(*found->second))
      continue; // đã mất, hay đã đi xa trong lúc cây đang dựng
    Object &object = *found->second;
    if (object.slots.empty())
      object.slots.resize(object.watch->indices.size() / 3);
    object.slots[done.items[done.order[slot]].triangle] = slot;
  }
  parents.assign(mainNodes, 0);
  leafOf.assign(mainFacets, 0);
  for (uint32_t i = 0; i < mainNodes; i++) {
    const TreeNode &node = nodes.items[i];
    if (node.count > 0)
      for (uint32_t k = node.first; k < node.first + node.count; k++)
        leafOf[k] = i;
    else
      parents[node.first] = parents[node.first + 1] = i;
  }
  std::vector<Object *> all;
  for (const auto &[model, object] : objects)
    all.push_back(object.get());
  eachTriangle(all, [&](const Object &object, uint32_t triangle) { write(object, triangle, object.slots[triangle], true); });
  dirtyNodes.assign(mainNodes, 0);
  dirtyFacets.assign(mainFacets / CLUMP + 1, 0);
  refit(true);
  std::fill(dirtyNodes.begin(), dirtyNodes.end(), char(0));
  nodes.all = facets.all = oldFacets.all = details.all = true;
}

// những vật chưa kịp vào cây chính, thường chỉ vài cái, dựng lại mỗi khung
void GpuWorld::buildExtra(const std::vector<Object *> &waiting) {
  extraRoot = 0;
  nodes.items.resize(mainNodes);
  facets.items.resize(mainFacets);
  oldFacets.items.resize(mainFacets);
  details.items.resize(mainFacets);
  std::vector<std::pair<const Object *, uint32_t>> items;
  std::vector<TreeBox> boxes;
  for (const Object *object : waiting)
    for (uint32_t i = 0; i < object->watch->indices.size() / 3; i++) {
      items.emplace_back(object, i);
      boxes.push_back(boxOf(facetOf(*object, i, false)));
    }
  if (items.empty())
    return;
  std::vector<TreeNode> small;
  std::vector<uint32_t> order;
  buildTree(boxes, small, order);
  extraRoot = mainNodes;
  for (TreeNode node : small) {
    node.first += node.count > 0 ? mainFacets : mainNodes;
    nodes.items.push_back(node);
  }
  const uint32_t count = static_cast<uint32_t>(order.size());
  facets.items.resize(mainFacets + count);
  oldFacets.items.resize(mainFacets + count);
  details.items.resize(mainFacets + count);
  for (uint32_t i = 0; i < count; i++)
    write(*items[order[i]].first, items[order[i]].second, mainFacets + i, true);
  nodes.changed.push_back({mainNodes, static_cast<uint32_t>(small.size())});
  facets.changed.push_back({mainFacets, count});
  oldFacets.changed.push_back({mainFacets, count});
  details.changed.push_back({mainFacets, count});
}

// gom các cụm vừa đổi thành từng khúc
static std::vector<GpuWorld::Range> rangesOf(std::vector<char> &marks, uint32_t size, uint32_t total) {
  std::vector<GpuWorld::Range> ranges;
  for (uint32_t i = 0; i < marks.size(); i++) {
    if (!marks[i])
      continue;
    marks[i] = 0;
    const uint32_t first = i * size, end = (std::min)(total, first + size);
    if (first >= total)
      break;
    if (!ranges.empty() && ranges.back().first + ranges.back().count + size * 2 >= first)
      ranges.back().count = end - ranges.back().first; // hở ít thì gửi luôn cả chỗ hở
    else
      ranges.push_back({first, end - first});
  }
  return ranges;
}

void GpuWorld::update(const Scene &scene, const FragmentShader &shader, const Sky &skyNow, float fogStart, float fogEnd, bool hideVeils) {
  turn++;
  changed = false;
  std::vector<Model *> models;
  for (Model *model : scene.get_models())
    if (model->mesh && model->mesh->indices.size() >= 3)
      models.push_back(model);

  // ---- lưới nào vừa bị sửa
  std::vector<Watch *> used;
  for (const Model *model : models) {
    std::shared_ptr<Watch> &watch = watches[model->mesh.get()];
    if (!watch) {
      watch = std::make_shared<Watch>();
      watch->mesh = model->mesh;
    }
    if (watch->seen != turn) {
      watch->seen = turn;
      used.push_back(watch.get());
    }
  }
  std::vector<int> shapes(used.size());
  parallelFor(static_cast<int>(used.size()), [&](int first, int last) {
    for (int i = first; i < last; i++) {
      shapes[i] = used[i]->shape;
      look(*used[i]);
    }
  });
  for (size_t i = 0; i < used.size(); i++) // đánh số ảnh phải làm lần lượt
    if (used[i]->shape != shapes[i] && used[i]->textures)
      for (const Texture &texture : *used[i]->textures)
        numberOf(used[i]->textures, texture);

  // ---- vật nào thêm, mất, dời
  std::vector<Object *> shifted, waiting;
  std::vector<GpuLook> table = looks.items;
  size_t waitingTriangles = 0;
  bool structure = false;
  for (const Model *model : models) {
    const std::shared_ptr<Watch> &watch = watches.at(model->mesh.get());
    std::unique_ptr<Object> &object = objects[model];
    const Mat4 matrix = model->getWorldMatrix();
    if (object && (object->watch != watch || object->shape != watch->shape)) { // thay lưới khác
      clearSlots(*object);
      object->watch = watch;
      object->shape = watch->shape;
      object->number = ++lastNumber;
      structure = true;
    }
    if (!object) {
      object = std::make_unique<Object>();
      object->watch = watch;
      object->shape = watch->shape;
      object->number = ++lastNumber;
      object->matrix = object->oldMatrix = matrix;
      if (freeOwners.empty()) {
        object->owner = static_cast<uint32_t>(table.size());
        table.emplace_back();
      } else {
        object->owner = freeOwners.back();
        freeOwners.pop_back();
      }
      structure = true;
    }
    const bool wasShifted = object->moved;
    object->oldMatrix = object->seen + 1 == turn ? object->matrix : matrix;
    object->moved = watch->moved || std::memcmp(object->matrix.m, matrix.m, sizeof(matrix.m)) != 0;
    object->matrix = matrix;
    object->normalMatrix = model->getNormalMatrix();
    object->seen = turn;
    if (object->moved && !object->slots.empty() && hasStrayed(*object)) {
      clearSlots(*object); // sang nằm tạm ở cây nhỏ
      structure = true;
    }
    if (object->moved)
      shifted.push_back(object.get());
    else if (wasShifted)
      changed = true; // khung trước còn dời, khung này mới đứng yên hẳn
    if (object->slots.empty()) {
      waiting.push_back(object.get());
      waitingTriangles += watch->indices.size() / 3;
    }

    const Look &surface = model->getLook();
    const bool ownColors = !watch->colors.empty();
    GpuLook &entry = table[object->owner];
    entry = {};
    entry.color = {float(surface.color.r), float(surface.color.g), float(surface.color.b)};
    entry.gloss = std::clamp(surface.gloss, 0.0f, 1.0f);
    entry.glow = surface.glow;
    entry.translucency = surface.translucency;
    entry.refraction = surface.refraction;
    entry.repeat = model->getRepeat();
    entry.flags = (watch->mesh->smooth ? 1 : 0) | (model->visible && !(hideVeils && isVeil(*model)) ? 0 : 2) | (ownColors ? 4 : 0) |
                  (ownColors && model->material ? 8 : 0) | (model->takesDecals ? 0 : 16);
    entry.image = -2;
    if (model->material && model->material->texture && !model->material->texture->empty() &&
        watch->uvs.size() == watch->indices.size())
      entry.image = numberOf(model->material->texture, model->material->texture->front());
  }
  std::erase_if(objects, [&](const auto &item) {
    if (item.second->seen == turn)
      return false;
    clearSlots(*item.second);
    freeOwners.push_back(item.second->owner);
    structure = true;
    return true;
  });
  std::erase_if(watches, [&](const auto &item) { return item.second->seen != turn; });
  untidy = untidy || structure || !shifted.empty();
  changed = changed || structure || !shifted.empty();

  // ---- cây
  // Dựng ngay tại chỗ thì khung này đứng cả trăm ms, nên chỉ làm lúc mới mở màn. Bình thường thì vật mới nằm tạm ở cây
  // nhỏ, dựng lại mỗi khung vài ms, chờ luồng khác dựng xong cây chính.
  const bool heavy = mainNodes == 0 || waitingTriangles > (std::max)(20000u, mainFacets / 2);
  if (heavy && !objects.empty()) {
    if (job.valid())
      job.get(); // cây đang dựng dở đã cũ
    const auto now = collect();
    buildTree(now->boxes, now->nodes, now->order);
    adopt(*now);
    untidy = false;
    waiting.clear();
  } else if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    const auto done = job.get();
    adopt(*done);
    waiting.clear();
    for (const auto &[model, object] : objects)
      if (object->slots.empty())
        waiting.push_back(object.get());
  } else {
    eachTriangle(shifted, [&](const Object &object, uint32_t triangle) { write(object, triangle, object.slots[triangle], false); });
    for (const Object *object : shifted) {
      for (const uint32_t slot : object->slots) {
        dirtyFacets[slot / CLUMP] = 1;
        dirtyNodes[leafOf[slot]] = 1;
      }
    }
    refit(false);
    std::vector<char> clumps(mainNodes / CLUMP + 1, 0);
    for (uint32_t i = 0; i < mainNodes; i++)
      if (i % 8 == 0 && allClean(i)) {
        i += 7;
      } else if (dirtyNodes[i]) {
        clumps[i / CLUMP] = 1;
        dirtyNodes[i] = 0;
      }
    nodes.changed = rangesOf(clumps, CLUMP, mainNodes);
    facets.changed = rangesOf(dirtyFacets, CLUMP, mainFacets);
    details.changed = facets.changed;
  }
  buildExtra(waiting);
  // Thay cây là phải ghi và gửi lại mọi tam giác, nên đừng thay khi chưa cần: chỉ khi cây nhỏ đã nặng, hay lâu rồi
  // chưa dọn. Vật đi xa đã tách ra nên cây cũ vẫn còn gọn.
  size_t outside = 0;
  for (const Object *object : waiting)
    outside += object->watch->indices.size() / 3;
  if (untidy && !job.valid() && (outside > 2500 || turn >= lastAdopt + (outside > 0 ? 120 : 600)) && !objects.empty()) {
    untidy = false;
    job = std::async(std::launch::async, [work = collect()]() mutable {
      buildTree(work->boxes, work->nodes, work->order);
      return std::move(work);
    });
  }
  changed = replace(looks, std::move(table)) || changed;

  // ---- đèn và trời
  std::vector<GpuLamp> lights;
  for (const PointLight *light : scene.get_lights()) {
    if (light->getIntensity() <= 0)
      continue; // đèn đang tắt
    GpuLamp lamp{};
    lamp.position = point(light->getPosition());
    lamp.radius = light->getRadius();
    lamp.color = point(light->getColor() * light->getIntensity());
    if (const auto *spot = dynamic_cast<const SpotLight *>(light)) {
      lamp.spot = 1;
      lamp.aim = point(spot->getAim());
      lamp.edge = std::cos(spot->getConeAngle());
      lamp.full = std::cos(spot->getConeAngle() * (1 - spot->getSoftness()));
    }
    lights.push_back(lamp);
  }
  changed = replace(lamps, std::move(lights)) || changed;
  std::vector<GpuDecal> stuck;
  const Camera *camera = scene.get_camera();
  // mỗi tia trúng đâu là phải thử hết các vết, nên trên card để ít hơn
  for (const DecalBox &box : collectDecals(scene.get_decals(), camera ? camera->pos : Vec3(), 64))
    stuck.push_back({point(box.x), -Vec3::multi(box.x, box.center), point(box.y), -Vec3::multi(box.y, box.center),
                     point(box.z), -Vec3::multi(box.z, box.center), point(box.up), box.alpha,
                     {float(box.color.r), float(box.color.g), float(box.color.b)}, numberOf(*box.owner, *box.texture)});
  changed = replace(decals, std::move(stuck)) || changed;
  const auto screen = [](const Color &c) { return TreePoint{float(c.r), float(c.g), float(c.b)}; };
  GpuSky now{};
  now.toSun = point(shader.getDistantLight().getDirection(Vec3()).normalize());
  now.sun = point(shader.getDistantLight().getRadiance(Vec3()));
  now.ambientUp = point(shader.ambient(Vec3(0, 1, 0)));
  now.ambientDown = point(shader.ambient(Vec3(0, -1, 0)));
  now.horizon = screen(skyNow.horizon);
  now.zenith = screen(skyNow.zenith);
  now.skySun = point(skyNow.toSun);
  now.sunColor = screen(skyNow.sunColor);
  now.fogStart = fogStart;
  now.fogEnd = fogEnd;
  now.stars = skyNow.stars;
  now.skyHasSun = skyNow.hasSun;
  changed = changed || std::memcmp(&now, &sky, sizeof(now)) != 0;
  sky = now;
}
