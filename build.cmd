@echo off
rem build.cmd        : bản Release, chạy nhanh
rem build.cmd debug  : bản Debug, chậm hơn nhiều, chỉ dùng khi cần dò lỗi
rem build.cmd test   : build rồi chạy các bài thử của engine
rem build.cmd pack hust : đóng gói game hust vào out\pack để gửi cho người khác
chcp 65001 >nul
setlocal
cd /d "%~dp0"
set PRESET=x64-release
if /i "%~1"=="debug" set PRESET=x64-debug

rem Tìm Visual Studio nếu chưa mở sẵn môi trường biên dịch
where cl >nul 2>&1
if not errorlevel 1 goto BUILD
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto NOVS
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINST=%%~I"
if not defined VSINST goto NOVS
call "%VSINST%\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul || goto ERR

:BUILD
cmake --preset %PRESET% || goto ERR
if /i "%~1"=="pack" (
  if "%~2"=="" (
    echo Thiếu tên game, ví dụ: build.cmd pack physics_demo
    exit /b 1
  )
  cmake --build out\build\%PRESET% --target "%~2" || goto ERR
  cmake -DNAME="%~2" -DROOT="%CD:\=/%" -DBUILD="%CD:\=/%/out/build/%PRESET%" -P cmake\pack.cmake || goto ERR
  exit /b 0
)
cmake --build out\build\%PRESET% || goto ERR
if /i "%~1"=="test" (
  out\build\%PRESET%\engine_tests.exe || exit /b 1
  out\build\%PRESET%\feature_tests.exe || exit /b 1
  out\build\%PRESET%\world_tests.exe || exit /b 1
  rem chạy thật từng game một giây, không mở cửa sổ, không đụng vào ván lưu của mình
  set "ENGINE_SAVE_FOLDER=%TEMP%\enginegame3d_smoke"
  for %%G in (hust hust_goc physics_demo studio showcase leo_may mat_troi_vo luot_sang) do (
    out\build\%PRESET%\games\%%G\%%G_terminal.exe --headless --mute --play --frames=60 || (
      echo [HỎNG]  chạy thử game %%G, xem %TEMP%\enginegame3d_smoke
      exit /b 1
    )
    echo [ok]    chạy thử game %%G
  )
  rem Leo Mây có máy tự chơi: sửa đường hay sửa nhân vật mà không tới đích được nữa thì biết ngay
  out\build\%PRESET%\games\leo_may\leo_may_terminal.exe --headless --mute --size=160x90 --may=30 --frames=2500 || (
    echo [HỎNG]  máy tự chơi Leo Mây không tới được đích, xem %TEMP%\enginegame3d_smoke
    exit /b 1
  )
  echo [ok]    máy tự chơi Leo Mây tới đích
  rem Mặt Trời Vỡ cũng vậy: đánh hết quái, mở cổng, hạ trùm, nhặt mảnh
  out\build\%PRESET%\games\mat_troi_vo\mat_troi_vo_terminal.exe --headless --mute --size=160x90 --may=30 --frames=2500 || (
    echo [HỎNG]  máy tự chơi Mặt Trời Vỡ không qua được vùng 1, xem %TEMP%\enginegame3d_smoke
    exit /b 1
  )
  echo [ok]    máy tự chơi Mặt Trời Vỡ qua được vùng 1
  rem Lướt Sáng: máy đua hết bốn giải, mười bảy chặng, qua đủ tám đường
  out\build\%PRESET%\games\luot_sang\luot_sang_terminal.exe --headless --mute --every-step --size=160x90 --may=40 --frames=20000 || (
    echo [HỎNG]  máy tự đua Lướt Sáng không qua được bốn giải, xem %TEMP%\enginegame3d_smoke
    exit /b 1
  )
  echo [ok]    máy tự đua Lướt Sáng qua cả bốn giải
  rem Ghi một lượt rồi phát lại ở cỡ hình và nhịp vẽ khác: từng vật, từng quả cầu phải nằm đúng chỗ cũ ở mọi nhịp
  rem viết thẳng thư mục tạm ra: biến vừa đặt trong khối lệnh này thì tới đây vẫn còn rỗng
  del /q "%TEMP%\enginegame3d_smoke\ghi\luot*.txt" 2>nul
  out\build\%PRESET%\games\leo_may\leo_may_terminal.exe --headless --mute --size=160x90 --may=1 --frames=400 "--record=%TEMP%\enginegame3d_smoke\ghi\luot.txt" || exit /b 1
  out\build\%PRESET%\games\leo_may\leo_may_terminal.exe --headless --mute --size=240x134 --every-step "--replay=%TEMP%\enginegame3d_smoke\ghi\luot.txt" || (
    echo [HỎNG]  phát lại lượt chơi Leo Mây không khớp lúc ghi
    exit /b 1
  )
  echo [ok]    phát lại lượt chơi khớp lúc ghi
  exit /b 0
)
echo.
echo Đã build xong. Chạy:
for %%G in (hust hust_goc physics_demo leo_may showcase) do (
  echo   out\build\%PRESET%\games\%%G\%%G_terminal.exe   trong terminal
  echo   out\build\%PRESET%\games\%%G\%%G_do_hoa.exe     trong cửa sổ đồ họa
)
exit /b 0

:NOVS
echo Không tìm thấy Visual Studio có bộ biên dịch C++.
exit /b 1

:ERR
echo Build bị lỗi.
exit /b 1
