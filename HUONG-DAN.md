# Hướng dẫn dùng engine

Bản chi tiết. Bản ngắn nằm ở [README](README.md).

## Chạy

Sau khi build, chạy `out\build\x64-release\games\physics_demo\physics_demo_terminal.exe` hoặc `physics_demo_do_hoa.exe`. Game nào cũng có hai file như vậy, cùng một game, chỉ khác chỗ hiện hình.

| Lệnh | Hiện ở đâu |
|---|---|
| `physics_demo_terminal.exe` | terminal, vẽ bằng ký tự |
| `physics_demo_terminal.exe --color` | terminal, vẽ bằng ô màu |
| `physics_demo_do_hoa.exe` | cửa sổ đồ họa |
| `physics_demo_do_hoa.exe --window --terminal` | cả hai cùng lúc |

Lúc nào mở lên cũng ở độ phân giải thấp nhất và tắt path tracing. Cửa sổ nằm gọn giữa màn hình, đổi độ phân giải thì cửa sổ vẫn giữ nguyên cỡ và chỗ đứng, chỉ điểm ảnh to nhỏ khác đi.

Bản terminal tự mở một terminal riêng, cỡ chữ tự chỉnh theo độ phân giải. Terminal này là console của Windows Terminal, vẽ chữ bằng GPU nên mượt. Bản đóng gói có sẵn nó trong thư mục `gpu-console`, bản build thì chép từ Windows Terminal (từ 1.24) trong máy. Không có cả hai, hoặc Windows chạy chip ARM, thì dùng console cũ, chậm hơn nhiều ở độ phân giải cao. 

**Vẽ bằng ký tự** (bấm `F1` để đổi qua lại với ô màu): chỉ có chữ trên nền đen, không tô nền. Chất liệu của vật chọn loại chữ, độ sáng chọn chữ nhiều hay ít mực, còn màu chữ giữ đúng tông màu của hình:

| Chất | Chữ | Chất | Chữ |
|---|---|---|---|
| đá | `.:;+iI#EHBM@` | nước | `` `-~=zsS5gQ@ `` |
| gỗ | `-_=!\|lIfHNB@` | mây, tuyết | `.,:~coe6O80Q@` |
| cỏ cây | `',;^*vyYwVWMg@` | vải, sơn màu | `.:;crtnuakhbdpG&@` |
| kim loại | `.-=/xzXZ%$&@` | vật sáng | `'*+xX#%W@` |
| kính | `` `':/()[]CUDO0Q@ `` | trời | `` `.-:~=+*xo `` |
| chữ đời đầu | `.,:;+*omM@` | | |

Engine tự đoán chất từ màu, độ bóng, độ trong, độ tự sáng (`engine/render/Matter.h`). Đoán sai thì đặt lại bằng `model.matter = Matter::WOOD;` hay ô `chất` trong cửa sổ biên tập. Lượng mực của từng chữ là số đo thật trên màn hình, nằm trong `TerminalDisplay.cpp`.

Góc trên bên trái luôn ghi số hình/giây, `F1`, `F2`, `F6` đang ở chế độ nào, và đang vẽ bằng CPU hay GPU (vẽ thường là CPU, path tracing là GPU). Tắt được trong bảng Cài đặt.

Bấm `F2` trong game để tăng dần 160x90, 240x134, 320x180, 464x260 rồi quay về đầu, càng nét càng chậm, hoặc mở bằng `--size=320x180`. Thêm `--hour=21` để bắt đầu lúc 21 giờ trong game. Thêm `--mute` để tắt tiếng. Thêm `--times` thì lúc thoát in ra mỗi phần của engine tốn bao nhiêu mili giây mỗi khung. Thêm `--here` nếu muốn chơi ngay trong terminal đang gõ lệnh, khi đó hình tự co cho vừa nên sẽ thô hơn.

