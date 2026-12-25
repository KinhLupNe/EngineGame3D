# Phần mềm của bên khác

## Jolt Physics 5.7.0

Hệ thống vật lý. Mã nguồn: https://github.com/jrouwe/JoltPhysics

```
Copyright 2021 Jorrit Rouwe

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## cgltf 1.15

Đọc file mô hình glTF, nằm ở `third_party/cgltf`. Mã nguồn: https://github.com/jkuhlmann/cgltf

```
Copyright (c) 2018-2021 Johannes Kuhlmann

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## stb_truetype 1.28

Vẽ chữ từ file phông, nằm ở `third_party/stb`. Tác giả Sean Barrett, public domain hoặc MIT, xem `third_party/stb/LICENSE`. Mã nguồn: https://github.com/nothings/stb

## miniaudio 0.11.26

Phát âm thanh, nằm ở `third_party/miniaudio`. Tác giả David Reid, public domain hoặc MIT No Attribution, xem `third_party/miniaudio/LICENSE`. Mã nguồn: https://github.com/mackron/miniaudio

## Dear ImGui 1.93.1 (bản docking)

Giao diện của cửa sổ biên tập, nằm ở `third_party/imgui`. Tác giả Omar Cornut, giấy phép MIT, xem `third_party/imgui/LICENSE.txt`. Mã nguồn: https://github.com/ocornut/imgui

## ImGuizmo

Mũi tên để kéo, xoay vật, nằm ở `third_party/imguizmo`. Tác giả Cedric Guillemet, giấy phép MIT, xem `third_party/imguizmo/LICENSE`. Mã nguồn: https://github.com/CedricGuillemet/ImGuizmo, bản 5b473bc

## KayKit: Adventurers Character Pack 1.0

Nhân vật hiệp sĩ và các động tác, `games/physics_demo/assets/knight.glb`. Tác giả Kay Lousberg, www.kaylousberg.com. Giấy phép CC0 1.0, dùng tự do kể cả bán: http://creativecommons.org/publicdomain/zero/1.0/

Lấy từ https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0

## KayKit: Skeletons 1.0 và Dungeon Remastered 1.0

Quái xương, vũ khí của chúng, và các mảnh tàn tích trong `games/mat_troi_vo/assets`. Tác giả Kay Lousberg, www.kaylousberg.com. Giấy phép CC0 1.0: http://creativecommons.org/publicdomain/zero/1.0/

Lấy từ https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Skeletons-1.0 và https://github.com/KayKit-Game-Assets/KayKit-Dungeon-Remastered-1.0. Các file nhân vật đã bỏ bớt động tác không dùng cho nhẹ, hình giữ nguyên.

## Windows Terminal (OpenConsole)

Console vẽ chữ bằng GPU, `OpenConsole.exe` trong thư mục `gpu-console` của bản đóng gói. Không nằm trong mã nguồn, `build.cmd pack` chép từ Windows Terminal trên máy. Tác giả Microsoft, giấy phép MIT, xem `third_party/windows-terminal/LICENSE`. Mã nguồn: https://github.com/microsoft/terminal. Microsoft cũng phát hành nó để đóng kèm phần mềm khác: https://www.nuget.org/packages/Microsoft.Windows.Console.ConPTY

## Tài liệu tham khảo

- Cách kéo lưới theo xương: https://github.khronos.org/glTF-Tutorials/gltfTutorial/gltfTutorial_020_Skins.html
- Hoạt cảnh trong glTF: https://lisyarus.github.io/blog/posts/gltf-animation.html
- Path tracing: https://github.com/KinhLupNe/Path-tracing-Render-CUDA
- Cây hộp bao để dò tia nhanh: https://github.com/jbikker/bvh_article
- Bắn thẳng về phía đèn: https://pbr-book.org/4ed/Light_Transport_I_Surface_Reflection/A_Better_Path_Tracer
- Bố cục cửa sổ biên tập theo Godot: https://docs.godotengine.org/en/stable/getting_started/introduction/first_look_at_the_editor.html
- Tên file có dấu, để mọi hàm Windows hiểu UTF-8: https://learn.microsoft.com/en-us/windows/apps/design/globalizing/use-utf8-code-page
- Màu và vật liệu trong file glTF: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
- Lấy một ô trong ảnh ghép: https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_texture_transform
- Dọn tài nguyên khi sang màn: https://docs.unity3d.com/ScriptReference/Resources.UnloadUnusedAssets.html
- Đưa game sang máy khác: https://learn.microsoft.com/en-us/cpp/windows/deployment-in-visual-cpp
- Ghi lại lúc sập: https://learn.microsoft.com/en-us/windows/win32/dxtecharts/crash-dump-analysis
- Vẽ hình bằng ký tự, chọn chữ theo lượng mực và màu theo lượng sáng thật: https://hpjansson.org/chafa/ và https://isene.org/2026/07/Pictures-Out-Of-Text.html
- Đối chiếu cả engine: Jason Gregory, Game Engine Architecture, bản 4; Hughes và các tác giả khác, Computer Graphics: Principles and Practice, bản 3

