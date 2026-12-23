#include "engine/editor/EditorImpl.h"
#include "engine/platform/Profiler.h"
#include "engine/scene/Pick.h"
#include "third_party/imgui/backends/imgui_impl_dx11.h"
#include "third_party/imgui/backends/imgui_impl_win32.h"
#include "third_party/imgui/imgui_internal.h"
#include <algorithm>
#include <stdexcept>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

void EditorTexture::upload(ID3D11Device *device, ID3D11DeviceContext *context, const FrameBuffer &frame) {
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

LRESULT CALLBACK Editor::Impl::handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(window, GWLP_USERDATA));
  // Bài thử tự động gửi chuột giả vào cửa sổ, con trỏ thật nằm chỗ khác nên Windows cứ báo là
  // chuột đã rời đi. Đặt biến môi trường này thì bỏ qua lời báo đó.
  static const bool fakeMouse = GetEnvironmentVariableW(L"ENGINE_FAKE_MOUSE", nullptr, 0) > 0;
  if (fakeMouse && message == WM_MOUSELEAVE)
    return 0;
  if (self && ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam))
    return 1;
  switch (message) {
  case WM_CLOSE:
    if (self)
      self->open = false;
    return 0;
  case WM_KEYDOWN:
    if (self && wParam == VK_F12)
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

void Editor::Impl::createDevice() {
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
  throw std::runtime_error("Could not start Direct3D 11 for the editor");
}

void Editor::Impl::createTarget() {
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
  style.WindowMenuButtonPosition = ImGuiDir_None;
  const auto set = [&](ImGuiCol which, ImU32 color) { style.Colors[which] = ImGui::ColorConvertU32ToFloat4(color); };
  const ImU32 deep = IM_COL32(27, 31, 38, 255), panel = IM_COL32(35, 40, 49, 255), field = IM_COL32(24, 27, 34, 255);
  const ImU32 raised = IM_COL32(52, 59, 72, 255), accent = IM_COL32(72, 132, 214, 255);
  set(ImGuiCol_WindowBg, panel);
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
  set(ImGuiCol_Border, IM_COL32(18, 21, 26, 255));
  style.ScaleAllSizes(scale);
}

Editor::Editor(Engine &engine, const std::wstring &title, bool startHeld) : impl(std::make_unique<Impl>(engine)) {
  Impl &d = *impl;
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = Impl::handle;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) /* mũi tên */;
  windowClass.lpszClassName = L"EngineGame3DEditor";
  RegisterClassW(&windowClass);
  const int width = GetSystemMetrics(SM_CXSCREEN) * 9 / 10, height = GetSystemMetrics(SM_CYSCREEN) * 17 / 20;
  d.window = CreateWindowExW(0, windowClass.lpszClassName, (L"Biên tập - " + title).c_str(), WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, width, height, nullptr, nullptr,
                             windowClass.hInstance, nullptr);
  if (!d.window)
    throw std::runtime_error("Could not create the editor window");
  try {
    d.createDevice();
  } catch (...) {
    DestroyWindow(d.window);
    throw;
  }
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.ConfigDragClickToInputText = true; // bấm vào ô số là gõ được luôn
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  try {
    const std::u8string file = savePath("editor.ini").u8string();
    d.layoutFile.assign(file.begin(), file.end());
    io.IniFilename = d.layoutFile.c_str();
  } catch (const std::exception &) {
    io.IniFilename = nullptr; // không lưu được bố cục thì thôi
  }
  const float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(d.window);
  chooseStyle(scale);
  wchar_t windows[MAX_PATH] = {};
  GetWindowsDirectoryW(windows, MAX_PATH);
  const std::filesystem::path font = std::filesystem::path(windows) / "Fonts" / "segoeui.ttf";
  if (std::filesystem::exists(font))
    io.Fonts->AddFontFromFileTTF(font.string().c_str(), 17 * scale);
  ImGui_ImplWin32_Init(d.window);
  ImGui_ImplDX11_Init(d.device.Get(), d.context.Get());

  d.thumbnailBall.mesh = std::make_shared<Mesh>(Mesh::createSphere(1, 28));
  d.thumbnailCamera = Camera(Vec3(0, 0, 3), 0, 0, 0.1f, 10, 1, 0.75f);
  d.thumbnailRender.getScene().set_camera(&d.thumbnailCamera);
  d.thumbnailRender.getScene().addModel(&d.thumbnailBall);
  d.thumbnailRender.disableShadows();
  d.thumbnailRender.setBackground({44, 50, 61});
  d.thumbnailRender.getShader().getDistantLight().setDir(Vec3(0.5f, 0.7f, 0.8f).normalize());
  d.thumbnailRender.getShader().setAmbientLight(AmbientLight(Vec3(0.42f, 0.42f, 0.45f), Vec3(0.2f, 0.2f, 0.22f)));

  d.held = startHeld;
  d.warmUp = startHeld ? 3 : 0;
  if (!startHeld)
    d.beforeRun = engine.stage.toData();
  if (!engine.stage.getFileName().empty())
    d.stageName = engine.stage.getFileName();
  d.current = d.snapshot();
  if (startHeld)
    d.beforeWarmUp = d.current;
  if (const Camera *camera = engine.render.getScene().get_camera())
    d.eye = *camera;
  d.lastDraw = ImGui::GetTime();
  SetWindowLongPtrW(d.window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&d));
  ShowWindow(d.window, SW_SHOW);
  Log::info("Đã mở cửa sổ biên tập");
}

