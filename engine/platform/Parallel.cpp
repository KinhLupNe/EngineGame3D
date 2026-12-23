#include "engine/platform/Parallel.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

static thread_local bool insideWork = false;

class WorkerPool {
private:
  std::mutex mutex;
  std::condition_variable wake, finished;
  std::vector<std::thread> threads;
  const std::function<void(int, int)> *work = nullptr;
  int count = 0, chunk = 1;
  std::atomic<int> next = 0;
  int busy = 0;
  unsigned round = 0;
  bool stopping = false;

  // ai rảnh thì lấy phần kế tiếp, phần nặng phần nhẹ tự cân bằng
  void takeWork() {
    insideWork = true;
    for (int first; (first = next.fetch_add(chunk)) < count;)
      (*work)(first, (std::min)(first + chunk, count));
    insideWork = false;
  }

  void live() {
    unsigned seen = 0;
    std::unique_lock lock(mutex);
    while (true) {
      wake.wait(lock, [&] { return stopping || round != seen; });
      if (stopping)
        return;
      seen = round;
      lock.unlock();
      takeWork();
      lock.lock();
      if (--busy == 0)
        finished.notify_one();
    }
  }

public:
  WorkerPool() {
    const int helpers = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 0, 15);
    for (int i = 0; i < helpers; i++)
      threads.emplace_back([this] { live(); });
  }

  ~WorkerPool() {
    {
      const std::lock_guard lock(mutex);
      stopping = true;
    }
    wake.notify_all();
    for (std::thread &thread : threads)
      thread.join();
  }

  void run(int total, const std::function<void(int, int)> &job) {
    {
      const std::lock_guard lock(mutex);
      work = &job;
      count = total;
      chunk = (std::max)(1, total / (static_cast<int>(threads.size() + 1) * 4));
      next = 0;
      busy = static_cast<int>(threads.size());
      round++;
    }
    wake.notify_all();
    takeWork(); // luồng gọi cũng làm chứ không ngồi chờ
    std::unique_lock lock(mutex);
    finished.wait(lock, [&] { return busy == 0; });
  }
};

void parallelFor(int count, const std::function<void(int first, int last)> &work) {
  if (count <= 0)
    return;
  if (insideWork || count == 1) {
    work(0, count);
    return;
  }
  static WorkerPool pool;
  static std::mutex oneCaller; // hai luồng cùng gọi thì lần lượt
  const std::lock_guard lock(oneCaller);
  pool.run(count, work);
}
