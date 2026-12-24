/**
 * @file Behavior.h
 * @brief Hành vi của vật trong màn: đồng xu biết xoay và biết bị nhặt, cửa biết mở
 * @detail Viết một lớp, khai tên một lần trong Game::start:
 *   engine.stage.behave<Coin>("xu", {{"giá", 1}});
 * Vật nào có loại "xu" (chọn trong bảng Thuộc tính, hay object.type = "xu") đều tự có một Coin riêng,
 * kể cả vật thêm giữa lúc chơi và bản sao của vật mẫu:
 *   class Coin : public Behavior {
 *     void update(Engine &engine) override { self->model.rotation.y += engine.step * 3; }
 *     void visited(Engine &engine, const Visit &visit) override {
 *       if (visit.entered && visit.name == "người chơi") {
 *         engine.stage.sendAll("nhặt xu", self->note("giá"));
 *         engine.stage.remove(self->id);
 *       }
 *     }
 *   };
 * Đang dựng cảnh trong cửa sổ biên tập thì không hành vi nào chạy.
 */
#ifndef BEHAVIOR_H
#define BEHAVIOR_H
#include "engine/data/Data.h"

struct Engine;
struct StageObject;

// có gì đó vừa đi vào hay đi ra khỏi vùng cảm ứng
struct Visit {
  bool entered;
  std::string name; // tên vật trong màn, hoặc tên đặt bằng StageBodies::setName, không có thì trống
  int id = 0;       // số của vật trong màn, 0 là không phải vật của màn
  uint32_t body = 0; // thân vật lý
  int zone = 0;      // số của vùng, khi vùng gắn vào vật có hành vi
};

class Behavior {
public:
  StageObject *self = nullptr; // vật của mình, luôn còn sống khi các hàm dưới đây được gọi

  virtual ~Behavior() = default;

  // một lần, trước lần update đầu tiên. Các vật khác trong màn đều đã có mặt.
  virtual void start(Engine &) {}

  // mỗi bước, trước Game::update, nên vật vừa dời được tính luôn vào bước vật lý này
  virtual void update(Engine &) {}

  // Vật này là vùng cảm ứng, hay có vùng gắn vào. Game phải gọi StageBodies::tellZones.
  virtual void visited(Engine &, const Visit &) {}

  // ai đó vừa gọi stage.send hay stage.sendAll
  virtual void heard(Engine &, const std::string &name, const Data &data) {}

  // Lưu ván: những gì cần nhớ ngoài chỗ đứng, màu, ghi chú. load được gọi ngay sau start.
  virtual Data save() const { return {}; }
  virtual void load(const Data &) {}
};
#endif
