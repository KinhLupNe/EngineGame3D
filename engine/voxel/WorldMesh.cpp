#include "engine/voxel/WorldMesh.h"
#include "engine/voxel/BlockTextures.h"

Mesh buildWorldMesh(const World &world,
                    std::shared_ptr<const std::vector<Texture>> textures) {
  // góc có 0, 1, 2 hay 3 khối kề bên chắn thì tối dần
  static const float OPENNESS[4] = {1.0f, 0.8f, 0.62f, 0.45f};

  Mesh mesh;
  mesh.textures = std::move(textures);
  struct Cell {
    int x, y, z;
    Cell operator+(const Cell &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Cell operator-() const { return {-x, -y, -z}; }
  };
  const auto typeAt = [&](const Cell &c) { return world.getDataBlock(c.x, c.y, c.z); };
  const auto isSolid = [&](const Cell &c) { return isOpaque(typeAt(c)); };

  const auto addFace = [&](const Cell &cell, const Cell &normal) {
    const Cell front = cell + normal;
    const BlockType type = typeAt(cell);
    if (isSolid(front))
      return; // mặt bị khối bên cạnh che
    if (type == BlockType::GLASS && typeAt(front) == type)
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
    mesh.addQuad(Vec3(static_cast<float>(corner.x), static_cast<float>(corner.y),
                      static_cast<float>(corner.z)),
                 Vec3(static_cast<float>(normal.x), static_cast<float>(normal.y),
                      static_cast<float>(normal.z)),
                 mesh.textures ? Color() : blockColor(type, normal.y > 0),
                 {openness(-du, -dv), openness(du, -dv), openness(du, dv), openness(-du, dv)});
    if (mesh.textures)
      mesh.triangleTextures.insert(mesh.triangleTextures.end(), 2, blockTexture(type, normal.y));
  };

  for (int z = 0; z < world.getDepth(); ++z)
    for (int y = 0; y < world.getHeight(); ++y)
      for (int x = 0; x < world.getWidth(); ++x) {
        const Cell cell{x, y, z};
        if (typeAt(cell) == BlockType::AIR)
          continue;
        for (const Cell &normal : {Cell{1, 0, 0}, Cell{-1, 0, 0}, Cell{0, 1, 0}, Cell{0, -1, 0},
                                   Cell{0, 0, 1}, Cell{0, 0, -1}})
          addFace(cell, normal);
      }
  // bảng tra chỉ cần lúc dựng, giữ lại tốn bộ nhớ hơn cả chính cái lưới
  std::unordered_map<Vec3, uint32_t>().swap(mesh.vertexMap);
  return mesh;
}
