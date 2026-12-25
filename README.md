# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey) ![Physics](https://img.shields.io/badge/Physics-Jolt-orange)

**EngineGame3D là một engine game 3D chạy trên terminal, dùng để phát triển game.**

Dự án mang tính học thuật: dựng lại pipeline đồ họa từ con số không, không dùng OpenGL hay SDL. Hình được tính bằng CPU rồi in ra thành ký tự, bật path tracing thì dò tia bằng card màn hình.

> **Ghi chú của tác giả:** Engine này đi lên từ hai dự án code chay lớn nhất mà tôi từng làm, ngốn của tôi hơn 18 tháng. Hơn 3 tháng chỉ để đọc sách và viết toán, rồi gần 2000 dòng code tay mới hiện được khối vuông đầu tiên. Sau đó là cuốn *Physically Based Rendering* gần 2000 trang, có lúc cả ngày 12 tiếng chỉ đọc được một trang.

## Demo

| Showcase | Leo Mây |
|---|---|
| ![Showcase](./assets/demo-phim.png) | ![Leo Mây](./assets/demo-leo-may.png) |

Vẽ hoàn toàn bằng ký tự trong terminal:

![Hiện bằng ký tự trong terminal](./assets/demo-ky-tu.png)

**[Tải game demo](https://github.com/KinhLupNe/EngineGame3D/releases/tag/demo-v1.0)**

## Hai dự án gốc, tôi code tay

**1. Engine 3D trên terminal (2025).** Tự chứng minh công thức rồi tự viết pipeline rasterization từ đầu. [Code gốc](https://github.com/KinhLupNe/EngineGame3D/tree/c6f976a)

![Phiên bản đầu tiên](./assets/demo.jpg)

https://github.com/user-attachments/assets/3aa335b5-0aa1-4bc7-b1d4-7adcd95303ec

**2. Path tracing bằng CUDA (2026).** Dò tia realtime trên GPU, viết theo loạt *Ray Tracing in One Weekend*. [Code gốc](https://github.com/KinhLupNe/Path-tracing-Render-CUDA)

Từ 12/2026, tôi ghép hai dự án này lại và phát triển tiếp thành engine cùng với AI (Claude).

## Kiến trúc và pipeline

![Kiến trúc](https://github.com/user-attachments/assets/edbf6529-2360-49b4-bc6d-6f5ba19ba53c)

- **Vẽ thường (CPU):** đổi đỉnh, cắt xén, tô tam giác, chiếu sáng, in ra ký tự.
- **Path tracing (GPU):** dò tia bằng Direct3D 11, kèm khử nhiễu.
- **Vật lý:** [Jolt Physics](https://github.com/jrouwe/JoltPhysics).

## Cài đặt

Cần Windows 10 trở lên, Visual Studio có bộ C++ (kèm CMake và Ninja), và mạng cho lần build đầu.

```bash
git clone https://github.com/KinhLupNe/EngineGame3D.git
cd EngineGame3D
.\build.cmd
```

File chạy nằm ở `out\build\x64-release\games`.

## Dùng engine

Mỗi game là một file `main.cpp` với hai hàm: `start` dựng cảnh, `update` chạy 60 lần mỗi giây. Cửa sổ, terminal, phím chuột và nhịp thời gian đã có engine lo. Code mẫu, phím tắt, vật lý, nhân vật, âm thanh, đóng gói: xem [HUONG-DAN.md](./HUONG-DAN.md).

## Làm game trên engine này

Đây là phần quan trọng nhất: engine làm ra là để làm game. Hai demo ở trên là hai bản đầu tiên, và từ đây tôi sẽ phát triển các game của mình trên chính engine này.

## Giấy phép

MIT License. Phần mềm của bên khác: xem [THIRD_PARTY.md](./THIRD_PARTY.md).
