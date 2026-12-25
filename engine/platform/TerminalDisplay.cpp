#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/CrashHandler.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <appmodel.h>
#pragma comment(lib, "advapi32.lib")

// ---------------------------- TerminalEncoder ----------------------------

// Mỗi ký tự từ dấu cách tới '~' phủ bao nhiêu phần nghìn nửa trên và nửa dưới của ô. Đo thật: in kín màn
// hình bằng Consolas đậm, ô 5 x 10 điểm, trên console của Windows Terminal, rồi lấy trung bình lượng sáng.
static const struct {
  uint16_t top, bottom;
} INK[95] = {
    {0, 0}, {94, 77}, {116, 0}, {182, 213}, {198, 287}, {192, 203}, {165, 312}, {61, 0},
    {92, 152}, {93, 149}, {193, 23}, {29, 162}, {0, 101}, {0, 60}, {0, 61}, {84, 124},
    {174, 287}, {113, 188}, {138, 200}, {129, 216}, {137, 246}, {149, 221}, {124, 288}, {165, 115},
    {172, 256}, {172, 243}, {45, 57}, {45, 105}, {46, 129}, {5, 145}, {46, 128}, {120, 99},
    {195, 409}, {136, 268}, {178, 299}, {139, 183}, {194, 253}, {152, 253}, {147, 179}, {142, 278},
    {149, 280}, {128, 184}, {118, 157}, {151, 233}, {72, 175}, {212, 218}, {186, 288}, {180, 247},
    {180, 178}, {181, 316}, {177, 243}, {133, 236}, {145, 110}, {134, 240}, {151, 204}, {129, 308},
    {161, 223}, {146, 134}, {168, 206}, {130, 168}, {85, 124}, {125, 164}, {109, 13}, {0, 107},
    {46, 0}, {91, 242}, {167, 248}, {87, 174}, {160, 254}, {85, 223}, {148, 138}, {110, 367},
    {166, 214}, {114, 193}, {137, 195}, {131, 234}, {122, 193}, {134, 265}, {107, 214}, {100, 247},
    {107, 304}, {105, 309}, {111, 129}, {80, 200}, {165, 146}, {70, 250}, {73, 198}, {61, 310},
    {77, 220}, {73, 273}, {112, 193}, {95, 166}, {94, 133}, {99, 169}, {0, 151},
};

static float inkOf(char glyph) { return (INK[glyph - ' '].top + INK[glyph - ' '].bottom) / 2000.0f; }

// Chữ cho từng chất, hình dáng gợi ra bề mặt: đá thì góc cạnh, gỗ có thớ, cỏ là nét xiên và chữ v, mây tròn...
// Thứ tự trong chuỗi không quan trọng, lúc chạy xếp lại theo lượng mực.
static std::string lettersOf(Matter matter) {
  switch (matter) {
  case Matter::STONE: return ".:;+iIEH#BM@";
  case Matter::WOOD: return "-_=!|lIfHNB@";
  case Matter::PLANT: return "',;^*vyYwVWMg@";
  case Matter::METAL: return ".-=/xzXZ%$&@";
  case Matter::GLASS: return "`':/()[]CUDO0Q@";
  case Matter::WATER: return "`-~=zsS5gQ@";
  case Matter::CLOUD: return ".,:~coe6O80Q@";
  case Matter::CLOTH: return ".:;crtnuakhbdpG&@";
  case Matter::LIGHT: return "'*+xX#%W@";
  case Matter::CLASSIC: return ".,:;+*omM@";
  case Matter::SMOKE: return "`.,:;~cso";
  case Matter::TEXT: return ".:+oXHNM@";
  default: return "`.-:~=+*xo"; // trời: thưa và đều, không giành mắt với vật
  }
}

// chữ dồn mực lên trên hay xuống dưới, cho ô mà chỉ một nửa có hình: mép vật, nét chữ
static const char TOPS[] = "`'^\"*", BOTTOMS[] = ".-_=uywg";

static const std::string &rampOf(Matter matter) {
  static const std::vector<std::string> ramps = [] {
    std::vector<std::string> all;
    for (int i = 0; i <= static_cast<int>(Matter::SKY); i++) {
      std::string ramp = lettersOf(static_cast<Matter>(i));
      std::ranges::stable_sort(ramp, {}, inkOf);
      all.push_back(ramp);
    }
    return all;
  }();
  return ramps[static_cast<size_t>(matter)];
}

// Mọi phép trộn màu đều làm trên lượng sáng thật, trộn thẳng số 0 tới 255 thì ra tối và xỉn
struct Shine {
  float r = 0, g = 0, b = 0;

  Shine operator+(const Shine &o) const { return {r + o.r, g + o.g, b + o.b}; }
  Shine operator*(float t) const { return {r * t, g * t, b * t}; }

