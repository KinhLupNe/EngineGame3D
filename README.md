# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey)
![Dependencies](https://img.shields.io/badge/Dependencies-None-critical)

EngineGame3D là một trình kết xuất 3D chạy trong terminal . Dự án mang tính học thuật: tái hiện pipeline đồ hoạ từ đầu mà không sử dụng OpenGL, SDL hay các thư viện bên ngoài. Engine hiển thị kết quả bằng ký tự ASCII ngay trong cửa sổ console.

Lời nhắn : Dự án code chay lớn nhất mà tôi từng code, từ lượng kiến thức toán học, kiến thức về lập trình, thời gian code, nó ngốn của tôi hơn 3 tháng.


## Demo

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
        ┌────────┐      ┌────────┐
        │ Mesh   │─────▶│ Buffer │
        └────────┘      └────────┘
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
                                                         ASCII Rendering
```

## Trước pipline
1.**Model Object**  model tạo bởi các mesh có mặt gần nhau sẽ được tối ưu bằng thuật toán Neirbor-face culling
## Pipeline
1. **Vertex shader** – chuyển đổi đỉnh bằng ma trận `Model * View * Projection`.
2. **Cắt xén** – thuật toán Sutherland–Hodgman với sáu mặt phẳng frustum.
3. **Loại bỏ mặt sau** – loại bỏ tam giác quay lưng với camera.
4. **Lắp ráp primitive** – chuyển bộ chỉ số thành các tam giác.
5. **NDC → Viewport** – ánh xạ toạ độ lên không gian terminal.
6. **Rasterization** – vẽ cạnh tam giác bằng thuật toán nội suy tuyến tính đơn giản.

## Cấu trúc thư mục

```
engine/       Phần dùng chung cho mọi game, không gọi tới games/
  math/       Toán vector và ma trận
  render/     Pipeline, cắt xén, tô tam giác, ánh sáng, khung hình
  scene/      Camera, mesh, model, cảnh
  voxel/      Thế giới khối
  platform/   Phần dính tới Windows, tìm file assets
games/        Mỗi game một thư mục, có assets riêng
  hust/       Chữ HUST bằng khối và khối lập phương bay quanh
tests/        Bài thử cho engine, chạy bằng build.cmd test
```

## Biên dịch

### Yêu cầu

- CMake 3.15 trở lên và Ninja (có sẵn trong Visual Studio)
- Trình biên dịch hỗ trợ C++20 MSVC: cl

### Cấu hình và build
``` terminal
Chỉnh chiều ngang terminal lên trên 300, chiều dọc trên 105 , cũng như chỉnh kí tự nhỏ xuống khoảng 6.

```bash
.\build.cmd
```

## Chạy

Sau khi build, chạy `out\build\x64-release\games\hust\hust.exe`.
Có rất nhiều game mà tôi sẽ phát triển dựa vào engine này, bạn vào thư mục game, chỉ cần gọi ra là trải nghiệm game đó

## Giấy phép

MIT License

---

Dự án được tạo ra cho mục đích học tập và tái hiện các thành phần chính của pipeline đồ hoa from scratch

