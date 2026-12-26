/**
 * @file Profiler.h
 * @brief Đo mỗi phần việc tốn bao nhiêu mili giây, nhớ lại từng khung hình
 * @detail Đặt ProfileScope ở đầu đoạn cần đo, hết khối ngoặc là tính xong:
 *   { ProfileScope scope("tìm đường"); ... }
 * Bấm F3 để xem trong cửa sổ Log. Chỉ dùng ở luồng chính.
 */
#ifndef PROFILER_H
#define PROFILER_H
#include <algorithm>
#include <chrono>
#include <deque>
#include <exception>
#include <string>
#include <vector>

class Profiler {
public:
  struct Entry {
    std::string name;
    float now = 0;      // đang cộng dồn trong khung này
    double total = 0;   // cộng dồn từ lần tổng kết trước
    float peak = 0;
    float shown = 0;    // trung bình mỗi khung trong nửa giây vừa rồi, mili giây
    float shownPeak = 0; // khung tốn nhất trong nửa giây đó
  };

  struct Frame {
    float interval;           // cách khung trước bao nhiêu mili giây, tính bằng đồng hồ thật
    std::vector<float> parts; // khớp với getEntries, khung cũ có thể thiếu những mục mới thêm sau
  };

  static constexpr size_t KEPT = 600; // khoảng mười giây

private:
  using Clock = std::chrono::steady_clock;
  std::vector<Entry> entries; // theo thứ tự gặp lần đầu, không bao giờ bớt
  std::deque<Frame> history;  // cũ trước, mới sau
  Clock::time_point last = Clock::now();
  int frames = 0;
  int skipped = 3; // mấy khung đầu còn đang mở game
  double seconds = 0;

public:
  static Profiler &get() {
    static Profiler profiler;
    return profiler;
  }

  void add(const char *name, double milliseconds) {
    for (Entry &entry : entries)
      if (entry.name == name) {
        entry.now += static_cast<float>(milliseconds);
        return;
      }
    entries.push_back({name, static_cast<float>(milliseconds)});
  }

  // Vừa làm một việc nặng có chủ ý như mở cửa sổ: bỏ mấy khung tới, kẻo tính nhầm là game giật
  void skipFrames() { skipped = 3; }

  // Hết một khung hình. Số trung bình nửa giây mới đổi một lần cho kịp đọc. false là khung này
  // bị bỏ, không tính.
  bool endFrame() {
    const auto now = Clock::now();
    Frame frame{std::chrono::duration<float, std::milli>(now - last).count(), {}};
    last = now;
    if (skipped > 0) {
      skipped--;
      for (Entry &entry : entries)
        entry.now = 0;
      return false;
    }
    frame.parts.reserve(entries.size());
    for (Entry &entry : entries) {
      frame.parts.push_back(entry.now);
      entry.total += entry.now;
      entry.peak = (std::max)(entry.peak, entry.now);
      entry.now = 0;
    }
    seconds += frame.interval / 1000;
    history.push_back(std::move(frame));
    if (history.size() > KEPT)
      history.pop_front();
    frames++;
    if (seconds < 0.5)
      return true;
    for (Entry &entry : entries) {
      entry.shown = static_cast<float>(entry.total / frames);
      entry.shownPeak = entry.peak;
      entry.total = entry.peak = 0;
    }
    frames = 0;
    seconds = 0;
    return true;
  }

  const std::vector<Entry> &getEntries() const { return entries; }

  const std::deque<Frame> &getHistory() const { return history; }

  // hình/giây của 1% khung chậm nhất, để thấy giật mà số trung bình giấu mất
  static float slowestPercent(const std::deque<Frame> &history) {
    if (history.empty())
      return 0;
    std::vector<float> times;
    for (const Frame &frame : history)
      times.push_back(frame.interval);
    std::sort(times.rbegin(), times.rend());
    const size_t count = (std::max)(size_t{1}, times.size() / 100);
    float sum = 0;
    for (size_t i = 0; i < count; i++)
      sum += times[i];
    return 1000 * count / (std::max)(0.001f, sum);
  }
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
    try {
      Profiler::get().add(name, std::chrono::duration<double, std::milli>(Clock::now() - start).count());
    } catch (const std::exception &) {
      // hết bộ nhớ thì bỏ một lần đo, không đáng để sập
    }
  }
};
#endif
