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
#include "engine/scene/Decal.h"
#include "engine/scene/Particles.h"
#include "engine/stage/MaterialLibrary.h"
#include <map>

enum class StageKind { GROUP, BOX, BALL, CYLINDER, QUAD, FIGURE, LAMP, SPOT, PARTICLES, ZONE, DECAL, COUNT };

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
  std::string group; // nhóm va chạm. ZONE cũng dùng, để chọn nó để ý tới ai.

  std::string file; // FIGURE: file .glb trong assets. DECAL: file ảnh
  std::string clip; // FIGURE: động tác đang làm, trống là đứng yên
  std::unique_ptr<AnimatedModel> figure;

  std::unique_ptr<PointLight> light; // LAMP, SPOT. Đèn nón chiếu về phía -z của vật.
  std::string style;                 // PARTICLES: fire, smoke, sparks, dust
  std::unique_ptr<Particles> particles;
  std::unique_ptr<Decal> decal;      // DECAL: chiếu ảnh xuống theo trục y của vật, độ lớn là cỡ của vết

  // ---- vật mẫu
  std::string prefab; // tên mẫu, chỉ ghi ở vật gốc của mỗi bản sao
  int instance = 0;   // số của vật gốc, 0 là không thuộc bản sao nào
  int part = 0;       // nó là vật thứ mấy trong mẫu
  Data missing;       // mẫu không đọc được: giữ nguyên dữ liệu để lần lưu sau không làm mất

  // Ghi chú cho game, gõ ở cuối bảng Thuộc tính, lưu cùng màn. Tên gì, nghĩa gì là do game:
  //   engine.stage.load(door->notes["sang màn"].text());
  Data notes;

  uint64_t made = 0; // mỗi lần dựng một số, để biết vật cùng id đã bị dựng lại
};

class Stage {
public:
  using Apart = std::vector<std::pair<std::string, std::string>>;

  struct Environment {
    float hour = 10;        // mấy giờ, quyết định nắng, màu trời, sao
    float fogStart = 0, fogEnd = 0; // bằng nhau là không có sương
    float bounce = 1;       // ánh sáng hắt
    float mist = 0;         // sương mỏng để thấy luồng sáng, xem Render::setMist

    bool operator==(const Environment &) const = default;
  };

private:
  Render &render;
  Assets &assets;
  MaterialLibrary &materials;
  std::vector<std::unique_ptr<StageObject>> objects;
  int lastId = 0;
  int version = 0, run = 0;
  uint64_t lastMade = 0;
  Data design; // xem getDesign
  Environment environment;
  bool open = false;    // có màn đang mở
  bool ownSky = true;   // trời và sương do màn quyết định, không thì do code của game
  std::filesystem::path path;
  Apart apart;
  std::map<std::string, Data> prefabs;
  std::map<std::string, std::string> savedPrefabs; // chữ trong file, khác thì chưa lưu

  std::filesystem::path prefabPath(const std::string &name) const;

  // mọi vật gắn vào vật này, kể cả cháu chắt, nó đứng đầu
  std::vector<StageObject *> familyOf(StageObject &object) const;

  StageObject *member(int instance, int part) const;

  // những gì bản sao này khác với mẫu
  Data instanceData(const StageObject &root) const;

  // dựng bản sao từ dữ liệu trên, trả về vật gốc
  StageObject &build(const Data &item);

  // xóa rồi dựng lại, vật khác đang gắn vào nó thì gắn lại
  void rebuild(int id, const Data &item);

  // vật và con cháu của nó thành nội dung của mẫu
  Data capture(StageObject &root) const;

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

  // ---------------- vật mẫu ----------------
  // Mẫu là một vật kèm mọi thứ gắn vào nó, lưu ở assets/prefabs/<tên>.json. Đặt bao nhiêu bản sao
  // cũng được, sửa mẫu thì mọi bản đổi theo, trừ những gì đã sửa riêng ở từng bản. Bản sao được dựng
  // lại khi mẫu đổi, nên giữ id của vật chứ đừng giữ con trỏ.

