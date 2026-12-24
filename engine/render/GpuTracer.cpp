#include "engine/render/GpuTracer.h"
#include "engine/platform/Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
// CMake dùng fxc biên dịch shaders/PathTracer.hlsl thành những file này
#include "shaders/Finish.h"
#include "shaders/Gather.h"
#include "shaders/Prepare.h"
#include "shaders/Smooth.h"
#include "shaders/Trace.h"
#include "shaders/TraceLive.h"
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;
using Float3 = TreePoint;

namespace {
// mở một lần rồi mọi lần chụp ảnh dùng chung
struct Card {
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<ID3D11ComputeShader> trace, traceLive, gather, prepare, smooth, finish;
  std::string name;
  bool ready = false;

  Card() {
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
      return;
    ComPtr<IDXGIFactory6> newer;
    factory.As(&newer);
    for (UINT i = 0;; i++) {
      // máy xách tay thường có hai card, hỏi card mạnh trước
      ComPtr<IDXGIAdapter1> adapter;
      const HRESULT found = newer ? newer->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))
                                  : factory->EnumAdapters1(i, &adapter);
      if (FAILED(found))
        return;
      DXGI_ADAPTER_DESC1 desc{};
      adapter->GetDesc1(&desc);
      if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
        continue; // card giả chạy bằng CPU, chậm hơn bộ dò tia CPU của mình
      const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
      if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &level, 1,
                                   D3D11_SDK_VERSION, &device, nullptr, &context)))
        continue;
      const auto make = [&](const BYTE *code, size_t size, ComPtr<ID3D11ComputeShader> &out) {
        return SUCCEEDED(device->CreateComputeShader(code, size, nullptr, &out));
      };
      if (!make(TraceCode, sizeof(TraceCode), trace) || !make(TraceLiveCode, sizeof(TraceLiveCode), traceLive) || !make(GatherCode, sizeof(GatherCode), gather) ||
          !make(PrepareCode, sizeof(PrepareCode), prepare) || !make(SmoothCode, sizeof(SmoothCode), smooth) ||
          !make(FinishCode, sizeof(FinishCode), finish))
        continue;
      char text[256] = {};
      WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, text, sizeof(text) - 1, nullptr, nullptr);
      name = text;
      ready = true;
      return;
    }
  }

  // Không bao giờ hủy: lúc chương trình tắt thì Windows tự thu lại, còn tự hủy ở đó dễ sập
  static Card *&current() {
    static Card *card = new Card;
    return card;
  }
};

struct Buffer {
  ComPtr<ID3D11Buffer> data;
  ComPtr<ID3D11ShaderResourceView> read;
  ComPtr<ID3D11UnorderedAccessView> write;
  UINT room = 0;

  bool create(ID3D11Device *device, UINT stride, UINT count, const void *initial) {
    data.Reset();
    read.Reset();
    write.Reset();
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = stride * (std::max)(1u, count);
    desc.Usage = initial ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (initial ? 0 : D3D11_BIND_UNORDERED_ACCESS);
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = stride;
    D3D11_SUBRESOURCE_DATA source{initial, 0, 0};
    return SUCCEEDED(device->CreateBuffer(&desc, initial ? &source : nullptr, &data)) &&
           SUCCEEDED(device->CreateShaderResourceView(data.Get(), nullptr, &read)) &&
           (initial || SUCCEEDED(device->CreateUnorderedAccessView(data.Get(), nullptr, &write)));
  }

  template <typename T> bool load(ID3D11Device *device, const std::vector<T> &items) {
    static const T empty{};
    return create(device, sizeof(T), static_cast<UINT>(items.size()), items.empty() ? &empty : items.data());
  }

  // chỉ gửi phần vừa đổi. Mảng to ra thì xin chỗ mới, chừa dư để khỏi xin lại hoài.
  template <typename T> bool follow(ID3D11Device *device, ID3D11DeviceContext *context, GpuWorld::Part<T> &part) {
    const UINT count = static_cast<UINT>(part.items.size());
    bool good = true;
    if (!data || count > room) {
      room = count + count / 4 + 16;
      good = create(device, sizeof(T), room, nullptr);
      part.all = true;
    }
    if (part.all) {
      part.changed.clear();
      if (count > 0)
        part.changed.push_back({0, count});
    }
    for (const GpuWorld::Range &range : part.changed)
      if (good) {
        const D3D11_BOX box{static_cast<UINT>(range.first * sizeof(T)), 0, 0,
                            static_cast<UINT>((range.first + range.count) * sizeof(T)), 1, 1};
        context->UpdateSubresource(data.Get(), 0, &box, &part.items[range.first], 0, 0);
      }
    part.changed.clear();
    part.all = false;
    return good;
  }
};

