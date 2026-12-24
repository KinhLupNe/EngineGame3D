/**
 * @file CaptionText.h
 * @brief Viết các dòng chữ của khung hình (FrameBuffer::getCaptions) lên cửa sổ đồ họa bằng phông của Windows
 * @detail Chữ luôn nét và cùng một cỡ, dù khung hình có bao nhiêu điểm ảnh.
 */
#ifndef CAPTION_TEXT_H
#define CAPTION_TEXT_H
#include "engine/render/FrameBuffer.h"

class CaptionText {
private:
  void *font = nullptr;
  int height = 0;

public:
  CaptionText() = default;

  ~CaptionText();

  CaptionText(const CaptionText &) = delete;
  CaptionText &operator=(const CaptionText &) = delete;

  // Khung hình nằm ở left, top trên dc, mỗi điểm ảnh của nó phóng to scaleX x scaleY lần. height: cỡ chữ.
  void write(void *dc, const FrameBuffer &frame, int left, int top, float scaleX, float scaleY, int height);
};

#endif
