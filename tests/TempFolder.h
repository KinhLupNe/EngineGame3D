#ifndef TEMP_FOLDER_H
#define TEMP_FOLDER_H
#include <filesystem>

// Thư mục tạm của một bộ thử, nằm trong thư mục build, xong thì tự xóa. Mỗi bộ thử một thư mục
// (TEST_FOLDER đặt trong CMakeLists.txt) nên chạy cùng lúc được.
struct TempFolder {
  std::filesystem::path path = TEST_FOLDER;

  TempFolder() {
    clean();
    std::filesystem::create_directories(path);
  }

  ~TempFolder() { clean(); }

  void clean() const {
    std::error_code ignored; // file còn đang mở thì để đó, không đáng để sập
    std::filesystem::remove_all(path, ignored);
  }
};
#endif
