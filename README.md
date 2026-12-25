# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey)
![Physics](https://img.shields.io/badge/Physics-Jolt-orange)

EngineGame3D là một engine 3D tự vẽ từng điểm ảnh bằng CPU. Dự án mang tính học thuật: tái hiện pipeline đồ hoạ từ đầu mà không sử dụng OpenGL hay SDL. Phần vẽ hoàn toàn tự viết, phần vật lý dùng [Jolt Physics](https://github.com/jrouwe/JoltPhysics). Cùng một khung hình hiện được trong cửa sổ, trong terminal bằng ô màu, hoặc bằng ký tự ASCII.

Lời nhắn : Dự án code chay lớn nhất mà tôi từng code, từ lượng kiến thức toán học, kiến thức về lập trình, thời gian code, nó ngốn của tôi hơn 18 tháng.


## Demo

Sân chơi phô diễn, path tracing lúc chạy (`showcase`):

![Sân chơi phô diễn](./assets/demo-phim.png)

Leo Mây, game vượt chướng ngại vật (`leo_may`):

![Leo Mây](./assets/demo-leo-may.png)

![Hiện trong cửa sổ](./assets/demo-cua-so.png)

![Ban đêm có đuốc](./assets/demo-dem.png)

![Đèn đường và đèn pin, đèn nào cũng đổ bóng](./assets/demo-den.png)

Ánh sáng hắt giữa các vật, trái là tắt, phải là bật:

![Ánh sáng hắt](./assets/demo-hat-sang.png)

![Vật lý: bắn văng một thùng khỏi kim tự tháp](./assets/demo-vat-ly.png)

![Mặt cong và bóng đổ](./assets/demo-mat-cong.png)

![Hiện bằng ký tự trong terminal](./assets/demo-ky-tu.png)

Phiên bản đầu tiên, chỉ có ký tự:

![demo cube](./assets/demo.jpg)


https://github.com/user-attachments/assets/3aa335b5-0aa1-4bc7-b1d4-7adcd95303ec



## Kiến trúc

![pipelineRendering](https://github.com/user-attachments/assets/edbf6529-2360-49b4-bc6d-6f5ba19ba53c)


```text

          ┌────────┐
          │ Object │ 
          └────┬───┘
               ▼
               │
               │   neibor-face culling 
               │ 
               ▼
          ┌────────┐
          │ Scene  │
          └────┬───┘
               ▼
        ┌────────────┐
        │   Model    │────────┐
        └────┬───────┘        │
             ▼                ▼
        ┌─────────────────────────┐
        │ Mesh (đỉnh, chỉ số, màu)│
        └─────────────────────────┘
                               │
              ┌────────────────────────────────────┐
              ▼                                    ▼
        Vertex Shader ──▶ Clipping & Culling ──▶ Assembly ──▶ Rasterization
                         (Frustum 6-plane)       (to triangle)   │
                                                                 │ 
                                                                 ▼
                                                          fragment-shader(lighting)
                                                                   │
                                                                   │
                                                                   ▼
                                                         Chiếu sáng (nắng, bóng đổ, góc khuất)
                                                                   │
                                                                   ▼
                                                          FrameBuffer (màu)
                                                                   │
                                                      ┌────────────┴────────────┐
                                                      ▼                         ▼
                                                WindowDisplay            TerminalDisplay
```

## Trước pipline
1.**Model Object**  model tạo bởi các mesh có mặt gần nhau sẽ được tối ưu bằng thuật toán Neirbor-face culling
## Pipeline
1. **Vertex shader** – chuyển đổi đỉnh bằng ma trận `Model * View * Projection`.
2. **Cắt xén** – thuật toán Sutherland–Hodgman với sáu mặt phẳng frustum.
3. **Loại bỏ mặt sau** – loại bỏ tam giác quay lưng với camera.
4. **Lắp ráp primitive** – chuyển bộ chỉ số thành các tam giác.
5. **NDC → Viewport** – ánh xạ toạ độ lên khung hình.
6. **Rasterization** – tô tam giác bằng số nguyên, các mặt khít nhau không hở.
7. **Texture mapping** – dán ảnh lên mặt, đúng phối cảnh, có bản thu nhỏ (mipmap) cho mặt ở xa, có lá đục lỗ và kính trong. Mặt gương, thủy tinh, mặt nước soi được những gì đang nằm trong khung hình (screen space reflection), qua thủy tinh dày thì cảnh hiện ra lộn ngược.
8. **Bóng đổ** – vẽ cảnh thêm một lần từ phía mặt trời để biết chỗ nào bị che nắng.
9. **Chiếu sáng** – chỉ tính cho điểm ảnh nhìn thấy được: nắng hoặc trăng theo giờ trong ngày, đuốc và đèn nón có bóng đổ, ánh sáng hắt giữa các vật, ánh sáng nền (chỗ nào không thấy trời thì tối), đốm loáng, sương mù. Cộng trộn theo lượng ánh sáng thật bằng số thực.
10. **Kính, nước, khói, lửa** – vẽ chung một lượt từ xa tới gần.
11. **Đổi ra màu màn hình** – đúng một lần, chỗ quá sáng thì dịu về trắng. Cách vẽ này và path tracing dùng chung công thức (`engine/render/LightMath.h`) nên hai bên ra cùng một cảnh.
12. **Hiện hình** – cửa sổ và terminal cùng đọc một `FrameBuffer`.

## Cấu trúc thư mục

```
engine/       Phần dùng chung cho mọi thể loại game, không gọi tới modules/ hay games/
  math/       Toán vector và ma trận
  editor/     Cửa sổ biên tập: cây cảnh, thuộc tính, kho vật liệu, nhật ký, tốc độ
  stage/      Màn chơi và kho vật liệu, lưu thành file JSON
  render/     Pipeline, cắt xén, tô tam giác, ánh sáng, texture, trời, khung hình, dò tia
  scene/      Camera (góc nhìn thứ nhất và thứ ba, né tường, phóng to, rung), mesh, model, hạt, cảnh
  anim/       Nhân vật có xương: đọc file glTF (.glb), làm động tác, pha chuyển mượt
  draw/       Vẽ chữ (có tiếng Việt), ảnh và ô màu đè lên khung hình
  audio/      Tiếng động, tiếng theo vị trí, nhạc nền
  data/       Lưu và đọc dữ liệu dạng JSON
  physics/    Vật lý: rơi, nảy, lăn, chồng, khớp nối, nhân vật đi trên dốc, bắn tia
  app/        Vòng lặp chung, chuyển màn, tạm dừng, hẹn giờ, kho tài nguyên
  platform/   Cửa sổ, terminal, phím và chuột, nhịp thời gian, đọc ảnh, tìm file assets
modules/      Phần phụ, game nào cần thì bật trong CMakeLists.txt
  voxel/      Thế giới ghép từ khối vuông, chia mảnh, bắn tia; loại khối do game tự khai báo
  craft/      Dựng hình, vẽ ảnh, tạo tiếng và nhạc bằng công thức, khỏi kèm file
games/        Mỗi game một thư mục, có assets riêng
  studio/     Phòng dựng màn chơi, cũng là khung mẫu cho game mới
  hust/       Chữ HUST bằng khối, đi lại, đập và đặt khối
  physics_demo/  Cảnh thử vật lý: kim tự tháp thùng, domino, dốc, cửa, bắn bóng
  leo_may/    Leo Mây: game vượt chướng ngại vật trên các đảo bay, ba chặng từ sáng tới đêm
  showcase/   Sân chơi phô diễn engine: đền trong hang bên bờ biển, thứ gì cũng xô, chém, ném được
third_party/  Mã của bên khác, giấy phép xem THIRD_PARTY.md
tests/        Bài thử cho engine, chạy bằng build.cmd test
```

## Biên dịch

### Yêu cầu

- CMake 3.24 trở lên và Ninja (có sẵn trong Visual Studio)
- Trình biên dịch hỗ trợ C++20 MSVC: cl
- Có mạng ở lần build đầu, CMake tự tải Jolt Physics (19 MB)

### Cấu hình và build
```bash
.\build.cmd
```

## Chạy

Sau khi build, chạy `out\build\x64-release\games\hust\hust_terminal.exe` hoặc `hust_do_hoa.exe`. Game nào cũng có hai file như vậy, cùng một game, chỉ khác chỗ hiện hình.

| Lệnh | Hiện ở đâu |
|---|---|
| `hust_terminal.exe` | terminal, vẽ bằng ký tự |
| `hust_terminal.exe --color` | terminal, vẽ bằng ô màu |
| `hust_do_hoa.exe` | cửa sổ đồ họa |
| `hust_do_hoa.exe --window --terminal` | cả hai cùng lúc |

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

Engine tự đoán chất từ màu, độ bóng, độ trong, độ tự sáng (`engine/render/Matter.h`). Đoán sai thì đặt lại bằng `model.matter = Matter::WOOD;` hay ô `chất` trong cửa sổ biên tập. Lượng mực của từng chữ là số đo thật trên màn hình, nằm trong `TerminalDisplay.cpp`.

Góc trên bên trái luôn ghi số hình/giây, `F1`, `F2`, `F6` đang ở chế độ nào, và đang vẽ bằng CPU hay GPU (vẽ thường là CPU, path tracing là GPU). Tắt được trong bảng Cài đặt.

Bấm `F2` trong game để tăng dần 160x90, 240x134, 320x180, 464x260 rồi quay về đầu, càng nét càng chậm, hoặc mở bằng `--size=320x180`. Thêm `--hour=21` để bắt đầu lúc 21 giờ trong game. Thêm `--mute` để tắt tiếng. Thêm `--here` nếu muốn chơi ngay trong terminal đang gõ lệnh, khi đó hình tự co cho vừa nên sẽ thô hơn.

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

Có rất nhiều game mà tôi sẽ phát triển dựa vào engine này, bạn vào thư mục game, chỉ cần gọi ra là trải nghiệm game đó

Cảnh vật lý: chạy `out\build\x64-release\games\physics_demo\physics_demo_terminal.exe` hoặc `physics_demo_do_hoa.exe`. Chuột trái bắn bóng, chuột phải bắn thùng, `F` chém kiếm, `V` đổi góc nhìn thứ nhất và thứ ba, lăn chuột để lùi xa hay lại gần, giữ `C` để phóng to, `R` dựng lại. `N` đổi ngày đêm, `L` bật tắt đèn pin, `M` bật tắt sương để thấy luồng đèn và tia nắng, giữ `G` để quay chậm, `P` tạm dừng, `K` lưu chỗ đứng, `J` về chỗ đã lưu. Mọi phím đổi được trong bảng Phím tắt. Xem khung va chạm: bật trong cửa sổ Log hoặc cửa sổ biên tập. Thêm `--night` để vào thẳng ban đêm, `--mist` để có sương sẵn.

### Leo Mây

`games\leo_may\leo_may_terminal.exe` hoặc `leo_may_do_hoa.exe`. Tới cổng vàng càng nhanh càng tốt, nhặt xu dọc đường. Rơi thì về cờ gần nhất. Đường đi có hồ nước với bè nổi, cầu treo, sân đầy cầu kim loại và thủy tinh, tường gạch húc đổ được, bậc kính giẫm là vỡ, trụ đá đẩy đổ làm cầu, cầu trượt vàng. Chui qua vòng sáng thì được nhảy thêm một lần giữa trời. Bấm `F6` bật path tracing thì cầu thủy tinh, cầu kim loại đẹp hết cỡ.

| Phím | Việc |
|---|---|
| `W A S D` | chạy |
| `dấu cách` | nhảy, bấm lần nữa giữa không trung thì nhảy lần hai. Nhả sớm thì nhảy thấp |
| chuột, mũi tên | nhìn quanh, không đụng tới thì camera tự xoay theo |
| lăn chuột | lùi xa, lại gần |
| `P`, `R` | tạm dừng, chơi lại từ đầu |

`--co=3` bắt đầu từ cờ số 3. `--may` cho máy tự chơi, `--may=30` thì tua nhanh 30 lần, `build.cmd test` dùng nó để biết đường còn đi được tới đích.

### Sân chơi phô diễn

`games\showcase\showcase_terminal.exe` hoặc `showcase_do_hoa.exe`. Vào là cầm hiệp sĩ luôn. Thùng gỗ, cầu kim loại, cầu thủy tinh, cờ đô mi nô, trụ đá, thùng nổ, đèn treo, chuông vàng, quả tạ, đồ nổi trên biển đều xô, chém, ném được.

| Phím | Việc |
|---|---|
| `W A S D`, `Ctrl` | đi, chạy |
| `dấu cách` | nhảy, dưới nước thì ngoi lên |
| chuột trái, `F` | chém. Chém khối pha lê thì tượng thức dậy và tường nổ |
| chuột phải, `E` | ném cầu, lần lượt bạc, thủy tinh, vàng, cầu sáng |
| `C`, `R` | cầm camera bay tự do, làm lại từ đầu |

Bấm `F6` để bật path tracing, hoặc mở bằng `--path-tracing`: phản chiếu đúng cả những thứ nằm ngoài khung hình, bóng đổ mềm.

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

Ra `out\pack\physics_demo.zip`, bên trong có `physics_demo_terminal.exe` và `physics_demo_do_hoa.exe`. Giải nén ở máy nào cũng chạy được, không phải cài thêm gì (Windows 10 bản 1903 trở lên). Trong bản này tiêu đề cửa sổ chỉ ghi `F1`, `F2`, `F6`, còn `F3` và `F12` tắt sẵn, mở lại bằng `--tools` hoặc `config.playerTools = true`.

Hai file `.pdb` trong `out\pack` đừng gửi đi mà giữ lại: người chơi gửi `sap.dmp` về thì cần chúng để biết sập ở dòng nào.

### Thay ảnh cho khối

Ảnh khối được vẽ sẵn bằng công thức. Muốn dùng ảnh của mình thì bỏ file PNG vuông (16x16, 32x32...) vào `games\hust\assets\textures` rồi build lại: `stone.png`, `dirt.png`, `grass_top.png`, `grass_side.png`, `brick.png`, `wood_side.png`, `wood_top.png`, `leaves.png`, `glass.png`. Thiếu file nào thì file đó dùng ảnh vẽ sẵn.

## Giấy phép

Phần mềm của bên khác: xem [THIRD_PARTY.md](./THIRD_PARTY.md).

MIT License

---

Dự án được tạo ra cho mục đích học tập và tái hiện các thành phần chính của pipeline đồ hoa from scratch

