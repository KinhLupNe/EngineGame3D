#include "engine/editor/EditorImpl.h"
#include "engine/platform/Profiler.h"
#include "engine/scene/Pick.h"
#include "third_party/imgui/imgui_internal.h"
#include <algorithm>
#include <ctime>
#include <stdexcept>

Editor::Editor(Engine &engine, GameHold &hold, const std::wstring &title, bool startHeld)
  : impl(std::make_unique<Impl>(engine, hold, title)) {
  Impl &d = *impl;
  d.thumbnailBall.mesh = std::make_shared<Mesh>(Mesh::createSphere(1, 28));
  d.thumbnailCamera = Camera(Vec3(0, 0, 3), 0, 0, 0.1f, 10, 1, 0.75f);
  d.thumbnailRender.getScene().set_camera(&d.thumbnailCamera);
  d.thumbnailRender.getScene().addModel(&d.thumbnailBall);
  d.thumbnailRender.disableShadows();
  d.thumbnailRender.setBackground({44, 50, 61});
  d.thumbnailRender.getShader().getDistantLight().setDir(Vec3(0.5f, 0.7f, 0.8f).normalize());
  d.thumbnailRender.getShader().setAmbientLight(AmbientLight(Vec3(0.42f, 0.42f, 0.45f), Vec3(0.2f, 0.2f, 0.22f)));

  d.hold.held = startHeld;
  d.warmUp = startHeld ? 3 : 0;
  d.running = !startHeld;
  if (engine.stage.isOpen() && engine.stage.getDesign().isEmpty())
    engine.stage.setDesign(engine.stage.toData());
  d.seenFile = engine.stage.getFileName();
  d.stageName = d.seenFile.empty() ? d.freeStageName() : d.seenFile;
  d.current = d.saved = d.snapshot();
  try {
    d.draft = loadData(savePath("ban-nhap.json"));
  } catch (const std::exception &error) {
    Log::error(std::string("Không đọc được bản nháp: ") + error.what());
  }
  if (startHeld)
    d.beforeWarmUp = d.current;
  if (const Camera *camera = engine.render.getScene().get_camera())
    d.eye = *camera;
  Log::info("Đã mở cửa sổ biên tập");
}

// Đóng cửa sổ mà chưa lưu thì chỗ vừa dựng vẫn còn trong game. Mở lại phải còn thấy nó.
Editor::~Editor() {
  if (!impl->running && impl->engine.stage.isOpen()) {
    impl->engine.stage.setDesign(impl->engine.stage.toData());
    impl->current = impl->snapshot();
  }
  impl->keepDraft();
}

bool Editor::isOpen() const { return impl->frame.isOpen(); }

void Editor::poll() { impl->frame.poll(); }

bool Editor::holdsGame() {
  if (impl->warmUp > 0) {
    impl->warmUp--;
    return false;
  }
  if (!impl->beforeWarmUp.empty()) {
    impl->restore(impl->beforeWarmUp);
    impl->beforeWarmUp.clear();
  }
  if (impl->hold.wantStep) {
    impl->hold.wantStep = false;
    return false;
  }
  return impl->hold.held;
}

// ---------------------------- vẽ ----------------------------

void Editor::Impl::chooseLayout(ImGuiID space) {
  laidOut = true;
  if (ImGui::DockBuilderGetNode(space) && ImGui::DockBuilderGetNode(space)->IsSplitNode())
    return; // đã có bố cục từ lần trước
  ImGui::DockBuilderRemoveNode(space);
  ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(space, ImGui::GetMainViewport()->WorkSize);
  ImGuiID middle = space, left, right, leftLow, rightLow;
  ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.19f, &left, &middle);
  ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.30f, &right, &middle);
  ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.32f, &leftLow, &left);
  ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.42f, &rightLow, &right);
  ImGui::DockBuilderDockWindow("Cảnh", left);
  ImGui::DockBuilderDockWindow("Tài nguyên", leftLow);
  ImGui::DockBuilderDockWindow("Thuộc tính", right);
  ImGui::DockBuilderDockWindow("Phím tắt", right);
  ImGui::DockBuilderDockWindow("Cài đặt", right);
  ImGui::DockBuilderDockWindow("Vật liệu", rightLow);
  ImGui::DockBuilderDockWindow("Màn hình", middle);
  ImGui::DockBuilderFinish(space);
}

