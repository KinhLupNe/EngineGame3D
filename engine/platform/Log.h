/**
 * @file Log.h
 * @brief Nhật ký: ghi lại chuyện gì xảy ra, ở file nào, dòng nào
 * @detail Hiện trong cửa sổ biên tập (F12) và ghi ra file. Gọi từ luồng nào cũng được:
 *   Log::warn("Không thấy file " + name);
 * Dòng giống hệt dòng ngay trước thì chỉ tăng số lần, nên lỗi lặp mỗi khung cũng không ngập.
 */
#ifndef LOG_H
#define LOG_H
#include <cstdint>
#include <filesystem>
#include <source_location>
#include <string>
#include <vector>

enum class LogLevel { INFO, WARN, FAIL };

class Log {
public:
  struct Entry {
    LogLevel level;
    std::string text;
    std::string file; // chỉ tên file, không có thư mục
    int line;
    std::string time; // giờ:phút:giây lúc xảy ra gần nhất
    int count;        // lặp lại bao nhiêu lần liên tiếp
    uint64_t number;  // tăng dần, không đổi khi các dòng cũ bị bỏ
  };

  using Place = std::source_location;

  static void info(const std::string &text, const Place &place = Place::current());

  // có gì đó không ổn nhưng vẫn chạy tiếp được
  static void warn(const std::string &text, const Place &place = Place::current());

  static void error(const std::string &text, const Place &place = Place::current());

  // Từ giờ ghi thêm ra file này. File của lần chạy trước được giữ lại, thêm chữ "-truoc" vào tên.
  static void openFile(const std::filesystem::path &path);

  static std::filesystem::path getFile();

  // chép ra, vì luồng khác có thể đang ghi thêm. Chỉ giữ 2000 dòng gần nhất.
  static std::vector<Entry> getEntries();

  // tăng mỗi khi có gì mới, để biết có cần chép lại không
  static uint64_t getVersion();

  static int count(LogLevel level);

  static void clear();
};
#endif
