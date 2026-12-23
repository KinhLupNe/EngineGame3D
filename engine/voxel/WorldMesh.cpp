#include "engine/voxel/WorldMesh.h"

Mesh buildWorldMesh(const World &world) {
  Mesh mesh;
  const auto isSolid = [&](int x, int y, int z) {
    return world.getDataBlock(x, y, z) != BlockType::AIR;
  };
  for (int z = 0; z < world.getDepth(); ++z)
    for (int y = 0; y < world.getHeight(); ++y)
      for (int x = 0; x < world.getWidth(); ++x) {
        if (!isSolid(x, y, z))
          continue;
        const BlockType type = world.getDataBlock(x, y, z);
        const Color side = blockColor(type, false);
        const float fx = static_cast<float>(x);
        const float fy = static_cast<float>(y);
        const float fz = static_cast<float>(z);
        if (!isSolid(x + 1, y, z))
          mesh.addQuad({fx + 1, fy, fz}, {1, 0, 0}, side);
        if (!isSolid(x - 1, y, z))
          mesh.addQuad({fx, fy, fz}, {-1, 0, 0}, side);
        if (!isSolid(x, y + 1, z))
          mesh.addQuad({fx, fy + 1, fz}, {0, 1, 0}, blockColor(type, true));
        if (!isSolid(x, y - 1, z))
          mesh.addQuad({fx, fy, fz}, {0, -1, 0}, side);
        if (!isSolid(x, y, z + 1))
          mesh.addQuad({fx, fy, fz + 1}, {0, 0, 1}, side);
        if (!isSolid(x, y, z - 1))
          mesh.addQuad({fx, fy, fz}, {0, 0, -1}, side);
      }
  // bảng tra chỉ cần lúc dựng, giữ lại tốn bộ nhớ hơn cả chính cái lưới
  std::unordered_map<Vec3, uint32_t>().swap(mesh.vertexMap);
  return mesh;
}
