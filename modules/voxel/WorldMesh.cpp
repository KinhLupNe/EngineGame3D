#include "modules/voxel/WorldMesh.h"
#include <array>
#include <unordered_map>

// Ghép các ô vuông thành lưới, đỉnh trùng vị trí thì dùng chung
struct QuadBuilder {
  Mesh mesh;
  std::unordered_map<Vec3, uint32_t> vertexMap;

  // Lấy index của một vị trí, thêm mới nếu chưa có
  uint32_t getVertexIndex(const Vec3 &pos) {
    auto it = vertexMap.find(pos);
    if (it != vertexMap.end()) {
      return it->second;
    } else {
      const auto newIndex = static_cast<uint32_t>(mesh.vertices.size());
      mesh.vertices.emplace_back(pos, Vec3(0, 0, 0));
      vertexMap[pos] = newIndex;
      return newIndex;
    }
  }

  // Thêm một quad với 4 đỉnh không lặp.
  // open: độ thoáng ở 4 góc, theo thứ tự pos, pos + du, pos + du + dv, pos + dv
  void addQuad(const Vec3 &pos, const Vec3 &normal, const Color &color,
               const std::array<float, 4> &open) {
    mesh.triangleColors.insert(mesh.triangleColors.end(), 2, color);
    Vec3 du, dv;
    // Xác định hai cạnh vuông góc
    if (normal.x != 0) {
      du = Vec3{0, 1, 0};
      dv = Vec3{0, 0, 1};
    } else if (normal.y != 0) {
      du = Vec3{1, 0, 0};
      dv = Vec3{0, 0, 1};
    } else {
      du = Vec3{1, 0, 0};
      dv = Vec3{0, 1, 0};
    }

    // Lấy index (tự động thêm mới nếu cần) từ 4 đỉnh của quad
    const uint32_t corner[4] = {getVertexIndex(pos), getVertexIndex(pos + du),
                                getVertexIndex(pos + du + dv), getVertexIndex(pos + dv)};

    // Ảnh luôn đứng thẳng và không bị soi gương khi nhìn từ ngoài vào
    const auto uvOf = [&](int i) {
      const float d = i == 1 || i == 2 ? 1.0f : 0.0f; // đã đi theo du chưa
      const float e = i >= 2 ? 1.0f : 0.0f;           // đã đi theo dv chưa
      if (normal.x != 0)
        return Vec2(normal.x > 0 ? 1 - e : e, d);
      if (normal.y != 0)
        return Vec2(d, normal.y > 0 ? 1 - e : e);
      return Vec2(normal.z > 0 ? d : 1 - d, e);
    };

    // Chia đôi theo đường chéo nối hai góc thoáng hơn, để vệt tối tròn đều ở mọi góc
    const int first = open[0] + open[2] >= open[1] + open[3] ? 0 : 1;
    int order[6] = {first, first + 1, first + 2, first, first + 2, (first + 3) % 4};
    // du x dv ngược hướng normal thì đảo chiều, để mặt trước quay ra ngoài
    if (Vec3::multi(du * dv, normal) < 0.0f) {
      std::swap(order[1], order[2]);
      std::swap(order[4], order[5]);
    }
    for (int i : order) {
      mesh.indices.push_back(corner[i]);
      mesh.cornerOcclusion.push_back(open[i]);
      mesh.cornerUVs.push_back(uvOf(i));
    }
  }
};

Mesh buildWorldMesh(const World &world) {
  return buildWorldMesh(world, 0, 0, 0, world.getWidth(), world.getHeight(), world.getDepth());
}

Mesh buildWorldMesh(const World &world, int x0, int y0, int z0, int x1, int y1, int z1) {
  // góc có 0, 1, 2 hay 3 khối kề bên chắn thì tối dần
  static const float OPENNESS[4] = {1.0f, 0.8f, 0.62f, 0.45f};

  const BlockSet &blocks = world.getBlockSet();
  QuadBuilder builder;
  Mesh &mesh = builder.mesh;
  mesh.textures = blocks.textures;
  struct Cell {
    int x, y, z;
    Cell operator+(const Cell &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Cell operator-() const { return {-x, -y, -z}; }
  };
  const auto idAt = [&](const Cell &c) { return world.getBlock(c.x, c.y, c.z); };
  const auto isSolid = [&](const Cell &c) { return world.isOpaque(c.x, c.y, c.z); };

  const auto addFace = [&](const Cell &cell, const Cell &normal) {
    const Cell front = cell + normal;
    const BlockId id = idAt(cell);
    const BlockKind &kind = blocks.kinds[id];
    if (isSolid(front))
      return; // mặt bị khối bên cạnh che
    if (kind.joinsSame && idAt(front) == id)
      return; // hai tấm kính ghép liền thì không có vách ở giữa
    // hai trục của mặt, phải khớp với du, dv trong Mesh::addQuad
    const Cell du = normal.x ? Cell{0, 1, 0} : Cell{1, 0, 0};
    const Cell dv = normal.z ? Cell{0, 1, 0} : Cell{0, 0, 1};
    const auto openness = [&](const Cell &u, const Cell &v) {
      const bool sideU = isSolid(front + u), sideV = isSolid(front + v);
      // hai bên cùng chắn thì góc kín hẳn, khối ở chéo có hay không cũng vậy
      return OPENNESS[sideU && sideV ? 3 : sideU + sideV + isSolid(front + u + v)];
    };
    // mặt hướng dương nằm ở phía xa của khối
    const Cell corner = normal.x + normal.y + normal.z > 0 ? front : cell;
    builder.addQuad(Vec3(static_cast<float>(corner.x), static_cast<float>(corner.y),
                      static_cast<float>(corner.z)),
                 Vec3(static_cast<float>(normal.x), static_cast<float>(normal.y),
                      static_cast<float>(normal.z)),
                 mesh.textures ? Color() : normal.y > 0 ? kind.top : kind.side,
                 {openness(-du, -dv), openness(du, -dv), openness(du, dv), openness(-du, dv)});
    if (mesh.textures)
      mesh.triangleTextures.insert(mesh.triangleTextures.end(), 2,
                                   normal.y > 0   ? kind.topImage
                                   : normal.y < 0 ? kind.bottomImage
                                                  : kind.sideImage);
  };

  for (int z = z0; z < z1; ++z)
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) {
        const Cell cell{x, y, z};
        if (idAt(cell) == AIR)
          continue;
        for (const Cell &normal : {Cell{1, 0, 0}, Cell{-1, 0, 0}, Cell{0, 1, 0}, Cell{0, -1, 0},
                                   Cell{0, 0, 1}, Cell{0, 0, -1}})
          addFace(cell, normal);
      }
  return std::move(builder.mesh);
}
