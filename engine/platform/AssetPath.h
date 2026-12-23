#ifndef ASSET_PATH_H
#define ASSET_PATH_H
#include <filesystem>
#include <string>

// Đường dẫn tới file trong thư mục assets nằm cạnh file .exe.
// Nhờ vậy chạy từ thư mục nào, chép game đi đâu cũng tìm thấy.
std::filesystem::path assetPath(const std::string &name);
#endif
