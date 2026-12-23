/**
 * @file TerminalDisplay.h
 * @brief Hiện khung hình trong terminal, bằng ô màu hoặc bằng ký tự
 */
#ifndef TERMINAL_DISPLAY_H
#define TERMINAL_DISPLAY_H
#include "engine/platform/Display.h"
#include "engine/platform/MouseCapture.h"
#include <string>
#include <vector>

enum class TerminalMode {
  COLOR, // mỗi ô chữ chứa hai điểm ảnh chồng nhau
  ASCII  // mỗi ô một ký tự, càng sáng càng đậm
};

// Đổi khung hình thành chuỗi gửi cho terminal. Nhớ khung trước để chỉ gửi ô có thay đổi.
class TerminalEncoder {
private:
  struct Cell {
    char glyph = ' '; // ' ' hoặc ký tự ASCII, '^' trong chế độ COLOR là nửa ô trên
    Color front;
    Color back;

    bool operator==(const Cell &) const = default;
  };

  int columns = 0;
  int rows = 0;
  TerminalMode mode = TerminalMode::COLOR;
  std::vector<Cell> cells;

  Cell cellAt(const FrameBuffer &frame, int column, int row, int usedColumns,
              int usedRows) const;

public:
  // khung hình tự co giãn cho vừa columns x rows ô, giữ đúng tỉ lệ
  std::string encode(const FrameBuffer &frame, int columns, int rows, TerminalMode mode);
};

class TerminalDisplay : public Display {
private:
  TerminalEncoder encoder;
  TerminalMode mode;
  MouseCapture mouse;

public:
  explicit TerminalDisplay(TerminalMode mode = TerminalMode::COLOR);

  ~TerminalDisplay() override;

  TerminalDisplay(const TerminalDisplay &) = delete;
  TerminalDisplay &operator=(const TerminalDisplay &) = delete;

  void show(const FrameBuffer &frame) override;

  void poll(Input &input) override;

  bool hasMouse() const override { return mouse.isActive(); }

  void releaseMouse() override { mouse.stop(); }

  void toggleMode();
};
#endif
