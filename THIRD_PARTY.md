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
- Khử nhiễu dùng lại khung trước và làm mịn theo bề mặt (SVGF): https://cg.ivd.kit.edu/publications/2017/svgf/svgf_preprint.pdf
- Path tracing lúc chơi, bỏ ánh sáng cũ khi cảnh động đậy: https://developer.nvidia.com/blog/path-tracing-quake-ii
- Đối chiếu cả engine: Jason Gregory, Game Engine Architecture, bản 4; Hughes và các tác giả khác, Computer Graphics: Principles and Practice, bản 3
