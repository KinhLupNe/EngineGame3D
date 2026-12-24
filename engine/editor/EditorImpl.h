#ifndef EDITOR_IMPL_H
#define EDITOR_IMPL_H
#include "engine/editor/Editor.h"
#include "engine/editor/ToolWindow.h"
#include "engine/platform/Log.h"
#include <functional>
#include <map>
#include <variant>
#include "third_party/imguizmo/ImGuizmo.h"

struct Editor::Impl {
  // đang chọn gì. Vật của màn nhớ bằng số vì hoàn tác sẽ tạo lại chúng.
  struct StageItem {
    int id;
    bool operator==(const StageItem &) const = default;
  };
  struct SkyItem {
    bool operator==(const SkyItem &) const = default;
  };
  struct CameraItem {
    bool operator==(const CameraItem &) const = default;
  };
  using Selection = std::variant<std::monostate, StageItem, Model *, PointLight *, Particles *, SkyItem, CameraItem>;

  Engine &engine;
  GameHold &hold;
  ToolWindow frame;
  bool laidOut = false;
  int frames = 0;

  // ---- chạy, dừng
  int warmUp = 0; // mới mở thì cho game đi vài bước để nó đặt xong camera
  std::string beforeWarmUp; // rồi trả các vật của màn về như lúc mới mở
  bool running = false;     // đã bấm Chạy. Bấm Dừng thì trả màn về Stage::getDesign.
  std::string seenFile;     // file màn game đang mở, đổi thì stageName đổi theo

  // ---- góc nhìn
  ToolTexture picture;
  Camera eye;
  bool freeEye = false; // nhìn bằng mắt riêng, không theo camera của game
  float flySpeed = 6;
  bool flying = false; // đang giữ chuột phải để bay
  ImVec2 viewCorner, viewSize; // hình nằm ở đâu trong cửa sổ
  bool viewHovered = false;
  ImGuizmo::OPERATION tool = ImGuizmo::TRANSLATE;
  bool localAxes = false;
  bool snap = false;

  // ---- chọn và sửa
  Selection selected;
  std::shared_ptr<Material> material; // đang mở trong kho
  std::string filter;
  Vec3 euler;           // góc đang gõ, giữ riêng để số không nhảy lung tung
  Quat eulerSource;
  std::function<void()> later; // việc làm sau khi vẽ xong các bảng, vì nó dựng lại vật đang hiện
  std::string prefabName;  // đang gõ tên mẫu mới
  std::string capturing;   // đang chờ bấm phím mới cho hành động này
  std::string markName;    // mốc sắp thêm
  std::string noteName;    // ghi chú sắp thêm
  float markTime = 0;
  std::string apartA, apartB; // hai nhóm sắp cấm đụng nhau
  std::map<Material *, std::pair<std::string, ToolTexture>> thumbnails;
  Render thumbnailRender{56, 56};
  Model thumbnailBall;
  Camera thumbnailCamera;

  // ---- hoàn tác
  std::string current;             // trạng thái đã ghi nhận gần nhất
  std::vector<std::string> undo, redo;
  size_t undoAtRun = 0;            // lúc bấm Chạy có bao nhiêu bước, phần sau là của game chứ không phải của mình
  // ---- chống mất công: chỗ chưa lưu được ghi ra một bản nháp
  std::string saved;               // trạng thái lúc mở hay lưu gần nhất
  double draftTime = -100;
  std::optional<Data> draft;       // bản nháp còn sót từ lần trước, chờ người dùng quyết
  bool wasBusy = false;            // khung trước đang kéo hay gõ dở

  // ---- file
  std::string stageName = "man1.json";
  std::vector<std::string> files;
  double filesTime = -100;

  Impl(Engine &engine, GameHold &hold, const std::wstring &title)
    : engine(engine), hold(hold), frame(L"Biên tập - " + title, "editor", VK_F12, 0.9f, 0.85f) {
  }

  void chooseLayout(ImGuiID space);

  // ---- hành động
  const Camera *shownCamera() const;
  Model *selectedModel() const;
  StageObject *selectedObject() const;
  void forgetDead();
  void run();
  void pause();
  void stop();
  void save();
  void openStage(const std::string &name);
  std::string freeStageName();
  void drawNotes(StageObject &object);
  std::string snapshot() const;
  void restore(const std::string &text);
  void noteChange();
  bool isDirty() const { return current != saved; }
  void keepDraft();
  void takeDraft();
  void dropDraft();
  void stepBack();
  void stepForward();
  void addObject(StageKind kind, const std::string &file = "");
  void addPrefab(const std::string &name);
  void copySelected();
  void removeSelected();
  void lookAt(const Vec3 &target, float distance);
  void refreshFiles();
  Vec3 placeInFront() const;

  // ---- các bảng
  void drawToolbar();
  void drawTree();
  void drawTreeObject(StageObject &object);
  void drawView();
  void drawOverlay();
  void drawInspector();
  void drawModel(Model &model, StageObject *object);
  void drawLight(PointLight &light);
  void drawParticles(Particles &particles, StageObject *object);
  void drawPrefab(StageObject &object);
  void drawMarks(StageObject &object);
  void drawGroup(StageObject &object);
  void drawActions();
  void drawSky();
  void drawCamera();
  void drawMaterials();
  bool drawLook(Look &look);
  void drawFiles();
  void drawShortcuts();
  void drawSettings();
  void showBeside(const char *title, const char *neighbour);
  void shortcuts();
};

// màu 0 tới 255 của engine
bool colorBox(const char *label, Color &color);

std::string labelOf(const Model &model, int number);
#endif
