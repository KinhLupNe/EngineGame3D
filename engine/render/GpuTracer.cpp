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
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;
using Float3 = GpuScene::Float3;

static_assert(sizeof(GpuScene::Node) == 32 && sizeof(GpuScene::Facet) == 48 &&
              sizeof(GpuScene::Surface) == 112 && sizeof(GpuScene::Lamp) == 64);

namespace {
// mở một lần rồi mọi lần chụp ảnh dùng chung
struct Card {
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<ID3D11ComputeShader> trace, gather, prepare, smooth, finish;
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
      if (!make(TraceCode, sizeof(TraceCode), trace) || !make(GatherCode, sizeof(GatherCode), gather) ||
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
};
static_assert(sizeof(Frame) == 18 * 16);

Float3 times(const Float3 &v, float t) { return {v.x * t, v.y * t, v.z * t}; }

bool same(const Float3 &a, const Float3 &b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
} // namespace

bool GpuView::operator==(const GpuView &o) const {
  return same(eye, o.eye) && same(forward, o.forward) && same(right, o.right) && same(up, o.up) &&
         halfWidth == o.halfWidth && halfHeight == o.halfHeight && width == o.width && height == o.height &&
         bounces == o.bounces && aperture == o.aperture && focus == o.focus;
}

struct GpuTracer::Impl {
  Card &card;
  Buffer nodes, facets, surfaces, lamps, images, texels, linearOf;
  Buffer fresh, tint, bare, guide[2], sum[2], sumTint[2], sumBare[2], soft[2], picture;
  ComPtr<ID3D11Buffer> constants, staging[2];
  Frame frame{};
  GpuView last{};
  bool restart = true;  // cảnh vừa đổi, bỏ hết những gì đã dồn
  int turn = 0;         // khung này ghi vào bộ nào trong hai bộ
  int filled = 0;       // có mấy khung đã gửi mà chưa lấy hình về
  uint32_t seed = 0;
  int passes = 0;
  float samples = 1;    // tự chỉnh theo sức của card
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
    filled = 0;
    const UINT count = static_cast<UINT>(w) * h;
    ID3D11Device *device = card.device.Get();
    bool good = fresh.create(device, 16, count, nullptr) && tint.create(device, 16, count, nullptr) &&
                bare.create(device, 16, count, nullptr) &&
                picture.create(device, 4, count, nullptr);
    for (int i = 0; i < 2; i++) {
      good = good && guide[i].create(device, 16, count, nullptr) && sum[i].create(device, 16, count, nullptr) &&
             sumTint[i].create(device, 16, count, nullptr) && sumBare[i].create(device, 16, count, nullptr) &&
             soft[i].create(device, 16, count, nullptr);
      D3D11_BUFFER_DESC desc{};
      desc.ByteWidth = count * 4;
      desc.Usage = D3D11_USAGE_STAGING;
      desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      good = good && SUCCEEDED(device->CreateBuffer(&desc, nullptr, &staging[i]));
    }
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
    ID3D11UnorderedAccessView *writes[4] = {};
    UINT count = 0;
    for (const Buffer *output : outputs)
      writes[count++] = output->write.Get();
    for (const Bind &input : inputs)
      context->CSSetShaderResources(input.slot, 1, input.buffer->read.GetAddressOf());
    context->CSSetUnorderedAccessViews(0, 4, writes, nullptr);
    context->CSSetShader(shader, nullptr, 0);
    context->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
    // gỡ ra ngay, vì bước sau đọc đúng thứ bước này vừa ghi
    ID3D11UnorderedAccessView *none[4] = {};
    ID3D11ShaderResourceView *nothing[14] = {};
    context->CSSetUnorderedAccessViews(0, 4, none, nullptr);
    context->CSSetShaderResources(0, 14, nothing);
  }

