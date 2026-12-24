/**
 * @file CaptionText.h
 * @brief Viết các dòng chữ của khung hình (FrameBuffer::getCaptions) bằng phông của Windows
 * @detail Chữ luôn nét và cùng một cỡ, dù khung hình có bao nhiêu điểm ảnh.
 */
#ifndef CAPTION_TEXT_H
#define CAPTION_TEXT_H
#include "engine/render/FrameBuffer.h"

class CaptionText {
private:
  void *font = nullptr;
  int height = 0;
  bool soft = true;

public:
  CaptionText() = default;

  ~CaptionText();

  CaptionText(const CaptionText &) = delete;
  CaptionText &operator=(const CaptionText &) = delete;

  // Khung hình nằm ở left, top trên dc, mỗi điểm ảnh của nó phóng to scaleX x scaleY lần. height: cỡ chữ.
  // soft: mép chữ pha dần vào nền, không dùng được khi nền sẽ bị bỏ đi.
  void write(void *dc, const FrameBuffer &frame, int left, int top, float scaleX, float scaleY, int height, bool soft);
};

// Lớp trong suốt đè lên cửa sổ của chương trình khác, như terminal, chỉ để viết chữ. Chuột xuyên qua nó.
// Mọi hàm phải gọi từ cùng một luồng.
class CaptionCover {
private:
  CaptionText writer;
  void *window = nullptr, *picture = nullptr, *bitmap = nullptr, *firstBitmap = nullptr;
  int width = 0, height = 0;
  std::vector<Caption> shown;

public:
  // khung hình đang hiện ở đâu trong cửa sổ host, tính bằng điểm trên màn hình kể từ góc phần ruột
  struct Place {
    int left = 0, top = 0, width = 0, height = 0;
  };

  CaptionCover() = default;

  ~CaptionCover();

  CaptionCover(const CaptionCover &) = delete;
  CaptionCover &operator=(const CaptionCover &) = delete;

  // gọi mỗi khung hình, để lớp phủ đi theo cửa sổ host
  void show(void *host, const FrameBuffer &frame, const Place &place);

  void hide();
};
#endif
