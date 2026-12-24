/**
 * @file TerminalDisplay.h
 * @brief Hiện khung hình trong terminal, bằng ô màu hoặc bằng ký tự
 */
#ifndef TERMINAL_DISPLAY_H
#define TERMINAL_DISPLAY_H
#include "engine/platform/CursorCover.h"
#include "engine/platform/Display.h"
#include "engine/platform/MouseCapture.h"
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class TerminalMode {
  COLOR, // mỗi ô chữ chứa hai điểm ảnh chồng nhau
  ASCII  // mỗi ô một ký tự, trên nền đen. Chất liệu chọn loại chữ, độ sáng chọn chữ nhiều hay ít mực
};

// Đổi khung hình thành chuỗi gửi cho terminal. Nhớ khung trước để chỉ gửi ô có thay đổi.
class TerminalEncoder {
private:
  struct Cell {
    char32_t glyph = ' '; // '^' trong chế độ COLOR là nửa ô trên
    Color front;
    Color back;

    bool operator==(const Cell &) const = default;
  };

  int columns = 0;
  int rows = 0;
  TerminalMode mode = TerminalMode::COLOR;
  std::vector<Cell> cells;

  std::vector<Cell> shownBars[2]; // dòng chữ trên và dưới hình đang hiện

  void writeBar(std::string &out, const FrameBuffer &frame, bool status, int row, int left, int usedColumns);

  // before: ký tự đang hiện ở ô này
  Cell cellAt(const FrameBuffer &frame, int column, int row, int usedColumns,
              int usedRows, char32_t before) const;

  static Cell inkCell(const Color &top, const Color &bottom, Matter topMatter, Matter bottomMatter, char32_t before);

public:
  // khung hình tự co giãn cho vừa columns x rows ô, giữ đúng tỉ lệ
  std::string encode(const FrameBuffer &frame, int columns, int rows, TerminalMode mode);
};

class TerminalDisplay : public Display {
private:
  std::atomic<TerminalMode> mode;
  std::atomic<float> pixelShape = 1;
  const bool ownConsole;

  // Terminal vẽ chậm, nên việc gửi hình chạy ở luồng riêng để game không phải chờ.
  // Game chỉ để lại khung mới nhất, khung cũ chưa kịp gửi thì bỏ.
  std::mutex mutex;
  std::condition_variable arrived;
  FrameBuffer pending;
  bool hasPending = false;
  bool stopping = false;
  std::thread sender;

  void sendFrames();

  MouseCapture mouse;
  CursorCover cover; // giấu con trỏ trong lúc giữ chuột
  bool autoCapture = true; // chỉ tự giữ chuột một lần lúc mới vào game
  void *host = nullptr;    // cửa sổ đang chứa terminal

  void captureMouse();

public:
  // Trong terminal do openOwnTerminal mở thì cửa sổ giữ nguyên một cỡ, còn cỡ chữ tự chỉnh theo
  // khung hình để mỗi điểm có đúng một chỗ.
  explicit TerminalDisplay(TerminalMode mode);

  ~TerminalDisplay() override;

  TerminalDisplay(const TerminalDisplay &) = delete;
  TerminalDisplay &operator=(const TerminalDisplay &) = delete;

  void show(const FrameBuffer &frame) override;

  void poll(Input &input) override;

  bool hasMouse() const override { return mouse.isActive(); }

  void waitForClick() override { autoCapture = false; }

  void releaseMouse() override { mouse.stop(); }

  void toggleMode();

  // Độ phân giải nào cũng in được chữ đọc được. Chỉ với terminal do openOwnTerminal mở, nó chừa sẵn chỗ.
  bool writesText() const { return ownConsole; }

  // đang vẽ bằng ký tự, nên khung hình cần kèm chất liệu
  bool showsLetters() const { return mode == TerminalMode::ASCII; }

  // Một điểm ảnh hiện ra rộng gấp mấy lần cao. Khác 1 thì camera phải bù lại, không thì hình tròn thành bầu dục.
  float getPixelShape() const { return pixelShape; }

  void setTitle(const std::wstring &title) override;
};

// Chạy lại chính chương trình này trong một terminal mới. Các terminal khác không cho
// chương trình đổi cỡ chữ nên hình sẽ thô. Trả về false nếu không mở được.
// Máy có Windows Terminal từ 1.24 thì dùng console đi kèm nó, vẽ chữ bằng GPU nên nhanh hơn
// console cũ của Windows nhiều lần.
bool openOwnTerminal(const std::wstring &arguments);
#endif
