#ifndef WORLD_MESH_H
#define WORLD_MESH_H
#include "engine/scene/Mesh.h"
#include "modules/voxel/World.h"

// Dựng lưới cho cả thế giới, bỏ các mặt bị khối bên cạnh che (neighbor-face culling)
Mesh buildWorldMesh(const World &world);
#endif
