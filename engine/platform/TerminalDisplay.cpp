#include "engine/platform/TerminalDisplay.h"
#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

// ---------------------------- TerminalEncoder ----------------------------

static const std::string RAMP = ".,:;+*omM@";

// màu gốc của điểm trước khi bị tối đi, vì ký tự đã thể hiện độ sáng rồi
static Color fullBright(const Pixel &pixel) {
  const auto restore = [&](uint8_t channel) {
    return static_cast<uint8_t>(std::min(255, channel * 255 / pixel.light));
  };
  return {restore(pixel.r), restore(pixel.g), restore(pixel.b)};
}

TerminalEncoder::Cell TerminalEncoder::cellAt(const FrameBuffer &frame, int column, int row,
                                              int usedColumns, int usedRows) const {
  // lấy điểm nằm giữa vùng mà mỗi phần của ô phủ lên
  const auto sample = [&](int part, int parts) -> const Pixel & {
    const int x = (2 * column + 1) * frame.getWidth() / (2 * usedColumns);
    const int y = (2 * (row * parts + part) + 1) * frame.getHeight() / (2 * usedRows * parts);
    return frame.at(x, frame.getHeight() - 1 - y);
  };

  Cell cell;
  if (mode == TerminalMode::ASCII) {
    const Pixel &pixel = sample(0, 1);
    if (pixel.light > 0) {
      cell.glyph = RAMP[pixel.light * RAMP.size() / 256];
      cell.front = fullBright(pixel);
    }
  } else {
    cell.back = sample(1, 2).color();
    const Color top = sample(0, 2).color();
    if (top != cell.back) {
      cell.glyph = '^';
      cell.front = top;
    }
  }
  return cell;
}

static void appendColor(std::string &out, const char *kind, const Color &color) {
  out += kind;
  out += std::to_string(color.r) + ';' + std::to_string(color.g) + ';' +
         std::to_string(color.b) + 'm';
}

std::string TerminalEncoder::encode(const FrameBuffer &frame, int columns, int rows,
                                    TerminalMode mode) {
  std::string out;
  const bool restart = columns != this->columns || rows != this->rows ||
                       mode != this->mode || cells.empty();
  if (restart) {
    this->columns = columns;
    this->rows = rows;
    this->mode = mode;
    cells.assign(static_cast<size_t>(columns) * rows, Cell{});
    out += "\x1b[0m\x1b[2J";
  }

  // ô chữ cao gấp đôi rộng, nên một ô ứng với 1 x 2 điểm vuông
  const float scale = std::min(static_cast<float>(columns) / frame.getWidth(),
                               2.0f * rows / frame.getHeight());
  const int usedColumns = std::clamp(static_cast<int>(frame.getWidth() * scale + 0.5f), 1, columns);
  const int usedRows = std::clamp(static_cast<int>(frame.getHeight() * scale / 2 + 0.5f), 1, rows);
  const int left = (columns - usedColumns) / 2, top = (rows - usedRows) / 2;

  bool hasFront = false, hasBack = false;
  Color front, back;
  for (int row = 0; row < usedRows; row++) {
    int cursor = -1; // con trỏ đang đứng ở cột nào của dòng này
    for (int column = 0; column < usedColumns; column++) {
      const Cell cell = cellAt(frame, column, row, usedColumns, usedRows);
      Cell &old = cells[static_cast<size_t>(row) * columns + column];
      if (cell == old && !restart)
        continue;
      old = cell;
      if (cursor != column)
        out += "\x1b[" + std::to_string(top + row + 1) + ';' +
               std::to_string(left + column + 1) + 'H';
      cursor = column + 1;

      if (mode == TerminalMode::COLOR && (!hasBack || back != cell.back)) {
        appendColor(out, "\x1b[48;2;", cell.back);
        back = cell.back;
        hasBack = true;
      }
      if (cell.glyph != ' ' && (!hasFront || front != cell.front)) {
        appendColor(out, "\x1b[38;2;", cell.front);
        front = cell.front;
        hasFront = true;
      }
      if (mode == TerminalMode::COLOR && cell.glyph == '^')
        out += "\xe2\x96\x80"; // ký tự nửa ô trên, U+2580
      else
        out += cell.glyph;
    }
  }
  if (!out.empty())
    out += "\x1b[0m";
  return out;
}