  // đọc mọi mẫu trong assets, engine tự gọi lúc mở game
  void loadPrefabs();

  const std::map<std::string, Data> &getPrefabs() const { return prefabs; }

  // đặt một bản sao, trả về vật gốc của nó. Không có mẫu này thì ném std::invalid_argument.
  StageObject &addPrefab(const std::string &name, const Vec3 &position = Vec3());

  // Tìm theo tên trong một bản sao, vì các bản sao có con trùng tên nhau
  StageObject *findIn(const StageObject &root, const std::string &name) const;

  // vật gốc của bản sao chứa vật này, nullptr nếu không thuộc bản sao nào
  StageObject *rootOf(const StageObject &object) const;

  // biến vật này và con của nó thành mẫu mới, bản thân nó thành bản sao đầu tiên
  void makePrefab(int id, const std::string &name);

  // những gì sửa riêng ở bản sao này trở thành của mẫu, mọi bản khác đổi theo
  void applyToPrefab(int id);

  // bỏ hết phần sửa riêng
  void resetInstance(int id);

  bool isChanged(const StageObject &root) const;

  // thành vật bình thường, không dính tới mẫu nữa
  void unlink(int id);

  // thay nội dung của mẫu
  void setPrefab(const std::string &name, const Data &content);

  // cả kho mẫu, để hoàn tác
  Data prefabsData() const;
  void setPrefabs(const Data &data);

  // ghi những mẫu có thay đổi. save tự gọi.
  void savePrefabs();

  // ---------------- nhóm va chạm ----------------
  // Những cặp nhóm đi xuyên qua nhau, StageBodies chỉnh vật lý theo danh sách này
  const Apart &getApart() const { return apart; }

  void setApart(Apart pairs) {
    apart = std::move(pairs);
    touch();
  }

  // FIGURE: đổi file mô hình, DECAL: đổi ảnh. Không đọc được thì ghi lỗi, vật để trống.
  void setFile(StageObject &object, const std::string &file);

  // PARTICLES: đổi kiểu
  void setStyle(StageObject &object, const std::string &style);

  const Environment &getEnvironment() const { return environment; }

  void setEnvironment(const Environment &environment);

  Data toData() const;

  void fromData(const Data &data);

  // Tên file tính từ assets. Không có file, hay file hỏng, thì mở màn trống, trả về false.
  bool load(const std::string &name);

  // ghi màn như đang thấy
  void save(const std::string &name) { save(name, toData()); }

  // Ghi nội dung này. Đang có file cùng tên của một màn khác, hay file hỏng, thì nó được cất sang bên.
  void save(const std::string &name, const Data &content);

  // Màn như lúc người ta dựng, chưa bị game làm xê dịch: từ lần load, save hay bấm Chạy gần nhất.
  // Trống nếu màn dựng bằng code.
  const Data &getDesign() const { return design; }

  void setDesign(Data data) { design = std::move(data); }

  // tên file của lần load hay save gần nhất, trống nếu chưa có
  std::string getFileName() const { return path.filename().string(); }

  // Tăng mỗi khi có vật được thêm, bớt hay dựng lại, kể cả giữa lúc chơi. StageBodies xem số này rồi
  // chỉ dựng thân cho đúng những vật đã đổi.
  int getVersion() const { return version; }

  // Tăng mỗi khi vào chơi lại từ đầu: mở màn, bấm Chạy, bấm Dừng. Khác lần trước thì game đưa người
  // chơi về chỗ xuất phát, dựng lại thế giới.
  int getRun() const { return run; }

  // vừa sửa body, mass, group hay chỗ đứng của vật bằng code thì gọi để vật lý biết
  void touch() { version++; }

  void restart() {
    run++;
    touch();
  }

  // Engine tự gọi mỗi bước. seconds = 0 thì chỉ đưa đèn, hạt, nhân vật về đúng chỗ của vật.
  void update(float seconds);
};

// tên để hiện ra cho người dùng
const char *nameOf(StageKind kind);
#endif
