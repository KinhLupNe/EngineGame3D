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

static void require(HRESULT result, const std::filesystem::path &path) {
  if (FAILED(result))
    throw std::runtime_error("Could not read image: " + path.string());
}

Texture loadTexture(const std::filesystem::path &path) {
  const HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct Cleanup {
    bool needed;
    ~Cleanup() {
      if (needed)
        CoUninitialize();
    }
  } cleanup{SUCCEEDED(started)};

  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICFormatConverter> converter;
  require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&factory)), path);
  require(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                             WICDecodeMetadataCacheOnDemand, &decoder), path);
  require(decoder->GetFrame(0, &frame), path);
  require(factory->CreateFormatConverter(&converter), path);
  require(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                WICBitmapDitherTypeNone, nullptr, 0,
                                WICBitmapPaletteTypeCustom), path);
  UINT width = 0, height = 0;
  require(converter->GetSize(&width, &height), path);
  if (width != height || width == 0 || (width & (width - 1)) != 0 || width > 4096)
    throw std::runtime_error("Image must be square, side 16, 32, 64...: " + path.string());

  std::vector<BYTE> bytes(static_cast<size_t>(width) * height * 4);
  require(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(bytes.size()), bytes.data()),
          path);
  std::vector<Texel> texels;
  texels.reserve(static_cast<size_t>(width) * height);
  for (size_t i = 0; i < bytes.size(); i += 4)
    texels.push_back({{bytes[i], bytes[i + 1], bytes[i + 2]}, bytes[i + 3]});
  return Texture(static_cast<int>(width), std::move(texels));
}
