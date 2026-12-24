#include "engine/editor/ToolWindow.h"
#include "engine/data/Data.h"
#include "engine/platform/Log.h"
#include "third_party/imgui/backends/imgui_impl_dx11.h"
#include "third_party/imgui/backends/imgui_impl_win32.h"
#include "third_party/imgui/imgui_internal.h"
#include <algorithm>
#include <stdexcept>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

void ToolTexture::upload(ID3D11Device *device, ID3D11DeviceContext *context, const FrameBuffer &frame) {
  if (frame.getWidth() != width || frame.getHeight() != height) {
    width = frame.getWidth();
    height = frame.getHeight();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8X8_UNORM; // đúng thứ tự b, g, r của Pixel
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    texture.Reset();
    view.Reset();
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view))) {
      width = height = 0;
      return;
    }
  }
  D3D11_MAPPED_SUBRESOURCE map;
  if (!texture || FAILED(context->Map(texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map)))
    return;
  for (int y = 0; y < height; y++) // khung hình đếm dòng từ dưới lên
    std::copy_n(&frame.at(0, height - 1 - y), width,
                reinterpret_cast<Pixel *>(static_cast<char *>(map.pData) + static_cast<size_t>(y) * map.RowPitch));
  context->Unmap(texture.Get(), 0);
}

LRESULT CALLBACK ToolWindow::handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  auto *self = reinterpret_cast<ToolWindow *>(GetWindowLongPtrW(window, GWLP_USERDATA));
  // Bài thử tự động gửi chuột giả vào cửa sổ, con trỏ thật nằm chỗ khác nên Windows cứ báo là
  // chuột đã rời đi. Đặt biến môi trường này thì bỏ qua lời báo đó.
  static const bool fakeMouse = GetEnvironmentVariableW(L"ENGINE_FAKE_MOUSE", nullptr, 0) > 0;
  if (fakeMouse && message == WM_MOUSELEAVE)
    return 0;
  if (self) {
    if (message == WM_KEYDOWN)
      self->lastKey = static_cast<int>(wParam);
    else if (message == WM_LBUTTONDOWN)
      self->lastKey = VK_LBUTTON;
    else if (message == WM_RBUTTONDOWN)
      self->lastKey = VK_RBUTTON;
    // Mỗi cửa sổ một bộ giao diện riêng. Windows có thể gửi tin tới đây ngay lúc cửa sổ khác đang vẽ
    // dở (hỏi xem chuột nằm trên cửa sổ nào chẳng hạn), nên xong việc phải trả lại bộ đang dùng.
    ImGuiContext *const drawing = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(self->gui);
    const LRESULT handled = ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);
    ImGui::SetCurrentContext(drawing);
    if (handled)
      return 1;
  }
  switch (message) {
  case WM_CLOSE:
    if (self)
      self->open = false;
    return 0;
  case WM_KEYDOWN:
    if (self && static_cast<int>(wParam) == self->closeKey)
      self->open = false;
    return 0;
  case WM_SIZE:
    if (self && wParam != SIZE_MINIMIZED) {
      self->newWidth = LOWORD(lParam);
      self->newHeight = HIWORD(lParam);
    }
    return 0;
  case WM_SYSCOMMAND:
    if ((wParam & 0xFFF0) == SC_KEYMENU)
      return 0; // bấm Alt không được làm game đứng hình
    break;
  default:
    break;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

void ToolWindow::createDevice() {
  DXGI_SWAP_CHAIN_DESC desc{};
  desc.BufferCount = 2;
  desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.OutputWindow = window;
  desc.SampleDesc.Count = 1;
  desc.Windowed = TRUE;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
  // máy không có card thì vẫn vẽ được bằng CPU (WARP)
  for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
    if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
                                                &desc, &chain, &device, nullptr, &context))) {
      createTarget();
      return;
    }
  throw std::runtime_error("Could not start Direct3D 11 for a tool window");
}

void ToolWindow::createTarget() {
  ComPtr<ID3D11Texture2D> buffer;
  if (SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer))))
    device->CreateRenderTargetView(buffer.Get(), nullptr, &target);
}

