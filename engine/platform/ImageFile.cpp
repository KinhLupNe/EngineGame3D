#include "engine/platform/ImageFile.h"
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
template <typename Open> static Texture decode(const std::string &name, Open open) {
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
  if (width != height || width == 0 || (width & (width - 1)) != 0 || width > 4096)
    throw std::runtime_error("Image must be square, side 16, 32, 64...: " + name);

  std::vector<BYTE> bytes(static_cast<size_t>(width) * height * 4);
  require(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(bytes.size()), bytes.data()),
          name);
  std::vector<Texel> texels;
  texels.reserve(static_cast<size_t>(width) * height);
  for (size_t i = 0; i < bytes.size(); i += 4)
    texels.push_back({{bytes[i], bytes[i + 1], bytes[i + 2]}, bytes[i + 3]});
  return Texture(static_cast<int>(width), std::move(texels));
}

Texture loadTexture(const std::filesystem::path &path) {
  return decode(path.string(), [&](IWICImagingFactory *factory, IWICBitmapDecoder **decoder) {
    return factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnDemand, decoder);
  });
}

Texture loadTexture(const void *bytes, size_t size, const std::string &name) {
  return decode(name, [&](IWICImagingFactory *factory, IWICBitmapDecoder **decoder) {
    ComPtr<IWICStream> stream;
    HRESULT result = factory->CreateStream(&stream);
    if (SUCCEEDED(result))
      result = stream->InitializeFromMemory(
          const_cast<BYTE *>(static_cast<const BYTE *>(bytes)), static_cast<DWORD>(size));
    if (SUCCEEDED(result))
      result = factory->CreateDecoderFromStream(stream.Get(), nullptr,
                                                WICDecodeMetadataCacheOnDemand, decoder);
    return result;
  });
}
