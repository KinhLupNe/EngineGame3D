/**
 * @file GpuWorld.h
 * @brief Cảnh ở dạng card màn hình đọc được, cập nhật mỗi khung hình
 * @detail Mọi tam giác của mọi vật nằm chung một cây hộp bao, tính theo thế giới, vì tia đi trong một
 * cây nhanh hơn hẳn đi trong nhiều cây lồng nhau (đo được 2,6 lần). Vật nào động đậy thì chỉ sửa
 * tam giác của nó và những hộp chứa nó. Sửa mãi thì hộp phình ra, nên có một luồng khác dựng lại cây
 * cho gọn, xong lúc nào thay lúc đó. Vật mới thêm nằm tạm ở một cây nhỏ tới lần thay kế tiếp.
 */
#ifndef GPU_WORLD_H
#define GPU_WORLD_H
#include "engine/render/BoxTree.h"
#include "engine/render/FragmentShader.h"
#include "engine/render/Sky.h"
#include "engine/scene/Scene.h"
#include <future>
#include <memory>
#include <unordered_map>
#include <vector>

// Thứ tự và kích thước các struct phải khớp từng byte với shaders/PathTracer.hlsl
struct GpuFacet {
  TreePoint a;
  int32_t image; // -1 là không có ảnh
  TreePoint ab;
  uint32_t color; // r, g, b mỗi thứ một byte
  TreePoint ac;
  uint32_t owner; // số thứ tự trong looks
};

struct GpuDetail {
  TreePoint n0;
  float u0;
  TreePoint n1;
  float v0;
  TreePoint n2;
  float u1;
  float v1, u2, v2, pad;
};

struct GpuLook {
  TreePoint color;
  float gloss;
  float glow, refraction, repeat;
  uint32_t flags; // 1 mặt cong, 2 ẩn với mắt, 4 lưới có màu riêng, 8 nhân thêm màu vật liệu,
                  // 16 không dính vết dán
  int32_t image;  // -2 là dùng ảnh của lưới
  float translucency;
  uint32_t pad[2];
};

struct GpuLamp {
  TreePoint position;
  float radius;
  TreePoint color;
  float spot; // 1 là đèn nón
  TreePoint aim;
  float edge;
  float full;
  TreePoint pad;
};

struct GpuDecal {
  TreePoint x; float shiftX; // đưa một điểm về hệ trục của hộp
  TreePoint y; float shiftY;
  TreePoint z; float shiftZ;
  TreePoint up; float alpha;
  TreePoint color; int32_t image;
};

struct GpuImage {
  // kind: 0 kín, 1 thủng lỗ, 2 trong mờ. levels: có mấy bản thu nhỏ, nằm nối tiếp nhau từ first, bản đầu là ảnh gốc
  uint32_t first, side, kind, levels;
};

struct GpuSky {
  TreePoint toSun, sun, ambientUp, ambientDown, horizon, zenith, skySun, sunColor;
  float fogStart, fogEnd, stars;
  uint32_t skyHasSun;
};

class GpuWorld {
public:
  struct Range {
    uint32_t first, count;
  };

  // một mảng trong bộ nhớ, kèm những khúc vừa đổi cần gửi lại cho card
  template <typename T> struct Part {
    std::vector<T> items;
    std::vector<Range> changed;
    bool all = true; // gửi lại hết
  };

private:
  // Theo dõi một lưới, vì game sửa thẳng vào lưới mà không báo ai
  struct Watch {
    std::shared_ptr<Mesh> mesh; // giữ lại để địa chỉ không bị lưới khác dùng mất
    std::vector<Vertex> vertices, oldVertices;
    std::vector<uint32_t> indices;
    std::vector<Color> colors;
    std::vector<Vec2> uvs;
    std::vector<uint16_t> imageNumbers;
    std::shared_ptr<const std::vector<Texture>> textures;
    uint64_t textureId = 0; // của ảnh đầu, đổi thì file ảnh vừa được nạp lại
    int shape = 0;        // tăng khi số tam giác, màu hay ảnh đổi
    bool moved = false;   // khung này có đỉnh dời chỗ
    bool wasMoved = false;
    uint64_t seen = 0;
  };