static void chooseStyle(float scale) {
  ImGui::StyleColorsDark();
  ImGuiStyle &style = ImGui::GetStyle();
  style.WindowRounding = style.ChildRounding = 0;
  style.FrameRounding = style.GrabRounding = style.TabRounding = 3;
  style.WindowPadding = {8, 8};
  style.FramePadding = {7, 4};
  style.ItemSpacing = {7, 5};
  style.IndentSpacing = 16;
  style.FrameBorderSize = 1; // ô chưa đánh dấu cũng phải thấy được
  style.WindowMenuButtonPosition = ImGuiDir_None;
  const auto set = [&](ImGuiCol which, ImU32 color) { style.Colors[which] = ImGui::ColorConvertU32ToFloat4(color); };
  const ImU32 deep = IM_COL32(27, 31, 38, 255), panel = IM_COL32(35, 40, 49, 255), field = IM_COL32(24, 27, 34, 255);
  const ImU32 raised = IM_COL32(52, 59, 72, 255), accent = IM_COL32(72, 132, 214, 255);
  set(ImGuiCol_WindowBg, panel);
  set(ImGuiCol_Border, IM_COL32(74, 84, 102, 255));
  set(ImGuiCol_TableHeaderBg, raised);
  set(ImGuiCol_ChildBg, panel);
  set(ImGuiCol_PopupBg, IM_COL32(30, 34, 42, 250));
  set(ImGuiCol_MenuBarBg, deep);
  set(ImGuiCol_TitleBg, deep);
  set(ImGuiCol_TitleBgActive, deep);
  set(ImGuiCol_Tab, deep);
  set(ImGuiCol_TabSelected, panel);
  set(ImGuiCol_TabDimmed, deep);
  set(ImGuiCol_TabDimmedSelected, panel);
  set(ImGuiCol_TabHovered, raised);
  set(ImGuiCol_TabSelectedOverline, accent);
  set(ImGuiCol_FrameBg, field);
  set(ImGuiCol_FrameBgHovered, IM_COL32(40, 46, 58, 255));
  set(ImGuiCol_FrameBgActive, IM_COL32(48, 56, 70, 255));
  set(ImGuiCol_Button, raised);
  set(ImGuiCol_ButtonHovered, IM_COL32(66, 76, 94, 255));
  set(ImGuiCol_ButtonActive, accent);
  set(ImGuiCol_Header, IM_COL32(56, 88, 134, 255));
  set(ImGuiCol_HeaderHovered, IM_COL32(58, 68, 86, 255));
  set(ImGuiCol_HeaderActive, accent);
  set(ImGuiCol_CheckMark, IM_COL32(120, 180, 255, 255));
  set(ImGuiCol_SliderGrab, accent);
  set(ImGuiCol_Separator, IM_COL32(58, 66, 80, 255));
  style.ScaleAllSizes(scale);
}

// mở lại đúng chỗ lần trước, trừ khi chỗ đó giờ nằm ngoài mọi màn hình
void ToolWindow::recallPlace(int width, int height) {
  try {
    const auto data = loadData(savePath(name + "-window.json"));
    if (!data)
      return;
    RECT area{(*data)["left"].whole(), (*data)["top"].whole(), (*data)["right"].whole(), (*data)["bottom"].whole()};
    if (area.right - area.left < width / 5 || area.bottom - area.top < height / 5 ||
        !MonitorFromRect(&area, MONITOR_DEFAULTTONULL))
      return;
    WINDOWPLACEMENT place{sizeof(place)};
    GetWindowPlacement(window, &place);
    place.rcNormalPosition = area;
    place.showCmd = SW_HIDE;
    SetWindowPlacement(window, &place);
  } catch (const std::exception &) {
    // file hỏng thì cứ mở ở chỗ mặc định
  }
}

void ToolWindow::rememberPlace() const {
  WINDOWPLACEMENT place{sizeof(place)};
  if (!GetWindowPlacement(window, &place))
    return;
  Data data;
  data["left"] = static_cast<int>(place.rcNormalPosition.left);
  data["top"] = static_cast<int>(place.rcNormalPosition.top);
  data["right"] = static_cast<int>(place.rcNormalPosition.right);
  data["bottom"] = static_cast<int>(place.rcNormalPosition.bottom);
  try {
    saveData(savePath(name + "-window.json"), data);
  } catch (const std::exception &) {
    // không nhớ được chỗ thì thôi
  }
}

