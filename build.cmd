@echo off

rem build.cmd        : bản Release, chạy nhanh
rem build.cmd debug  : bản Debug, chậm hơn nhiều, chỉ dùng khi cần dò lỗi
set PRESET=x64-release
if /i "%1"=="debug" set PRESET=x64-debug

cd E:\IT\devGame3D\Engine3D


cmake --preset %PRESET%
if errorlevel 1 exit /b 1


cmake --build out\build\%PRESET%
if errorlevel 1 exit /b 1


cd E:\IT\devGame3D\Engine3D\out\build\%PRESET%

echo.
echo Đã build xong và đang ở:
echo %CD%
pause