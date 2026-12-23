/**
 * @file ToolWindow.h
 * @brief Khung chung của các cửa sổ công cụ: cửa sổ Windows, Direct3D và một bộ Dear ImGui riêng
 * @detail Mỗi cửa sổ nhớ chỗ đứng và bố cục của nó cho lần mở sau.
 */
#ifndef TOOL_WINDOW_H
#define TOOL_WINDOW_H
#include "engine/render/FrameBuffer.h"
#include <string>
#include <utility>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include "third_party/imgui/imgui.h"

template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

class ToolWindow {
private:
  HWND window = nullptr;
  std::string name;
  int closeKey;
  bool open = true;
  ImGuiContext *gui = nullptr;
  ComPtr<IDXGISwapChain> chain;
  ComPtr<ID3D11RenderTargetView> target;
  int lastKey = 0; // phím hay nút chuột vừa bấm trong cửa sổ này
  UINT newWidth = 0, newHeight = 0; // vừa đổi cỡ, khung sau mới đổi theo
  std::string layoutFile;

  static LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

  void createDevice();
  void createTarget();
  void recallPlace(int width, int height);
  void rememberPlace() const;

public:
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;

  // name: tên file để nhớ bố cục. closeKey: phím đóng cửa sổ này, ví dụ VK_F12. width, height tính
  // theo phần của màn hình.
  ToolWindow(const std::wstring &title, const std::string &name, int closeKey, float width, float height);

  ~ToolWindow();

  ToolWindow(const ToolWindow &) = delete;
  ToolWindow &operator=(const ToolWindow &) = delete;

  bool isOpen() const { return open; }

  void close() { open = false; }

  // phím vừa bấm kể từ lần hỏi trước, mã của Windows, 0 là không có. Để đổi phím cho game.
  int takeKey() { return std::exchange(lastKey, 0); }

  // nhận chuột, phím của riêng cửa sổ này
  void poll();

  // Bắt đầu một khung. false là đang thu nhỏ, khỏi vẽ.
  bool begin();

  void end();
};

// một ảnh trên card màn hình, cập nhật từ khung hình của engine
struct ToolTexture {
  ComPtr<ID3D11Texture2D> texture;
  ComPtr<ID3D11ShaderResourceView> view;
  int width = 0, height = 0;

  void upload(ID3D11Device *device, ID3D11DeviceContext *context, const FrameBuffer &frame);

  ImTextureRef ref() const { return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(view.Get()))); }
};

// ô gõ chữ cho std::string
bool textBox(const char *label, std::string &text, const char *hint = "");

// text có chứa part không, không phân biệt hoa thường. part trống thì luôn đúng.
bool contains(const std::string &text, const std::string &part);
#endif