  float largest() const { return std::max({r, g, b}); }
};

static float shineOf(uint8_t channel) {
  static const std::array<float, 256> table = [] {
    std::array<float, 256> t{};
    for (int i = 0; i < 256; i++)
      t[i] = i <= 10 ? i / 255.0f / 12.92f : std::pow((i / 255.0f + 0.055f) / 1.055f, 2.4f);
    return t;
  }();
  return table[channel];
}

static uint8_t channelOf(float shine) {
  static const std::array<uint8_t, 4097> table = [] {
    std::array<uint8_t, 4097> t{};
    for (int i = 0; i <= 4096; i++) { // chia ô theo căn bậc hai, chỗ tối cần mịn hơn
      const float v = (i / 4096.0f) * (i / 4096.0f);
      t[i] = static_cast<uint8_t>((v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f) * 255 + 0.5f);
    }
    return t;
  }();
  return table[static_cast<size_t>(std::sqrt(std::clamp(shine, 0.0f, 1.0f)) * 4096 + 0.5f)];
}

static Color colorOf(const Shine &s) { return {channelOf(s.r), channelOf(s.g), channelOf(s.b)}; }

// Hai màu lệch nhau quá ít thì mắt không phân biệt được. Bỏ qua chúng để đỡ phải gửi:
// lửa bập bùng hay trời chuyển màu làm mọi ô thay đổi li ti ở mỗi khung.
static bool looksSame(const Color &a, const Color &b) {
  const auto close = [](int x, int y) { return x - y <= 5 && y - x <= 5; };
  return close(a.r, b.r) && close(a.g, b.g) && close(a.b, b.b);
}

// Chữ nhiều mực nhất chỉ phủ chừng ba phần mười ô, nên cả hình phải nén vào khoảng sáng đó. Nén đều bằng một
// đường cong, để chỗ sáng chỗ tối vẫn hơn kém nhau đúng thứ tự.
static const float FULL_INK = 0.30f, LIFT = 0.72f; // LIFT dưới 1: kéo chỗ tối lên cho còn nhìn ra

// Chọn chữ và màu chữ trên nền đen, sao cho mực nhân màu ra đúng màu và độ sáng cần có. Chữ lấy trong bộ
// của chất liệu, ít mực nhất mà vẫn đủ sáng, nên màu chữ luôn tươi hết mức có thể.
TerminalEncoder::Cell TerminalEncoder::inkCell(const Color &topColor, const Color &bottomColor, Matter topMatter, Matter bottomMatter, char32_t before) {
  const auto shine = [](const Color &c) { return Shine{shineOf(c.r), shineOf(c.g), shineOf(c.b)}; };
  const Shine top = shine(topColor), bottom = shine(bottomColor);
  const float up = top.largest(), down = bottom.largest();
  Shine seen = (top + bottom) * 0.5f;
  Matter matter = up >= down ? topMatter : bottomMatter;
  if (matter == Matter::CLASSIC) { // như phiên bản đầu tiên: chia đều độ sáng ra mười chữ, mọi chữ cùng một độ tươi
    static const std::string LETTERS = lettersOf(Matter::CLASSIC);
    const Shine &lit = up >= down ? top : bottom; // không trộn hai nửa, để mép các mặt rõ ràng
    Cell cell;
    if (lit.largest() <= 0)
      return cell;
    cell.glyph = LETTERS[std::min(LETTERS.size() - 1, static_cast<size_t>(lit.largest() * LETTERS.size()))];
    cell.front = colorOf(lit * (1 / lit.largest()));
    return cell;
  }
  const char *half = nullptr;
  // nửa này sáng, nửa kia gần như tối: dùng chữ chỉ có mực ở nửa sáng
  if (std::max(up, down) > 0.05f && std::min(up, down) < std::max(up, down) * 0.22f) {
    half = up > down ? TOPS : BOTTOMS;
    seen = up > down ? top : bottom;
  }
  const float peak = seen.largest();
  Cell cell;
  float wanted = FULL_INK * std::pow(peak, LIFT); // lượng sáng cả ô phải có
  if (wanted < 0.008f)
    return cell; // tối quá thì để trống
  if (matter == Matter::LIGHT || matter == Matter::TEXT)
    wanted = std::max(wanted, 0.16f); // vật sáng và chữ thì phải nổi
  const std::string ramp = half ? half : rampOf(matter);
  const auto share = [&](char glyph) { // mực trong phần có hình
    const auto &ink = INK[glyph - ' '];
    return half ? (up > down ? ink.top : ink.bottom) / 1000.0f : inkOf(glyph);
  };
  char glyph = ramp[0];
  for (const char next : ramp) {
    if (share(next) > share(glyph))
      glyph = next;
    if (share(glyph) >= wanted)
      break;
  }
  // sáng nhúc nhích một chút thì giữ chữ cũ, kẻo cả màn hình lăn tăn
  if (const char kept = before < 127 ? static_cast<char>(before) : ' '; kept != ' ' && ramp.find(kept) != std::string::npos &&
      share(kept) >= wanted * 0.97f && share(kept) < share(glyph) * 1.35f)
    glyph = kept;
  cell.glyph = glyph;
  cell.front = colorOf(seen * (std::min(1.0f, wanted / share(glyph)) / peak));
  return cell;
}

