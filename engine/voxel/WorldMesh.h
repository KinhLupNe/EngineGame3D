#ifndef WORLD_MESH_H
#define WORLD_MESH_H
#include "engine/scene/Mesh.h"
#include "engine/voxel/World.h"

// Dựng lưới cho cả thế giới, bỏ các mặt bị khối bên cạnh che (neighbor-face culling).
// textures lấy từ makeBlockTextures, bỏ trống thì khối có màu trơn.
Mesh buildWorldMesh(const World &world,
                    std::shared_ptr<const std::vector<Texture>> textures = nullptr);
#endif
