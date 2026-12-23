# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey)
![Dependencies](https://img.shields.io/badge/Dependencies-None-critical)

EngineGame3D là một engine 3D tự vẽ từng điểm ảnh bằng CPU. Dự án mang tính học thuật: tái hiện pipeline đồ hoạ từ đầu mà không sử dụng OpenGL, SDL hay các thư viện bên ngoài. Cùng một khung hình hiện được trong cửa sổ, trong terminal bằng ô màu, hoặc bằng ký tự ASCII.

Lời nhắn : Dự án code chay lớn nhất mà tôi từng code, từ lượng kiến thức toán học, kiến thức về lập trình, thời gian code, nó ngốn của tôi hơn 3 tháng.


## Demo

![Hiện trong cửa sổ](./assets/demo-cua-so.png)

![Ban đêm có đuốc](./assets/demo-dem.png)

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
7. **Texture mapping** – dán ảnh lên mặt, đúng phối cảnh, có bản thu nhỏ (mipmap) cho mặt ở xa, có lá đục lỗ và kính trong.
8. **Bóng đổ** – vẽ cảnh thêm một lần từ phía mặt trời để biết chỗ nào bị che nắng.
9. **Chiếu sáng** – chỉ tính cho điểm ảnh nhìn thấy được: nắng hoặc trăng theo giờ trong ngày, đuốc (không xuyên tường), ánh sáng nền, bóng đổ, góc khuất, đốm loáng, sương mù.
10. **Hiện hình** – cửa sổ và terminal cùng đọc một `FrameBuffer`.

## Cấu trúc thư mục

```
engine/       Phần dùng chung cho mọi thể loại game, không gọi tới modules/ hay games/
  math/       Toán vector và ma trận
  render/     Pipeline, cắt xén, tô tam giác, ánh sáng, texture, trời, khung hình
  scene/      Camera, mesh, model, cảnh
  physics/    Va chạm hộp, rơi, trượt dọc vật cản
  platform/   Cửa sổ, terminal, phím và chuột, nhịp thời gian, đọc ảnh, tìm file assets
modules/      Phần phụ, game nào cần thì bật trong CMakeLists.txt
  voxel/      Thế giới ghép từ khối vuông, bắn tia; loại khối do game tự khai báo
games/        Mỗi game một thư mục, có assets riêng
  hust/       Chữ HUST bằng khối, đi lại, đập và đặt khối
tests/        Bài thử cho engine, chạy bằng build.cmd test
```

## Biên dịch

### Yêu cầu

- CMake 3.15 trở lên và Ninja (có sẵn trong Visual Studio)
- Trình biên dịch hỗ trợ C++20 MSVC: cl

### Cấu hình và build
```bash
.\build.cmd
```

## Chạy

Sau khi build, chạy `out\build\x64-release\games\hust\hust.exe`.

| Lệnh | Hiện ở đâu |
|---|---|
| `hust.exe` | cả cửa sổ lẫn terminal |
| `hust.exe --window` | chỉ cửa sổ |
| `hust.exe --terminal` | chỉ terminal, bằng ô màu |
| `hust.exe --terminal --ascii` | chỉ terminal, bằng ký tự |

Game tự mở một terminal riêng chữ nhỏ để đủ chỗ cho cả 320 x 180 điểm. Thêm `--hour=21` để bắt đầu lúc 21 giờ trong game. Thêm `--here` nếu muốn chơi ngay trong terminal đang gõ lệnh, khi đó hình tự co cho vừa nên sẽ thô hơn.

| Phím | Việc |
|---|---|
| `W A S D` | đi, giữ nhiều phím cùng lúc được |
| chuột hoặc phím mũi tên | nhìn quanh |
| `dấu cách` | nhảy |
| `Ctrl` | giữ để chạy |
| chuột trái, chuột phải | đập khối đang ngắm, đặt gạch |
| `F` | bật tắt bay, khi bay thì `dấu cách` lên, `Shift` xuống |
| `C` | terminal đổi giữa ô màu và ký tự |
| `T` | giữ để thời gian trôi nhanh |
| `Esc` | thả chuột (bấm chuột vào game để giữ lại), bấm lần nữa để thoát |

Có rất nhiều game mà tôi sẽ phát triển dựa vào engine này, bạn vào thư mục game, chỉ cần gọi ra là trải nghiệm game đó

### Thay ảnh cho khối

Ảnh khối được vẽ sẵn bằng công thức. Muốn dùng ảnh của mình thì bỏ file PNG vuông (16x16, 32x32...) vào `games\hust\assets\textures` rồi build lại: `stone.png`, `dirt.png`, `grass_top.png`, `grass_side.png`, `brick.png`, `wood_side.png`, `wood_top.png`, `leaves.png`, `glass.png`. Thiếu file nào thì file đó dùng ảnh vẽ sẵn.

## Giấy phép

MIT License

---

Dự án được tạo ra cho mục đích học tập và tái hiện các thành phần chính của pipeline đồ hoa from scratch

