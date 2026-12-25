# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey)
![Physics](https://img.shields.io/badge/Physics-Jolt-orange)

**EngineGame3D là một engine game 3D chạy trên terminal, dùng để phát triển game.**

Dự án mang tính học thuật: dựng lại pipeline đồ họa từ con số không, không dùng OpenGL hay SDL. Từng điểm ảnh được tính bằng CPU rồi in ra thành ký tự. Bật path tracing thì hình được dò tia bằng card màn hình. Phần vật lý dùng [Jolt Physics](https://github.com/jrouwe/JoltPhysics).

> **Ghi chú của tác giả**
>
> Engine này đi lên từ hai dự án code chay lớn nhất mà tôi từng làm. Từ kiến thức toán học, lập trình tới thời gian code, nó ngốn của tôi hơn 18 tháng.
>
> - Hơn 3 tháng chỉ đọc sách và viết toán, tự chứng minh từng công thức.
> - Gần 2000 dòng code tay mới hiện được khối vuông lên màn hình. Có lần chọn sai hệ quy chiếu, phải code lại từ đầu.
> - Đọc cuốn *Physically Based Rendering* gần 2000 trang khi tiếng Anh còn rất kém, có lúc cả ngày 12 tiếng chỉ được một trang.
> - Rồi mới tự code được path tracing bằng CUDA.

## Demo

| Showcase | Leo Mây |
|---|---|
| ![Showcase](./assets/demo-phim.png) | ![Leo Mây](./assets/demo-leo-may.png) |

Vẽ hoàn toàn bằng ký tự trong terminal:

![Hiện bằng ký tự trong terminal](./assets/demo-ky-tu.png)

## Hai dự án gốc, tôi code tay

EngineGame3D là kết hợp của hai dự án tôi tự code tay trước đó:

**1. Engine 3D trên terminal (2025).** Tự chứng minh công thức rồi tự viết pipeline rasterization từ đầu: chiếu, cắt xén, tô tam giác, depth buffer, ánh sáng, in ra bằng ký tự. Code gốc: [bản tháng 9/2025](https://github.com/KinhLupNe/EngineGame3D/tree/c6f976a).

![Phiên bản đầu tiên](./assets/demo.jpg)

https://github.com/user-attachments/assets/3aa335b5-0aa1-4bc7-b1d4-7adcd95303ec

**2. Path tracing bằng CUDA (2026).** Viết sau khi đọc cuốn *Physically Based Rendering*, dựa theo loạt *Ray Tracing in One Weekend*: kim loại, thủy tinh, độ sâu trường ảnh, nhòe chuyển động, chạy realtime trên GPU. Code gốc: [Path-tracing-Render-CUDA](https://github.com/KinhLupNe/Path-tracing-Render-CUDA).

![Path tracing bằng CUDA](https://raw.githubusercontent.com/KinhLupNe/Path-tracing-Render-CUDA/main/docs/images/best_render.png)

Từ 12/2026, tôi ghép hai dự án này lại và phát triển tiếp thành engine cùng với AI (Claude).

## Kiến trúc

![Kiến trúc](https://github.com/user-attachments/assets/edbf6529-2360-49b4-bc6d-6f5ba19ba53c)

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

```
engine/       Phần dùng chung: render, scene, physics, anim, audio, editor, platform...
modules/      Phần phụ, game nào cần thì bật (khối vuông, dựng hình và tiếng bằng công thức)
games/        Mỗi game một thư mục
tests/        Bài thử, chạy bằng build.cmd test
```

## Pipeline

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

Bật path tracing thì phần tô tam giác và chiếu sáng được thay bằng dò tia trên card màn hình (Direct3D 11), kèm khử nhiễu.

## Cài đặt

Cần Windows 10 trở lên và Visual Studio có bộ C++ (kèm CMake và Ninja). Lần build đầu cần mạng để tải Jolt Physics.

```bash
git clone https://github.com/KinhLupNe/EngineGame3D.git
cd EngineGame3D
.\build.cmd
```

File chạy nằm ở `out\build\x64-release\games`.

## Dùng engine

Tạo `games\tengame\main.cpp`, thêm `add_game(tengame games/tengame/main.cpp)` vào `CMakeLists.txt`, rồi viết hai hàm. Cửa sổ, terminal, phím chuột và nhịp thời gian đã có engine lo.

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

Phím có sẵn trong mọi game:

| Phím | Việc |
|---|---|
| `F1` | đổi giữa ký tự và ô màu |
| `F2` | đổi độ phân giải |
| `F3` | cửa sổ Log: tốc độ, thông số, lỗi |
| `F4` | chế độ chụp ảnh |
| `F6` | bật tắt path tracing |
| `F12` | cửa sổ biên tập: dựng màn, sửa vật liệu |

Đóng gói để gửi cho người khác: `.\build.cmd pack tengame`

Vật lý, nhân vật có xương, âm thanh, màn chơi, lưu ván: xem [HUONG-DAN.md](./HUONG-DAN.md).

## Làm game trên engine này

Đây là phần quan trọng nhất: engine làm ra là để làm game. Hai demo ở trên là hai bản đầu tiên, và từ đây tôi sẽ phát triển các game của mình trên chính engine này.

## Giấy phép

MIT License. Phần mềm của bên khác: xem [THIRD_PARTY.md](./THIRD_PARTY.md).
