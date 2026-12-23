#ifndef IMAGE_FILE_H
#define IMAGE_FILE_H
#include "engine/draw/Image.h"
#include <filesystem>

// Đọc ảnh PNG, BMP, JPG... bằng bộ đọc ảnh có sẵn của Windows.
// Ảnh phải vuông, cạnh là 16, 32, 64... Lỗi thì ném std::runtime_error.
Texture loadTexture(const std::filesystem::path &path);

// ảnh để vẽ lên màn hình
Image loadImage(const std::filesystem::path &path);

// như trên nhưng ảnh nằm sẵn trong bộ nhớ, name chỉ dùng để báo lỗi
Texture loadTexture(const void *bytes, size_t size, const std::string &name);
#endif
