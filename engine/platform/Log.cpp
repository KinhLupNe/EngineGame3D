#include "engine/platform/Log.h"
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
struct Store {
  std::mutex mutex;
  std::deque<Log::Entry> entries;
  std::ofstream file;
  std::filesystem::path path;
  uint64_t version = 0, lastNumber = 0;
  int counts[3] = {};
};

// không bao giờ hủy: lúc chương trình đang tắt vẫn có thể có người ghi nhật ký
Store &store() {
  static Store *instance = new Store;
  return *instance;
}

std::string clockNow() {
  SYSTEMTIME now;
  GetLocalTime(&now);
  char text[16];
  std::snprintf(text, sizeof(text), "%02d:%02d:%02d", now.wHour, now.wMinute, now.wSecond);
  return text;
}

void write(LogLevel level, const std::string &text, const Log::Place &place) {
  std::string file = place.file_name();
  file = file.substr(file.find_last_of("/\\") + 1);
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  s.version++;
  s.counts[static_cast<int>(level)]++;
  const std::string time = clockNow();
  if (!s.entries.empty()) {
    Log::Entry &last = s.entries.back();
    if (last.level == level && last.text == text && last.line == static_cast<int>(place.line()) &&
        last.file == file) {
      last.count++;
      last.time = time;
      return;
    }
    if (last.count > 1 && s.file.is_open())
      s.file << "         ... dòng trên lặp lại " << last.count << " lần\n";
  }
  s.entries.push_back({level, text, file, static_cast<int>(place.line()), time, 1, ++s.lastNumber});
  if (s.entries.size() > 2000)
    s.entries.pop_front();
  static const char *NAMES[] = {"tin ", "nhắc", "LỖI "};
  const std::string line = time + " [" + NAMES[static_cast<int>(level)] + "] " + text + "  (" + file +
                           ":" + std::to_string(place.line()) + ")\n";
  if (s.file.is_open())
    s.file << line << std::flush; // sập ngay sau đó thì dòng này vẫn còn
  const int length = MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, nullptr, 0);
  std::wstring wide(length, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, wide.data(), length);
  OutputDebugStringW(wide.c_str());
}
} // namespace

void Log::info(const std::string &text, const Place &place) { write(LogLevel::INFO, text, place); }

void Log::warn(const std::string &text, const Place &place) { write(LogLevel::WARN, text, place); }

void Log::error(const std::string &text, const Place &place) { write(LogLevel::FAIL, text, place); }

void Log::openFile(const std::filesystem::path &path) {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  s.file.close();
  std::error_code ignored;
  std::filesystem::path before = path;
  before.replace_filename(path.stem().wstring() + L"-truoc" + path.extension().wstring());
  std::filesystem::rename(path, before, ignored);
  s.file.open(path, std::ios::binary | std::ios::trunc);
  s.path = s.file.is_open() ? path : std::filesystem::path();
}

std::filesystem::path Log::getFile() {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  return s.path;
}

std::vector<Log::Entry> Log::getEntries() {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  return {s.entries.begin(), s.entries.end()};
}

uint64_t Log::getVersion() {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  return s.version;
}

int Log::count(LogLevel level) {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  return s.counts[static_cast<int>(level)];
}

void Log::clear() {
  Store &s = store();
  const std::lock_guard lock(s.mutex);
  s.entries.clear();
  s.version++;
  for (int &count : s.counts)
    count = 0;
}
