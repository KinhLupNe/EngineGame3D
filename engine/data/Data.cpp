#include "engine/data/Data.h"
#include "engine/platform/Log.h"
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

static const Data NOTHING;

Data &Data::operator[](const std::string &key) {
  if (!std::holds_alternative<Map>(value))
    value = Map();
  Map &map = std::get<Map>(value);
  for (auto &[name, item] : map)
    if (name == key)
      return item;
  return map.emplace_back(key, Data()).second;
}

const Data &Data::operator[](const std::string &key) const {
  for (const auto &[name, item] : entries())
    if (name == key)
      return item;
  return NOTHING;
}

const Data &Data::operator[](size_t index) const {
  const List *list = std::get_if<List>(&value);
  return list && index < list->size() ? (*list)[index] : NOTHING;
}

void Data::push(Data item) {
  if (!std::holds_alternative<List>(value))
    value = List();
  std::get<List>(value).push_back(std::move(item));
}

size_t Data::size() const {
  if (const List *list = std::get_if<List>(&value))
    return list->size();
  return entries().size();
}

const Data::Map &Data::entries() const {
  static const Map none;
  const Map *map = std::get_if<Map>(&value);
  return map ? *map : none;
}

bool Data::flag(bool fallback) const {
  const bool *found = std::get_if<bool>(&value);
  return found ? *found : fallback;
}

double Data::precise(double fallback) const {
  const double *found = std::get_if<double>(&value);
  return found ? *found : fallback;
}

int Data::whole(int fallback) const {
  const double number = std::round(precise(fallback));
  return number >= -2147483648.0 && number <= 2147483647.0 ? static_cast<int>(number) : fallback;
}

std::string Data::text(const std::string &fallback) const {
  const std::string *found = std::get_if<std::string>(&value);
  return found ? *found : fallback;
}

Vec3 Data::vec3(const Vec3 &fallback) const {
  const List *list = std::get_if<List>(&value);
  if (!list || list->size() != 3)
    return fallback;
  return Vec3((*list)[0].number(fallback.x), (*list)[1].number(fallback.y),
              (*list)[2].number(fallback.z));
}

// ---------------------------- ghi ----------------------------

static void writeText(const std::string &text, std::string &out) {
  out += '"';
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (static_cast<unsigned char>(c) < 0x20) {
      static const char *DIGITS = "0123456789abcdef";
      out += "\\u00";
      out += DIGITS[c >> 4];
      out += DIGITS[c & 15];
    } else {
      out += c;
    }
  }
  out += '"';
}

std::string Data::toText() const {
  std::string out;
  const auto put = [&](const auto &self, const Data &data, int depth) -> void {
    const std::string indent(static_cast<size_t>(depth + 1) * 2, ' ');
    const std::string close(static_cast<size_t>(depth) * 2, ' ');
    if (const bool *flag = std::get_if<bool>(&data.value)) {
      out += *flag ? "true" : "false";
    } else if (const double *number = std::get_if<double>(&data.value)) {
      if (!std::isfinite(*number)) {
        out += "null"; // JSON không ghi được vô cực
        return;
      }
      char digits[40];
      // số float thì ghi gọn theo float, 0.1f ra 0.1 chứ không ra 0.10000000149
      const float small = static_cast<float>(*number);
      const auto end = small == *number ? std::to_chars(digits, digits + 40, small)
                                        : std::to_chars(digits, digits + 40, *number);
      out.append(digits, end.ptr);
    } else if (const std::string *text = std::get_if<std::string>(&data.value)) {
      writeText(*text, out);
    } else if (const List *list = std::get_if<List>(&data.value)) {
      // danh sách toàn số thì viết trên một dòng cho dễ nhìn
      bool simple = true;
      for (const Data &item : *list)
        simple = simple && std::holds_alternative<double>(item.value);
      out += '[';
      for (size_t i = 0; i < list->size(); i++) {
        out += i ? (simple ? ", " : ",") : "";
        if (!simple)
          out += "\n" + indent;
        self(self, (*list)[i], depth + 1);
      }
      out += simple ? "]" : "\n" + close + "]";
    } else if (const Map *map = std::get_if<Map>(&data.value)) {
      out += '{';
      for (size_t i = 0; i < map->size(); i++) {
        out += (i ? ",\n" : "\n") + indent;
        writeText((*map)[i].first, out);
        out += ": ";
        self(self, (*map)[i].second, depth + 1);
      }
      out += map->empty() ? "}" : "\n" + close + "}";
    } else {
      out += "null";
    }
  };
  put(put, *this, 0);
  return out;
}

