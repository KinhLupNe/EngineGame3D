/**
 * @file Audio.h
 * @brief Tiếng động, tiếng phát ra từ một chỗ trong thế giới, và nhạc nền
 */
#ifndef AUDIO_H
#define AUDIO_H
#include "engine/math/Math.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// một tiếng đã nằm sẵn trong bộ nhớ, phát chồng lên nhau bao nhiêu lần cũng được
struct Sound {
  std::vector<float> samples; // từ -1 tới 1, nhiều kênh thì xen kẽ trái phải trái phải
  int channels = 1;
  int rate = 48000;

  float getSeconds() const { return static_cast<float>(samples.size() / channels) / rate; }
};

// WAV, MP3 hoặc FLAC. Lỗi thì ném std::runtime_error.
std::shared_ptr<const Sound> loadSound(const std::filesystem::path &path);

using VoiceId = uint32_t; // một lần phát
inline constexpr VoiceId NO_VOICE = 0;

struct PlaySettings {
  float volume = 1; // 1 là nguyên gốc
  float pitch = 1;  // 2 là cao gấp đôi và nhanh gấp đôi. Đổi nhẹ mỗi lần phát thì đỡ nhàm.
  bool loop = false;
  float fullWithin = 2;   // chỉ cho playAt: gần hơn mức này thì to hết cỡ
  float silentBeyond = 30; // xa hơn mức này thì không nghe thấy
  // Đang phát quá 64 tiếng thì bỏ tiếng có số này nhỏ nhất, cùng số thì bỏ tiếng nghe nhỏ nhất. Lời
  // thoại nên để 1.
  int priority = 0;
  std::string group; // để chỉnh âm lượng riêng, trống là "tiếng động". Nhạc nền là "nhạc".
};

class Audio {
public:
  enum class Output {
    SPEAKERS, // máy không có loa thì tự chuyển sang NONE, game vẫn chạy
    NONE      // tính đủ mọi thứ nhưng không ra tiếng, lấy kết quả bằng mix
  };

private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  explicit Audio(Output output = Output::SPEAKERS);

  ~Audio();

  Audio(const Audio &) = delete;
  Audio &operator=(const Audio &) = delete;

  bool isSilent() const;

  // Phát thẳng vào tai, cho tiếng bấm nút chẳng hạn. Có quá nhiều tiếng một lúc thì bỏ tiếng cũ.
  VoiceId play(std::shared_ptr<const Sound> sound, const PlaySettings &settings = {});

  // phát từ một chỗ trong thế giới, xa thì nhỏ, bên nào thì nghe bên đó
  VoiceId playAt(std::shared_ptr<const Sound> sound, const Vec3 &position,
                 const PlaySettings &settings = {});

  // Các hàm dưới nhận cả tiếng đã phát xong, khi đó không làm gì.
  void setPosition(VoiceId voice, const Vec3 &position);

  void setVolume(VoiceId voice, float volume);

  void setPitch(VoiceId voice, float pitch);

  void stop(VoiceId voice, float fadeSeconds = 0.02f);

  bool isPlaying(VoiceId voice) const;

  int getVoiceCount() const;

  // Nhạc nền, lặp mãi, đọc dần từ file nên bài dài không tốn bộ nhớ.
  // Đang có bài khác thì bài cũ nhỏ dần trong lúc bài mới to dần.
  void playMusic(const std::filesystem::path &path, float volume = 1, float fadeSeconds = 1);

  void stopMusic(float fadeSeconds = 1);

  // tai đang ở đâu, quay mặt về đâu, thường là theo camera
  void setListener(const Vec3 &position, const Vec3 &forward, const Vec3 &up = Vec3(0, 1, 0));

  // âm lượng chung, 0 là im hết
  void setMasterVolume(float volume);

  // Âm lượng của một nhóm, nhân với âm lượng chung. Đặt trước khi có tiếng nào thuộc nhóm cũng được.
  void setGroupVolume(const std::string &group, float volume);

  // những nhóm đã được nhắc tới, luôn có "nhạc" và "tiếng động"
  std::vector<std::string> getGroups() const;

  // Dừng mọi tiếng và nhạc tại chỗ, bật lại thì phát tiếp. Tiếng play trong lúc dừng thì vẫn nghe, để
  // còn bấm nút trong menu tạm dừng.
  void setPaused(bool paused);

  bool isPaused() const;

  // Thay ruột của một tiếng đã nạp. Chỗ nào đang phát dở thì phát nốt bản cũ.
  void replace(Sound &place, Sound &&next);

  // tắt mọi tiếng động, nhạc nền vẫn chạy
  void stopAll();

  // engine tự gọi mỗi khung: dọn những tiếng đã phát xong
  void update(float seconds);

  // Chỉ cho Output::NONE: mọi tiếng từ giờ ghi ra file thô, số thực 32 bit, hai kênh, 48000 mẫu một giây.
  // Dùng khi xuất phim từ một lượt đã ghi: tiếng đi đúng theo nhịp của game chứ không theo đồng hồ.
  void capture(const std::filesystem::path &path);

  // chỉ cho Output::NONE: lấy đoạn tiếng kế tiếp, hai kênh xen kẽ, 48000 mẫu một giây
  std::vector<float> mix(int frames);
};
#endif
