#include "engine/editor/EditorImpl.h"
#include "engine/platform/Profiler.h"
#include "engine/scene/Pick.h"
#include "third_party/imgui/imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static const float DEGREE = 57.29578f;

bool textBox(const char *label, std::string &text, const char *hint) {
  char buffer[256];
  strncpy_s(buffer, text.c_str(), _TRUNCATE);
  if (!ImGui::InputTextWithHint(label, hint, buffer, sizeof(buffer)))
    return false;
  text = buffer;
  return true;
}

bool colorBox(const char *label, Color &color) {
  float value[3] = {color.r / 255.0f, color.g / 255.0f, color.b / 255.0f};
  if (!ImGui::ColorEdit3(label, value, ImGuiColorEditFlags_DisplayHex))
    return false;
  const auto channel = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
  color = {channel(value[0]), channel(value[1]), channel(value[2])};
  return true;
}

std::string labelOf(const Model &model, int number) {
  if (!model.name.empty())
    return model.name;
  const size_t triangles = model.mesh ? model.mesh->indices.size() / 3 : 0;
  return "vật " + std::to_string(number) + " (" + std::to_string(triangles) + " tam giác)";
}

// nhãn ở cột trái, ô nhập ở cột phải, giống Godot
static void row(const char *label) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(ImGui::GetFontSize() * 7);
  ImGui::SetNextItemWidth(-1);
}

// đầu mục gập được, màu nhạt để không lẫn với dòng đang chọn
static bool section(const char *title) {
  ImGui::PushStyleColor(ImGuiCol_Header, ImGui::GetColorU32(ImGuiCol_Button));
  const bool open = ImGui::CollapsingHeader(title);
  ImGui::PopStyleColor();
  return open;
}

static bool dragVec(const char *id, Vec3 &v, float speed) {
  float value[3] = {v.x, v.y, v.z};
  if (!ImGui::DragFloat3(id, value, speed, 0, 0, "%.2f"))
    return false;
  v = Vec3(value[0], value[1], value[2]);
  return true;
}

static bool contains(const std::string &text, const std::string &part) {
  return part.empty() || ImStristr(text.c_str(), nullptr, part.c_str(), nullptr);
}

// ---------------------------- thanh công cụ ----------------------------

void Editor::Impl::drawToolbar() {
  if (!ImGui::BeginMainMenuBar())
    return;
  if (ImGui::BeginMenu("Màn")) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    textBox("tên file", stageName);
    if (ImGui::MenuItem("Lưu", "Ctrl+S"))
      save();
    if (ImGui::BeginMenu("Mở")) {
      refreshFiles();
      bool any = false;
      for (const std::string &file : files)
        if (file.ends_with(".json") && file != "materials.json") {
          any = true;
          if (ImGui::MenuItem(file.c_str()))
            openStage(file);
        }
      if (!any)
        ImGui::TextDisabled("chưa có màn nào");
      ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Màn mới")) {
      engine.stage.clear();
      engine.stage.start();
      selected = std::monostate();
      beforeRun.reset();
      held = true;
      wasBusy = true;
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Đóng cửa sổ biên tập", "F12"))
      open = false;
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Sửa")) {
    if (ImGui::MenuItem("Hoàn tác", "Ctrl+Z", false, held && !undo.empty()))
      stepBack();
    if (ImGui::MenuItem("Làm lại", "Ctrl+Y", false, held && !redo.empty()))
      stepForward();
    ImGui::Separator();
    if (ImGui::MenuItem("Nhân đôi", "Ctrl+D", false, selectedObject() != nullptr))
      copySelected();
    if (ImGui::MenuItem("Xóa", "Delete", false, selectedObject() != nullptr))
      removeSelected();
    ImGui::EndMenu();
  }
  if (ImGui::MenuItem("Phím tắt"))
    ImGui::SetWindowFocus("Phím tắt");
  if (ImGui::MenuItem("Cài đặt"))
    ImGui::SetWindowFocus("Cài đặt");
  ImGui::Dummy({ImGui::GetFontSize(), 0});
  const ImVec2 wide(ImGui::GetFontSize() * 5.5f, 0); // đổi chữ mà nút không nhảy chỗ
  if (held) {
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(44, 122, 72, 255));
    if (ImGui::Button("Chạy", wide))
      run();
    ImGui::PopStyleColor();
  } else if (ImGui::Button("Tạm dừng", wide)) {
    pause();
  }
  ImGui::BeginDisabled(!held);
  if (ImGui::Button("Một bước", wide)) {
    if (!beforeRun)
      beforeRun = engine.stage.toData();
    wantStep = true;
  }
  ImGui::EndDisabled();
  ImGui::BeginDisabled(!beforeRun);
  if (ImGui::Button("Dừng", wide))
    stop();
  ImGui::SetItemTooltip("đứng lại, các vật của màn về chỗ lúc chưa chạy");
  ImGui::EndDisabled();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
  ImGui::SliderFloat("##speed", &engine.speed, 0.05f, 2, "nhanh x%.2f");

  if (!errorText.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 120, 110, 255));
    ImGui::TextUnformatted(("Game dừng vì lỗi: " + errorText).c_str());
    ImGui::PopStyleColor();
  } else {
    ImGui::TextDisabled(held ? beforeRun ? "đang tạm dừng" : "đang dựng cảnh" : "game đang chạy");
  }
  const std::string counts = std::to_string(Log::count(LogLevel::FAIL)) + " lỗi, " +
                             std::to_string(Log::count(LogLevel::WARN)) + " nhắc";
  ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(counts.c_str()).x - 16);
  const bool bad = Log::count(LogLevel::FAIL) > 0;
  ImGui::PushStyleColor(ImGuiCol_Text, bad ? IM_COL32(255, 120, 110, 255) : IM_COL32(150, 160, 175, 255));
  ImGui::TextUnformatted(counts.c_str());
  ImGui::PopStyleColor();
  ImGui::EndMainMenuBar();
}

void Editor::Impl::shortcuts() {
  const ImGuiIO &io = ImGui::GetIO();
  if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
    save();
  if (io.WantTextInput)
    return; // đang gõ chữ thì phím là chữ
  if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z))
    stepBack();
  if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y))
    stepForward();
  if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D))
    copySelected();
  if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    removeSelected();
  if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || io.KeyCtrl)
    return; // đang bay thì W E R là phím bay
  if (ImGui::IsKeyPressed(ImGuiKey_W, false))
    tool = ImGuizmo::TRANSLATE;
  if (ImGui::IsKeyPressed(ImGuiKey_E, false))
    tool = ImGuizmo::ROTATE;
  if (ImGui::IsKeyPressed(ImGuiKey_R, false))
    tool = ImGuizmo::SCALE;
  if (ImGui::IsKeyPressed(ImGuiKey_F, false))
    if (const Model *model = selectedModel())
      lookAt(model->getWorldPosition(), 5);
}

// ---------------------------- cây cảnh ----------------------------