const Camera *Editor::Impl::shownCamera() const {
  return freeEye ? &eye : engine.render.getScene().get_camera();
}

void Editor::draw() {
  Impl &d = *impl;
  d.forgetDead();
  if (const std::string now = d.engine.stage.getFileName(); now != d.seenFile) { // game vừa sang màn khác
    d.seenFile = now;
    if (!now.empty())
      d.stageName = now;
    d.undo.clear(); // các bước cũ là của màn trước, hoàn tác rồi lưu thì đè lên màn này
    d.redo.clear();
    d.undoAtRun = 0;
  }
  if (d.hold.held)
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
  if (!d.frame.begin())
    return;
  d.picture.upload(d.frame.device.Get(), d.frame.context.Get(), d.engine.render.getFrameBuffer());
  ImGuizmo::BeginFrame();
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
  if (d.later)
    std::exchange(d.later, nullptr)();
  d.shortcuts();
  d.noteChange();

  d.frame.end();
}

// ---------------------------- chạy, dừng, hoàn tác ----------------------------

std::string Editor::Impl::snapshot() const {
  Data all;
  all["materials"] = engine.materials.toData();
  all["prefabs"] = engine.stage.prefabsData();
  all["stage"] = engine.stage.toData();
  all["open"] = engine.stage.isOpen();
  return all.toText();
}

void Editor::Impl::restore(const std::string &text) {
  const Data all = Data::fromText(text);
  engine.materials.fromData(all["materials"]);
  engine.stage.setPrefabs(all["prefabs"]);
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
  if (finished)
    engine.stage.touch(); // vừa kéo giãn hay đổi kiểu vật lý thì thân va chạm phải theo
  if (!hold.held || !finished)
    return;
  std::string now = snapshot();
  if (now == current)
    return;
  undo.push_back(std::move(current));
  if (undo.size() > 200)
    undo.erase(undo.begin());
  redo.clear();
  current = std::move(now);
  if (!running && ImGui::GetTime() - draftTime > 10)
    keepDraft();
}

// Ghi chỗ chưa lưu ra một file riêng, để mở màn khác, tắt nhầm hay game sập thì vẫn lấy lại được
void Editor::Impl::keepDraft() {
  if (!isDirty())
    return;
  draftTime = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0;
  try {
    Data data;
    data["file"] = stageName;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char text[32];
    std::strftime(text, sizeof(text), "%H:%M ngày %d/%m", &local);
    data["time"] = text;
    data["all"] = Data::fromText(current);
    saveData(savePath("ban-nhap.json"), data);
  } catch (const std::exception &error) {
    Log::error(std::string("Không ghi được bản nháp: ") + error.what());
  }
}

void Editor::Impl::takeDraft() {
  const Data data = *std::exchange(draft, std::nullopt);
  if (!engine.stage.isOpen())
    engine.stage.start(false);
  running = false;
  hold.held = true;
  undo.push_back(snapshot());
  redo.clear();
  restore(data["all"].toText());
  stageName = data["file"].text(stageName);
  Log::info("Đã lấy lại bản chưa lưu của " + stageName + ". Bấm Ctrl+S để lưu hẳn.");
}

void Editor::Impl::dropDraft() {
  draft.reset();
  std::error_code ignored;
  std::filesystem::remove(savePath("ban-nhap.json"), ignored);
}

void Editor::Impl::stepBack() {
  if (undo.empty() || !hold.held)
    return;
  redo.push_back(current);
  const std::string text = undo.back();
  undo.pop_back();
  restore(text);
}

