#include "engine/draw/Font.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <unordered_map>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma warning(push, 0)
#pragma warning(disable : 4505)
#include "third_party/stb/stb_truetype.h"
#pragma warning(pop)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

struct Font::Impl {
  std::vector<unsigned char> file; // stb đọc thẳng từ đây, phải sống cùng info
  stbtt_fontinfo info{};
  float scale = 1;
  int ascent = 0, lineHeight = 0;
  std::unordered_map<char32_t, Glyph> glyphs;
};

Font::Font(const std::filesystem::path &path, float size) : impl(std::make_unique<Impl>()) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream)
    throw std::runtime_error("Could not open font: " + path.string());
  impl->file.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
  const int start = impl->file.size() > 12 ? stbtt_GetFontOffsetForIndex(impl->file.data(), 0) : -1;
  if (start < 0 || !stbtt_InitFont(&impl->info, impl->file.data(), start))
    throw std::runtime_error("Not a usable font: " + path.string());
  impl->scale = stbtt_ScaleForMappingEmToPixels(&impl->info, size);
  int ascent, descent, gap;
  stbtt_GetFontVMetrics(&impl->info, &ascent, &descent, &gap);
  impl->ascent = static_cast<int>(std::ceil(ascent * impl->scale));
  impl->lineHeight = impl->ascent + static_cast<int>(std::ceil((gap - descent) * impl->scale));
}

Font::~Font() = default;
Font::Font(Font &&) noexcept = default;
Font &Font::operator=(Font &&) noexcept = default;

Font Font::system(const std::string &file, float size) {
  wchar_t folder[MAX_PATH];
  const UINT length = GetWindowsDirectoryW(folder, MAX_PATH);
  if (length == 0 || length >= MAX_PATH)
    throw std::runtime_error("Could not find the Windows folder");
  return Font(std::filesystem::path(folder) / "Fonts" / file, size);
}

const Font::Glyph &Font::getGlyph(char32_t letter) const {
  const auto found = impl->glyphs.find(letter);
  if (found != impl->glyphs.end())
    return found->second;

  Glyph glyph{};
  const int index = stbtt_FindGlyphIndex(&impl->info, static_cast<int>(letter));
  int advance, bearing, x0, y0, x1, y1;
  stbtt_GetGlyphHMetrics(&impl->info, index, &advance, &bearing);
  glyph.advance = advance * impl->scale;
  stbtt_GetGlyphBitmapBox(&impl->info, index, impl->scale, impl->scale, &x0, &y0, &x1, &y1);
  glyph.left = x0;
  glyph.top = y0;
  glyph.width = x1 - x0;
  glyph.height = y1 - y0;
  if (glyph.width > 0 && glyph.height > 0) {
    glyph.cover.resize(static_cast<size_t>(glyph.width) * glyph.height);
    stbtt_MakeGlyphBitmap(&impl->info, glyph.cover.data(), glyph.width, glyph.height, glyph.width,
                          impl->scale, impl->scale, index);
    // chữ nhỏ mà nét mảnh thì nhạt như sương, nên đậm thêm chỗ có ít mực
    for (uint8_t &ink : glyph.cover)
      ink = static_cast<uint8_t>(std::pow(ink / 255.0f, 0.65f) * 255 + 0.5f);
  }
  return impl->glyphs.emplace(letter, std::move(glyph)).first->second;
}

float Font::getKerning(char32_t left, char32_t right) const {
  return stbtt_GetCodepointKernAdvance(&impl->info, static_cast<int>(left),
                                       static_cast<int>(right)) * impl->scale;
}

int Font::getLineHeight() const { return impl->lineHeight; }

int Font::getAscent() const { return impl->ascent; }

int Font::measure(const std::string &text) const {
  float widest = 0, pen = 0;
  char32_t previous = 0;
  for (const char32_t letter : lettersOf(text)) {
    if (letter == U'\n') {
      pen = 0;
      previous = 0;
      continue;
    }
    if (previous)
      pen += getKerning(previous, letter);
    pen += getGlyph(letter).advance;
    widest = (std::max)(widest, pen);
    previous = letter;
  }
  return static_cast<int>(std::ceil(widest));
}

std::string Font::wrap(const std::string &text, int maxWidth) const {
  std::string done, line;
  size_t at = 0;
  while (at <= text.size()) {
    const size_t end = (std::min)(text.find_first_of(" \n", at), text.size());
    const std::string word = text.substr(at, end - at);
    const std::string longer = line.empty() ? word : line + " " + word;
    if (!line.empty() && measure(longer) > maxWidth) {
      done += line + "\n";
      line = word;
    } else {
      line = longer;
    }
    if (end < text.size() && text[end] == '\n') {
      done += line + "\n";
      line.clear();
    }
    at = end + 1;
  }
  return done + line;
}

std::u32string lettersOf(const std::string &text) {
  std::u32string letters;
  for (size_t i = 0; i < text.size();) {
    const uint8_t first = static_cast<uint8_t>(text[i]);
    const int length = first < 0x80 ? 1 : (first >> 5) == 6 ? 2 : (first >> 4) == 14 ? 3
                       : (first >> 3) == 30 ? 4 : 0;
    char32_t letter = length == 1 ? first : first & (0x7F >> length);
    bool good = length > 0 && i + length <= text.size();
    for (int k = 1; good && k < length; k++) {
      const uint8_t next = static_cast<uint8_t>(text[i + k]);
      good = (next & 0xC0) == 0x80;
      letter = letter << 6 | (next & 0x3F);
    }
    letters.push_back(good ? letter : U'\uFFFD');
    i += good ? length : 1;
  }
  return letters;
}