void Editor::Impl::drawTreeObject(StageObject &object) {
  Model &model = object.model;
  std::vector<StageObject *> children;
  for (const Model *child : model.getChildren())
    if (StageObject *inner = engine.stage.ownerOf(child))
      children.push_back(inner);
  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                             ImGuiTreeNodeFlags_DefaultOpen;
  if (children.empty())
    flags |= ImGuiTreeNodeFlags_Leaf;
  const Selection self = StageItem{object.id};
  if (selected == self)
    flags |= ImGuiTreeNodeFlags_Selected;
  ImGui::PushID(object.id);
  bool shown = model.visible;
  if (ImGui::Checkbox("##thấy", &shown))
    model.visible = shown;
  ImGui::SetItemTooltip("hiện hay ẩn");
  ImGui::SameLine();
  const bool expanded = ImGui::TreeNodeEx("vật", flags, "%s", model.name.c_str());
  if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
    selected = self;
  if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    lookAt(model.getWorldPosition(), 5);
  // kéo vật này thả lên vật kia là gắn vào
  if (ImGui::BeginDragDropSource()) {
    ImGui::SetDragDropPayload("vật", &object.id, sizeof(int));
    ImGui::TextUnformatted(model.name.c_str());
    ImGui::EndDragDropSource();
  }
  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("vật"))
      if (StageObject *moved = engine.stage.find(*static_cast<const int *>(payload->Data)))
        try {
          moved->model.attachTo(model);
          wasBusy = true;
        } catch (const std::invalid_argument &) {
          Log::warn("Không gắn được \"" + moved->model.name + "\" vào chính con của nó");
        }
    ImGui::EndDragDropTarget();
  }
  if (ImGui::BeginPopupContextItem()) {
    selected = self;
    if (ImGui::MenuItem("Nhìn vào", "F"))
      lookAt(model.getWorldPosition(), 5);
    if (ImGui::MenuItem("Nhân đôi", "Ctrl+D"))
      copySelected();
    if (ImGui::MenuItem("Rời khỏi vật cha", nullptr, false, model.getParent() != nullptr)) {
      model.detach();
      wasBusy = true;
    }
    if (ImGui::MenuItem("Xóa", "Delete"))
      removeSelected();
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  ImGui::TextDisabled("%s", nameOf(object.kind));
  if (expanded) {
    for (StageObject *child : children)
      if (engine.stage.find(child->id)) // có thể vừa bị xóa ở dòng trên
        drawTreeObject(*child);
    ImGui::TreePop();
  }
  ImGui::PopID();
}

void Editor::Impl::drawTree() {
  if (!ImGui::Begin("Cảnh")) {
    ImGui::End();
    return;
  }
  if (ImGui::Button("+ Thêm"))
    ImGui::OpenPopup("thêm");
  if (ImGui::BeginPopup("thêm")) {
    for (const StageKind kind : {StageKind::BOX, StageKind::BALL, StageKind::CYLINDER, StageKind::QUAD,
                                 StageKind::LAMP, StageKind::SPOT, StageKind::PARTICLES, StageKind::GROUP})
      if (ImGui::MenuItem(nameOf(kind)))
        addObject(kind);
    if (ImGui::BeginMenu(nameOf(StageKind::FIGURE))) {
      refreshFiles();
      bool any = false;
      for (const std::string &file : files)
        if (file.ends_with(".glb") || file.ends_with(".gltf")) {
          any = true;
          if (ImGui::MenuItem(file.c_str()))
            addObject(StageKind::FIGURE, file);
        }
      if (!any)
        ImGui::TextDisabled("bỏ file .glb vào thư mục assets");
      ImGui::EndMenu();
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  textBox("##lọc", filter, "tìm theo tên");

  if (ImGui::Selectable("Trời và ánh sáng", std::holds_alternative<SkyItem>(selected)))
    selected = SkyItem{};
  if (ImGui::Selectable("Camera của game", std::holds_alternative<CameraItem>(selected)))
    selected = CameraItem{};

  const Scene &scene = engine.render.getScene();
  const auto &objects = engine.stage.getObjects();
  ImGui::SeparatorText(("Vật của màn (" + std::to_string(objects.size()) + ")").c_str());
  std::vector<int> roots; // nhớ số, vì xóa một vật thì danh sách đổi ngay
  for (const auto &object : objects)
    if (filter.empty() ? !object->model.getParent() : contains(object->model.name, filter))
      roots.push_back(object->id);
  for (const int id : roots)
    if (StageObject *object = engine.stage.find(id))
      drawTreeObject(*object);
  if (objects.empty())
    ImGui::TextDisabled("chưa có, bấm Thêm");

  std::vector<std::pair<Model *, std::string>> models;
  int number = 0;
  for (Model *model : scene.get_models()) {
    number++;
    if (model->mesh && !engine.stage.ownerOf(model)) {
      std::string label = labelOf(*model, number);
      if (contains(label, filter))
        models.emplace_back(model, std::move(label));
    }
  }
  if (section(("Vật do code tạo (" + std::to_string(models.size()) + ")###code").c_str())) {
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(models.size()));
    while (clipper.Step())
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
        ImGui::PushID(models[i].first);
        ImGui::Checkbox("##thấy", &models[i].first->visible);
        ImGui::SameLine();
        if (ImGui::Selectable(models[i].second.c_str(), selected == Selection(models[i].first)))
          selected = models[i].first;
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
          lookAt(models[i].first->getWorldPosition(), 5);
        ImGui::PopID();
      }
  }
  const auto fromStage = [&](const auto *item) {
    return std::any_of(objects.begin(), objects.end(), [&](const auto &object) {
      return static_cast<const void *>(object->light.get()) == item ||
             static_cast<const void *>(object->particles.get()) == item;
    });
  };
  const auto list = [&](const char *title, const char *kind, const auto &items) {
    if (!section(title))
      return;
    int count = 0;
    for (auto *item : items) {
      count++;
      if (fromStage(item))
        continue;
      ImGui::PushID(item);
      const std::string label = item->name.empty() ? kind + std::string(" ") + std::to_string(count) : item->name;
      if (contains(label, filter) && ImGui::Selectable(label.c_str(), selected == Selection(item)))
        selected = item;
      ImGui::PopID();
    }
  };
  list("Đèn do code tạo", "đèn", scene.get_lights());
  list("Hạt do code tạo", "hạt", scene.get_particles());
  ImGui::End();
}

// ---------------------------- màn hình ----------------------------

