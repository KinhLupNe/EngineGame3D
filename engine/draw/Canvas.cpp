#include "engine/draw/Canvas.h"
#include <algorithm>
#include <cmath>

// phần chung của hai khung
static Rect overlap(const Rect &a, const Rect &b) {
  const int left = (std::max)(a.x, b.x), top = (std::max)(a.y, b.y);
  const int right = (std::min)(a.x + a.width, b.x + b.width);
  const int bottom = (std::min)(a.y + a.height, b.y + b.height);
  return {left, top, (std::max)(0, right - left), (std::max)(0, bottom - top)};
}

Canvas::Canvas(FrameBuffer &frame) : frame(frame) { clearClip(); }

void Canvas::clearClip() { clip = {0, 0, frame.getWidth(), frame.getHeight()}; }

void Canvas::setClip(const Rect &area) {
  clearClip();
  clip = overlap(clip, area);
}

// x, y phải nằm trong clip
void Canvas::blend(int x, int y, const Color &color, float alpha) {
  const int row = frame.getHeight() - 1 - y; // khung hình đếm dòng từ dưới lên
  const int amount = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 256 + 0.5f);
  if (amount == 0)
    return;
  const Pixel &behind = frame.at(x, row);
  const auto mix = [&](int front, int back) {
    return static_cast<uint8_t>((front * amount + back * (256 - amount) + 128) >> 8);
  };
  const int level = (std::max)({color.r, color.g, color.b});
  // giữ tối thiểu 1 vì 0 nghĩa là điểm nền
  frame.set(x, row, Pixel({mix(color.r, behind.r), mix(color.g, behind.g), mix(color.b, behind.b)},
                          (std::max)(uint8_t{1}, mix(level, behind.light))));
  if (amount > 128)
    frame.setMatter(x, row, Matter::TEXT);
}

void Canvas::fillRect(const Rect &area, const Color &color, float alpha) {
  const Rect seen = overlap(area, clip);
  for (int y = seen.y; y < seen.y + seen.height; y++)
    for (int x = seen.x; x < seen.x + seen.width; x++)
      blend(x, y, color, alpha);
}

void Canvas::drawRect(const Rect &area, const Color &color, float alpha) {
  if (area.width <= 0 || area.height <= 0)
    return;
  fillRect({area.x, area.y, area.width, 1}, color, alpha);
  if (area.height > 1)
    fillRect({area.x, area.y + area.height - 1, area.width, 1}, color, alpha);
  fillRect({area.x, area.y + 1, 1, area.height - 2}, color, alpha);
  if (area.width > 1)
    fillRect({area.x + area.width - 1, area.y + 1, 1, area.height - 2}, color, alpha);
}

void Canvas::drawImage(const Image &image, int x, int y, float alpha) {
  drawImage(image, {x, y, image.getWidth(), image.getHeight()}, {}, {}, alpha);
}

void Canvas::drawImage(const Image &image, const Rect &to, const Rect &from, const Color &tint,
                       float alpha) {
  const Rect whole{0, 0, image.getWidth(), image.getHeight()};
  const Rect part = from.width > 0 && from.height > 0 ? from : whole;
  const Rect seen = overlap(to, clip);
  for (int y = seen.y; y < seen.y + seen.height; y++) {
    const int row = part.y + static_cast<int>((y - to.y + 0.5f) * part.height / to.height);
    if (row < 0 || row >= whole.height)
      continue;
    for (int x = seen.x; x < seen.x + seen.width; x++) {
      const int column = part.x + static_cast<int>((x - to.x + 0.5f) * part.width / to.width);
      if (column < 0 || column >= whole.width)
        continue;
      const Texel &texel = image.at(column, row);
      const auto tinted = [](int a, int b) { return static_cast<uint8_t>((a * b + 127) / 255); };
      blend(x, y, {tinted(texel.color.r, tint.r), tinted(texel.color.g, tint.g),
                   tinted(texel.color.b, tint.b)},
            alpha * texel.alpha / 255);
    }
  }
}

void Canvas::drawText(const Font &font, const std::string &text, int x, int y,
                      const TextStyle &style) {
  if (frame.takesCaptions() && font.getLineHeight() <= 20) { // chữ to thì ghép từ ký tự vẫn đọc được
    if (style.alpha < 0.3f)
      return;
    int middle = y + font.getLineHeight() / 2;
    size_t at = 0;
    while (at <= text.size()) {
      const size_t end = (std::min)(text.find('\n', at), text.size());
      Caption caption{x, middle, lettersOf(text.substr(at, end - at)), style.color};
      const int length = static_cast<int>(caption.text.size()); // mỗi chữ chiếm đúng một điểm ngang
      if (style.align != Align::LEFT)
        caption.x -= style.align == Align::CENTER ? length / 2 : length;
      if (middle >= clip.y && middle < clip.y + clip.height)
        frame.addCaption(std::move(caption));
      middle += font.getLineHeight();
      at = end + 1;
    }
    return;
  }
  const auto write = [&](int offset, const Color &color, float alpha) {
    int baseline = y + font.getAscent() + offset;
    size_t at = 0;
    while (at <= text.size()) {
      const size_t end = (std::min)(text.find('\n', at), text.size());
      const std::string line = text.substr(at, end - at);
      float pen = static_cast<float>(x + offset);
      if (style.align != Align::LEFT)
        pen -= font.measure(line) / (style.align == Align::CENTER ? 2 : 1);
      char32_t previous = 0;
      for (const char32_t letter : lettersOf(line)) {
        if (previous)
          pen += font.getKerning(previous, letter);
        previous = letter;
        const Font::Glyph &glyph = font.getGlyph(letter);
        const Rect box{static_cast<int>(std::floor(pen + 0.5f)) + glyph.left, baseline + glyph.top,
                       glyph.width, glyph.height};
        const Rect seen = overlap(box, clip);
        for (int row = seen.y; row < seen.y + seen.height; row++)
          for (int column = seen.x; column < seen.x + seen.width; column++)
            blend(column, row, color,
                  alpha * glyph.cover[static_cast<size_t>(row - box.y) * box.width + column - box.x] / 255);
        pen += glyph.advance;
      }
      baseline += font.getLineHeight();
      at = end + 1;
    }
  };
  if (style.shadow)
    write(1, {0, 0, 0}, style.alpha * 0.7f);
  write(0, style.color, style.alpha);
}