// khớp với cbuffer Frame trong file .hlsl
struct Frame {
  Float3 eye; uint32_t width;
  Float3 forward; uint32_t height;
  Float3 right; uint32_t seed;
  Float3 up; uint32_t samples;
  Float3 lensRight; float aperture;
  Float3 lensUp; float focus;
  Float3 toSun; uint32_t bounces;
  Float3 sun; uint32_t lampCount;
  Float3 ambientUp; float fogStart;
  Float3 ambientDown; float fogEnd;
  Float3 horizon; float stars;
  Float3 zenith; uint32_t skyHasSun;
  Float3 skySun; float vignette;
  Float3 sunColor; uint32_t nodeCount;
  Float3 oldEye; uint32_t mode;
  Float3 oldForward; uint32_t smoothing;
  Float3 oldRight; uint32_t stride;
  Float3 oldUp; float pixelSize;
  uint32_t live, extraRoot, decalCount, thin;
};
static_assert(sizeof(Frame) == 19 * 16);

Float3 times(const Float3 &v, float t) { return {v.x * t, v.y * t, v.z * t}; }

bool same(const Float3 &a, const Float3 &b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
} // namespace

GpuView GpuView::from(const Camera &camera, int width, int height) {
  const auto point = [](const Vec3 &v) { return TreePoint{v.x, v.y, v.z}; };
  GpuView view{};
  view.eye = point(camera.pos);
  view.forward = point(camera.getForward());
  view.right = point(camera.getRight());
  view.up = point(camera.getUp());
  view.halfHeight = std::tan(camera.fovY * 0.5f);
  view.halfWidth = view.halfHeight * camera.aspect;
  view.width = width;
  view.height = height;
  return view;
}

bool GpuView::sameEye(const GpuView &o) const {
  return same(eye, o.eye) && same(forward, o.forward) && same(right, o.right) && same(up, o.up) &&
         halfWidth == o.halfWidth && halfHeight == o.halfHeight && width == o.width && height == o.height &&
         bounces == o.bounces && aperture == o.aperture && focus == o.focus && live == o.live;
}

struct GpuTracer::Impl {
  Card &card;
  Buffer nodes, facets, oldFacets, details, looks, lamps, decals, images, texels, linearOf;
  Buffer fresh, tint, bare, was, clean, guide[2], sum[2], sumTint[2], sumBare[2], soft[2], picture;
  ComPtr<ID3D11Buffer> constants, staging;
  Frame frame{};
  GpuView last{};
  bool restart = true;  // bỏ hết những gì đã dồn
  bool sceneMoved = false; // cảnh khác khung trước, không cộng dồn thẳng được
  bool waiting = false; // đã giao việc mà chưa lấy hình về
  int turn = 0;         // khung này ghi vào bộ nào trong hai bộ
  uint32_t seed = 0;
  int passes = 0;
  float samples = 1;    // tự chỉnh theo sức của card
  int fewer = 0;        // một tia mà card vẫn không kịp thì bớt việc: bóng mềm và ánh hắt chỉ dò cho một nửa (1) hay một phần tư (2) số điểm ảnh
  int patience = 0;     // đổi rồi thì chờ một lúc xem sao, khỏi nhấp nháy qua lại
  std::vector<uint32_t> shown;
  int width = 0, height = 0;

  // đồng hồ trên card, đọc chậm vài khung để không phải chờ
  struct Clock {
    ComPtr<ID3D11Query> disjoint, start, end;
    int samples = 0; // 0 là đang rảnh
  };
  Clock clocks[4];
  int clock = 0;
  float milliseconds = 0;