void Editor::Impl::drawView() {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  const bool visible = ImGui::Begin("Màn hình", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  viewHovered = false;
  if (!visible) {
    ImGui::End();
    return;
  }
  ImGui::SetCursorPos(ImGui::GetCursorPos() + ImVec2(6, 4));
  const auto toolButton = [&](const char *label, ImGuizmo::OPERATION which, const char *tip) {
    const bool on = tool == which;
    if (on)
      ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(ImGuiCol_ButtonActive));
    if (ImGui::Button(label))
      tool = which;
    if (on)
      ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s", tip);
    ImGui::SameLine();
  };
  toolButton("Dời", ImGuizmo::TRANSLATE, "phím W");
  toolButton("Xoay", ImGuizmo::ROTATE, "phím E");
  toolButton("Co giãn", ImGuizmo::SCALE, "phím R");
  ImGui::Checkbox("theo trục của vật", &localAxes);
  ImGui::SameLine();
  ImGui::Checkbox("bắt nấc", &snap);
  ImGui::SetItemTooltip("dời từng 0,25, xoay từng 15 độ");
  ImGui::SameLine();
  if (ImGui::Checkbox("mắt tự do", &freeEye) && freeEye)
    if (const Camera *camera = engine.render.getScene().get_camera())
      eye = *camera;
  ImGui::SetItemTooltip("giữ chuột phải trên hình để bay: W A S D, Q xuống, E lên, lăn chuột đổi tốc độ");

  // hình giữ đúng tỉ lệ, phóng to hết cỡ còn chỗ
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float scale = (std::min)(room.x / picture.width, room.y / picture.height);
  if (picture.width == 0 || scale <= 0) {
    ImGui::End();
    return;
  }
  viewSize = ImVec2(std::floor(picture.width * scale), std::floor(picture.height * scale));
  viewCorner = ImGui::GetCursorScreenPos() + ImVec2(std::floor((room.x - viewSize.x) / 2), std::floor((room.y - viewSize.y) / 2));
  ImDrawList *paint = ImGui::GetWindowDrawList();
  paint->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr); // điểm ảnh vuông, không nhòe
  paint->AddImage(picture.ref(), viewCorner, viewCorner + viewSize);
  paint->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
  // Không đặt nút lên hình: nút sẽ giành mất cú bấm của mũi tên kéo vật
  const ImRect area(viewCorner, viewCorner + viewSize);
  viewHovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(area.Min, area.Max);
  const bool clicked = viewHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  if (ImGui::BeginDragDropTargetCustom(area, ImGui::GetID("hình"))) {
    if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("vật liệu"))
      if (const Camera *looking = shownCamera()) {
        const Material *dropped = *static_cast<Material *const *>(payload->Data);
        const ImVec2 at = (ImGui::GetIO().MousePos - viewCorner) / viewSize;
        const auto hit = pickModel(engine.render.getScene(), looking->pos, rayThrough(*looking, at.x * 2 - 1, 1 - at.y * 2));
        for (const auto &item : engine.materials.getAll())
          if (hit && item.get() == dropped) {
            StageObject *owner = engine.stage.ownerOf(hit->model);
            (owner ? owner->model : *hit->model).material = item;
            wasBusy = true;
          }
      }
    ImGui::EndDragDropTarget();
  }
  if (viewHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    flying = true;
  flying = flying && ImGui::IsMouseDown(ImGuiMouseButton_Right);
  if (engine.render.getPhoto()) { // đang chụp ảnh thì chỉ xem
    ImGui::End();
    return;
  }

  const ImGuiIO &io = ImGui::GetIO();
  if (flying) {
    if (!freeEye) {
      if (const Camera *camera = engine.render.getScene().get_camera())
        eye = *camera;
      freeEye = true;
    }
    eye.yaw -= io.MouseDelta.x * 0.004f;
    eye.pitch = std::clamp(eye.pitch - io.MouseDelta.y * 0.004f, -1.5f, 1.5f);
    const auto axis = [](ImGuiKey positive, ImGuiKey negative) {
      return static_cast<float>(ImGui::IsKeyDown(positive) - ImGui::IsKeyDown(negative));
    };
    const Vec3 way = eye.getForward() * axis(ImGuiKey_W, ImGuiKey_S) + eye.getRight() * axis(ImGuiKey_D, ImGuiKey_A) +
                     Vec3(0, 1, 0) * axis(ImGuiKey_E, ImGuiKey_Q);
    if (io.MouseWheel != 0)
      flySpeed = std::clamp(flySpeed * (1 + io.MouseWheel * 0.15f), 0.5f, 60.0f);
    eye.pos = eye.pos + way * (flySpeed * (io.KeyShift ? 3 : 1) * (std::min)(0.1f, io.DeltaTime));
  } else if (viewHovered && freeEye && io.MouseWheel != 0) {
    eye.pos = eye.pos + eye.getForward() * io.MouseWheel;
  }

  const Camera *camera = shownCamera();
  if (camera) {
    paint->PushClipRect(viewCorner, viewCorner + viewSize, true);
    drawOverlay();
    paint->PopClipRect();
    if (clicked && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing()) {
      const ImVec2 at = (io.MousePos - viewCorner) / viewSize;
      const auto hit = pickModel(engine.render.getScene(), camera->pos, rayThrough(*camera, at.x * 2 - 1, 1 - at.y * 2));
      if (!hit)
        selected = std::monostate();
      else if (const StageObject *owner = engine.stage.ownerOf(hit->model))
        selected = StageItem{owner->id};
      else
        selected = hit->model;
      if (const Model *model = selectedModel(); model && model->material)
        material = model->material;
    }
  }
  ImGui::End();
}

static void toColumns(const Mat4 &matrix, float (&out)[16]) {
  for (int row = 0; row < 4; row++)
    for (int column = 0; column < 4; column++)
      out[column * 4 + row] = matrix.m[row][column];
}

// nghịch đảo của ma trận chỉ gồm dời, xoay, co giãn
static Mat4 inverseOf(const Mat4 &matrix) {
  const auto &m = matrix.m;
  const auto column = [&](int i) { return Vec3(m[0][i], m[1][i], m[2][i]); };
  const Vec3 a = column(0), b = column(1), c = column(2), t = column(3);
  const Vec3 x = b * c, y = c * a, z = a * b;
  const float size = Vec3::multi(a, x);
  if (std::abs(size) < 1e-12f)
    return Mat4();
  const auto line = [&](const Vec3 &v, int i, float (&out)[4][4]) {
    out[i][0] = v.x / size, out[i][1] = v.y / size, out[i][2] = v.z / size, out[i][3] = -Vec3::multi(v, t) / size;
  };
  float out[4][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 1}};
  line(x, 0, out), line(y, 1, out), line(z, 2, out);
  return Mat4(out);
}

