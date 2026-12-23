/**
 * @file Timers.h
 * @brief Hẹn giờ: mấy giây nữa thì làm việc này, hoặc cứ mấy giây làm một lần
 * @detail Tính theo thời gian trong game, nên tạm dừng hay chạy chậm thì hẹn giờ cũng theo.
 */
#ifndef TIMERS_H
#define TIMERS_H
#include <algorithm>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <vector>

using TimerId = uint32_t;

class Timers {
private:
  struct Timer {
    TimerId id;
    float left;
    float period; // 0 là chỉ làm một lần
    std::function<void()> work;
  };

  std::vector<Timer> timers;
  TimerId lastId = 0;

public:
  TimerId after(float seconds, std::function<void()> work) {
    timers.push_back({++lastId, seconds, 0, std::move(work)});
    return lastId;
  }

  TimerId every(float seconds, std::function<void()> work) {
    if (seconds <= 0)
      throw std::invalid_argument("Repeating timer needs a period above zero");
    timers.push_back({++lastId, seconds, seconds, std::move(work)});
    return lastId;
  }

  // đã xong hoặc đã hủy rồi thì không sao
  void cancel(TimerId id) {
    for (Timer &timer : timers)
      if (timer.id == id)
        timer.id = 0;
  }

  void clear() {
    for (Timer &timer : timers)
      timer.id = 0;
  }

  int getCount() const {
    return static_cast<int>(std::count_if(timers.begin(), timers.end(),
                                          [](const Timer &timer) { return timer.id != 0; }));
  }

  // engine tự gọi mỗi bước. Việc được làm có thể đặt thêm hay hủy hẹn giờ khác.
  void update(float seconds) {
    const size_t count = timers.size(); // cái mới đặt trong lúc này thì tính từ bước sau
    for (size_t i = 0; i < count; i++) {
      timers[i].left -= seconds;
      while (timers[i].id != 0 && timers[i].left <= 0) {
        const auto work = timers[i].work; // chép ra, vì timers có thể nới chỗ trong lúc chạy
        if (timers[i].period > 0)
          timers[i].left += timers[i].period;
        else
          timers[i].id = 0;
        work();
      }
    }
    std::erase_if(timers, [](const Timer &timer) { return timer.id == 0; });
  }
};
#endif