## Bài báo và ý tưởng cho phần dò tia

Engine mượn ý tưởng chứ không chép mã. Trước khi sửa, bật path tracing lên trông xấu hơn lúc tắt: gương và thủy tinh nhòe, vệt đèn trên sàn biến mất, hình lấm tấm.

Trái là trước khi sửa, phải là sau khi sửa, cùng một chỗ trong game Leo Mây:

![Trước và sau khi sửa path tracing](./assets/path-tracing-truoc-sau.png)

### 1. Đèn nhiều mà không nhiễu

[Combining Analytic Direct Illumination and Stochastic Shadows](https://research.nvidia.com/publication/2018-05_Combining-Analytic-Direct), Heitz, Hill, McGuire, 2018

Bộ ba Heitz – Hill – McGuire toàn mấy ông chuyên săn những mánh toán ngắn mà hiệu quả thực chiến cực cao (Eric Heitz cũng là người làm ra chính kỹ thuật LTC dùng làm nền trong bài này).

- **Mình vướng:** cảnh có mấy chục ngọn đèn, mỗi tia chỉ kịp hỏi một ngọn chọn ngẫu nhiên. Chọn trượt nhiều nên hình lấm tấm, làm mịn xong thì chỗ được đèn rọi nhạt và loang lổ.
- **Ý của họ:** ánh sáng khi chưa kể bóng thì tính thẳng bằng công thức, không có gì ngẫu nhiên. Chỉ phần bóng mới phải bắn tia, và chỉ phần bóng mới cần làm mịn.
- **Họ được:** mặt sáng sạch nhiễu, hoa văn giữ nguyên nét. Làm mịn mạnh tay thì cũng chỉ nhòe bóng.
- **Mình được:** ánh đèn màu đều và rực, hình hết lấm tấm, không phải bỏ bớt ngọn đèn nào.
- **Khác bài gốc:** mình chỉ hỏi bóng cho mặt trời và ngọn đèn mạnh nhất tại từng điểm, các đèn còn lại không có bóng. Họ nhân ánh sáng với tỉ lệ bóng, mình thì cộng.

### 2. Gương và thủy tinh nét

[Rendering Perfect Reflections and Refractions in Path-Traced Games](https://developer.nvidia.com/blog/rendering-perfect-reflections-and-refractions-in-path-traced-games), NVIDIA, 2020, dùng trong Quake II RTX

- **Mình vướng:** bước làm mịn coi mặt gương như mặt tường, nên trộn luôn hình trong gương thành một vũng mờ.
- **Ý của họ:** gặp gương thì đi tiếp tới vật được soi, rồi coi chính vật đó là thứ đang nhìn thấy.
- **Họ được:** hình trong gương và sau lớp kính được khử nhiễu tử tế như cảnh nhìn trực tiếp, gần như không tốn thêm.
- **Mình được:** gương phẳng, gương lồi lõm, cầu vàng, cầu thủy tinh đều nét, soi được cả gương trong gương.
- **Khác bài gốc:** gặp thủy tinh, họ chia điểm ảnh ra, nửa đi nhánh dội lại, nửa đi nhánh xuyên qua. Mình đi cả hai nhánh ở mỗi điểm ảnh.

### 3. Chỉ làm mịn chỗ cần

[Spatiotemporal Variance-Guided Filtering, SVGF](https://cg.ivd.kit.edu/publications/2017/svgf/svgf_preprint.pdf), Schied và các tác giả khác, 2017

- **Mình vướng:** mỗi khung hình chỉ kịp bắn vài tia mỗi điểm ảnh, để nguyên thì đầy hạt.
- **Ý của họ:** dồn kết quả của các khung trước, đo xem chỗ nào còn nhiễu rồi mới làm mịn mạnh ở đó, và tách màu bề mặt ra trước để không nhòe hoa văn.
- **Họ được:** từ một tia mỗi điểm ảnh vẫn ra hình mượt, ít nhấp nháy hơn hẳn các cách trước đó, chạy kịp thời gian thực.
- **Mình được:** bóng mềm và ánh sáng hắt mịn, vân gạch, vân gỗ vẫn rõ.
- **Khác bài gốc:** phần đèn và gương đã sạch sẵn nhờ hai bài trên, nên mình chỉ làm mịn bóng mềm và ánh sáng hắt.

### 4. Bóng không kéo vệt

[Path Tracing for Quake II](https://developer.nvidia.com/blog/path-tracing-quake-ii), Schied, NVIDIA, 2019

- **Mình vướng:** dồn khung cũ thì khi vật chạy, bóng cũ còn đọng lại phía sau.
- **Ý của họ:** chỗ nào ánh sáng vừa đổi thì bỏ bớt phần cũ ở đúng chỗ đó.
- **Họ được:** Quake II chơi được bằng path tracing, bóng bám sát vật.
- **Mình được:** bóng đi theo nhân vật và mấy quả cầu lăn, không để lại vệt.
- **Khác bài gốc:** họ dò lại vài điểm của khung trước để biết chỗ nào đổi. Mình làm đơn giản hơn: ánh sáng cũ mà lệch quá xa các điểm xung quanh thì kéo về.

### 5. Mới mượn một nhận xét

[Dynamic Diffuse Global Illumination, DDGI](https://research.nvidia.com/publication/2019-05_dynamic-diffuse-global-illumination-ray-traced-irradiance-fields), Majercik và các tác giả khác, 2019

- **Ý của họ:** đặt một lưới điểm đo ánh sáng hắt trong cảnh rồi cập nhật dần, dùng được cả khi vật và đèn đều động đậy.
- **Mình dùng tới đâu:** path tracing của mình không có lưới này. Chỉ mượn ý ánh sáng hắt vốn mềm nên không cần tính cho mọi điểm ảnh: card đuối thì chỉ dò một nửa hay một phần tư số điểm, phần còn lại mượn của điểm bên cạnh.

### 6. Đã đọc, chưa làm

[Efficient Incoherent Ray Traversal on GPUs Through Compressed Wide BVHs](https://research.nvidia.com/publication/2017-07_efficient-incoherent-ray-traversal-gpus-through-compressed-wide-bvhs), Ylitie, Karras, Laine, 2017

- **Ý của họ:** nén gọn cấu trúc tìm vật để tia đi nhanh hơn. Họ đạt gần gấp đôi tốc độ.
- **Mình:** để dành khi cần nhanh hơn nữa.

### 7. Bóng nắng của cả khu rừng

[CSM Scrolling](https://advances.realtimerendering.com/s2012/insomniac/Acton-CSM_Scrolling(Siggraph2012).pdf), Mike Acton, Insomniac Games, SIGGRAPH 2012

- **Mình vướng:** rừng có cả trăm cây, mỗi khung hình lại vẽ bóng của từng chiếc lá, nên game giật.
- **Ý của họ:** cây đứng yên thì bóng cũng đứng yên. Vẽ một lần rồi giữ lại, camera đi thì cho nó trượt theo, chỉ vẽ thêm dải vừa lộ ra ở mép. Vật đang động đậy thì vẽ riêng, đè lên sau.
- **Mình được:** cảnh rừng chạy mượt, bóng vẫn y như vẽ lại từ đầu.
- **Khác bài gốc:** mình không bắt game khai vật nào đứng yên, engine tự để ý. Vật bị dời hay gỡ đi thì chỉ xóa và vẽ lại đúng chỗ đó.

### 8. Cỏ, cây, núi, mây

- **Cỏ:** mọc theo cụm, mỗi cụm chung một dáng, gốc sẫm ngọn sáng, theo [Procedural Grass in Ghost of Tsushima](https://gdcvault.com/play/1027214), Eric Wohllaib, GDC 2021 (mình đọc bài tóm tắt, chưa xem bài nói gốc).
- **Tán lá:** nhiều tấm nhỏ mà ăn sáng như một khối tròn, theo cách của game Airborn kể ở [simonschreibt.de](https://simonschreibt.de/?p=45).
- **Núi:** bẻ cong nhiễu và bào mòn theo độ dốc, theo Inigo Quilez, [Domain Warping](https://iquilezles.org/articles/warp) và [More Noise](https://iquilezles.org/articles/morenoise).
- **Mây:** nhìn ngược về mặt trời xem phải xuyên bao nhiêu mây, viền sáng quanh cụm mây, ý từ [mây của Horizon Zero Dawn](https://www.advances.realtimerendering.com/s2015/The%20Real-time%20Volumetric%20Cloudscapes%20of%20Horizon%20-%20Zero%20Dawn%20-%20ARTR.pdf). Mình chỉ làm một lớp phẳng tính sẵn, nhẹ hơn nhiều.

Đường đua của Lướt Sáng: đối thủ được cân theo tay nghề và chỗ nên đứng, như Black Rock kể về game Pure trong [The Pure Advantage](https://gamedeveloper.com/design/the-pure-advantage-advanced-racing-game-ai).

Quầng sáng quanh chỗ chói dùng cách thu nhỏ rồi phóng dần lên của Jorge Jimenez, Call of Duty: Advanced Warfare, SIGGRAPH 2014.

### Phần tự tìm ra, không nhờ bài báo nào

Cú khựng lúc chơi là lỗi của chính engine. Vật nằm chồng một chỗ rồi nhảy đi xa làm cấu trúc tìm vật phình ra khắp màn, tia nào cũng chậm theo. Giờ vật nào đi xa thì tách riêng ra, và engine không còn dừng cả khung hình để dựng lại cấu trúc đó nữa.

Vệt đèn quét trên sàn đêm (hàng dưới của ảnh) mất là do lỗi của game: quả cầu gương nhấp nhô nên có lúc nuốt luôn ngọn đèn treo dưới nó. Giờ đèn đi theo quả cầu.