// khung bao quanh vật đang chọn, chấm đánh dấu đèn và hạt, mũi tên để kéo
void Editor::Impl::drawOverlay() {
  const Camera &camera = *shownCamera();
  ImDrawList *paint = ImGui::GetWindowDrawList();
  const Vec3 forward = camera.getForward(), right = camera.getRight(), up = camera.getUp();
  const float high = std::tan(camera.fovY * 0.5f), wide = high * camera.aspect;
  const auto project = [&](const Vec3 &p, ImVec2 &out) {
    const Vec3 d = p - camera.pos;
    const float ahead = Vec3::multi(d, forward);
    if (ahead < 0.05f)
      return false;
    out = viewCorner + viewSize * ImVec2(Vec3::multi(d, right) / ahead / wide * 0.5f + 0.5f,
                                         0.5f - Vec3::multi(d, up) / ahead / high * 0.5f);
    return true;
  };
  // đèn và hạt không có hình nên cần cái chấm để bấm vào
  for (const auto &object : engine.stage.getObjects()) {
    ImVec2 at;
    if ((!object->light && !object->particles) || !project(object->model.getWorldPosition(), at))
      continue;
    const bool chosen = selected == Selection(StageItem{object->id});
    const float radius = ImGui::GetFontSize() * 0.38f;
    const ImU32 color = object->light ? IM_COL32(255, 214, 110, 255) : IM_COL32(150, 214, 255, 255);
    paint->AddCircleFilled(at, radius, IM_COL32(20, 22, 28, 170));
    paint->AddCircle(at, radius, chosen ? IM_COL32(255, 255, 255, 255) : color, 0, chosen ? 3.0f : 2.0f);
    const ImVec2 d = ImGui::GetIO().MousePos - at;
    if (viewHovered && d.x * d.x + d.y * d.y < radius * radius * 1.6f) {
      ImGui::SetTooltip("%s", object->model.name.c_str());
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGuizmo::IsOver()) {
        selected = StageItem{object->id};
        viewHovered = false;
      }
    }
  }

  Model *model = selectedModel();
  if (!model)
    return;
  const auto outline = [&](const Model &shape) {
    const auto box = boundsOf(shape);
    if (!box)
      return;
    const Mat4 world = shape.getWorldMatrix();
    ImVec2 points[8];
    bool ok[8];
    for (int i = 0; i < 8; i++) {
      const Vec4 p = world * Vec4(i & 1 ? box->max.x : box->min.x, i & 2 ? box->max.y : box->min.y,
                                  i & 4 ? box->max.z : box->min.z, 1);
      ok[i] = project(Vec3(p.x, p.y, p.z), points[i]);
    }
    for (int i = 0; i < 8; i++)
      for (int axis : {1, 2, 4})
        if (!(i & axis) && ok[i] && ok[i | axis])
          paint->AddLine(points[i], points[i | axis], IM_COL32(255, 170, 60, 255), 1.5f);
  };
  outline(*model);
  if (const StageObject *object = selectedObject(); object && object->figure)
    for (const Model &part : object->figure->getParts())
      outline(part);

  float view[16], projection[16], matrix[16];
  toColumns(camera.getViewMatrix(), view);
  toColumns(camera.getProjectionMatrix(), projection);
  toColumns(model->getWorldMatrix(), matrix);
  ImGuizmo::SetDrawlist(paint);
  ImGuizmo::SetOrthographic(false);
  ImGuizmo::SetRect(viewCorner.x, viewCorner.y, viewSize.x, viewSize.y);
  const float step = tool == ImGuizmo::ROTATE ? 15.0f : 0.25f;
  const float steps[3] = {step, step, step};
  if (!ImGuizmo::Manipulate(view, projection, tool, localAxes || tool == ImGuizmo::SCALE ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
                            matrix, nullptr, snap || ImGui::GetIO().KeyCtrl ? steps : nullptr))
    return;
  float rows[4][4];
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++)
      rows[r][c] = matrix[c * 4 + r];
  const Mat4 wanted(rows);
  const Mat4 local = model->getParent() ? inverseOf(model->getParent()->getWorldMatrix()) * wanted : wanted;
  const auto column = [&](int i) { return Vec3(local.m[0][i], local.m[1][i], local.m[2][i]); };
  const auto length = [](const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); };
  // chỉ ghi đúng thứ đang kéo, kẻo sai số làm hai thứ kia trôi dần
  if (tool == ImGuizmo::TRANSLATE) {
    model->position = column(3);
  } else if (tool == ImGuizmo::ROTATE) {
    model->rotation = Vec3();
    model->orientation = Quat::fromAxes(column(0).normalize(), column(1).normalize(), column(2).normalize());
  } else {
    model->scale = Vec3((std::max)(0.01f, length(column(0))), (std::max)(0.01f, length(column(1))),
                        (std::max)(0.01f, length(column(2))));
  }
}

// ---------------------------- thuộc tính ----------------------------

// góc quay quanh y, rồi x, rồi z, tính bằng độ
static Vec3 toEuler(const Quat &q) {
  const Mat4 m = q.toMatrix();
  const float x = std::asin(std::clamp(-m.m[1][2], -1.0f, 1.0f));
  if (std::abs(m.m[1][2]) > 0.9999f) // chúc thẳng xuống hay ngửa thẳng lên
    return Vec3(x, std::atan2(-m.m[2][0], m.m[0][0]), 0) * DEGREE;
  return Vec3(x, std::atan2(m.m[0][2], m.m[2][2]), std::atan2(m.m[1][0], m.m[1][1])) * DEGREE;
}

static Quat fromEuler(const Vec3 &degrees) {
  return (Quat::around(Vec3(0, 1, 0), degrees.y / DEGREE) * Quat::around(Vec3(1, 0, 0), degrees.x / DEGREE) *
          Quat::around(Vec3(0, 0, 1), degrees.z / DEGREE)).normalized();
}

bool Editor::Impl::drawLook(Look &look) {
  bool changed = false;
  row("màu");
  changed |= colorBox("##màu", look.color);
  row("độ bóng");
  changed |= ImGui::SliderFloat("##bóng", &look.gloss, 0, 1, look.gloss >= 0.95f ? "%.2f kim loại" : "%.2f");
  row("tự sáng");
  changed |= ImGui::SliderFloat("##sáng", &look.glow, 0, 1, "%.2f");
  row("thủy tinh");
  bool glass = look.refraction > 0;
  if (ImGui::Checkbox("##kính", &glass)) {
    look.refraction = glass ? 1.5f : 0.0f;
    changed = true;
  }
  if (glass) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    changed |= ImGui::SliderFloat("##khúc xạ", &look.refraction, 1.01f, 2.5f, "khúc xạ %.2f");
  }
  return changed;
}

