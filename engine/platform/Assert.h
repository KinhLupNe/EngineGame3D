/**
 * @file Assert.h
 * @brief Kiểm tra điều mà mã tin chắc là đúng. Sai thì dừng ngay, ghi đúng dòng vào nhật ký.
 * @detail Dành cho lỗi của người viết mã, không phải lỗi do file hỏng hay người chơi. Bản chạy nhanh
 * vẫn kiểm tra. Cố ý không ném lỗi: ném thì game chạy tiếp với dữ liệu đã sai.
 *   ASSERT(index < items.size(), "hỏi món không có trong túi");
 */
#ifndef ENGINE_ASSERT_H
#define ENGINE_ASSERT_H
#include "engine/platform/Log.h"
#include <cstdlib>

[[noreturn]] inline void assertFailed(const char *condition, const std::string &why, const Log::Place &place) {
  Log::error("SAI GIẢ ĐỊNH: " + why + "  (" + condition + ")", place);
  std::abort(); // tới tay CrashHandler, có đủ danh sách hàm đang chạy
}

#define ASSERT(condition, why) \
  ((condition) ? static_cast<void>(0) : assertFailed(#condition, why, Log::Place::current()))
#endif
