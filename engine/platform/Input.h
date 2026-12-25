/**
 * @file Input.h
 * @brief Trạng thái bàn phím và chuột, cửa sổ và terminal cùng ghi vào, game chỉ việc hỏi
 * @detail mỗi bước logic đọc xong thì gọi endStep()
 */
#ifndef INPUT_H
#define INPUT_H
#include <array>
#include <cstdint>

// Giá trị trùng mã phím của Windows. Chữ cái và chữ số trùng luôn mã ASCII viết hoa.
enum class Key : uint8_t {
  MouseLeft = 0x01, MouseRight = 0x02,
  Tab = 0x09, Enter = 0x0D, Shift = 0x10, Ctrl = 0x11, Escape = 0x1B, Space = 0x20,
  Left = 0x25, Up = 0x26, Right = 0x27, Down = 0x28,
  Num0 = '0', Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
  F1 = 0x70, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
  A = 'A', B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z
};

class Input {
private:
  std::array<bool, 256> down{};
  std::array<bool, 256> pressed{};
  int mouseX = 0;
  int mouseY = 0;
  int wheel = 0;
  int wheelRest = 0; // phần lẻ chưa đủ một nấc

public:
  // ---------------- game hỏi ----------------

  // đang giữ. Chạm nhẹ một cái rồi nhả ngay giữa hai bước vẫn tính là giữ một bước.
  bool isDown(Key key) const { return down[static_cast<uint8_t>(key)] || wasPressed(key); }

  // vừa bấm xuống, giữ lâu cũng chỉ tính một lần
  bool wasPressed(Key key) const { return pressed[static_cast<uint8_t>(key)]; }

  // đúng lúc này phím có đang bị đè không, chạm rồi nhả ngay thì không tính. Để ghi lại lượt chơi.
  bool isHeld(Key key) const { return down[static_cast<uint8_t>(key)]; }

  // như wasPressed nhưng lấy luôn lần bấm đó, chỗ khác hỏi lại sẽ không thấy nữa
  bool takePress(Key key) {
    const bool result = wasPressed(key);
    pressed[static_cast<uint8_t>(key)] = false;
    return result;
  }

  // chuột đã đi bao nhiêu điểm ảnh, sang phải và xuống dưới là dương
  int getMouseX() const { return mouseX; }

  int getMouseY() const { return mouseY; }

  // số nấc lăn, lăn lên là dương
  int getWheel() const { return wheel; }

  // bấm-nhả thật nhanh giữa hai bước vẫn được wasPressed nhìn thấy
  void endStep() {
    pressed.fill(false);
    mouseX = mouseY = wheel = 0;
  }

  // ---------------- màn hình ghi ----------------

  void setKey(uint8_t code, bool isDown) {
    if (isDown && !down[code]) // Windows gửi lặp lại khi giữ phím, chỉ lấy lần đầu
      pressed[code] = true;
    down[code] = isDown;
  }

  void setKey(Key key, bool isDown) { setKey(static_cast<uint8_t>(key), isDown); }

  void moveMouse(int dx, int dy) {
    mouseX += dx;
    mouseY += dy;
  }

  static constexpr int NOTCH = 120; // Windows ghi một nấc lăn là 120

  // Bàn di gửi từng mẩu nhỏ hơn một nấc, phải cộng dồn
  void turnWheel(int units) {
    wheelRest += units;
    wheel += wheelRest / NOTCH;
    wheelRest %= NOTCH;
  }

  // chuyển sang chương trình khác thì sẽ không nhận được lúc nhả phím
  void releaseAll() { down.fill(false); }
};
#endif