Editor::~Editor() {
  SetWindowLongPtrW(impl->window, GWLP_USERDATA, 0);
  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  impl->target.Reset();
  impl->chain.Reset();
  DestroyWindow(impl->window);
}

bool Editor::isOpen() const { return impl->open; }

void Editor::poll() {
  MSG message;
  while (PeekMessageW(&message, impl->window, 0, 0, PM_REMOVE)) {
    TranslateMessage(&message); // để gõ được chữ có dấu
    DispatchMessageW(&message);
  }
}

bool Editor::holdsGame() {
  if (impl->warmUp > 0) {
    impl->warmUp--;
    return false;
  }
  if (!impl->beforeWarmUp.empty()) {
    impl->restore(impl->beforeWarmUp);
    impl->beforeWarmUp.clear();
  }
  if (impl->wantStep) { // cho đi đúng một bước rồi lại đứng
    impl->wantStep = false;
    return false;
  }
  return impl->held;
}

void Editor::stopOnError(const std::string &message) {
  impl->held = true;
  impl->errorText = message;
}

// ---------------------------- vẽ ----------------------------

void Editor::Impl::chooseLayout(ImGuiID space) {
  laidOut = true;
  if (ImGui::DockBuilderGetNode(space) && ImGui::DockBuilderGetNode(space)->IsSplitNode())
    return; // đã có bố cục từ lần trước
  ImGui::DockBuilderRemoveNode(space);
  ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(space, ImGui::GetMainViewport()->WorkSize);
  ImGuiID middle = space, left, right, bottom, leftLow, rightLow;
  ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.19f, &left, &middle);
  ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.30f, &right, &middle);
  ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, 0.28f, &bottom, &middle);
  ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.32f, &leftLow, &left);
  ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.42f, &rightLow, &right);
  ImGui::DockBuilderDockWindow("Cảnh", left);
  ImGui::DockBuilderDockWindow("Tài nguyên", leftLow);
  ImGui::DockBuilderDockWindow("Thuộc tính", right);
  ImGui::DockBuilderDockWindow("Phím tắt", right);
  ImGui::DockBuilderDockWindow("Cài đặt", right);
  ImGui::DockBuilderDockWindow("Vật liệu", rightLow);
  ImGui::DockBuilderDockWindow("Nhật ký###log", bottom);
  ImGui::DockBuilderDockWindow("Tốc độ", bottom);
  ImGui::DockBuilderDockWindow("Màn hình", middle);
  ImGui::DockBuilderFinish(space);
}

const Camera *Editor::Impl::shownCamera() const {
  return freeEye ? &eye : engine.render.getScene().get_camera();
}