TerminalEncoder::Cell TerminalEncoder::cellAt(const FrameBuffer &frame, int column, int row,
                                              int usedColumns, int usedRows, char32_t before) const {
  // lấy điểm nằm giữa vùng mà mỗi phần của ô phủ lên
  Matter matters[2];
  const auto sample = [&](int part) {
    const int x = (2 * column + 1) * frame.getWidth() / (2 * usedColumns);
    const int y = (2 * (row * 2 + part) + 1) * frame.getHeight() / (4 * usedRows);
    matters[part] = frame.matterAt(x, frame.getHeight() - 1 - y);
    return frame.at(x, frame.getHeight() - 1 - y).color();
  };
  const Color top = sample(0), bottom = sample(1);
  if (mode == TerminalMode::ASCII)
    return inkCell(top, bottom, matters[0], matters[1], before);
  Cell cell;
  cell.back = bottom;
  cell.front = top;
  if (!looksSame(top, bottom))
    cell.glyph = '^';
  return cell;
}

static void appendLetter(std::string &out, char32_t letter) { // UTF-8
  if (letter < 0x80) {
    out += static_cast<char>(letter);
  } else if (letter < 0x800) {
    out += static_cast<char>(0xC0 | letter >> 6);
    out += static_cast<char>(0x80 | (letter & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (letter >> 12 & 0x0F));
    out += static_cast<char>(0x80 | (letter >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (letter & 0x3F));
  }
}

static void appendColor(std::string &out, const char *kind, const Color &color) {
  out += kind;
  out += std::to_string(color.r) + ';' + std::to_string(color.g) + ';' +
         std::to_string(color.b) + 'm';
}

// Vẽ một dòng chữ thành lưới chấm rồi đổi ra ký tự chấm nổi (braille, U+2800): mỗi ký tự có 2 x 4 chấm, nên chữ
// nhỏ và nét hơn hẳn chữ ghép từ ô màu hay từ ký tự thường. Trả về từng hàng ký tự.
static std::vector<std::u32string> dotted(const std::u32string &text) {
  static const HFONT font = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                        CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Tahoma");
  std::wstring wide;
  for (const char32_t letter : text)
    wide += static_cast<wchar_t>(letter);
  const int length = static_cast<int>(wide.size());
  HDC dc = CreateCompatibleDC(nullptr);
  const HGDIOBJ oldFont = SelectObject(dc, font);
  SIZE size{};
  GetTextExtentPoint32W(dc, wide.c_str(), length, &size);
  const int columns = (size.cx + 2) / 2, rows = (size.cy + 3) / 4, width = columns * 2;
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -rows * 4; // số âm: dòng đầu tiên nằm trên cùng
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  void *memory = nullptr;
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &memory, nullptr, 0);
  std::vector<std::u32string> lines;
  if (bitmap) {
    const HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    PatBlt(dc, 0, 0, width, rows * 4, BLACKNESS);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, 0, 0, wide.c_str(), length);
    GdiFlush();
    const auto *dots = static_cast<const uint32_t *>(memory);
    static const int BITS[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
    for (int row = 0; row < rows; row++) {
      std::u32string &line = lines.emplace_back();
      for (int column = 0; column < columns; column++) {
        char32_t bits = 0;
        for (int y = 0; y < 4; y++)
          for (int x = 0; x < 2; x++)
            if (dots[(row * 4 + y) * width + column * 2 + x] & 0xFFFFFF)
              bits |= BITS[y][x];
        line += bits ? 0x2800 + bits : U' ';
      }
    }
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
  }
  SelectObject(dc, oldFont);
  DeleteDC(dc);
  return lines;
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
  float scale = std::min(static_cast<float>(columns) / frame.getWidth(),
                         2.0f * rows / frame.getHeight());
  if (scale > 1 && scale < 1.4f)
    scale = 1; // dư chỗ một chút thì để viền đen, phóng to lẻ thì chữ và nét mảnh bị méo
  const int usedColumns = std::clamp(static_cast<int>(frame.getWidth() * scale + 0.5f), 1, columns);
  const int usedRows = std::clamp(static_cast<int>(frame.getHeight() * scale / 2 + 0.5f), 1, rows);
  const int left = (columns - usedColumns) / 2, top = (rows - usedRows) / 2;
  // Chữ in nguyên dạng, mỗi đầu chừa một ô trống cho khỏi dính vào hình. Ô chữ nhỏ quá thì in bằng chấm.
  std::vector<Cell> written;
  std::vector<char> covered;
  if (!frame.getCaptions().empty()) {
    written.resize(static_cast<size_t>(usedColumns) * usedRows);
    covered.resize(written.size());
    for (const Caption &caption : frame.getCaptions()) {
      if (caption.text.empty())
        continue;
      if (usedColumns > LARGE_CELLS && caption.text != dottedText[caption.text].text)
        dottedText[caption.text] = {caption.text, dotted(caption.text)};
      const std::vector<std::u32string> lines = usedColumns > LARGE_CELLS ? dottedText[caption.text].lines : std::vector{caption.text};
      if (lines.empty())
        continue;
      const int length = static_cast<int>(lines[0].size()), tall = static_cast<int>(lines.size());
      const int first = caption.y * usedRows / frame.getHeight() - tall / 2;
      const int start = caption.x * usedColumns / frame.getWidth() - static_cast<int>(length * caption.anchor);
      for (int k = 0; k < tall; k++)
        for (int i = -1; i <= length; i++) {
          if (first + k < 0 || first + k >= usedRows || start + i < 0 || start + i >= usedColumns)
            continue;
          const size_t at = static_cast<size_t>(first + k) * usedColumns + start + i;
          written[at] = {i < 0 || i == length ? U' ' : lines[k][i], caption.color, {12, 12, 16}};
          covered[at] = 1;
        }
    }
    if (dottedText.size() > 60)
      dottedText.clear(); // đồng hồ đổi liên tục, đừng giữ mãi chữ cũ
  }

  bool hasFront = false, hasBack = false;
  Color front, back;
  for (int row = 0; row < usedRows; row++) {
    int cursor = -1; // con trỏ đang đứng ở cột nào của dòng này
    for (int column = 0; column < usedColumns; column++) {
      Cell &old = cells[static_cast<size_t>(row) * columns + column];
      const size_t at = static_cast<size_t>(row) * usedColumns + column;
      Cell cell = !covered.empty() && covered[at] ? written[at] : cellAt(frame, column, row, usedColumns, usedRows, restart ? U' ' : old.glyph);
      if (!restart && cell.glyph == old.glyph && looksSame(cell.front, old.front) &&
          looksSame(cell.back, old.back))
        continue;
      // màu đang bật mà gần giống thì dùng luôn, khỏi gửi lệnh đổi màu
      if (hasFront && looksSame(cell.front, front))
        cell.front = front;
      if (hasBack && looksSame(cell.back, back))
        cell.back = back;
      old = cell; // nhớ màu thật sự đã hiện, để sai lệch không cộng dồn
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
        appendLetter(out, cell.glyph);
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

static std::atomic<bool> closing = false; // đã trả terminal về như cũ, đừng gửi hình nữa

static void send(const std::string &text) {
  DWORD written;
  WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text.data(), static_cast<DWORD>(text.size()),
            &written, nullptr);
}

// trả terminal về như trước khi chơi, kể cả khi thoát bằng Ctrl+C
static void restoreTerminal() {
  closing = true;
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

// cửa sổ của console cổ điển, nullptr nếu đang chạy trong terminal khác
static HWND classicConsole() {
  HWND window = GetConsoleWindow();
  wchar_t name[32] = L"";
  GetClassNameW(window, name, 32);
  return std::wstring(name) == L"ConsoleWindowClass" ? window : nullptr;
}

// Giữ cửa sổ console ở đúng một cỡ, một chỗ, độ phân giải nào cũng vậy. Mỗi độ phân giải dùng cỡ chữ lớn
// nhất mà cả khung hình còn nằm lọt trong cửa sổ, thừa thì để viền đen.
class ConsoleFit {
private:
  struct Face { // một cỡ chữ, và ô chữ thật sự ra bao nhiêu điểm trên màn hình
    SHORT size;
    int width, height;
  };
  HANDLE output;
  HWND window;
  std::vector<Face> faces; // từ to tới nhỏ
  RECT place{};            // cửa sổ nằm ở đâu, tính cả viền
  bool full;               // phủ kín màn hình, không viền

  static int rowsOf(int height) { return (height + 1) / 2; } // mỗi ô chứa hai điểm chồng nhau

  void setFont(SHORT size) const {
    CONSOLE_FONT_INFOEX font{};
    font.cbSize = sizeof(font);
    font.dwFontSize = {0, size};
    font.FontFamily = FF_DONTCARE;
    font.FontWeight = FW_BOLD; // chữ đậm phủ nhiều mực hơn một phần ba, chế độ ký tự sáng hơn hẳn
    wcscpy_s(font.FaceName, L"Consolas");
    SetCurrentConsoleFontEx(output, FALSE, &font);
  }

  // Vùng đệm không được nhỏ hơn cửa sổ, nên nới nó thật rộng, chỉnh cửa sổ rồi mới thu lại.
  // Thu cửa sổ về một ô trước như cách hay gặp thì console đời mới không nới ra lại được.
  void setGrid(COORD size) const {
    const SMALL_RECT full{0, 0, static_cast<SHORT>(size.X - 1), static_cast<SHORT>(size.Y - 1)};
    SetConsoleScreenBufferSize(output, {std::max<SHORT>(size.X, 700), std::max<SHORT>(size.Y, 300)});
    SetConsoleWindowInfo(output, TRUE, &full);
    SetConsoleScreenBufferSize(output, size);
    // thanh cuộn hiện ra lúc vùng đệm còn lớn hơn cửa sổ, nó chiếm mất mấy ô ở mép
    ShowScrollBar(window, SB_BOTH, FALSE);
    SetConsoleWindowInfo(output, TRUE, &full);
  }

  // Xin chữ cao 9 thì ra ô 8 x 18 hay cỡ khác là tùy độ phóng to của màn hình, nên phải thử rồi đo
  void measure() {
    const COORD grid{80, 20};
    for (SHORT size = 24; size >= 3; size--) {
      setFont(size);
      setGrid(grid);
      CONSOLE_SCREEN_BUFFER_INFO now;
      RECT client;
      if (!GetConsoleScreenBufferInfo(output, &now) || !GetClientRect(window, &client) ||
          now.srWindow.Right + 1 != grid.X || now.srWindow.Bottom + 1 != grid.Y ||
          client.right % grid.X != 0 || client.bottom % grid.Y != 0)
        continue; // chữ to quá màn hình, không ra đủ lưới
      const Face face{size, static_cast<int>(client.right) / grid.X, static_cast<int>(client.bottom) / grid.Y};
      if (faces.empty() || face.width != faces.back().width || face.height != faces.back().height)
        faces.push_back(face);
    }
  }

  const Face *largest(int width, int height, int roomWidth, int roomHeight) const {
    for (const Face &face : faces)
      if (width * face.width <= roomWidth && rowsOf(height) * face.height <= roomHeight)
        return &face;
    return faces.empty() ? nullptr : &faces.back();
  }

  void choosePlace() {
    MONITORINFO screen{};
    screen.cbSize = sizeof(screen);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &screen);
    const RECT &work = screen.rcWork; // không tính thanh tác vụ
    RECT outer, client;
    GetWindowRect(window, &outer);
    GetClientRect(window, &client);
    const int frameWidth = outer.right - outer.left - client.right, frameHeight = outer.bottom - outer.top - client.bottom;
    const int roomWidth = (work.right - work.left - frameWidth) * SCREEN_SHARE / 8, roomHeight = (work.bottom - work.top - frameHeight) * SCREEN_SHARE / 8;
    int width = 0, height = 0; // vừa đủ chứa hình to nhất trong các mức
    for (const Resolution &one : RESOLUTIONS)
      if (const Face *face = largest(one.width, one.height, roomWidth, roomHeight)) {
        width = std::max(width, one.width * face->width);
        height = std::max(height, rowsOf(one.height) * face->height);
      }
    width = std::min(width, roomWidth) + frameWidth;
    height = std::min(height, roomHeight) + frameHeight;
    place.left = (work.left + work.right - width) / 2;
    place.top = (work.top + work.bottom - height) / 2;
    place.right = place.left + width;
    place.bottom = place.top + height;
  }

public:
  ConsoleFit(HANDLE output, HWND window, bool full) : output(output), window(window), full(full) {
    COORD grid;
    if (full && SetConsoleDisplayMode(output, CONSOLE_FULLSCREEN_MODE, &grid))
      return; // cửa sổ do console tự lo, xem fitFullscreen
    this->full = false;
    measure();
    choosePlace();
  }

  // Ở chế độ phủ kín màn hình, đổi cỡ chữ thì cửa sổ đứng yên còn lưới không tự xếp lại. Nên với mỗi cỡ chữ, hỏi
  // console xem màn hình chứa được bao nhiêu ô, cỡ nào vừa đủ chỗ thì xếp lưới kín màn hình bằng cỡ đó.
  float fitFullscreen(int width, int height) {
    for (SHORT size = 24; size >= 3; size--) {
      SetConsoleScreenBufferSize(output, {1000, 400}); // vùng đệm hẹp thì con số hỏi được cũng bị cắt theo
      setFont(size);
      Sleep(60);
      CONSOLE_SCREEN_BUFFER_INFO info;
      RECT client;
      if (!GetConsoleScreenBufferInfo(output, &info) || !GetClientRect(window, &client))
        break;
      const COORD most = info.dwMaximumWindowSize;
      if (most.X < width || most.Y < rowsOf(height))
        continue;
      setGrid(most);
      Sleep(60);
      return 2.0f * static_cast<float>(client.right / most.X) / static_cast<float>(client.bottom / most.Y);
    }
    return 1;
  }

  // Trả về điểm ảnh rộng gấp mấy lần cao, vì ô chữ không cao đúng gấp đôi rộng
  float fit(int width, int height) {
    if (full)
      return fitFullscreen(width, height);
    if (faces.empty())
      return 1;
    const bool wide = IsZoomed(window); // người chơi phóng to hết cỡ thì để yên cửa sổ, chỉ đổi cỡ chữ
    RECT room = place, now, client;
    GetWindowRect(window, &now);
    GetClientRect(window, &client);
    const int frameWidth = now.right - now.left - client.right, frameHeight = now.bottom - now.top - client.bottom;
    if (wide)
      room = now;
    const Face &face = *largest(width, height, room.right - room.left - frameWidth, room.bottom - room.top - frameHeight);
    setFont(face.size);
    if (!wide)
      for (int i = 0; i < 20; i++) { // đổi chữ xong console tự co giãn cửa sổ, có khi muộn hơn mình
        SetWindowPos(window, nullptr, room.left, room.top, room.right - room.left, room.bottom - room.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Sleep(5);
        CONSOLE_SCREEN_BUFFER_INFO info;
        GetWindowRect(window, &now);
        if (!GetConsoleScreenBufferInfo(output, &info))
          break;
        const COORD grid{static_cast<SHORT>(info.srWindow.Right - info.srWindow.Left + 1), static_cast<SHORT>(info.srWindow.Bottom - info.srWindow.Top + 1)};
        if (EqualRect(&now, &room) && info.dwSize.X == grid.X && info.dwSize.Y == grid.Y)
          break;
        SetConsoleScreenBufferSize(output, grid);
        ShowScrollBar(window, SB_BOTH, FALSE);
      }
    return 2.0f * face.width / face.height;
  }

  // Vừa đổi cỡ chữ xong console còn tự chỉnh lại cửa sổ một hai lần nữa, nên ngay sau đó phải canh thêm một lúc
  void hold() const {
    RECT now;
    if (full || IsZoomed(window) || IsIconic(window) || !GetWindowRect(window, &now))
      return;
    if (now.right - now.left != place.right - place.left || now.bottom - now.top != place.bottom - place.top) {
      ShowScrollBar(window, SB_BOTH, FALSE);
      SetWindowPos(window, nullptr, 0, 0, place.right - place.left, place.bottom - place.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
  }

  // người chơi kéo cửa sổ đi chỗ khác thì lần sau vẫn ở chỗ đó
  void rememberPlace() {
    RECT now;
    if (full || IsZoomed(window) || IsIconic(window) || !GetWindowRect(window, &now))
      return;
    OffsetRect(&place, now.left - place.left, now.top - place.top);
  }
};

TerminalDisplay::TerminalDisplay(TerminalMode mode, bool dots, bool fullscreen) : mode(mode), dots(dots), fullscreen(fullscreen) {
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
  beforeDying(restoreTerminal);
  send("\x1b[?1049h\x1b[?25l"); // màn hình phụ, giấu con trỏ
  host = GetForegroundWindow();
  closing = false;
  sender = std::thread(&TerminalDisplay::sendFrames, this);
}

TerminalDisplay::~TerminalDisplay() {
  {
    const std::lock_guard lock(mutex);
    stopping = true;
  }
  arrived.notify_one();
  sender.join();
  SetConsoleCtrlHandler(onConsoleClose, FALSE);
  restoreTerminal();
}

void TerminalDisplay::show(const FrameBuffer &frame) {
  {
    const std::lock_guard lock(mutex);
    pending = frame;
    hasPending = true;
    idle = false;
  }
  arrived.notify_one();
}

void TerminalDisplay::showAndWait(const FrameBuffer &frame, int number) {
  {
    const std::lock_guard lock(mutex);
    marker = number;
  }
  show(frame);
  std::unique_lock lock(mutex);
  sent.wait(lock, [&] { return idle; });
}

void TerminalDisplay::sendFrames() {
  // đo và đặt cửa sổ bằng điểm thật của màn hình, kể cả khi Windows đang phóng to 125%
  SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  TerminalEncoder encoder;
  FrameBuffer frame;
  std::optional<ConsoleFit> console;
  std::chrono::steady_clock::time_point holdUntil;
  int fittedWidth = 0, fittedHeight = 0, number = -1;
  while (true) {
    {
      std::unique_lock lock(mutex);
      arrived.wait(lock, [&] { return hasPending || stopping; });
      if (stopping)
        return;
      std::swap(frame, pending);
      hasPending = false;
      number = marker;
    }
    if (frame.getWidth() != fittedWidth || frame.getHeight() != fittedHeight) {
      fittedWidth = frame.getWidth();
      fittedHeight = frame.getHeight();
      if (classicConsole() && !closing) {
        // chỉ đổi cỡ được ở màn hình chính, nên ra đó rồi quay lại màn hình phụ
        send("\x1b[?1049l");
        if (console)
          console->rememberPlace();
        else
          console.emplace(GetStdHandle(STD_OUTPUT_HANDLE), classicConsole(), fullscreen);
        pixelShape = console->fit(fittedWidth, fittedHeight);
        holdUntil = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        send("\x1b[?1049h\x1b[?25l");
      }
      encoder = TerminalEncoder(); // màn hình vừa bị xóa, phải gửi lại từ đầu
    }
    if (console && std::chrono::steady_clock::now() < holdUntil)
      console->hold();
    int columns = 160, rows = 45; // khi in ra file, không hỏi được kích thước
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
      columns = info.srWindow.Right - info.srWindow.Left + 1;
      rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
    std::string text = encoder.encode(frame, columns, rows, mode);
    if (number >= 0) { // gửi sau cùng, nên thấy nó là cả khung đã tới nơi
      text += "\x1b[" + std::to_string(rows) + ';' + std::to_string(columns) + 'H';
      appendColor(text, "\x1b[48;2;", markerColor(number));
      text += " \x1b[0m\x1b[H";
    }
    if (!closing)
      send(text);
    shownFrames++;
    {
      const std::lock_guard lock(mutex);
      idle = !hasPending;
    }
    sent.notify_all();
  }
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
        if (autoCapture && key.bKeyDown) {
          host = GetForegroundWindow(); // gõ được phím nghĩa là terminal đang ở trước mặt
          captureMouse();
        }
      } else if (record.EventType == FOCUS_EVENT && !record.Event.FocusEvent.bSetFocus) {
        mouse.stop();
        input.releaseAll();
      } else if (record.EventType == MOUSE_EVENT) {
        const MOUSE_EVENT_RECORD &event = record.Event.MouseEvent;
        if (event.dwEventFlags == MOUSE_WHEELED) {
          input.turnWheel(static_cast<short>(HIWORD(event.dwButtonState)));
        } else if (mouse.isActive()) {
          input.setKey(Key::MouseLeft, event.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED);
          input.setKey(Key::MouseRight, event.dwButtonState & RIGHTMOST_BUTTON_PRESSED);
        } else if (event.dwEventFlags == 0 && event.dwButtonState == 0) {
          // giữ chuột từ lúc nhả nút, để cú bấm này không lọt vào game
          host = GetForegroundWindow();
          captureMouse();
        } else if (autoCapture && event.dwEventFlags == MOUSE_MOVED) {
          captureMouse(); // chuột vừa rê vào terminal
        }
      }
    }
  }
  if (mouse.isActive() && GetForegroundWindow() != host) {
    mouse.stop();
    input.releaseAll();
  }
  if (mouse.isActive()) {
    cover.show();
    cover.poll(input);
  } else if (cover.isShown()) {
    cover.hide();
    // ô che mất rồi thì không còn nhận được lúc nhả nút
    input.setKey(Key::MouseLeft, false);
    input.setKey(Key::MouseRight, false);
  }
  mouse.poll(input);
}

void TerminalDisplay::captureMouse() {
  if (HWND console = classicConsole())
    host = console;
  if (GetForegroundWindow() != host)
    return; // người chơi đang dùng chương trình khác, đừng giành chuột
  mouse.startHere();
  autoCapture = false;
}

void TerminalDisplay::toggleMode() {
  mode = mode == TerminalMode::COLOR ? TerminalMode::ASCII : TerminalMode::COLOR;
}

void TerminalDisplay::setTitle(const std::wstring &title) { SetConsoleTitleW(title.c_str()); }

// tên riêng để cài đặt bên dưới chỉ áp dụng cho console của game
static wchar_t CONSOLE_NAME[] = L"EngineGame3D";

// Console vẽ bằng GPU nằm cạnh file chạy của game. Bản gửi cho người chơi có sẵn nó.
static std::filesystem::path ownConsole() {
  wchar_t program[MAX_PATH];
  GetModuleFileNameW(nullptr, program, MAX_PATH);
  return std::filesystem::path(program).parent_path() / "gpu-console" / "OpenConsole.exe";
}

// Windows không cho chạy thẳng file nằm trong thư mục của Windows Terminal, nên chép ra cạnh
// file chạy của game. Rỗng nếu không chép được.
static std::wstring copyConsole(const std::filesystem::path &source) {
  const auto target = ownConsole();
  auto half = target;
  half += ".tmp"; // chép xong mới đổi tên, tắt máy giữa chừng cũng không để lại file dở
  std::error_code error;
  std::filesystem::create_directories(target.parent_path(), error);
  std::filesystem::copy_file(source, half, std::filesystem::copy_options::overwrite_existing, error);
  if (!error)
    std::filesystem::rename(half, target, error);
  return error ? L"" : target.wstring();
}

// Console phải cùng loại với Windows. Windows chạy chip ARM giả lập được game, còn console thì không.
static bool isArmWindows() {
  USHORT process = 0, machine = 0;
  return IsWow64Process2(GetCurrentProcess(), &process, &machine) && machine == IMAGE_FILE_MACHINE_ARM64;
}

// Lấy bản đi kèm game, không có thì mượn của Windows Terminal trong máy. Rỗng nếu cả hai đều không
// có, hoặc Windows Terminal quá cũ.
static std::wstring findGpuConsole() {
  std::error_code error;
  if (isArmWindows())
    return L"";
  if (const auto own = ownConsole(); std::filesystem::file_size(own, error) > 0 && !error)
    return own.wstring();
  const wchar_t *family = L"Microsoft.WindowsTerminal_8wekyb3d8bbwe";
  UINT32 count = 0, length = 0;
  if (GetPackagesByPackageFamily(family, &count, nullptr, &length, nullptr) !=
          ERROR_INSUFFICIENT_BUFFER || count == 0)
    return L"";
  std::vector<PWSTR> names(count);
  std::vector<wchar_t> text(length);
  if (GetPackagesByPackageFamily(family, &count, names.data(), &length, text.data()) != ERROR_SUCCESS)
    return L"";
  for (const wchar_t *name : names) {
    int major = 0, minor = 0; // tên có dạng Microsoft.WindowsTerminal_1.25.3521.0_x64__...
    if (swscanf_s(name, L"Microsoft.WindowsTerminal_%d.%d", &major, &minor) != 2 ||
        major * 1000 + minor < 1024)
      continue;
    wchar_t folder[MAX_PATH];
    UINT32 size = MAX_PATH;
    if (GetPackagePathByFullName(name, &size, folder) == ERROR_SUCCESS)
      return copyConsole(std::filesystem::path(folder) / "OpenConsole.exe");
  }
  return L"";
}

static bool startConsole(const std::wstring &console, const std::wstring &arguments,
                         wchar_t *title) {
  wchar_t program[MAX_PATH];
  GetModuleFileNameW(nullptr, program, MAX_PATH);
  std::wstring command = L'"' + console + L"\" \"" + program + L"\" " + arguments;
  STARTUPINFOW startup{};
  GetStartupInfoW(&startup); // giữ cách hiện cửa sổ mà người mở game yêu cầu
  startup.dwFlags &= STARTF_USESHOWWINDOW;
  startup.lpReserved2 = nullptr;
  startup.cbReserved2 = 0;
  startup.lpTitle = title;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE,
                      nullptr, nullptr, &startup, &process))
    return false;
  // máy thiếu thứ gì đó thì console chết ngay lúc nạp, khi ấy còn kịp mở bằng cách khác
  DWORD code = 0;
  const bool broken = WaitForSingleObject(process.hProcess, 700) == WAIT_OBJECT_0 &&
                      GetExitCodeProcess(process.hProcess, &code) && code >= 0xC0000000;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return !broken;
}

bool openOwnTerminal(const std::wstring &arguments) {
  const std::wstring gpuConsole = findGpuConsole();
  if (!gpuConsole.empty()) {
    // UseDx là cách Microsoft cho bật vẽ bằng GPU. Ghi vào mục mang tên game nên các console
    // khác trên máy không bị ảnh hưởng.
    const DWORD on = 1;
    const std::wstring key = std::wstring(L"Console\\") + CONSOLE_NAME;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"UseDx", REG_DWORD, &on, sizeof(on)) ==
            ERROR_SUCCESS &&
        startConsole(gpuConsole, arguments + L" --gpu-console", CONSOLE_NAME))
      return true;
  }
  // console cũ mà bật UseDx thì lại càng chậm, nên không được mang cái tên trên
  return startConsole(L"conhost.exe", arguments, nullptr);
}
