#ifndef PARALLEL_H
#define PARALLEL_H
#include <functional>

// Chia count việc cho mọi nhân CPU: work(first, last) làm các việc từ first tới last - 1.
// Các việc không được ghi vào cùng một chỗ. Chỉ trả về khi tất cả đã xong.
// Gọi lồng nhau thì phần bên trong chạy tuần tự.
void parallelFor(int count, const std::function<void(int first, int last)> &work);
#endif
