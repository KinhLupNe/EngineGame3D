#include "engine/platform/ImageFile.h"
#include <algorithm>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

static void require(HRESULT result, const std::string &name) {
  if (FAILED(result))
    throw std::runtime_error("Could not read image: " + name);
}

struct ComSession {
  const bool started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

  ~ComSession() {
    if (started)
      CoUninitialize();
  }
};

// open(factory, decoder) mở ảnh từ file hoặc từ bộ nhớ
template <typename Open> static Image decode(const std::string &name, Open open) {
  const ComSession session;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICFormatConverter> converter;
  require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&factory)), name);
  require(open(factory.Get(), decoder.GetAddressOf()), name);
  require(decoder->GetFrame(0, &frame), name);
  require(factory->CreateFormatConverter(&converter), name);
  require(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                WICBitmapDitherTypeNone, nullptr, 0,
                                WICBitmapPaletteTypeCustom), name);
  UINT width = 0, height = 0;
  require(converter->GetSize(&width, &height), name);
  if (width == 0 || height == 0 || width > 8192 || height > 8192)
    throw std::runtime_error("Image is empty or larger than 8192: " + name);

  std::vector<BYTE> bytes(static_cast<size_t>(width) * height * 4);
  require(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(bytes.size()), bytes.data()),
          name);
  std::vector<Texel> texels;
  texels.reserve(static_cast<size_t>(width) * height);
  for (size_t i = 0; i < bytes.size(); i += 4)
    texels.push_back({{bytes[i], bytes[i + 1], bytes[i + 2]}, bytes[i + 3]});
  return Image(static_cast<int>(width), static_cast<int>(height), std::move(texels));
}

// Ảnh dán lên vật phải vuông và cạnh là 16, 32, 64... Ảnh khác cỡ thì kéo giãn cho vừa, tọa độ
// dán vẫn từ 0 tới 1 nên nhìn lên vật không bị méo.
static Texture toTexture(const Image &image) {
  int size = 1;
  while (size < image.getWidth() || size < image.getHeight())
    size *= 2;
  size = (std::min)(size, 4096);
  std::vector<Texel> texels;
  texels.reserve(static_cast<size_t>(size) * size);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      texels.push_back(image.at(static_cast<int>((x + 0.5) * image.getWidth() / size),
                                static_cast<int>((y + 0.5) * image.getHeight() / size)));
  return Texture(size, std::move(texels));
}

Image loadImage(const std::filesystem::path &path) {
  return decode(path.string(), [&](IWICImagingFactory *factory, IWICBitmapDecoder **decoder) {
    return factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnDemand, decoder);
  });
}

Texture loadTexture(const std::filesystem::path &path) { return toTexture(loadImage(path)); }

Texture loadTexture(const void *bytes, size_t size, const std::string &name) {
  return toTexture(decode(name, [&](IWICImagingFactory *factory, IWICBitmapDecoder **decoder) {
    ComPtr<IWICStream> stream;
    HRESULT result = factory->CreateStream(&stream);
    if (SUCCEEDED(result))
      result = stream->InitializeFromMemory(
          const_cast<BYTE *>(static_cast<const BYTE *>(bytes)), static_cast<DWORD>(size));
    if (SUCCEEDED(result))
      result = factory->CreateDecoderFromStream(stream.Get(), nullptr,
                                                WICDecodeMetadataCacheOnDemand, decoder);
    return result;
  }));
}

void savePicture(const std::filesystem::path &path, const FrameBuffer &frame, int scale) {
  scale = std::clamp(scale, 1, 16);
  const UINT width = frame.getWidth() * scale, height = frame.getHeight() * scale;
  std::vector<BYTE> bytes;
  bytes.reserve(static_cast<size_t>(width) * height * 3);
  for (UINT y = 0; y < height; y++)
    for (UINT x = 0; x < width; x++) {
      const Pixel &pixel = frame.at(x / scale, frame.getHeight() - 1 - y / scale);
      bytes.insert(bytes.end(), {pixel.b, pixel.g, pixel.r});
    }
  const auto need = [&](HRESULT result) {
    if (FAILED(result))
      throw std::runtime_error("Could not write image: " + path.string());
  };
  const ComSession session;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> picture;
  need(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
  need(factory->CreateStream(&stream));
  need(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
  need(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
  need(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
  need(encoder->CreateNewFrame(&picture, nullptr));
  need(picture->Initialize(nullptr));
  need(picture->SetSize(width, height));
  WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
  need(picture->SetPixelFormat(&format));
  if (format != GUID_WICPixelFormat24bppBGR)
    need(E_FAIL);
  need(picture->WritePixels(height, width * 3, static_cast<UINT>(bytes.size()), bytes.data()));
  need(picture->Commit());
  need(encoder->Commit());
}
