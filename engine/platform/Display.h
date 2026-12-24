/**
 * @file Display.h
 * @brief Nơi hiện khung hình và nhận phím, chuột. Game vẽ một lần, muốn hiện ra bao nhiêu nơi cũng được.
 */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "engine/platform/Input.h"
#include "engine/render/FrameBuffer.h"
#include <atomic>
#include <string>

// Các mức độ phân giải, F2 lên từng mức. Mở game thì ở mức đầu.
struct Resolution {
  int width, height;
};
inline constexpr Resolution RESOLUTIONS[] = {{160, 90}, {240, 134}, {320, 180}, {464, 260}};

// Terminal, khung hình rộng tới chừng này thì ô chữ còn đủ to để in chữ bằng chính nó. Rộng hơn, tới DOT_CELLS,
// thì ghép chữ từ ký tự chấm nổi. Rộng hơn nữa thì tô chữ bằng điểm ảnh như mọi thứ khác trong hình.
inline constexpr int LARGE_CELLS = 240, DOT_CELLS = 320;

// cửa sổ game chiếm tối đa mấy phần tám màn hình, mỗi chiều
inline constexpr int SCREEN_SHARE = 7;

class Display {
protected:
  std::atomic<int> shownFrames = 0;

public:
  virtual ~Display() = default;

  virtual void show(const FrameBuffer &frame) = 0;

  // ghi mọi phím và chuyển động chuột từ lần gọi trước vào input
  virtual void poll(Input &input) = 0;

  // số khung đã thật sự hiện ra từ lần hỏi trước
  int takeShownFrames() { return shownFrames.exchange(0); }

  virtual void setTitle(const std::wstring &title) = 0;

  // Đang giữ chuột để nhìn quanh. Vào game là tự giữ, thả ra rồi thì bấm chuột để giữ lại.
  virtual bool hasMouse() const = 0;

  virtual void releaseMouse() = 0;

  // đừng tự giữ chuột nữa, chờ người chơi bấm vào
  virtual void waitForClick() = 0;

  // false khi người chơi đã đóng nó
  virtual bool isOpen() const { return true; }
};
#endif