**Ghi một lượt chơi rồi phát lại y hệt**, để quay cùng một cảnh ở nhiều kiểu hình: `--record=luot.txt` ghi phím và chuột theo từng nhịp của game, `--replay=luot.txt` phát lại rồi tự thoát. Mỗi nhịp ghi kèm vị trí camera và số tóm tắt vị trí mọi vật; phát lại xong, `luot.txt.ket-qua.txt` ghi `KHỚP` hoặc `LỆCH` từ nhịp nào. Thêm `--every-step` để mỗi khung hình đúng một nhịp, không theo đồng hồ. Sửa code của game thì lượt ghi cũ có thể không còn khớp. Xem `engine/app/Replay.h`.

| Phím | Việc |
|---|---|
| `W A S D` | đi, giữ nhiều phím cùng lúc được |
| chuột hoặc phím mũi tên | nhìn quanh |
| `dấu cách` | nhảy |
| `Ctrl` | giữ để chạy |
| chuột trái, chuột phải | đập khối đang ngắm, đặt gạch |
| `F` | bật tắt bay, khi bay thì `dấu cách` lên, `Shift` xuống |
| `F1` | terminal đổi giữa ký tự và ô màu |
| `F2` | tăng độ phân giải, hết mức thì về thấp nhất |
| `F3` | mở hay đóng cửa sổ Log: tốc độ, thông số của game, lỗi |
| `F4` | chế độ chụp ảnh, bấm lần nữa để chơi tiếp |
| `F5` | lưu ảnh màn hình vào thư mục Ảnh\EngineGame3D |
| `T` | giữ để thời gian trôi nhanh |
| `F6` | vừa chơi vừa path tracing bằng card màn hình |
| `F12` | mở hay đóng cửa sổ biên tập |
| `Esc` | thả chuột (bấm chuột vào game để giữ lại), bấm lần nữa để thoát |

### Cửa sổ Log

Bấm `F3` ở bất kỳ game nào. Cửa sổ này đứng riêng, không vẽ gì lên game, nhớ chỗ đứng và tự mở lại lần sau.

| Bảng | Để làm gì |
|---|---|
| Khung hình | hình/giây, 1% khung chậm nhất, biểu đồ từng khung. Rê chuột vào một cột để xem khung đó tốn vào đâu |
| Phần việc | mỗi phần tốn mấy ms, trung bình và lúc nặng nhất |
| Của game | thông số do game tự khai |
| Chỉnh số | kéo thanh trượt để đổi tốc độ chạy, lực nhảy... ngay lúc đang chơi, tự lưu |
| Cảnh và máy | số vật, tam giác, đèn, bộ nhớ, CPU, card |
| Nhật ký | lỗi, nhắc nhở, tin, kèm file và dòng code. Khung hình nào khựng cũng được ghi lại |

`Ghi ra file` lưu số đo từng khung vào `toc-do.csv`, mở bằng Excel được. Game bị lỗi lúc cửa sổ này đang mở thì đứng lại và hiện lỗi, bấm `Chạy tiếp` để thử tiếp.

Muốn xem một số trong game của bạn thì gọi mỗi bước:

```cpp
engine.stats.set("tốc độ", speed);
```

Muốn một con số chỉnh được bằng thanh trượt thì hỏi nó qua `tune` thay vì viết chết trong code. Số đã kéo lưu ở `assets/chinh-so.json`, bản đóng gói cũng dùng:

```cpp
const float jump = engine.tune("lực nhảy", 5, 0, 15); // bình thường là 5, kéo được từ 0 tới 15
```

### Cửa sổ biên tập

Bấm `F12` ở bất kỳ game nào, hoặc mở game với `--editor`. Cửa sổ này chạy song song với game, sửa gì thấy ngay.

Để dựng màn mới, chạy `out\build\x64-release\games\studio\studio_do_hoa.exe`.

