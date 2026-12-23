#ifndef IMAGE_FILE_H
#define IMAGE_FILE_H
#include "engine/draw/Image.h"
#include "engine/render/FrameBuffer.h"
#include <filesystem>

// Đọc ảnh PNG, BMP, JPG... bằng bộ đọc ảnh có sẵn của Windows.
// Ảnh không vuông thì tự kéo giãn cho vừa. Lỗi thì ném std::runtime_error.
Texture loadTexture(const std::filesystem::path &path);

// ảnh để vẽ lên màn hình
Image loadImage(const std::filesystem::path &path);

// Ghi khung hình ra file PNG, mỗi điểm thành ô vuông scale x scale để phóng to không bị nhòe
void savePicture(const std::filesystem::path &path, const FrameBuffer &frame, int scale = 1);

// loadTexture nhưng ảnh nằm sẵn trong bộ nhớ, name chỉ dùng để báo lỗi
Texture loadTexture(const void *bytes, size_t size, const std::string &name);
#endif