ToolWindow::ToolWindow(const std::wstring &title, const std::string &name, int closeKey, float width, float height)
  : name(name), closeKey(closeKey) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = handle;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) /* mũi tên */;
  const std::wstring className = L"EngineGame3D-" + std::wstring(name.begin(), name.end());
  windowClass.lpszClassName = className.c_str();
  RegisterClassW(&windowClass);
  const int w = static_cast<int>(GetSystemMetrics(SM_CXSCREEN) * width), h = static_cast<int>(GetSystemMetrics(SM_CYSCREEN) * height);
  window = CreateWindowExW(0, className.c_str(), title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, w, h,
                           nullptr, nullptr, windowClass.hInstance, nullptr);
  if (!window)
    throw std::runtime_error("Could not create a tool window");
  recallPlace(w, h);
  try {
    createDevice();
  } catch (...) {
    DestroyWindow(window);
    throw;
  }
  IMGUI_CHECKVERSION();
  gui = ImGui::CreateContext();
  ImGui::SetCurrentContext(gui);
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.ConfigDragClickToInputText = true; // bấm vào ô số là gõ được luôn
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  try {
    const std::u8string file = savePath(name + ".ini").u8string();
    layoutFile.assign(file.begin(), file.end());
    io.IniFilename = layoutFile.c_str();
  } catch (const std::exception &) {
    io.IniFilename = nullptr; // không lưu được bố cục thì thôi
  }
  const float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
  chooseStyle(scale);
  wchar_t windows[MAX_PATH] = {};
  GetWindowsDirectoryW(windows, MAX_PATH);
  const std::filesystem::path font = std::filesystem::path(windows) / "Fonts" / "segoeui.ttf";
  if (std::filesystem::exists(font))
    io.Fonts->AddFontFromFileTTF(font.string().c_str(), 17 * scale);
  ImGui_ImplWin32_Init(window);
  ImGui_ImplDX11_Init(device.Get(), context.Get());
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  ShowWindow(window, SW_SHOW);
}

ToolWindow::~ToolWindow() {
  rememberPlace();
  SetWindowLongPtrW(window, GWLP_USERDATA, 0);
  ImGui::SetCurrentContext(gui);
  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext(gui);
  target.Reset();
  chain.Reset();
  DestroyWindow(window);
}

void ToolWindow::poll() {
  MSG message;
  while (PeekMessageW(&message, window, 0, 0, PM_REMOVE)) {
    TranslateMessage(&message); // để gõ được chữ có dấu
    DispatchMessageW(&message);
  }
}

bool ToolWindow::begin() {
  if (IsIconic(window))
    return false;
  if (newWidth > 0 && newHeight > 0) {
    target.Reset();
    chain->ResizeBuffers(0, newWidth, newHeight, DXGI_FORMAT_UNKNOWN, 0);
    newWidth = newHeight = 0;
    createTarget();
  }
  if (!target)
    return false;
  ImGui::SetCurrentContext(gui);
  ImGui_ImplDX11_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();
  return true;
}

void ToolWindow::end() {
  ImGui::Render();
  const float clear[4] = {0.1f, 0.11f, 0.13f, 1};
  context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
  context->ClearRenderTargetView(target.Get(), clear);
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  // Windows chưa kịp nhận hình thì bỏ khung này, không đứng chờ kẻo game khựng theo
  const HRESULT shown = chain->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
  if (FAILED(shown) && shown != DXGI_ERROR_WAS_STILL_DRAWING) {
    Log::error("Card màn hình ngừng phản hồi, phải đóng cửa sổ " + name);
    open = false;
  }
}

bool textBox(const char *label, std::string &text, const char *hint) {
  char buffer[256];
  strncpy_s(buffer, text.c_str(), _TRUNCATE);
  if (!ImGui::InputTextWithHint(label, hint, buffer, sizeof(buffer)))
    return false;
  text = buffer;
  return true;
}

bool contains(const std::string &text, const std::string &part) {
  return part.empty() || ImStristr(text.c_str(), nullptr, part.c_str(), nullptr);
}