// ---------------------------- đọc ----------------------------

namespace {
class Reader {
private:
  const std::string &text;
  size_t at = 0;
  int depth = 0;

  [[noreturn]] void fail(const std::string &why) const {
    int line = 1;
    for (size_t i = 0; i < at && i < text.size(); i++)
      line += text[i] == '\n';
    throw std::runtime_error("Bad data at line " + std::to_string(line) + ": " + why);
  }

  char peek() const { return at < text.size() ? text[at] : '\0'; }

  void skipSpace() {
    while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t'))
      at++;
  }

  bool take(char c) {
    skipSpace();
    if (peek() != c || at >= text.size())
      return false;
    at++;
    return true;
  }

  void need(char c) {
    if (!take(c))
      fail(std::string("expected ") + c);
  }

  bool takeWord(const char *word) {
    const std::string wanted(word);
    if (text.compare(at, wanted.size(), wanted) != 0)
      return false;
    at += wanted.size();
    return true;
  }

  unsigned readHex() {
    unsigned code = 0;
    const auto end = at + 4 <= text.size()
                         ? std::from_chars(&text[at], &text[at] + 4, code, 16).ptr : nullptr;
    if (!end || end != &text[at] + 4)
      fail("bad \\u code");
    at += 4;
    return code;
  }

  std::string readText() {
    need('"');
    std::string out;
    while (true) {
      if (at >= text.size())
        fail("text is not closed");
      const char c = text[at++];
      if (c == '"')
        return out;
      if (static_cast<unsigned char>(c) < 0x20)
        fail("line break inside text");
      if (c != '\\') {
        out += c;
        continue;
      }
      const char kind = at < text.size() ? text[at++] : '\0';
      switch (kind) {
      case '"': case '\\': case '/': out += kind; break;
      case 'n': out += '\n'; break;
      case 't': out += '\t'; break;
      case 'r': out += '\r'; break;
      case 'b': out += '\b'; break;
      case 'f': out += '\f'; break;
      case 'u': {
        unsigned code = readHex();
        if (code >= 0xD800 && code < 0xDC00 && takeWord("\\u")) { // chữ ghép từ hai mã
          const unsigned low = readHex();
          if (low < 0xDC00 || low > 0xDFFF)
            fail("bad \\u pair");
          code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
        }
        if (code >= 0xD800 && code < 0xE000)
          fail("bad \\u pair");
        if (code < 0x80) {
          out += static_cast<char>(code);
        } else if (code < 0x800) {
          out += static_cast<char>(0xC0 | code >> 6);
          out += static_cast<char>(0x80 | (code & 63));
        } else if (code < 0x10000) {
          out += static_cast<char>(0xE0 | code >> 12);
          out += static_cast<char>(0x80 | (code >> 6 & 63));
          out += static_cast<char>(0x80 | (code & 63));
        } else {
          out += static_cast<char>(0xF0 | code >> 18);
          out += static_cast<char>(0x80 | (code >> 12 & 63));
          out += static_cast<char>(0x80 | (code >> 6 & 63));
          out += static_cast<char>(0x80 | (code & 63));
        }
        break;
      }
      default: fail("unknown escape");
      }
    }
  }

  Data readNumber() {
    const char *first = text.data() + at, *last = text.data() + text.size();
    double number = 0;
    const auto [end, error] = std::from_chars(first, last, number);
    if (error != std::errc() || !std::isfinite(number))
      fail("not a value");
    at += end - first;
    return number;
  }

  Data readValue() {
    skipSpace();
    if (++depth > 200)
      fail("nested too deeply");
    Data result;
    if (peek() == '{') {
      at++;
      Data::Map map;
      if (!take('}')) {
        do {
          skipSpace();
          std::string key = readText();
          need(':');
          Data item = readValue();
          map.emplace_back(std::move(key), std::move(item));
        } while (take(','));
        need('}');
      }
      result = Data::fromMap(std::move(map));
    } else if (peek() == '[') {
      at++;
      Data::List list;
      if (!take(']')) {
        do
          list.push_back(readValue());
        while (take(','));
        need(']');
      }
      result = Data(std::move(list));
    } else if (peek() == '"') {
      result = Data(readText());
    } else if (takeWord("true")) {
      result = Data(true);
    } else if (takeWord("false")) {
      result = Data(false);
    } else if (!takeWord("null")) {
      result = readNumber();
    }
    depth--;
    return result;
  }

public:
  explicit Reader(const std::string &text) : text(text) {
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) // Notepad hay thêm ba byte này
      at = 3;
  }