void Editor::Impl::drawModel(Model &model, StageObject *object) {
  row("tên");
  if (textBox("##tên", model.name) && object && model.name.empty())
    model.name = nameOf(object->kind);
  row("hiện");
  ImGui::Checkbox("##hiện", &model.visible);
  if (model.getParent()) {
    ImGui::SameLine();
    ImGui::TextDisabled("gắn vào %s", labelOf(*model.getParent(), 0).c_str());
  }

  ImGui::SeparatorText("Vị trí");
  row("chỗ đứng");
  dragVec("##chỗ", model.position, 0.02f);
  row("góc xoay");
  const Quat &q = model.orientation;
  if (q.x != eulerSource.x || q.y != eulerSource.y || q.z != eulerSource.z || q.w != eulerSource.w) {
    euler = toEuler(q);
    eulerSource = q;
  }
  if (dragVec("##góc", euler, 0.5f))
    model.orientation = eulerSource = fromEuler(euler);
  row("độ lớn");
  Vec3 size = model.scale;
  if (dragVec("##lớn", size, 0.01f))
    model.scale = Vec3((std::max)(0.001f, size.x), (std::max)(0.001f, size.y), (std::max)(0.001f, size.z));

  if (object && object->light)
    drawLight(*object->light);
  if (object && object->particles)
    drawParticles(*object->particles, object);

  if (object && object->kind == StageKind::FIGURE) {
    ImGui::SeparatorText("Mô hình");
    row("file");
    if (ImGui::BeginCombo("##file", object->file.c_str())) {
      refreshFiles();
      for (const std::string &file : files)
        if ((file.ends_with(".glb") || file.ends_with(".gltf")) && ImGui::Selectable(file.c_str(), file == object->file)) {
          engine.stage.setFile(*object, file);
          wasBusy = true;
        }
      ImGui::EndCombo();
    }
    if (object->figure) {
      row("động tác");
      if (ImGui::BeginCombo("##động tác", object->clip.empty() ? "(đứng yên)" : object->clip.c_str())) {
        if (ImGui::Selectable("(đứng yên)", object->clip.empty())) {
          object->clip.clear();
          engine.stage.setFile(*object, object->file); // về tư thế gốc
        }
        for (const ModelFile::Clip &clip : object->figure->getFile().clips)
          if (ImGui::Selectable(clip.name.c_str(), clip.name == object->clip))
            object->clip = clip.name;
        ImGui::EndCombo();
      }
    } else {
      ImGui::TextColored({1, 0.45f, 0.4f, 1}, "không đọc được file, xem Nhật ký");
    }
  }

  if (model.mesh || (object && object->kind == StageKind::FIGURE)) {
    ImGui::SeparatorText("Vật liệu");
    row("dùng");
    if (ImGui::BeginCombo("##vật liệu", model.material ? model.material->name.c_str() : "(riêng của vật)")) {
      if (ImGui::Selectable("(riêng của vật)", !model.material))
        model.material = nullptr;
      for (const auto &item : engine.materials.getAll())
        if (ImGui::Selectable(item->name.c_str(), item == model.material)) {
          model.material = item;
          material = item;
        }
      ImGui::EndCombo();
    }
    if (model.material) {
      ImGui::TextDisabled("sửa trong bảng Vật liệu, mọi vật dùng nó đổi theo");
      if (ImGui::Button("Mở trong bảng Vật liệu"))
        material = model.material;
    } else if (model.mesh) {
      if (!model.mesh->triangleColors.empty())
        ImGui::TextDisabled("lưới này có màu sẵn cho từng mặt");
      drawLook(model);
      if (ImGui::Button("Lưu thành vật liệu mới")) {
        material = engine.materials.create(model.name, model);
        model.material = material;
        wasBusy = true;
      }
    }
  }

  if (object && object->kind != StageKind::GROUP && !object->light && !object->particles) {
    ImGui::SeparatorText("Vật lý");
    row("kiểu");
    int body = static_cast<int>(object->body);
    if (ImGui::Combo("##kiểu", &body, "không có\0đứng yên, chắn đường\0rơi, lăn, bị đẩy\0"))
      object->body = static_cast<StageBody>(body);
    if (object->body == StageBody::FREE) {
      row("nặng (kg)");
      ImGui::DragFloat("##nặng", &object->mass, 0.5f, 0, 10000, object->mass > 0 ? "%.1f" : "tự tính theo cỡ");
    }
  }
  if (model.mesh) {
    ImGui::SeparatorText("Lưới");
    const Vec3 world = model.getWorldPosition();
    ImGui::Text("%d đỉnh, %d tam giác", static_cast<int>(model.mesh->vertices.size()),
                static_cast<int>(model.mesh->indices.size() / 3));
    ImGui::Text("trong thế giới: %.2f  %.2f  %.2f", world.x, world.y, world.z);
  }
}

void Editor::Impl::drawLight(PointLight &light) {
  ImGui::SeparatorText("Đèn");
  Vec3 &tint = light.getColor();
  float color[3] = {tint.x, tint.y, tint.z};
  row("màu");
  if (ImGui::ColorEdit3("##màu đèn", color, ImGuiColorEditFlags_Float))
    tint = Vec3(color[0], color[1], color[2]);
  row("độ sáng");
  ImGui::DragFloat("##độ sáng", &light.getIntensity(), 0.02f, 0, 20, "%.2f");
  row("tầm xa");
  float radius = light.getRadius();
  if (ImGui::DragFloat("##tầm", &radius, 0.1f, 0.1f, 200, "%.1f"))
    light.setRadius(radius);
  if (auto *spot = dynamic_cast<SpotLight *>(&light)) {
    row("góc mở");
    float cone = spot->getConeAngle() * DEGREE;
    if (ImGui::SliderFloat("##góc mở", &cone, 2, 80, "%.0f độ"))
      spot->setConeAngle(cone / DEGREE);
    row("mép nhòe");
    float softness = spot->getSoftness();
    if (ImGui::SliderFloat("##nhòe", &softness, 0, 1))
      spot->setSoftness(softness);
  }
  row("đổ bóng");
  bool shadows = light.hasShadows();
  if (ImGui::Checkbox("##bóng đèn", &shadows))
    light.setShadows(shadows);
}

void Editor::Impl::drawParticles(Particles &particles, StageObject *object) {
  ImGui::SeparatorText("Hạt");
  Particles::Settings &s = particles.settings;
  if (object) {
    static const std::pair<const char *, const char *> STYLES[] = {
        {"fire", "lửa"}, {"smoke", "khói"}, {"sparks", "tia lửa"}, {"dust", "bụi"}};
    row("kiểu");
    const auto *now = std::find_if(std::begin(STYLES), std::end(STYLES), [&](const auto &s) { return object->style == s.first; });
    if (ImGui::BeginCombo("##kiểu hạt", now != std::end(STYLES) ? now->second : "")) {
      for (const auto &[key, label] : STYLES)
        if (ImGui::Selectable(label, object->style == key))
          engine.stage.setStyle(*object, key);
      ImGui::EndCombo();
    }
  }
  row("mỗi giây");
  ImGui::DragFloat("##mỗi giây", &s.rate, 0.5f, 0, 500, "%.0f hạt");
  row("sống (giây)");
  ImGui::DragFloatRange2("##sống", &s.life.min, &s.life.max, 0.02f, 0.05f, 20, "%.2f", "%.2f");
  row("tốc độ");
  ImGui::DragFloatRange2("##tốc độ hạt", &s.speed.min, &s.speed.max, 0.02f, 0, 50, "%.2f", "%.2f");
  row("tỏa rộng");
  ImGui::SliderFloat("##tỏa", &s.spread, 0, 3.15f, "%.2f");
  row("vùng sinh");
  ImGui::DragFloat("##vùng", &s.area, 0.01f, 0, 20, "%.2f");
  row("cỡ đầu, cuối");
  float sizes[2] = {s.sizeStart, s.sizeEnd};
  if (ImGui::DragFloat2("##cỡ", sizes, 0.005f, 0.005f, 5, "%.3f"))
    s.sizeStart = sizes[0], s.sizeEnd = sizes[1];
  row("màu đầu");
  colorBox("##màu đầu", s.colorStart);
  row("màu cuối");
  colorBox("##màu cuối", s.colorEnd);
  row("trọng lực");
  dragVec("##trọng lực", s.gravity, 0.05f);
  ImGui::TextDisabled("đang có %d hạt", static_cast<int>(particles.getParticles().size()));
}

