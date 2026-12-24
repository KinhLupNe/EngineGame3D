/**
 * @file CrashHandler.h
 * @brief Game sập thì ghi lại sập vì gì, đang chạy tới hàm nào, dòng nào
 */
#ifndef CRASH_HANDLER_H
#define CRASH_HANDLER_H
#include <filesystem>
#include <string>

// Gọi một lần lúc mở game. Khi sập, ghi vào nhật ký danh sách hàm đang chạy, và ghi file sap.dmp
// vào folder để mở bằng Visual Studio. showBox: hiện hộp báo cho người chơi biết.
void installCrashHandler(const std::filesystem::path &folder, bool showBox = true);

// Việc phải làm trước khi chương trình tắt vì sập, ví dụ trả terminal về như cũ. Chỉ nhớ một việc.
void beforeDying(void (*work)());

// Lỗi (throw) gần nhất ở luồng này được ném ra từ hàm nào, dòng nào, hàm nào gọi nó. Mỗi dòng một
// hàm, gần nhất trước. Gọi trong catch, vì lúc đó không còn cách nào khác để biết.
std::string describeLastThrow();
#endif
