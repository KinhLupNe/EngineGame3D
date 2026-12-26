# EngineGame3D

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg) ![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey) ![Physics](https://img.shields.io/badge/Physics-Jolt-orange)

**EngineGame3D là một engine game 3D chạy trên terminal, dùng để phát triển game.**

Dự án mang tính học thuật: dựng lại pipeline đồ họa từ con số không, không dùng OpenGL hay SDL. Hình được tính bằng CPU rồi in ra thành ký tự, bật path tracing thì dò tia bằng card màn hình.

> **Ghi chú của tác giả:** Engine này đi lên từ hai dự án code chay lớn nhất mà tôi từng làm, ngốn của tôi hơn 18 tháng. Hơn 3 tháng chỉ để đọc sách và viết toán, rồi gần 2000 dòng code tay mới hiện được khối vuông đầu tiên. Sau đó là cuốn *Physically Based Rendering* gần 2000 trang, có lúc cả ngày 12 tiếng chỉ đọc được một trang.

## ✍️ Ai làm phần nào

**Tôi chỉ viết phần lõi đồ họa, phần còn lại không phải tôi viết.** Ghép lõi đó thành engine game rồi viết thành game là do AI (Claude) làm theo yêu cầu của tôi.

| Phần | Người viết |
|---|---|
| Lõi rasterization: toán vector và ma trận, đổi đỉnh, cắt xén, tô tam giác, depth buffer, chiếu sáng, camera, in hình ra ký tự | Tôi, code tay, 7 đến 8/2025 |
| Lõi path tracing bằng CUDA | Tôi, code tay, 5 đến 7/2026 |
| Phát triển lõi thành engine game: path tracing bằng Direct3D 11, khử nhiễu, bóng đổ, vật liệu, gắn vật lý, âm thanh, công cụ biên tập | Claude, từ 12/2026 |
| Các game, ở [nhánh games](https://github.com/KinhLupNe/EngineGame3D/tree/games) | Claude, từ 12/2026 |

Với tôi, phần lõi là phần tốn công nhất, quan trọng nhất và mất thời gian nhất: hơn 18 tháng đọc sách, chứng minh công thức và code tay, còn phần ghép thành engine và game chỉ mất vài ngày. Không có lõi thì không có gì để ghép.

**Code bây giờ có thể không còn giống bản gốc.** Claude vibe code tiếp ngay trên lõi tôi viết trước đó: chuyển các file gốc vào `engine/`, rồi sửa, tối ưu và viết lại dần. Muốn xem đúng code tôi viết tay thì xem bản gốc, đừng xem bản mới nhất.

Kiểm chứng được: code gốc nằm ở [mục Hai dự án gốc](#-hai-dự-án-gốc-tôi-code-tay), commit nào có Claude tham gia đều ghi `Co-Authored-By: Claude`.

## 🎬 Demo

Nhánh này chỉ có engine. Các game trong ảnh nằm ở [nhánh games](https://github.com/KinhLupNe/EngineGame3D/tree/games).

| Lướt Sáng | Mặt Trời Vỡ |
|---|---|
| ![Lướt Sáng](./assets/demo-luot-sang.png) | ![Mặt Trời Vỡ](./assets/demo-mat-troi-vo.png) |
| ![Hẻm Pha Lê](./assets/demo-hem-pha-le.png) | ![Đỉnh Cực Quang](./assets/demo-cuc-quang.png) |

| Showcase | Leo Mây |
|---|---|
| ![Showcase](./assets/demo-phim.png) | ![Leo Mây](./assets/demo-leo-may.png) |

Vẽ hoàn toàn bằng ký tự trong terminal:

![Hiện bằng ký tự trong terminal](./assets/demo-ky-tu.png)

**[Tải game demo](https://github.com/KinhLupNe/EngineGame3D/releases/tag/demo-v1.0)**

## 🚀 Tính năng và tiến độ

✅ là đã chạy được, ⬜ là chưa làm.

### Đồ họa

- ✅ **Pipeline rasterization viết tay trên CPU**
  - Đổi đỉnh, cắt xén, tô tam giác, depth buffer, dán ảnh đúng phối cảnh, mipmap.
- ✅ **Ánh sáng và bóng đổ**
  - Mặt trời, đèn tròn, đèn rọi, bóng đổ, ánh sáng hắt, góc khuất, sương mù, ngày đêm.
- ✅ **Vật liệu**
  - Bề mặt nhám, kim loại, kính, nước, gương phẳng và gương cầu lồi lõm.
- ✅ **Hạt và vết dán**
  - Khói, lửa, tia lửa, bụi, vết đạn.
- ✅ **Normal map**
  - Mặt phẳng nhìn vẫn thấy gồ ghề mà không phải thêm tam giác.
- ✅ **Bloom và tự chỉnh độ sáng**
  - Đèn tỏa quầng, mắt quen dần khi đi từ chỗ tối ra chỗ sáng.
- ✅ **Giữ lại bóng của vật đứng yên**
  - Cả khu rừng chỉ vẽ bóng một lần, camera đi thì vẽ thêm phần mới lộ ra.
- ✅ **Trời có mây, núi xa, sương thung lũng**
  - Mây trôi có viền nắng, lá cây cho nắng lọt qua, chỉnh màu cả hình.
- ✅ **Đất, đá, cây, cỏ dựng bằng công thức**
  - Khe đá nhiều lớp, núi tuyết, đồng cỏ lay theo gió.
- ⬜ **LOD và loại vật bị che**
  - Vật ở xa dùng lưới thưa hơn, vật khuất sau tường thì khỏi vẽ, để làm được màn chơi lớn.

### Path tracing

- ✅ **Dò tia bằng card màn hình, ngay lúc đang chơi**
  - Viết bằng Direct3D 11 nên không bắt buộc card NVIDIA.
- ✅ **Khử nhiễu**
  - Dồn kết quả các khung trước, chỉ làm mịn bóng mềm và ánh sáng hắt, nên gương và kính vẫn nét.
- ✅ **Chế độ chụp ảnh**
  - Đứng hình rồi dồn tia cho tới khi sạch nhiễu, có xóa phông theo ống kính.
- ⬜ **Bóng cho mọi ngọn đèn (ReSTIR)**
  - Hiện mỗi điểm chỉ dò bóng cho mặt trời và ngọn đèn mạnh nhất.
- ⬜ **Lưới điểm đo ánh sáng hắt (DDGI)**
  - Ánh sáng dội nhiều lần mà không tốn thêm nhiều tia.
- ⬜ **BVH nén, nhiều nhánh**
  - Tia tìm vật nhanh hơn, để dành cho cảnh nhiều tam giác.
- ⬜ **Khói và mây dò tia thật**
  - Ánh sáng xuyên qua và tán ra trong khói.

### Terminal

- ✅ **Vẽ hoàn toàn bằng ký tự**
  - Mỗi chất liệu một bộ chữ riêng, độ sáng quyết định chữ nhiều hay ít mực.
- ✅ **Tô kín màu và bốn mức độ phân giải**
  - Từ 160x90 tới 464x260, đổi ngay lúc chơi.
- ✅ **Chữ tách mảng rõ**
  - Viền tối quanh vật đứng trước, tăng tương phản từng vùng, cảnh nhiều sương vẫn đọc được.
- ⬜ **Chữ bám theo đường viền**
  - Cạnh nghiêng thì chọn chữ nghiêng như `/` và `\`, để hình rõ nét hơn ở độ phân giải thấp.
- ⬜ **Ảnh thật trong terminal (Sixel)**
  - Dùng cho terminal nào có hỗ trợ.
- ⬜ **Chạy trên Linux và macOS**
  - Hiện chỉ có Windows.

### Vật lý, nhân vật, âm thanh

- ✅ **Vật lý bằng Jolt**
  - Vật cứng, khớp nối, vùng cảm ứng, nhóm va chạm, nước nổi chìm, nhân vật đi và nhảy.
- ✅ **Nhân vật có xương**
  - Đọc file glTF, trộn động tác, vừa chạy vừa chém, gắn đồ vào tay.
- ✅ **Âm thanh**
  - Tiếng theo vị trí trong không gian, nhạc nền, chỉnh âm lượng theo nhóm.
- ⬜ **Vải và vật mềm**
  - Cờ bay, áo choàng, quả bóng bẹp khi rơi.
- ⬜ **Chân bám mặt đất (IK)**
  - Đứng trên bậc thang hay dốc thì bàn chân đặt đúng chỗ.
- ⬜ **Hạt va chạm với cảnh**
  - Tia lửa nảy trên sàn thay vì xuyên qua.
- ⬜ **Tiếng vang và tiếng bị tường che**
  - Trong hang nghe khác ngoài trời.

### Công cụ làm game

- ✅ **Cửa sổ biên tập**
  - Đặt vật, chỉnh vật liệu, chỉnh đèn khi game đang chạy, có hoàn tác.
- ✅ **Tự nạp lại file**
  - Sửa ảnh, mô hình, âm thanh, vật liệu là game đổi theo ngay.
- ✅ **Ghi và phát lại lượt chơi**
  - Phát lại y hệt từng bước, để quay cùng một cảnh ở nhiều kiểu hình.
- ✅ **Lưu ván, nhật ký, báo lỗi và đóng gói**
  - Một lệnh ra file zip, giải nén là chơi.
- ⬜ **Dựng đoạn phim cắt cảnh**
  - Đặt đường bay của camera và động tác nhân vật theo thời gian.
- ⬜ **Nạp màn ngầm**
  - Chuyển màn không phải dừng lại chờ.
- ⬜ **Tự build và chạy bài thử trên GitHub**
  - Mỗi lần đẩy code lên là biết ngay có hỏng gì không.

### Cảnh mẫu đi kèm

- ✅ **physics_demo**: cảnh thử vật lý, bắn bóng, bắn thùng.
- ✅ **studio**: phòng dựng màn chơi, mở sẵn cửa sổ biên tập, cũng là khung mẫu cho game mới.
- ✅ **hust_goc**: dựng lại cảnh đầu tiên của engine, tháng 8/2025.

Các game (Showcase, Leo Mây, Lướt Sáng, Mặt Trời Vỡ) nằm ở [nhánh games](https://github.com/KinhLupNe/EngineGame3D/tree/games).

## 📖 Hai dự án gốc, tôi code tay

**1. Engine 3D trên terminal (2025).** Tự chứng minh công thức rồi tự viết pipeline rasterization từ đầu. [Code gốc](https://github.com/KinhLupNe/EngineGame3D/tree/c6f976a)

![Phiên bản đầu tiên](./assets/demo.jpg)

https://github.com/user-attachments/assets/3aa335b5-0aa1-4bc7-b1d4-7adcd95303ec

**2. Path tracing bằng CUDA (2026).** Dò tia realtime trên GPU, viết theo loạt *Ray Tracing in One Weekend*. [Code gốc](https://github.com/KinhLupNe/Path-tracing-Render-CUDA)

Từ 12/2026, hai dự án này được ghép lại và phát triển tiếp thành engine game bằng AI (Claude), theo yêu cầu của tôi.

## 🧩 Kiến trúc và pipeline

![Kiến trúc](https://github.com/user-attachments/assets/edbf6529-2360-49b4-bc6d-6f5ba19ba53c)

- **Vẽ thường (CPU):** đổi đỉnh, cắt xén, tô tam giác, chiếu sáng, in ra ký tự.
- **Path tracing (GPU):** dò tia bằng Direct3D 11, kèm khử nhiễu.
- **Vật lý:** [Jolt Physics](https://github.com/jrouwe/JoltPhysics).

## ⚙️ Cài đặt

Cần Windows 10 trở lên, Visual Studio có bộ C++ (kèm CMake và Ninja), và mạng cho lần build đầu.

```bash
git clone https://github.com/KinhLupNe/EngineGame3D.git
cd EngineGame3D
.\build.cmd
```

File chạy nằm ở `out\build\x64-release\games`.

## 🎮 Phím tắt

| Phím | Việc |
|---|---|
| `W A S D`, chuột, `dấu cách` | đi, nhìn quanh, nhảy |
| `F1` | đổi giữa ký tự và tô kín màu |
| `F2` | tăng độ phân giải |
| `F6` | bật tắt path tracing |
| `F4` | chế độ chụp ảnh |
| `F12` | cửa sổ biên tập |

## 🛠 Làm game trên engine này

Engine làm ra là để làm game, và từ đây tôi sẽ phát triển các game của mình trên chính nó.

Mỗi game là một file `main.cpp` với hai hàm: `start` dựng cảnh, `update` chạy 60 lần mỗi giây. Cửa sổ, terminal, phím chuột và nhịp thời gian đã có engine lo. Code mẫu và cách dùng từng phần: xem [HUONG-DAN.md](./HUONG-DAN.md).

## 📚 Tham khảo và giấy phép

MIT License. Phần mềm của bên khác, các bài báo đã đọc và mình học được gì từ đó: xem [THIRD_PARTY.md](./THIRD_PARTY.md).