void Editor::Impl::drawSky() {
  Stage &stage = engine.stage;
  Stage::Environment sky = stage.getEnvironment();
  bool own = stage.isOpen() && stage.ownsSky();
  if (ImGui::Checkbox("màn này quyết định trời", &own)) {
    stage.start(own);
    sky = stage.getEnvironment();
  }
  ImGui::SetItemTooltip("tắt thì trời do code của game lo");
  ImGui::BeginDisabled(!own);
  bool changed = false;
  row("mấy giờ");
  changed |= ImGui::SliderFloat("##giờ", &sky.hour, 0, 24, "%.1f giờ");
  row("sáng hắt");
  changed |= ImGui::SliderFloat("##hắt", &sky.bounce, 0, 2, sky.bounce > 0 ? "%.2f" : "tắt");
  row("sương từ, tới");
  changed |= ImGui::DragFloatRange2("##sương", &sky.fogStart, &sky.fogEnd, 0.5f, 0, 500, "%.0f",
                                    sky.fogEnd > sky.fogStart ? "%.0f" : "không có");
  if (changed)
    stage.setEnvironment(sky);
  ImGui::EndDisabled();
  ImGui::SeparatorText("Đang dùng");
  const DistantLight &sun = engine.render.getShader().getDistantLight();
  const Vec3 way = sun.getDir(), light = sun.getRadiance(Vec3());
  ImGui::Text("nắng tới từ: %.2f  %.2f  %.2f", way.x, way.y, way.z);
  ImGui::Text("màu nắng: %.2f  %.2f  %.2f", light.x, light.y, light.z);
}

void Editor::Impl::drawCamera() {
  Camera *camera = engine.render.getScene().get_camera();
  if (!camera) {
    ImGui::TextColored({1, 0.45f, 0.4f, 1}, "game chưa đặt camera");
    return;
  }
  ImGui::TextDisabled("game đang chạy thì nó tự ghi đè");
  row("chỗ đứng");
  dragVec("##camera", camera->pos, 0.05f);
  row("quay ngang");
  ImGui::SliderAngle("##ngang", &camera->yaw, -180, 180);
  row("ngẩng, cúi");
  ImGui::SliderAngle("##dọc", &camera->pitch, -89, 89);
  row("góc rộng");
  ImGui::SliderAngle("##rộng", &camera->fovY, 10, 120);
  row("gần, xa nhất");
  float range[2] = {camera->zNear, camera->zFar};
  if (ImGui::DragFloat2("##gần xa", range, 0.05f, 0.01f, 5000) && range[1] > range[0] + 0.1f)
    camera->zNear = range[0], camera->zFar = range[1];
  if (ImGui::Button("Đưa camera của game tới chỗ mắt đang nhìn") && freeEye) {
    camera->pos = eye.pos;
    camera->yaw = eye.yaw;
    camera->pitch = eye.pitch;
  }
}

void Editor::Impl::drawInspector() {
  if (ImGui::Begin("Thuộc tính")) {
    ImGui::PushID(selectedModel() ? static_cast<const void *>(selectedModel()) : this);
    if (Model *model = selectedModel()) {
      drawModel(*model, selectedObject());
    } else if (const auto *light = std::get_if<PointLight *>(&selected)) {
      Vec3 position = (*light)->getPosition();
      row("chỗ đứng");
      if (dragVec("##đèn", position, 0.02f))
        (*light)->setPosition(position);
      drawLight(**light);
    } else if (const auto *cloud = std::get_if<Particles *>(&selected)) {
      row("chỗ đứng");
      dragVec("##hạt", (*cloud)->position, 0.02f);
      drawParticles(**cloud, nullptr);
    } else if (std::holds_alternative<SkyItem>(selected)) {
      drawSky();
    } else if (std::holds_alternative<CameraItem>(selected)) {
      drawCamera();
    } else {
      ImGui::TextDisabled("bấm vào một vật trên hình hoặc trong Cảnh");
    }
    ImGui::PopID();
  }
  ImGui::End();
}

// ---------------------------- kho vật liệu ----------------------------