  bool fetch(int which) {
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(card.context->Map(staging[which].Get(), 0, D3D11_MAP_READ, 0, &map)))
      return false;
    std::memcpy(shown.data(), map.pData, shown.size() * 4);
    card.context->Unmap(staging[which].Get(), 0);
    return true;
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

float GpuTracer::getMilliseconds() const { return impl->milliseconds; }

Color GpuTracer::colorAt(int x, int y) const {
  const uint32_t packed = impl->shown[static_cast<size_t>(y) * impl->width + x];
  return {static_cast<uint8_t>(packed), static_cast<uint8_t>(packed >> 8), static_cast<uint8_t>(packed >> 16)};
}

void GpuTracer::setScene(const GpuScene &scene) {
  Impl &d = *impl;
  ID3D11Device *device = d.card.device.Get();
  d.nodes.load(device, scene.nodes);
  d.facets.load(device, scene.facets);
  d.surfaces.load(device, scene.surfaces);
  d.lamps.load(device, scene.lamps);
  d.images.load(device, scene.images);
  d.texels.load(device, scene.texels);
  Frame &f = d.frame;
  f.nodeCount = static_cast<uint32_t>(scene.nodes.size());
  f.lampCount = static_cast<uint32_t>(scene.lamps.size());
  f.toSun = scene.toSun;
  f.sun = scene.sun;
  f.ambientUp = scene.ambientUp;
  f.ambientDown = scene.ambientDown;
  f.horizon = scene.horizon;
  f.zenith = scene.zenith;
  f.skySun = scene.skySun;
  f.sunColor = scene.sunColor;
  f.fogStart = scene.fogStart;
  f.fogEnd = scene.fogEnd;
  f.stars = scene.stars;
  f.skyHasSun = scene.skyHasSun;
  d.restart = true;
}

bool GpuTracer::trace(const GpuView &view, float milliseconds, bool wait, int fixedSamples) {
  Impl &d = *impl;
  if ((view.width != d.width || view.height != d.height) && !d.resize(view.width, view.height))
    return false;
  d.readClocks(milliseconds);
  Frame &f = d.frame;
  const bool still = !d.restart && view == d.last;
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
  f.bounces = view.bounces;
  f.smoothing = view.smooth;
  f.pixelSize = 2 * view.halfHeight / view.height;
  f.seed = d.seed;
  f.samples = fixedSamples > 0 ? fixedSamples : static_cast<uint32_t>(d.samples + 0.5f);

  // đứng yên đủ lâu thì hình đã sạch, cho card nghỉ
  const bool enough = still && d.passes >= 6000 && view.vignette == d.last.vignette && view.smooth == d.last.smooth;
  if (!enough) {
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
    d.run(d.card.trace.Get(), {{0, &d.nodes}, {1, &d.facets}, {2, &d.surfaces}, {3, &d.lamps}, {4, &d.images},
                               {5, &d.texels}, {6, &d.linearOf}},
          {&d.fresh, &d.tint, &d.guide[now], &d.bare});
    d.run(d.card.gather.Get(), {{7, &d.fresh}, {8, &d.tint}, {9, &d.guide[now]}, {10, &d.sum[before]},
                                {11, &d.sumTint[before]}, {12, &d.guide[before]}, {0, &d.bare}, {1, &d.sumBare[before]}},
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
    d.run(d.card.finish.Get(), {{9, &d.guide[now]}, {10, &d.sum[now]}, {11, &d.sumTint[now]}, {12, &d.sumBare[now]}, {13, &d.soft[softest]}},
          {&d.picture});
    context->CopyResource(d.staging[now].Get(), d.picture.data.Get());
    if (timing) {
      context->End(clock.end.Get());
      context->End(clock.disjoint.Get());
      clock.samples = static_cast<int>(f.samples);
      d.clock = (d.clock + 1) % 4;
    }
    context->Flush();
    d.seed += f.samples;
    d.passes += static_cast<int>(f.samples);
    d.filled = (std::min)(2, d.filled + 1);
    d.turn = before;
    d.restart = false;
    d.last = view;
    // hình của khung trước thì card đã xong rồi, lấy về ngay không phải chờ
    if (!d.fetch(wait || d.filled < 2 ? now : before))
      return false;
  } else if (d.filled > 0) {
    if (!d.fetch(1 - d.turn))
      return false;
    d.filled = 0;
  }
  return SUCCEEDED(d.card.device->GetDeviceRemovedReason());
}