| Bảng | Để làm gì |
|---|---|
| Cảnh | mọi vật, đèn, hạt đang có. Kéo vật này thả lên vật kia là gắn vào nhau |
| Màn hình | bấm để chọn vật, `W` dời, `E` xoay, `R` co giãn. Giữ chuột phải để bay: `W A S D`, `dấu cách` lên, `Shift` xuống, giữ `Ctrl` để nhanh, lăn chuột đổi tốc độ |
| Thuộc tính | vị trí, vật liệu, vật lý, đèn, hạt, động tác của thứ đang chọn |
| Vật liệu | kho vật liệu dùng chung. Sửa một cái là mọi vật dùng nó đổi theo. Kéo thả lên vật được |
| Phím tắt | mọi phím đang dùng được. Phím của game thì bấm vào để đổi, tự lưu |
| Cài đặt | độ phân giải, âm lượng, card hay CPU, khử nhiễu, ống kính. Tự lưu |

`Chạy` cho game chạy, `Dừng` trả các vật về chỗ cũ, `Một bước` đi đúng một bước. `Ctrl+S` lưu, `Ctrl+Z` hoàn tác, `Ctrl+D` nhân đôi. Màn lưu vào `games/<tên>/assets`, kho vật liệu là `materials.json` cùng chỗ.

Bấm `+ Thêm` ở bảng Cảnh để đặt vật, đèn, hạt, vùng cảm ứng, vết dán hay một bản sao của vật mẫu.

**Vật mẫu:** chọn một vật (kèm mọi thứ gắn vào nó), bấm `Thành vật mẫu` ở bảng Thuộc tính. Từ đó đặt bao nhiêu bản sao cũng được. Sửa một bản rồi bấm `Ghi vào mẫu` thì mọi bản đổi theo, trừ những gì đã sửa riêng ở từng bản. Mẫu lưu ở `assets/prefabs`. Bản sao được dựng lại khi mẫu đổi, nên code giữ `id` của vật chứ đừng giữ con trỏ.

**Sửa file là thấy ngay:** lưu ảnh, mô hình, tiếng, `materials.json` hay vật mẫu bằng phần mềm khác thì game đang chạy tự nạp lại trong khoảng một giây. File hỏng thì ghi lỗi và giữ bản cũ.

Vật do code tạo cũng hiện và sửa thử được, nhưng không lưu. Vật thêm trong cửa sổ biên tập thì lưu, và code lấy ra theo tên:

```cpp
engine.stage.load("man1.json");
StageObject *door = engine.stage.find("cửa");
door->model.material = engine.materials.get("gỗ");
bodies.update(*physics, engine.stage); // StageBodies: cho vật của màn tham gia vật lý
```

Mỗi vật có phần `Ghi chú cho game` ở cuối bảng Thuộc tính, gõ gì vào đó cũng được và code đọc ra, khỏi phải mã hóa vào tên:

```cpp
engine.open(door->note("sang màn").text());
```

**Hành vi:** viết một lớp, khai tên một lần, rồi chọn loại đó cho bao nhiêu vật cũng được. Vật nào có một bản riêng của nó, kể cả vật thêm giữa lúc chơi và bản sao của vật mẫu:

```cpp
class Coin : public Behavior {
  void update(Engine &engine) override { self->model.rotation.y += engine.step * 3; }

  void visited(Engine &engine, const Visit &visit) override { // có gì đi vào vùng cảm ứng của nó
    if (visit.entered && visit.name == "người chơi") {
      engine.stage.sendAll("nhặt xu", self->note("giá"));
      engine.stage.remove(self->id);
    }
  }
};

engine.stage.behave<Coin>("xu", {{"giá", 1}});  // trong start, trước stage.load. "giá" hiện sẵn trong bảng Thuộc tính
```

`studio` có sẵn ba loại để xem mẫu: `xoay`, `thang máy`, `cửa sang màn`. Muốn hành vi biết ai vào vùng thì sau `physics->step` gọi `bodies.tellZones(*physics, engine.stage)`, và đặt tên cho người chơi bằng `bodies.setName(player->getBody(), "người chơi")`.

**Thang máy, cửa trượt:** chọn kiểu vật lý "code lái, chở được đồ" rồi cứ dời `model.position`, người và thùng đứng trên sẽ đi theo.