void Editor::Impl::stepForward() {
  if (redo.empty() || !hold.held)
    return;
  undo.push_back(current);
  const std::string text = redo.back();
  redo.pop_back();
  restore(text);
}

void Editor::Impl::run() {
  if (!hold.held)
    return;
  if (!running) {
    running = true;
    undoAtRun = undo.size();
    if (engine.stage.isOpen())
      engine.stage.setDesign(engine.stage.toData());
    current = snapshot();
    keepDraft(); // game có thể sập ngay sau đây
    engine.stage.restart();
  }
  hold.error.clear();
  hold.held = false;
}

void Editor::Impl::pause() { hold.held = true; }

void Editor::Impl::stop() {
  if (!running)
    return;
  hold.held = true;
  if (engine.stage.isOpen() && !engine.stage.getDesign().isEmpty())
    engine.stage.fromData(Data(engine.stage.getDesign()));
  running = false;
  hold.error.clear();
  undo.resize((std::min)(undo.size(), undoAtRun)); // hoàn tác không được lôi đống thùng đã đổ trở lại
  redo.clear();
  current = snapshot();
}

void Editor::Impl::save() {
  try {
    if (!engine.stage.isOpen())
      engine.stage.start(false);
    if (running && !engine.stage.getDesign().isEmpty()) { // không lưu đống thùng đã đổ
      engine.stage.save(stageName, Data(engine.stage.getDesign()));
      Log::warn("Game đang chạy nên đã lưu màn như lúc chưa bấm Chạy. Muốn lưu chỗ vừa sửa thì bấm Dừng rồi sửa.");
    } else {
      engine.stage.save(stageName);
    }
    engine.materials.save(engine.assets.path("materials.json"));
    seenFile = engine.stage.getFileName();
    filesTime = -100;
    if (!running)
      current = snapshot();
    saved = current;
    if (!draft)
      dropDraft();
  } catch (const std::exception &error) {
    Log::error(std::string("Không lưu được: ") + error.what());
  }
}

void Editor::Impl::openStage(const std::string &name) {
  keepDraft();
  const bool lost = isDirty();
  stageName = name;
  engine.stage.load(name);
  seenFile = engine.stage.getFileName();
  selected = std::monostate();
  running = false;
  hold.held = true;
  undo.clear();
  redo.clear();
  undoAtRun = 0;
  current = saved = snapshot();
  if (lost)
    draft = loadData(savePath("ban-nhap.json"));
}

// tên chưa có file nào dùng, để màn mới không ghi đè màn cũ
std::string Editor::Impl::freeStageName() {
  std::error_code ignored;
  for (int i = 1;; i++)
    if (std::string name = "man" + std::to_string(i) + ".json"; !std::filesystem::exists(engine.assets.path(name), ignored))
      return name;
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
  if (kind == StageKind::FIGURE || kind == StageKind::DECAL)
    engine.stage.setFile(object, file);
  if (kind == StageKind::ZONE) {
    object.model.position.y += 1;
    object.model.scale = Vec3(2, 2, 2);
  }
  if (kind == StageKind::DECAL) // dán thẳng lên mặt đang nhìn vào, tường hay sàn đều được
    if (const Camera *camera = shownCamera())
      if (const auto hit = pickModel(engine.render.getScene(), camera->pos, camera->getForward())) {
        Decal placed;
        placed.put(hit->point, hit->normal, 1, 0, 0.5f);
        object.model.position = placed.box.position;
        object.model.orientation = placed.box.orientation;
      }
  engine.stage.update(0);
  selected = StageItem{object.id};
  wasBusy = true; // để ghi một bước hoàn tác
}

void Editor::Impl::addPrefab(const std::string &name) {
  if (!engine.stage.isOpen())
    engine.stage.start(false);
  selected = StageItem{engine.stage.addPrefab(name, placeInFront()).id};
  wasBusy = true;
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
