/**
 * @file WindowDisplay.h
 * @brief Cửa sổ Windows, phóng to khung hình thành các điểm ảnh vuông sắc nét
 */
#ifndef WINDOW_DISPLAY_H
#define WINDOW_DISPLAY_H
#include "engine/platform/Display.h"
#include <memory>
#include <string>

class WindowDisplay : public Display {
private:
  struct Impl; // giấu windows.h, để file nào dùng cửa sổ cũng không bị dính macro
  std::unique_ptr<Impl> impl;

public:
  // width, height: kích thước khung hình, cửa sổ tự chọn mức phóng to vừa màn hình
  WindowDisplay(const std::wstring &title, int width, int height);

  ~WindowDisplay() override;

  void show(const FrameBuffer &frame) override;

  void poll(Input &input) override;

  bool hasMouse() const override;

  void releaseMouse() override;

  void waitForClick() override;

  bool isOpen() const override;

  void setTitle(const std::wstring &title) override;
};

// hộp báo lỗi, vì terminal riêng của game đóng ngay khi thoát, không kịp đọc
void showError(const std::wstring &title, const std::string &message);
#endif