  Data read() {
    Data result = readValue();
    skipSpace();
    if (at != text.size())
      fail("extra text at the end");
    return result;
  }
};
} // namespace

Data Data::fromMap(Map map) {
  Data data;
  data.value = std::move(map);
  return data;
}

Data Data::fromText(const std::string &text) { return Reader(text).read(); }

static std::mutex keepLock;

static std::set<std::filesystem::path> &toKeep() {
  static std::set<std::filesystem::path> files;
  return files;
}

static std::filesystem::path tidy(const std::filesystem::path &path) {
  return std::filesystem::absolute(path).lexically_normal();
}

void keepBeforeSaving(const std::filesystem::path &path) {
  const std::lock_guard lock(keepLock);
  toKeep().insert(tidy(path));
}

// cất file đang có sang <tên>.cu, <tên>.cu2...
static void putAside(const std::filesystem::path &path) {
  const std::lock_guard lock(keepLock);
  const auto found = toKeep().find(tidy(path));
  if (found == toKeep().end())
    return;
  if (std::filesystem::exists(path)) {
    std::filesystem::path aside = path;
    aside += ".cu";
    for (int i = 2; std::filesystem::exists(aside); i++) {
      aside = path;
      aside += ".cu" + std::to_string(i);
    }
    std::filesystem::copy_file(path, aside); // không chép được thì ném lỗi, file cũ còn nguyên
    const std::u8string name = aside.filename().u8string();
    Log::warn("Đã cất bản cũ thành " + std::string(name.begin(), name.end()) + " trước khi ghi đè");
  }
  toKeep().erase(found);
}

void saveData(const std::filesystem::path &path, const Data &data) {
  putAside(path);
  std::filesystem::path draft = path;
  draft += ".tmp";
  {
    std::ofstream stream(draft, std::ios::binary);
    stream << data.toText() << '\n';
    stream.close();
    if (!stream)
      throw std::runtime_error("Could not write file: " + path.string());
  }
  // chờ đĩa ghi xong thật, không thì mất điện lúc này là file mới rỗng tuếch mà file cũ đã bị thay
  if (const HANDLE file = CreateFileW(draft.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr); file != INVALID_HANDLE_VALUE) {
    FlushFileBuffers(file);
    CloseHandle(file);
  }
  std::filesystem::rename(draft, path); // thay luôn file cũ
}

std::optional<Data> loadData(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    if (std::filesystem::exists(path)) {
      keepBeforeSaving(path);
      throw std::runtime_error("Could not open file: " + path.string());
    }
    return std::nullopt;
  }
  const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
  try {
    Data data = Data::fromText(text);
    const std::lock_guard lock(keepLock);
    toKeep().erase(tidy(path));
    return data;
  } catch (const std::runtime_error &error) {
    keepBeforeSaving(path);
    throw std::runtime_error(path.string() + ": " + error.what());
  }
}

static std::string saveName;

void setSaveName(const std::string &name) { saveName = name; }

std::filesystem::path savePath(const std::string &name) {
  wchar_t folder[MAX_PATH], program[MAX_PATH];
  // bài thử tự động đặt biến này để không đụng vào ván lưu và cài đặt thật của người chơi
  DWORD length = GetEnvironmentVariableW(L"ENGINE_SAVE_FOLDER", folder, MAX_PATH);
  if (length == 0)
    length = GetEnvironmentVariableW(L"APPDATA", folder, MAX_PATH);
  if (length == 0 || length >= MAX_PATH)
    throw std::runtime_error("Could not find the user data folder");
  GetModuleFileNameW(nullptr, program, MAX_PATH);
  std::filesystem::path own(std::u8string(saveName.begin(), saveName.end()));
  if (saveName.empty()) {
    std::wstring file = std::filesystem::path(program).stem().wstring();
    for (const std::wstring_view tail : {L"_terminal", L"_do_hoa"}) // hai bản của một game dùng chung ván lưu
      if (file.ends_with(tail))
        file.resize(file.size() - tail.size());
    own = file;
  }
  const auto home = std::filesystem::path(folder) / "EngineGame3D" / own;
  std::filesystem::create_directories(home);
  return home / name;
}
