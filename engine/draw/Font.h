/**
 * @file Font.h
 * @brief Phông chữ đọc từ file .ttf hoặc .otf, gõ được tiếng Việt
 * @detail Chữ nào dùng tới mới vẽ ra rồi giữ lại, nên vẽ lần sau rất nhanh.
 */
#ifndef FONT_H
#define FONT_H
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class Font {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  struct Glyph {
    int left, top;     // góc trên trái so với chỗ đặt bút, top âm là ở trên đường chân chữ
    int width, height;
    float advance;     // viết xong thì bút dời sang phải bao nhiêu
    std::vector<uint8_t> cover; // 0 là không có mực, 255 là đậm hết
  };

  // size: cỡ chữ tính bằng điểm ảnh. Chỉ mở file phông tin cậy, thư viện đọc phông không tự
  // chống file độc hại.
  Font(const std::filesystem::path &path, float size);

  ~Font();

  Font(Font &&) noexcept;
  Font &operator=(Font &&) noexcept;

  // phông có sẵn trong Windows, ví dụ system("tahoma.ttf", 12)
  static Font system(const std::string &file, float size);

  const Glyph &getGlyph(char32_t letter) const;

  // hai chữ đứng cạnh nhau thì xích lại hay giãn ra bao nhiêu
  float getKerning(char32_t left, char32_t right) const;

  int getLineHeight() const;

  // từ mép trên của dòng xuống đường chân chữ
  int getAscent() const;

  // bề ngang của dòng dài nhất
  int measure(const std::string &text) const;

  // xuống dòng sao cho không dòng nào rộng quá maxWidth, chỉ ngắt ở dấu cách
  std::string wrap(const std::string &text, int maxWidth) const;
};

// Tách chuỗi UTF-8 thành từng chữ. Byte hỏng thành dấu hỏi trong ô.
std::u32string lettersOf(const std::string &text);
#endif
