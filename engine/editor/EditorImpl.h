#ifndef EDITOR_IMPL_H
#define EDITOR_IMPL_H
#include "engine/editor/Editor.h"
#include "engine/platform/Log.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <map>
#include <variant>
#define IMGUI_DEFINE_MATH_OPERATORS
#include "third_party/imgui/imgui.h"
#include "third_party/imguizmo/ImGuizmo.h"

template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

// một ảnh trên card màn hình, cập nhật từ khung hình của engine
struct EditorTexture {
  ComPtr<ID3D11Texture2D> texture;
  ComPtr<ID3D11ShaderResourceView> view;
  int width = 0, height = 0;

  void upload(ID3D11Device *device, ID3D11DeviceContext *context, const FrameBuffer &frame);

  ImTextureRef ref() const { return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(view.Get()))); }
};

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
  HWND window = nullptr;
  bool open = true;
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<IDXGISwapChain> chain;
  ComPtr<ID3D11RenderTargetView> target;
  UINT newWidth = 0, newHeight = 0; // cửa sổ vừa đổi cỡ, khung sau mới đổi theo
  std::string layoutFile;
  bool laidOut = false;
  int frames = 0;

  // ---- chạy, dừng
  bool held = false;
  bool wantStep = false;
  int warmUp = 0; // mới mở thì cho game đi vài bước để nó đặt xong camera
  std::string beforeWarmUp; // rồi trả các vật của màn về như lúc mới mở
  std::optional<Data> beforeRun; // màn lúc bấm Chạy, bấm Dừng thì trả về đây
  std::string errorText;

  // ---- góc nhìn
  EditorTexture picture;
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
  std::map<Material *, std::pair<std::string, EditorTexture>> thumbnails;
  Render thumbnailRender{56, 56};
  Model thumbnailBall;
  Camera thumbnailCamera;

  // ---- hoàn tác
  std::string current;             // trạng thái đã ghi nhận gần nhất
  std::vector<std::string> undo, redo;
  bool wasBusy = false;            // khung trước đang kéo hay gõ dở

  // ---- file, nhật ký
  std::string stageName = "man1.json";
  std::vector<std::string> files;
  double filesTime = -100;
  std::vector<Log::Entry> log;
  uint64_t logVersion = ~0ull;
  bool showInfo = true, showWarn = true, showFail = true;
  std::string logFilter;
  std::vector<float> frameTimes = std::vector<float>(120);
  double lastDraw = 0;

  explicit Impl(Engine &engine) : engine(engine) {}

  static LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

  void createDevice();
  void createTarget();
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
  std::string snapshot() const;
  void restore(const std::string &text);
  void noteChange();
  void stepBack();
  void stepForward();
  void addObject(StageKind kind, const std::string &file = "");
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
  void drawSky();
  void drawCamera();
  void drawMaterials();
  bool drawLook(Look &look);
  void drawLog();
  void drawTiming();
  void drawFiles();
  void drawShortcuts();
  void drawSettings();
  void showBeside(const char *title, const char *neighbour);
  void shortcuts();
};

// ô gõ chữ cho std::string
bool textBox(const char *label, std::string &text, const char *hint = "");

// màu 0 tới 255 của engine
bool colorBox(const char *label, Color &color);

std::string labelOf(const Model &model, int number);
#endif