**Sang màn, lưu ván:** `engine.open("man2.json")` đợi xong bước đang chạy rồi mới đổi. `engine.stage.progress()` chỉ lấy chỗ khác so với màn gốc (xu nào mất, cửa nào mở, hành vi nhớ gì), mở lại bằng `engine.resume(...)`. Sau này sửa màn thì ván cũ vẫn dùng được:

```cpp
Data save;
save["màn"] = engine.stage.progress();
save["chỗ đứng"] = player->getPosition();
saveData(savePath("van1.json"), save);
```

Thêm bớt vật giữa lúc chơi (`stage.add`, `stage.remove`, `stage.addPrefab`) thì `StageBodies` chỉ đụng tới đúng vật đó, những vật khác vẫn lăn tiếp. `stage.getRun()` đổi khi mở màn hay bấm Chạy, lúc đó game mới cần đưa người chơi về chỗ xuất phát.

**Bản nháp:** chỗ chưa lưu được ghi riêng ra. Lỡ mở màn khác, tắt nhầm hay game sập thì lần sau mở cửa sổ biên tập sẽ hỏi có lấy lại không.

**Lưu không làm mất đồ cũ:** đang chơi mà bấm lưu thì ghi màn như lúc dựng, không ghi đống thùng đã đổ. File hỏng, hay file của màn khác trùng tên, thì được cất thành `man1.json.cu` trước khi ghi đè.

### Nhật ký và báo lỗi

`ASSERT(điều phải đúng, "vì sao")` trong `engine/platform/Assert.h` để dừng ngay khi mã sai, kể cả bản chạy nhanh.

`Log::info`, `Log::warn`, `Log::error` tự ghi kèm file và dòng. Nhật ký nằm ở `%APPDATA%\EngineGame3D\<tên game>\log.txt`, lần chạy trước là `log-truoc.txt`.

Code ném lỗi trong `update` hay `draw`: nếu cửa sổ biên tập đang mở thì game đứng lại cho xem, không thì báo rồi thoát. Game sập hẳn thì nhật ký ghi hàm nào, dòng nào, và có thêm `sap.dmp` để mở bằng Visual Studio.

### Chế độ chụp ảnh

Bấm `F4` ở bất kỳ game nào: thời gian đứng lại, camera bay tự do (`W A S D`, `dấu cách` lên, `Shift` xuống, giữ `Ctrl` để nhanh, lăn chuột để phóng to), và hình được vẽ bằng path tracing: gương, thủy tinh, bóng mềm, ánh sáng nảy qua lại. Tính bằng card màn hình (Direct3D 11, không cần CUDA) kèm khử nhiễu, nên bay vẫn mượt và ít lốm đốm, đứng yên một giây là sạch. Máy không có card phù hợp thì tự chuyển sang CPU, muốn ép dùng CPU thì thêm `--cpu`. `Z` bật tắt độ sâu trường ảnh, chỉnh độ mở và khoảng cách nét trong bảng Cài đặt.