void Editor::Impl::drawMaterials() {
  if (!ImGui::Begin("Vật liệu")) {
    ImGui::End();
    return;
  }
  MaterialLibrary &library = engine.materials;
  if (ImGui::Button("+ Mới")) {
    material = library.create("vật liệu", {{200, 200, 200}});
    wasBusy = true;
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(!material);
  if (ImGui::Button("Nhân đôi")) {
    const Material source = *material;
    material = library.create(source.name, source);
    material->repeat = source.repeat;
    library.setImage(*material, source.image);
    wasBusy = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Xóa") && material) {
    for (Model *model : engine.render.getScene().get_models())
      if (model->material == material)
        model->material = nullptr;
    library.remove(material);
    material = nullptr;
    wasBusy = true;
  }
  ImGui::SameLine();
  Model *model = selectedModel();
  ImGui::BeginDisabled(!model);
  if (ImGui::Button("Dùng cho vật đang chọn") && model) {
    model->material = material;
    wasBusy = true;
  }
  ImGui::EndDisabled();
  ImGui::EndDisabled();

  // mỗi vật liệu một quả cầu, vẽ bằng chính bộ vẽ của engine nên y như trong game
  const float side = 56 * ImGui::GetStyle().FontScaleMain * ImGui::GetFontSize() / 17;
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  for (const auto &item : library.getAll()) {
    const std::string look = std::to_string(item->color.r) + " " + std::to_string(item->color.g) + " " +
                             std::to_string(item->color.b) + " " + std::to_string(item->gloss) + " " +
                             std::to_string(item->glow) + " " + std::to_string(item->refraction) + " " +
                             item->image + " " + std::to_string(item->repeat) + (item->texture ? "+" : "-");
    auto &[drawn, image] = thumbnails[item.get()];
    if (drawn != look) {
      drawn = look;
      thumbnailBall.material = item;
      thumbnailRender.drawFrame();
      thumbnailBall.material = nullptr;
      image.upload(device.Get(), context.Get(), thumbnailRender.getFrameBuffer());
    }
    ImGui::PushID(item.get());
    ImGui::BeginGroup();
    const bool chosen = item == material;
    ImGui::PushStyleColor(ImGuiCol_Button, chosen ? ImGui::GetColorU32(ImGuiCol_ButtonActive) : IM_COL32(0, 0, 0, 0));
    if (ImGui::ImageButton("cầu", image.ref(), {side, side}))
      material = item;
    ImGui::PopStyleColor();
    if (ImGui::BeginDragDropSource()) { // kéo thả thẳng lên vật trên hình
      Material *pointer = item.get();
      ImGui::SetDragDropPayload("vật liệu", &pointer, sizeof(pointer));
      ImGui::TextUnformatted(item->name.c_str());
      ImGui::EndDragDropSource();
    }
    std::string label = item->name;
    while (label.size() > 3 && ImGui::CalcTextSize(label.c_str()).x > side + 12) {
      do // bỏ trọn một chữ, chữ có dấu dài mấy byte
        label.pop_back();
      while (!label.empty() && (static_cast<unsigned char>(label.back()) & 0xC0) == 0x80);
      if (!label.empty() && static_cast<unsigned char>(label.back()) >= 0xC0)
        label.pop_back();
    }
    ImGui::TextUnformatted(label.c_str());
    ImGui::EndGroup();
    ImGui::SetItemTooltip("%s", item->name.c_str());
    ImGui::PopID();
    if (ImGui::GetItemRectMax().x + side + 24 < right && item != library.getAll().back())
      ImGui::SameLine();
  }
  if (library.getAll().empty())
    ImGui::TextDisabled("chưa có vật liệu nào");

  if (material) {
    ImGui::SeparatorText("Đang sửa");
    ImGui::PushID(material.get());
    row("tên");
    std::string name = material->name;
    if (textBox("##tên vật liệu", name) && !name.empty())
      material->name = library.freeName(name, material.get());
    drawLook(*material);
    row("ảnh");
    if (ImGui::BeginCombo("##ảnh", material->image.empty() ? "(không có)" : material->image.c_str())) {
      refreshFiles();
      if (ImGui::Selectable("(không có)", material->image.empty()))
        library.setImage(*material, "");
      for (const std::string &file : files)
        for (const char *kind : {".png", ".jpg", ".jpeg", ".bmp"})
          if (file.ends_with(kind) && ImGui::Selectable(file.c_str(), file == material->image))
            library.setImage(*material, file);
      ImGui::EndCombo();
    }
    if (!material->image.empty()) {
      row("lặp ảnh");
      ImGui::DragFloat("##lặp", &material->repeat, 0.05f, 0.1f, 200, "%.1f lần");
      if (!material->texture)
        ImGui::TextColored({1, 0.45f, 0.4f, 1}, "không đọc được ảnh, xem Nhật ký");
    }
    int users = 0;
    for (const Model *user : engine.render.getScene().get_models())
      users += user->material == material;
    ImGui::TextDisabled("%d vật đang dùng", users);
    ImGui::PopID();
  }
  ImGui::End();
}

// ---------------------------- nhật ký, tốc độ, tài nguyên ----------------------------

void Editor::Impl::drawLog() {
  const int fails = Log::count(LogLevel::FAIL), warns = Log::count(LogLevel::WARN), infos = Log::count(LogLevel::INFO);
  const std::string title = (fails ? "Nhật ký (" + std::to_string(fails) + " lỗi)" : std::string("Nhật ký")) + "###log";
  if (!ImGui::Begin(title.c_str())) {
    ImGui::End();
    return;
  }
  ImGui::Checkbox(("lỗi " + std::to_string(fails) + "###lỗi").c_str(), &showFail);
  ImGui::SameLine();
  ImGui::Checkbox(("nhắc " + std::to_string(warns) + "###nhắc").c_str(), &showWarn);
  ImGui::SameLine();
  ImGui::Checkbox(("tin " + std::to_string(infos) + "###tin").c_str(), &showInfo);
  ImGui::SameLine();
  if (ImGui::Button("Xóa hết"))
    Log::clear();
  ImGui::SameLine();
  const bool copy = ImGui::Button("Chép");
  ImGui::SetItemTooltip("chép những dòng đang hiện, để dán cho người khác xem");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  textBox("##lọc nhật ký", logFilter, "tìm trong nhật ký");

  const bool fresh = logVersion != Log::getVersion();
  if (fresh) {
    logVersion = Log::getVersion();
    log = Log::getEntries();
  }
  std::vector<const Log::Entry *> shown;
  for (const Log::Entry &entry : log)
    if ((entry.level == LogLevel::FAIL ? showFail : entry.level == LogLevel::WARN ? showWarn : showInfo) &&
        (contains(entry.text, logFilter) || contains(entry.file, logFilter)))
      shown.push_back(&entry);
  if (copy) {
    std::string all;
    for (const Log::Entry *entry : shown)
      all += entry->time + "  " + entry->text + "  (" + entry->file + ":" + std::to_string(entry->line) + ")\n";
    ImGui::SetClipboardText(all.c_str());
  }
  if (ImGui::BeginTable("dòng", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("lúc", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00:00:00").x);
    ImGui::TableSetupColumn("chuyện gì", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("lần", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("x9999").x);
    ImGui::TableSetupColumn("ở đâu", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 10);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(shown.size()));
    while (clipper.Step())
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
        const Log::Entry &entry = *shown[i];
        const ImU32 color = entry.level == LogLevel::FAIL   ? IM_COL32(255, 120, 110, 255)
                            : entry.level == LogLevel::WARN ? IM_COL32(255, 206, 100, 255)
                                                            : IM_COL32(205, 212, 222, 255);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", entry.time.c_str());
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(entry.text.substr(0, entry.text.find('\n')).c_str()); // rê chuột để xem hết
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", entry.text.c_str());
        ImGui::TableNextColumn();
        if (entry.count > 1)
          ImGui::Text("x%d", entry.count);
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s:%d", entry.file.c_str(), entry.line);
      }
    // đang xem dòng cuối thì tự cuộn theo, đang đọc dòng cũ thì để yên
    if (fresh && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - ImGui::GetFontSize())
      ImGui::SetScrollHereY(1);
    ImGui::EndTable();
  }
  ImGui::End();
}

void Editor::Impl::drawTiming() {
  if (ImGui::Begin("Tốc độ")) {
    const float slowest = *std::max_element(frameTimes.begin(), frameTimes.end());
    float sum = 0;
    for (float time : frameTimes)
      sum += time;
    const std::string caption = std::to_string(static_cast<int>(1000 * frameTimes.size() / (std::max)(1.0f, sum))) +
                                " hình/giây, chậm nhất " + std::to_string(static_cast<int>(slowest)) + " ms";
    ImGui::PlotLines("##khung", frameTimes.data(), static_cast<int>(frameTimes.size()), 0, caption.c_str(), 0,
                     (std::max)(33.0f, slowest), {-1, ImGui::GetFontSize() * 4});
    const Scene &scene = engine.render.getScene();
    size_t triangles = 0;
    for (const Model *model : scene.get_models())
      triangles += model->mesh ? model->mesh->indices.size() / 3 : 0;
    ImGui::TextDisabled("%d vật, %d tam giác, %d đèn, %d tiếng", static_cast<int>(scene.get_models().size()),
                        static_cast<int>(triangles), static_cast<int>(scene.get_lights().size()),
                        engine.audio.getVoiceCount());
    if (ImGui::BeginTable("phần việc", 2, ImGuiTableFlags_RowBg)) {
      for (const Profiler::Entry &entry : Profiler::get().getEntries()) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(entry.name.c_str());
        ImGui::TableNextColumn();
        char text[32];
        snprintf(text, sizeof(text), "%.2f ms", entry.shown);
        ImGui::ProgressBar(entry.shown / 16.7f, {-1, 0}, text);
      }
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

void Editor::Impl::refreshFiles() {
  if (ImGui::GetTime() - filesTime < 2)
    return;
  filesTime = ImGui::GetTime();
  files.clear();
  std::error_code ignored;
  const std::filesystem::path root = engine.assets.path("");
  for (const auto &entry : std::filesystem::recursive_directory_iterator(root, ignored)) {
    if (!entry.is_regular_file(ignored))
      continue;
    const std::u8string name = std::filesystem::relative(entry.path(), root, ignored).generic_u8string();
    files.emplace_back(name.begin(), name.end());
  }
  std::sort(files.begin(), files.end());
}

void Editor::Impl::drawFiles() {
  if (ImGui::Begin("Tài nguyên")) {
    refreshFiles();
    for (const std::string &file : files) {
      ImGui::Selectable(file.c_str());
      const bool model = file.ends_with(".glb") || file.ends_with(".gltf");
      const bool stage = file.ends_with(".json") && file != "materials.json";
      if (model)
        ImGui::SetItemTooltip("bấm đúp để đặt vào cảnh");
      if (stage)
        ImGui::SetItemTooltip("bấm đúp để mở màn này");
      if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (model)
          addObject(StageKind::FIGURE, file);
        else if (stage)
          openStage(file);
      }
    }
    if (files.empty())
      ImGui::TextDisabled("thư mục assets đang trống");
  }
  ImGui::End();
}

// ---------------------------- phím tắt, cài đặt ----------------------------

// Bố cục đã lưu từ trước khi có bảng này thì đặt nó thành thẻ nằm cạnh bảng kia, khỏi trôi lơ lửng
void Editor::Impl::showBeside(const char *title, const char *neighbour) {
  const ImGuiWindow *window = ImGui::FindWindowByName(neighbour);
  if (window && window->DockId != 0 && !ImGui::FindWindowSettingsByID(ImHashStr(title)))
    ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_FirstUseEver);
}

static void keyTable(const char *title, const std::vector<Shortcut> &keys) {
  if (keys.empty())
    return;
  ImGui::SeparatorText(title);
  if (!ImGui::BeginTable(title, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
    return;
  ImGui::TableSetupColumn("phím", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7.5f);
  ImGui::TableSetupColumn("việc", ImGuiTableColumnFlags_WidthStretch);
  for (const Shortcut &shortcut : keys) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored({1, 0.86f, 0.5f, 1}, "%s", shortcut.key.c_str());
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", shortcut.what.c_str());
  }
  ImGui::EndTable();
}

void Editor::Impl::drawShortcuts() {
  showBeside("Phím tắt", "Thuộc tính");
  if (ImGui::Begin("Phím tắt")) {
    static const std::vector<Shortcut> ALWAYS = {
        {"F1", "terminal: ô màu hoặc ký tự"}, {"F2", "đổi độ phân giải"},
        {"F3", "bảng đo tốc độ, khung va chạm"}, {"F4", "vào hoặc thoát chế độ chụp ảnh"},
        {"F5", "lưu ảnh màn hình vào thư mục Ảnh"},
        {"F6", "bật tắt path tracing ngay lúc chơi"}, {"F12", "mở hoặc đóng cửa sổ này"},
        {"Esc", "thả chuột, bấm lần nữa để thoát game"}};
    static const std::vector<Shortcut> PHOTO = {
        {"W A S D", "bay"}, {"Dấu cách, Shift", "lên, xuống"}, {"Ctrl", "giữ để bay nhanh"},
        {"Lăn chuột", "phóng to, thu nhỏ"}, {"Z", "bật tắt độ sâu trường ảnh, chỉnh trong Cài đặt"}};
    static const std::vector<Shortcut> EDITOR = {
        {"Chuột trái", "chọn vật, kéo mũi tên"}, {"Giữ chuột phải", "bay bằng W A S D, Q xuống, E lên"},
        {"W  E  R", "dời, xoay, co giãn"}, {"Giữ Ctrl khi kéo", "bắt theo nấc"}, {"F", "nhìn vào vật đang chọn"},
        {"Ctrl+S", "lưu màn và kho vật liệu"}, {"Ctrl+Z, Ctrl+Y", "hoàn tác, làm lại"},
        {"Ctrl+D", "nhân đôi"}, {"Delete", "xóa"}};
    keyTable("Của game này", engine.shortcuts);
    keyTable("Game nào cũng có", ALWAYS);
    keyTable("Trong chế độ chụp ảnh", PHOTO);
    keyTable("Trong cửa sổ biên tập", EDITOR);
  }
  ImGui::End();
}

void Editor::Impl::drawSettings() {
  showBeside("Cài đặt", "Thuộc tính");
  if (ImGui::Begin("Cài đặt")) {
    Settings &s = engine.settings;
    ImGui::SeparatorText("Hình và tiếng");
    row("độ phân giải");
    const FrameBuffer &frame = engine.render.getFrameBuffer();
    const auto sizeName = [](int width, int height) { return std::to_string(width) + " x " + std::to_string(height); };
    if (ImGui::BeginCombo("##cỡ hình", sizeName(frame.getWidth(), frame.getHeight()).c_str())) {
      for (const auto &[width, height] : {std::pair(160, 90), std::pair(214, 120), std::pair(320, 180), std::pair(480, 270)})
        if (ImGui::Selectable(sizeName(width, height).c_str(), width == frame.getWidth())) {
          s.width = width;
          s.height = height;
        }
      ImGui::EndCombo();
    }
    row("âm lượng");
    float percent = s.volume * 100;
    if (ImGui::SliderFloat("##âm lượng", &percent, 0, 100, "%.0f%%"))
      s.volume = percent / 100;

    row("cách vẽ");
    int drawing = s.rayTraced ? 1 : 0;
    if (ImGui::Combo("##cách vẽ", &drawing, "thường, bằng CPU\0path tracing, bằng card (F6)\0"))
      s.rayTraced = drawing == 1;
    row("khử nhiễu");
    ImGui::Checkbox("##khử nhiễu", &s.photoSmooth);
    ImGui::SetItemTooltip("cho path tracing, cả lúc chơi lẫn chụp ảnh");
    if (const GpuTracer *tracer = engine.render.getLiveTracer())
      ImGui::TextDisabled("%d tia mỗi điểm mỗi khung, card mất %.1f ms", tracer->getSamples(), tracer->getMilliseconds());

    ImGui::SeparatorText("Chụp ảnh (F4)");
    if (const PathTracer *tracer = engine.render.getPhoto())
      ImGui::TextDisabled("đang chụp bằng %s, lượt %d", tracer->isOnGpu() ? "card màn hình" : "CPU", tracer->getPasses());
    else
      ImGui::TextDisabled("bấm F4 trong game để vào");
    row("tính bằng");
    int machine = s.photoGpu ? 0 : 1;
    if (ImGui::Combo("##máy", &machine, "card màn hình, nhanh\0CPU, chậm\0"))
      s.photoGpu = machine == 0;

    ImGui::SeparatorText("Ống kính (Z)");
    ImGui::BeginDisabled(!engine.render.getPhoto());
    row("bật");
    ImGui::Checkbox("##ống kính", &s.lens);
    ImGui::EndDisabled();
    row("độ mở");
    ImGui::SliderFloat("##độ mở", &s.aperture, 0, 1, "%.3f");
    ImGui::SetItemTooltip("càng to thì chỗ ngoài điểm nét càng nhòe");
    row("tự lấy nét");
    ImGui::Checkbox("##tự nét", &s.autoFocus);
    ImGui::SetItemTooltip("nét vào vật ở giữa màn hình");
    ImGui::BeginDisabled(s.autoFocus);
    row("nét ở cách");
    ImGui::DragFloat("##nét", &s.focus, 0.05f, 0.1f, 200, "%.2f");
    ImGui::EndDisabled();
    row("tối góc");
    ImGui::SliderFloat("##tối góc", &s.vignette, 0, 2, "%.2f");

    ImGui::Spacing();
    if (ImGui::Button("Về mặc định")) {
      const bool lens = s.lens;
      const int width = s.width, height = s.height;
      s = Settings();
      s.lens = lens;
      s.width = width;
      s.height = height;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("tự lưu");
  }
  ImGui::End();
}
