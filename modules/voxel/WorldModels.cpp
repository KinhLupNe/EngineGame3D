#include "modules/voxel/WorldModels.h"
#include "engine/platform/Parallel.h"
#include "modules/voxel/WorldMesh.h"
#include <algorithm>

WorldModels::WorldModels(const World &world)
  : world(world), columns((world.getWidth() + SIZE - 1) / SIZE),
    layers((world.getHeight() + SIZE - 1) / SIZE), rows((world.getDepth() + SIZE - 1) / SIZE),
    models(static_cast<size_t>(columns) * layers * rows, Model(Vec3(0, 0, 0))) {
  parallelFor(static_cast<int>(models.size()), [&](int first, int last) {
    for (int i = first; i < last; i++)
      rebuild(i % columns, i / columns % layers, i / columns / layers);
  });
}

void WorldModels::rebuild(int column, int layer, int row) {
  const int x = column * SIZE, y = layer * SIZE, z = row * SIZE;
  models[(static_cast<size_t>(row) * layers + layer) * columns + column].mesh =
      std::make_shared<Mesh>(buildWorldMesh(world, x, y, z, (std::min)(x + SIZE, world.getWidth()),
                                            (std::min)(y + SIZE, world.getHeight()),
                                            (std::min)(z + SIZE, world.getDepth())));
}

void WorldModels::addTo(Scene &scene) {
  for (Model &model : models)
    scene.addModel(&model);
}

void WorldModels::rebuildAround(int x, int y, int z) {
  // góc khuất phụ thuộc cả khối chéo bên cạnh, nên mọi mảnh cách không quá một khối đều đổi
  const auto first = [](int v) { return (std::max)(0, v - 1) / SIZE; };
  const auto last = [](int v, int count) { return (std::min)((v + 1) / SIZE, count - 1); };
  for (int row = first(z); row <= last(z, rows); row++)
    for (int layer = first(y); layer <= last(y, layers); layer++)
      for (int column = first(x); column <= last(x, columns); column++)
        rebuild(column, layer, row);
}