void Editor::draw() {
  Impl &d = *impl;
  if (IsIconic(d.window))
    return;
  if (d.newWidth > 0 && d.newHeight > 0) {
    d.target.Reset();
    d.chain->ResizeBuffers(0, d.newWidth, d.newHeight, DXGI_FORMAT_UNKNOWN, 0);
    d.newWidth = d.newHeight = 0;
    d.createTarget();
  }
  if (!d.target)
    return;
  d.forgetDead();
  if (d.held)
    d.engine.stage.update(0); // đang đứng yên mà kéo đèn thì ánh sáng vẫn theo

  Scene &scene = d.engine.render.getScene();
  const bool photographing = d.engine.render.getPhoto() != nullptr;
  if (d.freeEye && !photographing) {
    Camera *const theirs = scene.get_camera();
    d.eye.aspect = d.engine.getAspect();
    scene.set_camera(&d.eye);
    d.engine.render.drawFrame(true); // khử nhiễu chỉ theo được một góc nhìn, nhường cho game
    scene.set_camera(theirs);
  }
  d.picture.upload(d.device.Get(), d.context.Get(), d.engine.render.getFrameBuffer());

  ImGui_ImplDX11_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();
  ImGuizmo::BeginFrame();
  const double now = ImGui::GetTime();
  std::rotate(d.frameTimes.begin(), d.frameTimes.begin() + 1, d.frameTimes.end());
  d.frameTimes.back() = static_cast<float>(now - d.lastDraw) * 1000;
  d.lastDraw = now;

  d.drawToolbar();
  const ImGuiID space = ImGui::GetID("bố cục");
  if (!d.laidOut)
    d.chooseLayout(space);
  ImGui::DockSpaceOverViewport(space);
  d.drawTree();
  d.drawFiles();
  d.drawView();
  d.drawInspector();
  d.drawShortcuts();
  d.drawSettings();
  if (++d.frames == 3)
    ImGui::SetWindowFocus("Thuộc tính"); // bảng mới hiện ra sau hay giành chỗ
  d.drawMaterials();
  d.drawTiming();
  d.drawLog();
  d.shortcuts();
  d.noteChange();

  ImGui::Render();
  const float clear[4] = {0.1f, 0.11f, 0.13f, 1};
  d.context->OMSetRenderTargets(1, d.target.GetAddressOf(), nullptr);
  d.context->ClearRenderTargetView(d.target.Get(), clear);
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  if (FAILED(d.chain->Present(0, 0))) {
    Log::error("Card màn hình ngừng phản hồi, phải đóng cửa sổ biên tập");
    d.open = false;
  }
}

// ---------------------------- chạy, dừng, hoàn tác ----------------------------

std::string Editor::Impl::snapshot() const {
  Data all;
  all["materials"] = engine.materials.toData();
  all["stage"] = engine.stage.toData();
  all["open"] = engine.stage.isOpen();
  return all.toText();
}

void Editor::Impl::restore(const std::string &text) {
  const Data all = Data::fromText(text);
  engine.materials.fromData(all["materials"]);
  if (all["open"].flag())
    engine.stage.fromData(all["stage"]);
  else
    engine.stage.clear();
  current = text;
  forgetDead();
}

// Vừa kéo hay gõ xong một thứ thì ghi lại một bước để hoàn tác. Lúc game đang chạy thì vật tự
// động đậy liên tục nên không ghi.
void Editor::Impl::noteChange() {
  const bool busy = ImGui::IsAnyItemActive() || ImGuizmo::IsUsing() || ImGui::IsMouseDown(ImGuiMouseButton_Left);
  const bool finished = wasBusy && !busy;
  wasBusy = busy;
  if (!held || !finished)
    return;
  std::string now = snapshot();
  if (now == current)
    return;
  undo.push_back(std::move(current));
  if (undo.size() > 200)
    undo.erase(undo.begin());
  redo.clear();
  current = std::move(now);
}

void Editor::Impl::stepBack() {
  if (undo.empty() || !held)
    return;
  redo.push_back(current);
  const std::string text = undo.back();
  undo.pop_back();
  restore(text);
}

void Editor::Impl::stepForward() {
  if (redo.empty() || !held)
    return;
  undo.push_back(current);
  const std::string text = redo.back();
  redo.pop_back();
  restore(text);
}

void Editor::Impl::run() {
  if (!held)
    return;
  if (!beforeRun) {
    beforeRun = engine.stage.toData();
    engine.stage.touch(); // có thể vừa dời vật hay đổi kiểu vật lý
  }
  errorText.clear();
  held = false;
}

void Editor::Impl::pause() { held = true; }

void Editor::Impl::stop() {
  if (!beforeRun)
    return;
  held = true;
  if (engine.stage.isOpen())
    engine.stage.fromData(*beforeRun);
  beforeRun.reset();
  errorText.clear();
  current = snapshot();
}

void Editor::Impl::save() {
  try {
    if (!engine.stage.isOpen())
      engine.stage.start(false);
    if (beforeRun) { // đang chạy dở: lưu màn lúc chưa chạy, không lưu đống thùng đã đổ
      const std::filesystem::path path = engine.assets.path(stageName);
      saveData(path, *beforeRun);
      Log::warn("Game đang chạy nên đã lưu màn như lúc chưa bấm Chạy. Muốn lưu chỗ vừa sửa thì bấm Dừng rồi sửa.");
    } else {
      engine.stage.save(stageName);
    }
    engine.materials.save(engine.assets.path("materials.json"));
    filesTime = -100;
  } catch (const std::exception &error) {
    Log::error(std::string("Không lưu được: ") + error.what());
  }
}

