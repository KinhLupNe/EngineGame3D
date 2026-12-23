/**
 * @file Profiler.h
 * @brief Đo mỗi phần việc tốn bao nhiêu mili giây một khung hình
 * @detail Đặt ProfileScope ở đầu đoạn cần đo, hết khối ngoặc là tính xong:
 *   { ProfileScope scope("tìm đường"); ... }
 * Bấm F3 trong game để xem. Chỉ dùng ở luồng chính.
 */
#ifndef PROFILER_H
#define PROFILER_H
#include <chrono>
#include <string>
#include <vector>

class Profiler {
public:
  struct Entry {
    std::string name;
    double total = 0;   // cộng dồn từ lần tổng kết trước
    float shown = 0;    // trung bình mỗi khung, mili giây
  };

private:
  std::vector<Entry> entries; // theo thứ tự gặp lần đầu
  int frames = 0;
  double seconds = 0;

public:
  static Profiler &get() {
    static Profiler profiler;
    return profiler;
  }

  void add(const char *name, double milliseconds) {
    for (Entry &entry : entries)
      if (entry.name == name) {
        entry.total += milliseconds;
        return;
      }
    entries.push_back({name, milliseconds, 0});
  }

  // hết một khung hình. Nửa giây mới đổi số một lần cho kịp đọc.
  void endFrame(double frameSeconds) {
    frames++;
    seconds += frameSeconds;
    if (seconds < 0.5)
      return;
    std::erase_if(entries, [](const Entry &entry) { return entry.total == 0 && entry.shown == 0; });
    for (Entry &entry : entries) {
      entry.shown = static_cast<float>(entry.total / frames);
      entry.total = 0;
    }
    frames = 0;
    seconds = 0;
  }

  const std::vector<Entry> &getEntries() const { return entries; }
};

class ProfileScope {
private:
  using Clock = std::chrono::steady_clock;
  const char *name;
  Clock::time_point start = Clock::now();

public:
  explicit ProfileScope(const char *name) : name(name) {}

  ProfileScope(const ProfileScope &) = delete;
  ProfileScope &operator=(const ProfileScope &) = delete;

  ~ProfileScope() {
    Profiler::get().add(name, std::chrono::duration<double, std::milli>(Clock::now() - start).count());
  }
};
#endif
