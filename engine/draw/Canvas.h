/**
 * @file Canvas.h
 * @brief Vẽ chữ, ảnh và ô màu đè lên khung hình 3D
 * @detail Tọa độ tính từ góc trên trái, x sang phải, y xuống dưới, mỗi đơn vị một điểm ảnh.
 * Vẽ lòi ra ngoài thì phần lòi tự mất. Mọi hàm vẽ thẳng lên khung hình, cái sau đè cái trước.
 */
#ifndef CANVAS_H
#define CANVAS_H
#include "engine/draw/Font.h"
#include "engine/draw/Image.h"
#include "engine/render/FrameBuffer.h"
#include <string>

struct Rect {
  int x = 0, y = 0, width = 0, height = 0;
};

enum class Align { LEFT, CENTER, RIGHT };

struct TextStyle {
  Color color;
  float alpha = 1;
  bool shadow = true;        // viền tối bên dưới cho dễ đọc trên nền nào cũng được
  Align align = Align::LEFT; // x là mép trái, chính giữa, hay mép phải của chữ
};

class Canvas {
private:
  FrameBuffer &frame;
  Rect clip;

  void blend(int x, int y, const Color &color, float alpha);

public:
  explicit Canvas(FrameBuffer &frame);

  int getWidth() const { return frame.getWidth(); }

  int getHeight() const { return frame.getHeight(); }

  // từ giờ chỉ được vẽ trong khung này, ví dụ danh sách cuộn
  void setClip(const Rect &area);

  void clearClip();

  void fillRect(const Rect &area, const Color &color, float alpha = 1);

  // chỉ viền, dày một điểm
  void drawRect(const Rect &area, const Color &color, float alpha = 1);

  // vẽ ảnh đúng cỡ gốc
  void drawImage(const Image &image, int x, int y, float alpha = 1);

  // Co giãn phần from của ảnh cho vừa khung to. from trống là cả ảnh. tint nhân vào màu ảnh.
  // Nhờ from mà nhiều hình để chung một ảnh được.
  void drawImage(const Image &image, const Rect &to, const Rect &from = {},
                 const Color &tint = {}, float alpha = 1);

  // chữ UTF-8, xuống dòng bằng \n. y là mép trên của dòng đầu.
  void drawText(const Font &font, const std::string &text, int x, int y,
                const TextStyle &style = {});
};
#endif
