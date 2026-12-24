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
#include "engine/stage/Behavior.h"
#include "engine/stage/MaterialLibrary.h"
#include <functional>
#include <map>

enum class StageKind { GROUP, BOX, BALL, CYLINDER, QUAD, FIGURE, LAMP, SPOT, PARTICLES, ZONE, DECAL, COUNT };

// GUIDED: code dời model.position thì nó đi tới đó, chở và đẩy được thứ khác: thang máy, cửa trượt
enum class StageBody { NONE, FIXED, FREE, GUIDED, COUNT };

struct StageObject {
  int id = 0; // không đổi suốt đời vật, kể cả khi hoàn tác
  StageKind kind = StageKind::BOX;

  // Tên, vị trí, độ lớn, vật liệu của mọi loại đều nằm ở đây. Đèn và hạt cũng có, chỉ là không
  // có lưới. Hộp, cầu, trụ đều rộng đúng 1 khi scale là 1.
  Model model;

  // vật lý, game dùng addStage trong Physics để dựng
  StageBody body = StageBody::NONE;
  float mass = 0; // 0 là tự tính theo thể tích
  float friction = 0.6f, bounce = 0; // trơn như băng là 0, nảy như bạt nhún là gần 1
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
  //   engine.open(door->note("sang màn").text());
  // Đọc thì dùng note. notes["..."] là để ghi, chưa có thì nó tạo ra.
  Data notes;

  // không có thì lấy giá trị khai trong Stage::behave, không nữa thì là dữ liệu trống
  const Data &note(const std::string &name) const;

  std::string type; // tên hành vi, xem Behavior.h
  std::unique_ptr<Behavior> behavior; // stage tự tạo khi game chạy
  std::string behaviorType;           // hành vi trên là của loại nào
  const Data::Map *defaults = nullptr; // ghi chú mặc định của loại này
  Data state;           // đọc từ ván lưu, chờ hành vi được tạo
  bool leaving = false; // đã bị xóa, đợi hết bước này

  uint64_t made = 0; // mỗi lần dựng một số, để biết vật cùng id đã bị dựng lại
};

// Giữ một vật qua nhiều bước. Vật bị xóa, hay đã sang màn khác, thì tìm ra nullptr chứ không ra nhầm.
struct StageRef {
  int id = 0, level = 0;
};

class Stage {
public:
  using Factory = std::function<std::unique_ptr<Behavior>()>;

  struct Event {
    std::string name;
    Data data;
    int from = 0; // số của vật đã gửi, nếu nó cho biết
    int to = 0;   // 0 là gửi cho tất cả
  };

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
  int version = 0, run = 0, level = 0;
  struct Type {
    Factory make;
    Data::Map notes;
  };
  std::map<std::string, Type> types;
  bool inStep = false; // game đang chạy dở một bước, không được hủy vật nào
  std::vector<Event> outbox, heard;
  std::vector<std::pair<int, Visit>> visits; // (số của vùng, ai)
  Data plain; // như design nhưng ghi theo cách của toData, để so xem ván đang chơi khác gì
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

  // kể cả vật đang chờ xóa
  StageObject *findAny(int id) const;

  void forbidInStep(const char *what) const;

  void setType(StageObject &object, const std::string &type);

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

  // Con của nó mất theo. Giữa lúc game chạy thì vật ở lại tới hết bước rồi mới bị hủy, nên xóa trong
  // vòng lặp qua getObjects hay xóa chính mình đều được. find thì không thấy nó nữa.
  void remove(int id);

  // chép cả con, đứng cùng chỗ, trả về bản sao
  StageObject &duplicate(int id);

  // nullptr nếu không có
  StageObject *find(const std::string &name) const;
  StageObject *find(int id) const;
  StageObject *find(const StageRef &ref) const { return ref.level == level ? find(ref.id) : nullptr; }

  StageRef refOf(const StageObject &object) const { return {object.id, level}; }

  // ---------------- hành vi, xem Behavior.h ----------------

  // Khai một loại hành vi. notes: những ghi chú nó cần, kèm giá trị mặc định, sẽ hiện sẵn trong bảng
  // Thuộc tính. Đổi sang Game khác thì phải khai lại.
  template <typename T> void behave(const std::string &type, Data::Map notes = {}) {
    behave(type, [] { return std::make_unique<T>(); }, std::move(notes));
  }
  void behave(const std::string &type, Factory make, Data::Map notes = {});

  // các loại đã khai, để hiện ra cho người dùng chọn
  std::vector<std::string> getTypes() const;
  const Data::Map *getTypeNotes(const std::string &type) const;

  // Báo tin cho hành vi của một vật, hay của mọi vật. Tới nơi vào cuối bước này.
  void send(int id, const std::string &name, Data data = {}, int from = 0) { outbox.push_back({name, std::move(data), from, id}); }
  void sendAll(const std::string &name, Data data = {}, int from = 0) { outbox.push_back({name, std::move(data), from, 0}); }

  // những tin gửi cho tất cả ở bước trước, để Game::update cũng nghe được
  const std::vector<Event> &getEvents() const { return heard; }

  // StageBodies gọi: vùng có số này vừa có khách
  void addVisit(int zone, Visit visit) { visits.emplace_back(zone, std::move(visit)); }

  // Engine tự gọi quanh mỗi bước: beginStep, runBehaviors, Game::update, endStep.
  void beginStep() { inStep = true; }
  void runBehaviors(Engine &engine);
  void endStep(Engine &engine); // chuyển tin, rồi hủy những vật đã xóa
  void abandonStep(); // bước này gặp lỗi giữa chừng
  void clearTypes() { types.clear(); }

  // ---------------- lưu ván đang chơi ----------------
  // Chỉ gồm chỗ khác so với màn: vật nào đã mất, vật nào dời đi, hành vi nhớ gì. Sau này sửa màn thì
  // ván cũ vẫn dùng được.
  //   save["màn"] = engine.stage.progress();     rồi   engine.resume(save["màn"]);
  Data progress() const;

  // Mở lại màn rồi áp các chỗ khác vào. Trong lúc chơi thì dùng engine.resume.
  bool resume(const Data &progress);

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

  // Tên file tính từ assets. Không có file, hay file hỏng, thì mở màn trống, trả về false. Dùng trong
  // Game::start. Giữa lúc chơi thì dùng engine.open, vì các vật đang chạy dở.
  bool load(const std::string &name);

  // ghi màn như đang thấy
  void save(const std::string &name) { save(name, toData()); }

  // Ghi nội dung này. Đang có file cùng tên của một màn khác, hay file hỏng, thì nó được cất sang bên.
  void save(const std::string &name, const Data &content);

  // Màn như lúc người ta dựng, chưa bị game làm xê dịch: từ lần load, save hay bấm Chạy gần nhất.
  // Trống nếu màn dựng bằng code.
  const Data &getDesign() const { return design; }

  void setDesign(Data data);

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
