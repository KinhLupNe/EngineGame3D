/**
 * @file Stage.h
 * @brief Màn chơi: những vật dựng bằng cửa sổ biên tập (F12), lưu thành file JSON trong assets
 * @detail Game mở bằng engine.stage.load("man1.json") rồi hỏi vật theo tên:
 *   engine.stage.find("cửa")->model.position
 * Vật tạo bằng code vẫn để ngoài như cũ, hai thứ sống chung trong một cảnh.
 */
#ifndef STAGE_H
#define STAGE_H
#include "engine/anim/AnimatedModel.h"
#include "engine/render/Render.h"
#include "engine/scene/Particles.h"
#include "engine/stage/MaterialLibrary.h"

enum class StageKind { GROUP, BOX, BALL, CYLINDER, QUAD, FIGURE, LAMP, SPOT, PARTICLES, COUNT };

enum class StageBody { NONE, FIXED, FREE, COUNT };

struct StageObject {
  int id = 0; // không đổi suốt đời vật, kể cả khi hoàn tác
  StageKind kind = StageKind::BOX;

  // Tên, vị trí, độ lớn, vật liệu của mọi loại đều nằm ở đây. Đèn và hạt cũng có, chỉ là không
  // có lưới. Hộp, cầu, trụ đều rộng đúng 1 khi scale là 1.
  Model model;

  // vật lý, game dùng addStage trong Physics để dựng
  StageBody body = StageBody::NONE;
  float mass = 0; // 0 là tự tính theo thể tích

  std::string file; // FIGURE: file .glb trong assets
  std::string clip; // FIGURE: động tác đang làm, trống là đứng yên
  std::unique_ptr<AnimatedModel> figure;

  std::unique_ptr<PointLight> light; // LAMP, SPOT. Đèn nón chiếu về phía -z của vật.
  std::string style;                 // PARTICLES: fire, smoke, sparks, dust
  std::unique_ptr<Particles> particles;
};

class Stage {
public:
  struct Environment {
    float hour = 10;        // mấy giờ, quyết định nắng, màu trời, sao
    float fogStart = 0, fogEnd = 0; // bằng nhau là không có sương
    float bounce = 1;       // ánh sáng hắt

    bool operator==(const Environment &) const = default;
  };

private:
  Render &render;
  Assets &assets;
  MaterialLibrary &materials;
  std::vector<std::unique_ptr<StageObject>> objects;
  int lastId = 0;
  int version = 0;
  Environment environment;
  bool open = false;    // có màn đang mở
  bool ownSky = true;   // trời và sương do màn quyết định, không thì do code của game
  std::filesystem::path path;

  StageObject &make(StageKind kind, int id);

  void place(StageObject &object, float seconds);

public:
  Stage(Render &render, Assets &assets, MaterialLibrary &materials)
    : render(render), assets(assets), materials(materials) {
  }

  // bỏ hết, thành màn trống
  void clear();

  // Mở màn trống, giữ các vật đang có. ownSky: màn quyết định trời và sương, không thì để game lo.
  void start(bool ownSky = true);

  bool ownsSky() const { return ownSky; }

  bool isOpen() const { return open; }

  StageObject &add(StageKind kind, const std::string &name = "");

  // con của nó mất theo
  void remove(int id);

  // chép cả con, đứng cùng chỗ, trả về bản sao
  StageObject &duplicate(int id);

  // nullptr nếu không có
  StageObject *find(const std::string &name) const;
  StageObject *find(int id) const;

  // vật nào chứa model này, tính cả các mảnh của nhân vật
  StageObject *ownerOf(const Model *model) const;

  const std::vector<std::unique_ptr<StageObject>> &getObjects() const { return objects; }

  // FIGURE: đổi file mô hình. Không đọc được thì ghi lỗi, vật để trống.
  void setFile(StageObject &object, const std::string &file);

  // PARTICLES: đổi kiểu
  void setStyle(StageObject &object, const std::string &style);

  const Environment &getEnvironment() const { return environment; }

  void setEnvironment(const Environment &environment);

  Data toData() const;

  void fromData(const Data &data);

  // Tên file tính từ assets. Không có file thì mở màn trống, trả về false.
  bool load(const std::string &name);

  void save(const std::string &name);

  // tên file của lần load hay save gần nhất, trống nếu chưa có
  std::string getFileName() const { return path.filename().string(); }

  // Tăng mỗi khi thêm, bớt vật, mở màn hay bấm Chạy. Khác lần trước thì game phải dựng lại những
  // gì nó dựng từ màn, ví dụ thân vật lý.
  int getVersion() const { return version; }

  void touch() { version++; }

  // Engine tự gọi mỗi bước. seconds = 0 thì chỉ đưa đèn, hạt, nhân vật về đúng chỗ của vật.
  void update(float seconds);
};

// tên để hiện ra cho người dùng
const char *nameOf(StageKind kind);
#endif