// ---------------------------- TerminalDisplay ----------------------------

static DWORD originalMode = 0;
static DWORD originalInputMode = 0;
static UINT originalCodePage = 0;

static void send(const std::string &text) {
  DWORD written;
  WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text.data(), static_cast<DWORD>(text.size()),
            &written, nullptr);
}

// trả terminal về như trước khi chơi, kể cả khi thoát bằng Ctrl+C
static void restoreTerminal() {
  send("\x1b[0m\x1b[?25h\x1b[?1049l");
  if (originalMode)
    SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), originalMode);
  if (originalInputMode)
    SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), originalInputMode);
  if (originalCodePage)
    SetConsoleOutputCP(originalCodePage);
}

static BOOL WINAPI onConsoleClose(DWORD) {
  restoreTerminal();
  return FALSE; // để Windows đóng chương trình như bình thường
}

TerminalDisplay::TerminalDisplay(TerminalMode mode) : mode(mode) {
  HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
  if (GetConsoleMode(output, &originalMode))
    SetConsoleMode(output, originalMode | ENABLE_PROCESSED_OUTPUT |
                               ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  // nhận cả lúc nhấn lẫn lúc nhả phím, và chuột. Tắt chế độ bôi đen chữ bằng chuột
  // vì nó làm game đứng hình. Giữ PROCESSED_INPUT để Ctrl+C vẫn thoát được.
  HANDLE keyboard = GetStdHandle(STD_INPUT_HANDLE);
  if (GetConsoleMode(keyboard, &originalInputMode))
    SetConsoleMode(keyboard, ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT |
                                 ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT);
  originalCodePage = GetConsoleOutputCP();
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCtrlHandler(onConsoleClose, TRUE);
  send("\x1b[?1049h\x1b[?25l"); // màn hình phụ, giấu con trỏ
}

TerminalDisplay::~TerminalDisplay() {
  SetConsoleCtrlHandler(onConsoleClose, FALSE);
  restoreTerminal();
}

void TerminalDisplay::show(const FrameBuffer &frame) {
  int columns = 160, rows = 45; // khi in ra file, không hỏi được kích thước
  CONSOLE_SCREEN_BUFFER_INFO info;
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
    columns = info.srWindow.Right - info.srWindow.Left + 1;
    rows = info.srWindow.Bottom - info.srWindow.Top + 1;
  }
  send(encoder.encode(frame, columns, rows, mode));
}

void TerminalDisplay::poll(Input &input) {
  HANDLE keyboard = GetStdHandle(STD_INPUT_HANDLE);
  DWORD waiting = 0;
  while (GetNumberOfConsoleInputEvents(keyboard, &waiting) && waiting > 0) {
    INPUT_RECORD records[64];
    DWORD count = 0;
    if (!ReadConsoleInputW(keyboard, records, 64, &count))
      break;
    for (DWORD i = 0; i < count; i++) {
      const INPUT_RECORD &record = records[i];
      if (record.EventType == KEY_EVENT) {
        const KEY_EVENT_RECORD &key = record.Event.KeyEvent;
        input.setKey(static_cast<uint8_t>(key.wVirtualKeyCode), key.bKeyDown);
      } else if (record.EventType == FOCUS_EVENT && !record.Event.FocusEvent.bSetFocus) {
        mouse.stop();
        input.releaseAll();
      } else if (record.EventType == MOUSE_EVENT) {
        const MOUSE_EVENT_RECORD &event = record.Event.MouseEvent;
        if (event.dwEventFlags == MOUSE_WHEELED) {
          input.turnWheel(static_cast<short>(HIWORD(event.dwButtonState)) / WHEEL_DELTA);
        } else if (mouse.isActive()) {
          input.setKey(Key::MouseLeft, event.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED);
          input.setKey(Key::MouseRight, event.dwButtonState & RIGHTMOST_BUTTON_PRESSED);
        } else if (event.dwEventFlags == 0 && event.dwButtonState == 0) {
          // giữ chuột từ lúc nhả nút, để cú bấm này không lọt vào game
          mouse.startHere();
        }
      }
    }
  }
  mouse.poll(input);
}

void TerminalDisplay::toggleMode() {
  mode = mode == TerminalMode::COLOR ? TerminalMode::ASCII : TerminalMode::COLOR;
}
