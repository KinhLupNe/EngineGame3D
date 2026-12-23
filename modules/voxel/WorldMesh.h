#ifndef WORLD_MESH_H
#define WORLD_MESH_H
#include "engine/scene/Mesh.h"
#include "modules/voxel/World.h"

// Dựng lưới cho cả thế giới, bỏ các mặt bị khối bên cạnh che (neighbor-face culling)
Mesh buildWorldMesh(const World &world);

// chỉ dựng các khối từ (x0, y0, z0) tới trước (x1, y1, z1)
Mesh buildWorldMesh(const World &world, int x0, int y0, int z0, int x1, int y1, int z1);
#endif
