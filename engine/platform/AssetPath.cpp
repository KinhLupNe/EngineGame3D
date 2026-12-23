#include "engine/platform/AssetPath.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

std::filesystem::path assetPath(const std::string &name) {
  wchar_t exePath[MAX_PATH];
  GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  return std::filesystem::path(exePath).parent_path() / "assets" / name;
}