  explicit Impl(Card &card) : card(card) {
    std::vector<float> table(256);
    for (int i = 0; i < 256; i++) {
      const float c = i / 255.0f;
      table[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
    linearOf.load(card.device.Get(), table);
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(Frame);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    card.device->CreateBuffer(&desc, nullptr, &constants);
    for (Clock &c : clocks) {
      const D3D11_QUERY_DESC wide{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
      card.device->CreateQuery(&wide, &c.disjoint);
      card.device->CreateQuery(&stamp, &c.start);
      card.device->CreateQuery(&stamp, &c.end);
    }
  }

  bool resize(int w, int h) {
    width = w;
    height = h;
    restart = true;
    waiting = false;
    const UINT count = static_cast<UINT>(w) * h;
    ID3D11Device *device = card.device.Get();
    bool good = fresh.create(device, 16, count, nullptr) && tint.create(device, 16, count, nullptr) &&
                bare.create(device, 16, count, nullptr) && was.create(device, 16, count, nullptr) && clean.create(device, 16, count, nullptr) &&
                picture.create(device, 4, count, nullptr);
    for (int i = 0; i < 2; i++) {
      good = good && guide[i].create(device, 16, count, nullptr) && sum[i].create(device, 16, count, nullptr) &&
             sumTint[i].create(device, 16, count, nullptr) && sumBare[i].create(device, 16, count, nullptr) &&
             soft[i].create(device, 16, count, nullptr);
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = count * 4;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    good = good && SUCCEEDED(device->CreateBuffer(&desc, nullptr, staging.ReleaseAndGetAddressOf()));
    shown.assign(count, 0);
    return good;
  }

  void sendFrame() {
    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(card.context->Map(constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
      std::memcpy(map.pData, &frame, sizeof(frame));
      card.context->Unmap(constants.Get(), 0);
    }
  }

  struct Bind {
    UINT slot;
    const Buffer *buffer;
  };

  void run(ID3D11ComputeShader *shader, std::initializer_list<Bind> inputs, std::initializer_list<const Buffer *> outputs) {
    ID3D11DeviceContext *context = card.context.Get();
    ID3D11UnorderedAccessView *writes[6] = {};
    UINT count = 0;
    for (const Buffer *output : outputs)
      writes[count++] = output->write.Get();
    for (const Bind &input : inputs)
      context->CSSetShaderResources(input.slot, 1, input.buffer->read.GetAddressOf());
    context->CSSetUnorderedAccessViews(0, 6, writes, nullptr);
    context->CSSetShader(shader, nullptr, 0);
    context->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
    // gỡ ra ngay, vì bước sau đọc đúng thứ bước này vừa ghi
    ID3D11UnorderedAccessView *none[6] = {};
    ID3D11ShaderResourceView *nothing[14] = {};
    context->CSSetUnorderedAccessViews(0, 6, none, nullptr);
    context->CSSetShaderResources(0, 14, nothing);
  }

  // chỉnh số tia cho vừa thời gian được cấp
  void readClocks(float wanted) {
    for (Clock &c : clocks) {
      if (c.samples == 0)
        continue;
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT wide{};
      UINT64 start = 0, end = 0;
      ID3D11DeviceContext *context = card.context.Get();
      if (context->GetData(c.disjoint.Get(), &wide, sizeof(wide), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          context->GetData(c.start.Get(), &start, sizeof(start), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          context->GetData(c.end.Get(), &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        continue;
      const int used = c.samples;
      c.samples = 0;
      if (wide.Disjoint || wide.Frequency == 0)
        continue;
      milliseconds = static_cast<float>(static_cast<double>(end - start) * 1000 / wide.Frequency);
      const float goal = std::clamp(used * wanted / (std::max)(0.05f, milliseconds), 1.0f, 48.0f);
      samples += (goal - samples) * (goal < samples ? 0.6f : 0.3f); // quá tay thì giảm nhanh, tăng thì từ từ
    }
  }
};

GpuTracer::GpuTracer() : impl(std::make_unique<Impl>(*Card::current())) {}
GpuTracer::~GpuTracer() = default;

std::unique_ptr<GpuTracer> GpuTracer::create() {
  const Card &card = *Card::current();
  if (!card.ready) {
    Log::warn("Không có card màn hình phù hợp, chụp ảnh sẽ tính bằng CPU nên chậm hơn");
    return nullptr;
  }
  static const bool told = [&] {
    Log::info("Chụp ảnh bằng card " + card.name);
    return true;
  }();
  (void)told;
  return std::unique_ptr<GpuTracer>(new GpuTracer);
}

const std::string &GpuTracer::getCardName() { return Card::current()->name; }

int GpuTracer::getPasses() const { return impl->passes; }

int GpuTracer::getSamples() const { return static_cast<int>(impl->frame.samples); }

float GpuTracer::getMilliseconds() const { return impl->milliseconds; }

Color GpuTracer::colorAt(int x, int y) const {
  const uint32_t packed = impl->shown[static_cast<size_t>(y) * impl->width + x];
  return {static_cast<uint8_t>(packed), static_cast<uint8_t>(packed >> 8), static_cast<uint8_t>(packed >> 16)};
}

void GpuTracer::setWorld(GpuWorld &world) {
  Impl &d = *impl;
  ID3D11Device *device = d.card.device.Get();
  ID3D11DeviceContext *context = d.card.context.Get();
  // hình khung trước: chép ngay trên card, trước khi hình mới đè lên
  if (!world.oldFacets.all && d.oldFacets.data && d.facets.data && d.oldFacets.room == d.facets.room)
    context->CopyResource(d.oldFacets.data.Get(), d.facets.data.Get());
  d.nodes.follow(device, context, world.nodes);
  d.facets.follow(device, context, world.facets);
  if (d.oldFacets.room != d.facets.room) { // hai mảng phải bằng nhau thì mới chép qua lại được
    d.oldFacets.create(device, sizeof(GpuFacet), d.facets.room, nullptr);
    d.oldFacets.room = d.facets.room;
    context->CopyResource(d.oldFacets.data.Get(), d.facets.data.Get());
  }
  d.oldFacets.follow(device, context, world.oldFacets);
  d.details.follow(device, context, world.details);
  d.looks.follow(device, context, world.looks);
  d.lamps.follow(device, context, world.lamps);
  d.decals.follow(device, context, world.decals);
  d.images.follow(device, context, world.images);
  d.texels.follow(device, context, world.texels);
  Frame &f = d.frame;
  const GpuSky &sky = world.sky;
  f.nodeCount = static_cast<uint32_t>(world.nodes.items.size());
  f.extraRoot = world.extraRoot;
  f.lampCount = static_cast<uint32_t>(world.lamps.items.size());
  f.decalCount = static_cast<uint32_t>(world.decals.items.size());
  f.toSun = sky.toSun;
  f.sun = sky.sun;
  f.ambientUp = sky.ambientUp;
  f.ambientDown = sky.ambientDown;
  f.horizon = sky.horizon;
  f.zenith = sky.zenith;
  f.skySun = sky.skySun;
  f.sunColor = sky.sunColor;
  f.fogStart = sky.fogStart;
  f.fogEnd = sky.fogEnd;
  f.stars = sky.stars;
  f.skyHasSun = sky.skyHasSun;
  d.sceneMoved = world.changed;
}

bool GpuTracer::submit(const GpuView &view, float milliseconds, int fixedSamples) {
  Impl &d = *impl;
  if ((view.width != d.width || view.height != d.height) && !d.resize(view.width, view.height))
    return false;
  d.readClocks(milliseconds);
  Frame &f = d.frame;
  const bool still = !d.restart && !d.sceneMoved && view.sameEye(d.last);
  f.mode = d.restart ? 0 : still ? 1 : view.aperture != d.last.aperture || view.focus != d.last.focus ? 0 : 2;
  if (f.mode == 0)
    d.seed = 0;
  if (f.mode != 1)
    d.passes = 0;

  f.width = view.width;
  f.height = view.height;
  f.oldEye = d.last.eye;
  f.oldForward = d.last.forward;
  if (f.mode == 2) {
    f.oldRight = times(d.last.right, 1 / d.last.halfWidth);
    f.oldUp = times(d.last.up, 1 / d.last.halfHeight);
  }
  f.eye = view.eye;
  f.forward = view.forward;
  f.right = times(view.right, view.halfWidth);
  f.up = times(view.up, view.halfHeight);
  f.lensRight = view.right;
  f.lensUp = view.up;
  f.aperture = view.aperture;
  f.focus = view.focus;
  f.vignette = view.vignette;
  if (!view.live || fixedSamples > 0) {
    d.fewer = 0;
  } else if (d.patience > 0) {
    d.patience--;
  } else if (d.samples < 1.05f && d.milliseconds > milliseconds * 1.3f && d.fewer < 2) {
    d.fewer++;
    d.patience = 20;
  } else if (d.fewer > 0 && d.milliseconds < milliseconds * 0.75f) {
    d.fewer--;
    d.patience = 90;
  }
  f.thin = d.fewer;
  f.bounces = view.bounces;
  f.smoothing = view.smooth;
  f.live = view.live;
  f.pixelSize = 2 * view.halfHeight / view.height;
  f.seed = d.seed;
  f.samples = fixedSamples > 0 ? fixedSamples : static_cast<uint32_t>(d.samples + 0.5f);

  // đứng yên đủ lâu thì hình đã sạch, cho card nghỉ
  if (still && d.passes >= 6000 && view.vignette == d.last.vignette && view.smooth == d.last.smooth)
    return true;
  ID3D11DeviceContext *context = d.card.context.Get();
  Impl::Clock &clock = d.clocks[d.clock];
  const bool timing = clock.samples == 0;
  if (timing) {
    context->Begin(clock.disjoint.Get());
    context->End(clock.start.Get());
  }
  f.stride = 1;
  d.sendFrame();
  context->CSSetConstantBuffers(0, 1, d.constants.GetAddressOf());
  const int now = d.turn, before = 1 - d.turn;
  d.run(view.live ? d.card.traceLive.Get() : d.card.trace.Get(), {{0, &d.nodes}, {1, &d.facets}, {2, &d.details}, {3, &d.lamps}, {4, &d.images}, {5, &d.texels},
                             {6, &d.linearOf}, {7, &d.looks}, {8, &d.oldFacets}, {9, &d.decals}},
        {&d.fresh, &d.tint, &d.guide[now], &d.bare, &d.was, &d.clean});
  d.run(d.card.gather.Get(), {{7, &d.fresh}, {8, &d.tint}, {9, &d.guide[now]}, {10, &d.sum[before]},
                              {11, &d.sumTint[before]}, {12, &d.guide[before]}, {0, &d.bare}, {1, &d.sumBare[before]}, {2, &d.was}},
        {&d.sum[now], &d.sumTint[now], &d.sumBare[now]});
  int softest = 0;
  if (view.smooth) {
    d.run(d.card.prepare.Get(), {{10, &d.sum[now]}, {11, &d.sumTint[now]}, {12, &d.sumBare[now]}}, {&d.soft[0]});
    for (const uint32_t stride : {1u, 2u, 4u, 8u}) {
      f.stride = stride;
      d.sendFrame();
      d.run(d.card.smooth.Get(), {{9, &d.guide[now]}, {13, &d.soft[softest]}}, {&d.soft[1 - softest]});
      softest = 1 - softest;
    }
  }
  d.run(d.card.finish.Get(), {{9, &d.guide[now]}, {10, &d.sum[now]}, {11, &d.sumTint[now]}, {12, &d.sumBare[now]}, {13, &d.soft[softest]}, {7, &d.clean}},
        {&d.picture});
  context->CopyResource(d.staging.Get(), d.picture.data.Get());
  if (timing) {
    context->End(clock.end.Get());
    context->End(clock.disjoint.Get());
    clock.samples = static_cast<int>(f.samples);
    d.clock = (d.clock + 1) % 4;
  }
  context->Flush(); // bắt đầu làm ngay, đừng gom việc
  d.seed += f.samples;
  d.passes += static_cast<int>(f.samples);
  d.turn = before;
  d.restart = false;
  d.sceneMoved = false;
  d.last = view;
  d.waiting = true;
  return SUCCEEDED(d.card.device->GetDeviceRemovedReason());
}

bool GpuTracer::fetch() {
  Impl &d = *impl;
  if (!d.waiting)
    return true; // không có gì mới, hình cũ vẫn đúng
  d.waiting = false;
  D3D11_MAPPED_SUBRESOURCE map;
  if (FAILED(d.card.context->Map(d.staging.Get(), 0, D3D11_MAP_READ, 0, &map)))
    return false;
  std::memcpy(d.shown.data(), map.pData, d.shown.size() * 4);
  d.card.context->Unmap(d.staging.Get(), 0);
  return true;
}