void Editor::Impl::openStage(const std::string &name) {
  stageName = name;
  engine.stage.load(name);
  selected = std::monostate();
  beforeRun.reset();
  held = true;
  undo.clear();
  redo.clear();
  current = snapshot();
}

// ---------------------------- chọn vật ----------------------------

StageObject *Editor::Impl::selectedObject() const {
  const auto *item = std::get_if<StageItem>(&selected);
  return item ? engine.stage.find(item->id) : nullptr;
}

Model *Editor::Impl::selectedModel() const {
  if (StageObject *object = selectedObject())
    return &object->model;
  const auto *model = std::get_if<Model *>(&selected);
  return model ? *model : nullptr;
}

// game có thể đã xóa thứ đang chọn
void Editor::Impl::forgetDead() {
  const Scene &scene = engine.render.getScene();
  const auto alive = [](const auto &list, auto *item) { return std::find(list.begin(), list.end(), item) != list.end(); };
  bool gone = false;
  if (std::holds_alternative<StageItem>(selected))
    gone = !selectedObject();
  else if (const auto *model = std::get_if<Model *>(&selected))
    gone = !alive(scene.get_models(), *model);
  else if (const auto *light = std::get_if<PointLight *>(&selected))
    gone = !alive(scene.get_lights(), *light);
  else if (const auto *cloud = std::get_if<Particles *>(&selected))
    gone = !alive(scene.get_particles(), *cloud);
  if (gone)
    selected = std::monostate();
  const auto &all = engine.materials.getAll();
  if (material && std::find(all.begin(), all.end(), material) == all.end())
    material = nullptr;
  std::erase_if(thumbnails, [&](const auto &item) {
    return std::none_of(all.begin(), all.end(), [&](const auto &m) { return m.get() == item.first; });
  });
}

Vec3 Editor::Impl::placeInFront() const {
  const Camera *camera = shownCamera();
  if (!camera)
    return Vec3();
  // đặt lên mặt đất hay mặt bàn ở giữa màn hình, không có gì thì cách mắt 5 đơn vị
  const auto hit = pickModel(engine.render.getScene(), camera->pos, camera->getForward());
  const float distance = hit && hit->distance < 40 ? hit->distance : 5;
  const Vec3 p = camera->pos + camera->getForward() * distance;
  const auto tidy = [](float v) { return std::round(v * 4) / 4; };
  return Vec3(tidy(p.x), tidy(p.y), tidy(p.z));
}

void Editor::Impl::addObject(StageKind kind, const std::string &file) {
  if (!engine.stage.isOpen())
    engine.stage.start(false); // game tự lo trời của nó
  const Vec3 position = placeInFront();
  StageObject &object = engine.stage.add(kind, file.empty() ? "" : std::filesystem::path(file).stem().string());
  object.model.position = position;
  const bool solid = kind == StageKind::BOX || kind == StageKind::BALL || kind == StageKind::CYLINDER;
  if (solid || kind == StageKind::LAMP || kind == StageKind::SPOT)
    object.model.position.y += solid ? 0.5f : 2.5f;
  if (solid)
    object.body = StageBody::FIXED;
  if (solid && material)
    object.model.material = material;
  if (kind == StageKind::SPOT)
    object.model.orientation = Quat::around(Vec3(1, 0, 0), -1.5707963f); // chiếu xuống
  if (kind == StageKind::FIGURE)
    engine.stage.setFile(object, file);
  engine.stage.update(0);
  selected = StageItem{object.id};
  wasBusy = true; // để ghi một bước hoàn tác
}

void Editor::Impl::copySelected() {
  const StageObject *object = selectedObject();
  if (!object)
    return;
  selected = StageItem{engine.stage.duplicate(object->id).id};
  wasBusy = true;
}

void Editor::Impl::removeSelected() {
  if (const StageObject *object = selectedObject()) {
    engine.stage.remove(object->id);
    selected = std::monostate();
    wasBusy = true;
  }
}

void Editor::Impl::lookAt(const Vec3 &target, float distance) {
  if (!freeEye) {
    if (const Camera *camera = engine.render.getScene().get_camera())
      eye = *camera;
    freeEye = true;
  }
  eye.pos = target - eye.getForward() * distance;
}