  struct Object {
    std::shared_ptr<Watch> watch;
    int shape = 0;
    Mat4 matrix, oldMatrix, normalMatrix;
    TreePoint planted{}; // nằm ở đâu lúc cây bắt đầu dựng
    bool moved = false;
    uint32_t owner = 0;
    std::vector<uint32_t> slots; // tam giác thứ i nằm ở đâu trong facets, trống là đang ở cây nhỏ
    uint64_t seen = 0;
    uint64_t number = 0; // không trùng với vật nào khác, kể cả vật cũ ở cùng địa chỉ
  };

  // cây dựng ở luồng khác
  struct Job {
    struct Item {
      uint64_t object;
      uint32_t triangle;
    };
    std::vector<Item> items;
    std::vector<TreeBox> boxes;
    std::vector<TreeNode> nodes;
    std::vector<uint32_t> order;
  };

  std::unordered_map<const Mesh *, std::shared_ptr<Watch>> watches;
  std::unordered_map<const Model *, std::unique_ptr<Object>> objects;
  std::unordered_map<uint64_t, int> imageNumbers; // theo Texture::getId
  std::vector<std::shared_ptr<const std::vector<Texture>>> keptTextures;
  std::vector<uint32_t> freeOwners;
  std::vector<uint32_t> parents, leafOf;  // cha của mỗi nút, lá chứa mỗi tam giác, của cây chính
  std::vector<char> dirtyNodes, dirtyFacets; // mỗi ô đánh dấu một cụm
  uint32_t mainNodes = 0, mainFacets = 0;
  std::future<std::unique_ptr<Job>> job;
  uint64_t turn = 0, lastNumber = 0, lastAdopt = 0;
  bool untidy = false; // từ lần dựng trước tới giờ có gì động đậy

  int numberOf(const std::shared_ptr<const std::vector<Texture>> &owner, const Texture &texture);
  void look(Watch &watch);
  void write(const Object &object, uint32_t triangle, uint32_t slot, bool withOld);
  GpuFacet facetOf(const Object &object, uint32_t triangle, bool old) const;
  void clearSlots(Object &object);
  bool hasStrayed(const Object &object) const;
  std::unique_ptr<Job> collect();
  void adopt(Job &done);
  void refit(bool everything);
  bool allClean(uint32_t first) const;
  template <typename Work> void eachTriangle(const std::vector<Object *> &list, Work work);
  void buildExtra(const std::vector<Object *> &waiting);

public:
  Part<TreeNode> nodes;
  Part<GpuFacet> facets;
  Part<GpuFacet> oldFacets; // của khung trước, chỉ những khúc trong changed là phải gửi, còn lại
                            // card tự chép từ facets trước khi nhận khung mới
  Part<GpuDetail> details;
  Part<GpuLook> looks;
  Part<GpuLamp> lamps;
  Part<GpuDecal> decals;
  Part<GpuImage> images;
  Part<uint32_t> texels;
  uint32_t extraRoot = 0; // cây nhỏ bắt đầu ở nút nào, 0 là không có
  GpuSky sky{};
  bool changed = true;    // có gì khác lần update trước không, kể cả đèn và trời

  GpuWorld() = default;
  ~GpuWorld();

  // Gọi đúng một lần mỗi khung hình, vì nó nhớ vật nằm ở đâu lần trước.
  // hideVeils: mắt không thấy các tấm trong mờ, vì có chỗ khác vẽ chúng rồi. Trong gương thì vẫn thấy.
  void update(const Scene &scene, const FragmentShader &shader, const Sky &sky, float fogStart, float fogEnd, bool hideVeils = false);

  // tấm trong mờ dán ảnh, như luồng đèn giả, không phải thủy tinh
  static bool isVeil(const Model &model) {
    const Texture *texture = model.mesh ? model.getTexture(0) : nullptr;
    return texture && texture->getKind() == Texture::Kind::TRANSLUCENT && model.getLook().refraction <= 0;
  }

  int getTriangleCount() const { return static_cast<int>(facets.items.size()); }
};
#endif
