#include "engine/platform/AssetPath.h"
#include <fstream>
#include <iterator>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static std::filesystem::path homeFolder() {
  wchar_t exePath[MAX_PATH];
  GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  return std::filesystem::path(exePath).parent_path();
}

bool isDeveloping() {
  static const bool found = std::filesystem::exists(homeFolder() / "assets-goc.txt");
  return found;
}

std::filesystem::path assetPath(const std::string &name) {
  static const std::filesystem::path folder = [] {
    const auto home = homeFolder();
    // Đang ở máy viết game thì dùng thẳng thư mục trong mã nguồn. Nhờ vậy sửa trong cửa sổ biên
    // tập không bị lần build sau ghi đè. Đưa game sang máy khác thì đường dẫn này không còn.
    std::ifstream stream(home / "assets-goc.txt", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const std::filesystem::path source(std::u8string(text.begin(), text.end()));
    std::error_code ignored;
    return !text.empty() && std::filesystem::is_directory(source, ignored) ? source : home / "assets";
  }();
  return folder / name;
}