Thuật toán vật liệu, ống kính và cách dồn lượt lấy từ [Path-tracing-Render-CUDA](https://github.com/KinhLupNe/Path-tracing-Render-CUDA), thêm phần dò tia vào tam giác. Mã nằm ở `engine/render/PathTracer` (CPU), `engine/render/GpuTracer` cùng `engine/render/shaders/PathTracer.hlsl` (card màn hình) và `engine/app/PhotoMode`. Hai bản dùng chung công thức và dãy số ngẫu nhiên, bài thử so hai hình với nhau, nên sửa một bên thì phải sửa cả bên kia.

Trong code: `model.gloss = 1` là kim loại soi gương, thêm `model.mirror = true` là gương thật, vẽ thường cũng soi được cả thứ ở sau lưng camera (dò tia bằng CPU, chỉ nên đặt cho vài tấm), `model.refraction = 1.5f` là thủy tinh, `model.glow = 1` là tự phát sáng.

### Path tracing ngay lúc chơi

Bấm `F6`, hoặc chọn trong bảng Cài đặt. Game vẫn chạy bình thường, camera vẫn theo nhân vật, chỉ khác là hình được dò tia: gương, thủy tinh, bóng mềm, sáng hắt thật. Cần card màn hình hỗ trợ Direct3D 11. Máy tự chỉnh số tia để giữ 60 hình/giây.

Mỗi khung chỉ kịp vài tia, nên cái gì tính chắc được thì không bốc ngẫu nhiên: mọi ngọn đèn cộng đủ bằng công thức, gương và thủy tinh đi đúng đường tia tới vật thật. Hai phần đó không bao giờ bị làm mịn nên luôn nét. Chỉ bóng mềm và ánh sáng hắt là còn nhiễu và được làm mịn, card đuối thì phần này chỉ dò cho một nửa hay một phần tư số điểm ảnh. Ý tưởng lấy từ mấy bài báo ghi trong [THIRD_PARTY.md](THIRD_PARTY.md).

Cảnh nằm trong `engine/render/GpuWorld`: mọi tam giác chung một cây hộp bao, vật nào động đậy thì chỉ sửa hộp của nó, còn dựng lại cây cho gọn thì một luồng khác làm ngầm. Vật nào đi quá xa chỗ cũ thì tách sang một cây nhỏ, để hộp của cây lớn không phình ra làm chậm mọi tia.

### Đưa nhân vật vào game

Lấy file `.glb` có xương (Blender xuất ra được), bỏ vào `assets` của game:

```cpp
#include "engine/anim/AnimatedModel.h"

AnimatedModel knight(loadModelFile(assetPath("knight.glb")));
knight.addTo(scene);

// mỗi bước
knight.position = ...;
knight.play("Walking_A");              // đổi động tác thì tự pha cho mượt
knight.playOver("1H_Melee_Attack_Chop", "spine"); // vừa đi vừa chém
knight.playOver("Blocking", "spine", 1, true);    // vừa đi vừa giơ khiên, giữ tới khi gọi stopOver
knight.update(engine.step);
```

Engine đọc được từ file glTF: xương, động tác, ảnh màu (nằm trong file, nằm cạnh, hay nhúng dạng chữ), màu tô ở đỉnh, màu vật liệu, độ bóng, phát sáng, thủy tinh, chỗ thủng, trong mờ. Chưa đọc: ảnh gồ ghề (normal map), ảnh độ bóng, ảnh phát sáng, biến hình khuôn mặt (shape key). Gặp những thứ này thì vẫn mở mô hình và nhắc một dòng trong Log. File nén kiểu Draco hay meshopt thì không mở được, lúc xuất từ Blender đừng chọn Compression. File `.fbx`, `.obj` thì mở bằng Blender rồi xuất ra `.glb`.

Đứng, đi, chạy trộn vào nhau theo tốc độ, và mốc báo đúng lúc chân chạm đất:

```cpp
knight.playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, speed);
knight.update(engine.step);
if (knight.passedMark("chân"))
  engine.audio.playAt(step, knight.position);
```

Mốc đặt trong cửa sổ biên tập (chọn mô hình, chọn động tác, kéo thanh `lúc`), lưu thành `knight.marks.json` cạnh mô hình. Đặt bằng code cũng được: `knight.addMark("Walking_A", 0.13f, "chân")`.

### Những món hay dùng

```cpp
// phím theo tên hành động, người chơi tự đổi được
engine.actions.add("nhảy", {Key::Space});                     // trong start
if (engine.actions.isDown("nhảy")) ...
const float ahead = engine.actions.axis("tới trước", "lùi lại");

// nhóm va chạm: đạn bay xuyên qua người bắn
BodySettings bullet;
bullet.group = "đạn";
physics->setCollision("đạn", "người chơi", false);

// vùng cảm ứng
const BodyId door = physics->addZone(Shape::box({2, 2, 2}), position);
for (const auto &event : physics->getZoneEvents())            // sau mỗi step
  if (event.zone == door && event.entered) openDoor();

// nước: đồ nhẹ thì nổi, nặng thì chìm, Character tự biết bơi. Mặt nước nhìn thấy thì tự đặt một Model
physics->addWater(position, size, flow);                      // flow là dòng chảy, bỏ trống thì đứng yên

// màn chơi dài: cho đồ ở xa ngủ cho nhẹ
physics->setAwake(crate, false);

// vết dán
Decal &hole = holes.emplace_back(engine.assets.texture("vet-dan.png"));
hole.put(hit->point, hit->normal, 0.3f);                      // hit lấy từ castRay
scene.addDecal(&hole);

// sương mỏng để thấy tia nắng, luồng đèn
engine.render.setMist(0.35f);

// bề mặt gồ ghề: đoán từ chính ảnh (chỗ sáng là lồi), hoặc đưa độ cao riêng. Ảnh gồ ghề trong file glTF tự có.
picture.setReliefFromImage(4);

// quầng sáng quanh chỗ chói, mắt quen dần với chỗ tối. Mặc định tắt.
engine.render.setBloom(0.5f);
engine.render.setEyeAdaptation(0.8f, 1.5f);

// trời có mây và núi xa, sương đọng dưới thung lũng, nắng nhuộm vào sương, chỉnh màu cả hình
Sky sky = engine.render.getSky();
sky.smooth = true;
sky.clouds = std::make_shared<CloudMap>(7, 0.5f, 0.0f);          // giữ lại, đừng tạo mỗi khung
sky.ridges = std::make_shared<RidgeMap>(3, 0.3f, 1.0f, 0.0f);
engine.render.setSky(sky);
engine.render.setLowFog(0, 12, 0.004f);
engine.render.setSunHaze(0.6f);
engine.render.setGrade(1.15f, 1.1f);

// cảm giác tốc độ: mép hình nhòe, đèn chói kéo thành vệt ngang
engine.render.setRush(0.5f);
engine.render.setStreaks(0.5f);

leaves.translucency = 0.8f;                                      // lá cho nắng lọt qua
picture.setSoft(true);                                           // đất đá nhìn gần không vỡ ô vuông

// vẽ bằng ký tự mà cảnh bệt màu: tăng tương phản, kẻ viền tối quanh vật đứng trước
engine.render.setLetterClarity(0.7f, 0.8f);
if (engine.render.drawsLetters()) engine.render.setMist(0);

// đặt một bản sao của vật mẫu
StageObject &lamp = engine.stage.addPrefab("đèn đường", Vec3(5, 0, 0));

// chữ và ảnh, vẽ trong hàm draw(Engine &engine, Canvas &canvas)
canvas.drawText(*font, "Xin chào", 5, 5, {{255, 230, 120}}); // font = engine.assets.font("tahoma.ttf", 10)
canvas.drawImage(*icon, {10, 30, 16, 16});                    // icon = engine.assets.image("icon.png")

// tiếng
engine.audio.playAt(engine.assets.sound("boom.wav"), position);
engine.audio.playMusic(engine.assets.path("nhac.mp3"), 0.6f);
engine.audio.play(line, {.priority = 1, .group = "lời thoại"}); // không bị tiếng khác chen mất, chỉnh âm lượng riêng

// hẹn giờ, quay chậm, tạm dừng, chuyển màn
engine.timers.after(2, [this] { openDoor(); });
engine.speed = 0.3f;
engine.paused = true;
engine.change(std::make_unique<Level2>());

// gắn vật vào vật, hay vào tay nhân vật
lantern.attachTo(knight.getBone("handslot.l"));

// hạt
Particles fire(Particles::fire());
scene.addParticles(&fire);   // rồi gọi fire.update(engine.step) mỗi bước

// lưu
Data save;
save["player"]["position"] = position;
saveData(savePath("save.json"), save);
```

Đất, đá, cây, cỏ dựng bằng code nằm trong `modules/craft`: `Terrain.h` (đồi núi, khe đá nhiều lớp, đá tảng), `Plants.h` (cây, thông, đồng cỏ có gió).

### Làm game mới

Tạo `games\tengame\main.cpp`, thêm `add_game(tengame games/tengame/main.cpp)` vào `CMakeLists.txt`. Engine lo cửa sổ, terminal, phím chuột và nhịp thời gian, game chỉ viết hai hàm:

```cpp
#include "engine/app/Game.h"

class MyGame : public Game {
  Camera camera;
  Model ball;

public:
  void start(Engine &engine) override {   // dựng cảnh
    camera = Camera(Vec3(0, 0, 5), 0, 0, 0.1f, 100, engine.getAspect(), 3.14f / 3);
    ball.mesh = std::make_shared<Mesh>(Mesh::createSphere(1));
    engine.render.getScene().set_camera(&camera);
    engine.render.getScene().addModel(&ball);
  }

  void update(Engine &engine) override {  // chạy 60 lần mỗi giây
    if (engine.input.isDown(Key::D))
      ball.position.x += 3 * engine.step;
  }
};

int main(int argc, char **argv) {
  return runGame(argc, argv, GameConfig{L"Game của tôi"}, std::make_unique<MyGame>());
}
```

Đặt thêm `config.saveName = "tengame"` để ván lưu nằm trong thư mục tên đó. Không đặt thì lấy tên file `.exe` (bỏ đuôi `_terminal`, `_do_hoa`), sau này đổi tên file là người chơi mất ván.

### Đưa game cho người khác

```bash
.\build.cmd pack physics_demo
```

Ra `out\pack\physics_demo.zip`, bên trong có `physics_demo_terminal.exe` (chỉ gửi bản terminal, muốn kèm bản đồ họa thì sửa dòng `PROGRAMS` trong `cmake/pack.cmake`). Giải nén ở máy nào cũng chạy được, không phải cài thêm gì (Windows 10 bản 1903 trở lên). Trong bản này tiêu đề cửa sổ chỉ ghi `F1`, `F2`, `F6`, còn `F3` và `F12` tắt sẵn, mở lại bằng `--tools` hoặc `config.playerTools = true`.

File `.pdb` trong `out\pack` đừng gửi đi mà giữ lại: người chơi gửi `sap.dmp` về thì cần nó để biết sập ở dòng nào.

## Bên trong engine

```
engine/       Phần dùng chung: render, scene, physics, anim, audio, editor, platform...
modules/      Phần phụ, game nào cần thì bật (khối vuông, dựng hình, cây cỏ và tiếng bằng công thức)
games/        Cảnh mẫu của engine, mỗi cảnh một thư mục (các game nằm ở nhánh games)
tests/        Bài thử, chạy bằng build.cmd test
```

Các bước vẽ một khung hình:

1. **Vertex shader**: đổi đỉnh bằng ma trận `Model * View * Projection`.
2. **Cắt xén**: Sutherland–Hodgman với sáu mặt phẳng frustum.
3. **Loại mặt sau**: bỏ tam giác quay lưng với camera.
4. **Lắp ráp**: ghép bộ chỉ số thành tam giác, đổi từ NDC ra màn hình.
5. **Rasterization**: tô tam giác, so depth buffer.
6. **Texture mapping**: dán ảnh đúng phối cảnh, có mipmap.
7. **Bóng đổ**: vẽ thêm một lượt từ phía nguồn sáng.
8. **Chiếu sáng**: nắng, đèn, ánh sáng hắt, góc khuất, phản chiếu, sương mù.
9. **Kính, nước, khói, lửa**: vẽ sau cùng, từ xa tới gần.
10. **Hiện hình**: đổi từng điểm ảnh ra ký tự hoặc ô màu trong terminal.

Thế giới khối vuông thì bỏ sẵn các mặt bị khối bên cạnh che lúc dựng lưới (`modules/voxel/WorldMesh.h`). Bật path tracing thì phần tô tam giác và chiếu sáng được thay bằng dò tia trên card màn hình.
