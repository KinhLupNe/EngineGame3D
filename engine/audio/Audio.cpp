#include "engine/audio/Audio.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#pragma warning(push, 0)
#include "third_party/miniaudio/miniaudio.h"
#pragma warning(pop)

static const ma_uint32 RATE = 48000;
static const size_t MAX_VOICES = 64;

static ma_uint64 toMilliseconds(float seconds) {
  return static_cast<ma_uint64>((std::max)(0.0f, seconds) * 1000);
}

std::shared_ptr<const Sound> loadSound(const std::filesystem::path &path) {
  ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
  ma_decoder decoder;
  if (ma_decoder_init_file_w(path.c_str(), &config, &decoder) != MA_SUCCESS)
    throw std::runtime_error("Could not read sound: " + path.string());
  auto sound = std::make_shared<Sound>();
  sound->channels = static_cast<int>(decoder.outputChannels);
  sound->rate = static_cast<int>(decoder.outputSampleRate);
  std::vector<float> part(static_cast<size_t>(4096) * sound->channels);
  ma_uint64 read = 0;
  while (ma_decoder_read_pcm_frames(&decoder, part.data(), 4096, &read) == MA_SUCCESS && read > 0)
    sound->samples.insert(sound->samples.end(), part.begin(),
                          part.begin() + static_cast<size_t>(read) * sound->channels);
  ma_decoder_uninit(&decoder);
  if (sound->samples.empty())
    throw std::runtime_error("Sound is empty: " + path.string());
  return sound;
}

struct Audio::Impl {
  struct Voice {
    VoiceId id = NO_VOICE;
    std::shared_ptr<const Sound> data; // luồng âm thanh đọc thẳng từ đây, phải sống tới lúc tắt
    ma_audio_buffer_ref source{};
    ma_sound sound{};
    bool loop = false;
    bool held = false; // đang phát dở thì game tạm dừng
    int priority = 0;
    bool placed = false;
    Vec3 position;
    float volume = 1, fullWithin = 0, silentBeyond = 0;

    ~Voice() {
      if (id == NO_VOICE)
        return;
      ma_sound_uninit(&sound);
      ma_audio_buffer_ref_uninit(&source);
    }
  };

  struct Music {
    ma_sound sound{};
    bool ready = false;

    ~Music() {
      if (ready)
        ma_sound_uninit(&sound);
    }
  };

  // Mỗi nhóm có hai tầng: volume là âm lượng, world nằm dưới nó và đứng lại khi tạm dừng game
  struct Group {
    ma_sound_group volume{}, world{};

    ~Group() {
      ma_sound_group_uninit(&world);
      ma_sound_group_uninit(&volume);
    }
  };

  ma_engine engine{};
  std::ofstream captured; // xem capture
  std::map<std::string, std::unique_ptr<Group>> groups;
  Vec3 ear;
  std::vector<std::unique_ptr<Voice>> dying; // vừa bị cắt, đang nhỏ dần trong tích tắc cho khỏi lụp bụp
  // hai số dưới chỉ luồng âm thanh đụng tới
  float level = 1, squeeze = 1;
  std::atomic<float> master = 1;
  bool silent = false;
  bool paused = false;
  VoiceId lastId = NO_VOICE;
  // thư viện giữ địa chỉ nên mỗi tiếng nằm yên một chỗ
  std::vector<std::unique_ptr<Voice>> voices; // cũ trước, mới sau
  std::unique_ptr<Music> music;
  std::vector<std::unique_ptr<Music>> leaving; // bài cũ đang nhỏ dần

  // Chặng cuối, chạy ở luồng âm thanh: âm lượng chung đổi từ từ, và nhiều tiếng to cộng lại quá mức
  // thì ép xuống chứ không để vỡ tiếng.
  static void finish(void *self, float *out, ma_uint64 frames) {
    Impl &impl = *static_cast<Impl *>(self);
    const float wanted = impl.master;
    static const float CEILING = 0.97f, RELEASE = 1.0f / (0.2f * RATE);
    for (ma_uint64 i = 0; i < frames; i++) {
      impl.level += std::clamp(wanted - impl.level, -1.0f / 480, 1.0f / 480);
      float *frame = out + i * 2;
      const float peak = (std::max)(std::abs(frame[0]), std::abs(frame[1])) * impl.level;
      const float allowed = peak > CEILING ? CEILING / peak : 1;
      impl.squeeze = (std::min)(allowed, impl.squeeze + RELEASE);
      frame[0] *= impl.level * impl.squeeze;
      frame[1] *= impl.level * impl.squeeze;
    }
  }

  Group &group(const std::string &name) {
    auto &slot = groups[name.empty() ? "tiếng động" : name];
    if (!slot) {
      slot = std::make_unique<Group>();
      if (ma_sound_group_init(&engine, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &slot->volume) != MA_SUCCESS ||
          ma_sound_group_init(&engine, MA_SOUND_FLAG_NO_SPATIALIZATION, &slot->volume, &slot->world) != MA_SUCCESS)
        throw std::runtime_error("Could not create a sound group");
      if (paused)
        ma_sound_group_stop(&slot->world);
    }
    return *slot;
  }

  float loudnessAt(float volume, bool placed, const Vec3 &position, float fullWithin, float silentBeyond) const {
    if (!placed)
      return volume;
    const Vec3 way = position - ear;
    const float distance = std::sqrt(Vec3::multi(way, way));
    return volume * std::clamp((silentBeyond - distance) / (std::max)(0.01f, silentBeyond - fullWithin), 0.0f, 1.0f);
  }

  void cut(std::unique_ptr<Voice> voice) {
    if (ma_sound_is_playing(&voice->sound)) {
      ma_sound_stop_with_fade_in_milliseconds(&voice->sound, 15);
      dying.push_back(std::move(voice));
    }
  }

  Voice *find(VoiceId id) const {
    for (const auto &voice : voices)
      if (voice->id == id && id != NO_VOICE)
        return voice.get();
    return nullptr;
  }

  VoiceId start(std::shared_ptr<const Sound> data, const PlaySettings &settings,
                const Vec3 *position) {
    if (!data || data->samples.empty())
      throw std::invalid_argument("Cannot play an empty sound");
    if (voices.size() >= MAX_VOICES) {
      // tiếng lặp mà bỏ thì không tự phát lại được, nên giữ hơn tiếng thường cùng mức
      const auto worth = [&](const std::unique_ptr<Voice> &v) {
        return std::tuple(v->priority, v->loop, loudnessAt(v->volume, v->placed, v->position, v->fullWithin, v->silentBeyond));
      };
      const auto least = std::min_element(voices.begin(), voices.end(),
                                          [&](const auto &a, const auto &b) { return worth(a) < worth(b); });
      const float own = position ? loudnessAt(settings.volume, true, *position, settings.fullWithin, settings.silentBeyond) : settings.volume;
      if (std::tuple(settings.priority, settings.loop, own) < worth(*least))
        return NO_VOICE;
      cut(std::move(*least));
      voices.erase(least);
    }
    Group &home = group(settings.group);
    auto voice = std::make_unique<Voice>();
    ma_audio_buffer_ref_init(ma_format_f32, data->channels, data->samples.data(),
                             data->samples.size() / data->channels, &voice->source);
    voice->source.sampleRate = data->rate;
    if (ma_sound_init_from_data_source(&engine, &voice->source,
                                       position ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION,
                                       position ? &home.world : &home.volume, &voice->sound) != MA_SUCCESS)
      return NO_VOICE;
    voice->id = ++lastId;
    voice->data = std::move(data);
    voice->loop = settings.loop;
    voice->priority = settings.priority;
    voice->volume = settings.volume;
    voice->fullWithin = settings.fullWithin;
    voice->silentBeyond = settings.silentBeyond;
    voice->placed = position != nullptr;
    if (position)
      voice->position = *position;
    ma_sound *sound = &voice->sound;
    ma_sound_set_volume(sound, settings.volume);
    ma_sound_set_pitch(sound, settings.pitch);
    ma_sound_set_looping(sound, settings.loop);
    if (position) {
      ma_sound_set_position(sound, position->x, position->y, position->z);
      ma_sound_set_attenuation_model(sound, ma_attenuation_model_linear);
      ma_sound_set_min_distance(sound, settings.fullWithin);
      ma_sound_set_max_distance(sound, (std::max)(settings.silentBeyond, settings.fullWithin + 0.01f));
      ma_sound_set_doppler_factor(sound, 0);
    }
    ma_sound_start(sound);
    voices.push_back(std::move(voice));
    return lastId;
  }
};

Audio::Audio(Output output) : impl(std::make_unique<Impl>()) {
  ma_engine_config config = ma_engine_config_init();
  config.channels = 2;
  config.sampleRate = RATE;
  config.defaultVolumeSmoothTimeInPCMFrames = 480; // đổi âm lượng trong 10 ms, nhảy cái rụp thì nghe lụp bụp
  config.onProcess = Impl::finish;
  config.pProcessUserData = impl.get();
  impl->silent = output == Output::NONE;
  if (!impl->silent && ma_engine_init(&config, &impl->engine) == MA_SUCCESS) {
    impl->group("nhạc");
    impl->group("tiếng động");
    return;
  }
  impl->silent = true;
  config.noDevice = MA_TRUE;
  if (ma_engine_init(&config, &impl->engine) != MA_SUCCESS)
    throw std::runtime_error("Could not start audio");
  impl->group("nhạc");
  impl->group("tiếng động");
}

Audio::~Audio() {
  impl->voices.clear();
  impl->dying.clear();
  impl->leaving.clear();
  impl->music.reset();
  impl->groups.clear();
  ma_engine_uninit(&impl->engine);
}

bool Audio::isSilent() const { return impl->silent; }

VoiceId Audio::play(std::shared_ptr<const Sound> sound, const PlaySettings &settings) {
  return impl->start(std::move(sound), settings, nullptr);
}

VoiceId Audio::playAt(std::shared_ptr<const Sound> sound, const Vec3 &position,
                      const PlaySettings &settings) {
  return impl->start(std::move(sound), settings, &position);
}

void Audio::setPosition(VoiceId id, const Vec3 &position) {
  if (Impl::Voice *voice = impl->find(id)) {
    voice->position = position;
    ma_sound_set_position(&voice->sound, position.x, position.y, position.z);
  }
}

void Audio::setVolume(VoiceId id, float volume) {
  if (Impl::Voice *voice = impl->find(id)) {
    voice->volume = volume;
    ma_sound_set_volume(&voice->sound, volume);
  }
}

void Audio::setPitch(VoiceId id, float pitch) {
  if (Impl::Voice *voice = impl->find(id))
    ma_sound_set_pitch(&voice->sound, pitch);
}

void Audio::stop(VoiceId id, float fadeSeconds) {
  if (Impl::Voice *voice = impl->find(id))
    ma_sound_stop_with_fade_in_milliseconds(&voice->sound, toMilliseconds(fadeSeconds));
}

bool Audio::isPlaying(VoiceId id) const {
  const Impl::Voice *voice = impl->find(id);
  return voice && ma_sound_is_playing(&voice->sound) && !ma_sound_at_end(&voice->sound);
}

int Audio::getVoiceCount() const { return static_cast<int>(impl->voices.size()); }

void Audio::playMusic(const std::filesystem::path &path, float volume, float fadeSeconds) {
  auto next = std::make_unique<Impl::Music>();
  if (ma_sound_init_from_file_w(&impl->engine, path.c_str(),
                                MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION,
                                &impl->group("nhạc").world, nullptr, &next->sound) != MA_SUCCESS)
    throw std::runtime_error("Could not read music: " + path.string());
  next->ready = true;
  stopMusic(fadeSeconds);
  ma_sound_set_looping(&next->sound, MA_TRUE);
  ma_sound_set_volume(&next->sound, volume);
  ma_sound_set_fade_in_milliseconds(&next->sound, 0, 1, toMilliseconds(fadeSeconds));
  ma_sound_start(&next->sound);
  impl->music = std::move(next);
}

void Audio::stopMusic(float fadeSeconds) {
  if (!impl->music)
    return;
  ma_sound_stop_with_fade_in_milliseconds(&impl->music->sound, toMilliseconds(fadeSeconds));
  impl->leaving.push_back(std::move(impl->music));
}

void Audio::setListener(const Vec3 &position, const Vec3 &forward, const Vec3 &up) {
  impl->ear = position;
  ma_engine_listener_set_position(&impl->engine, 0, position.x, position.y, position.z);
  ma_engine_listener_set_direction(&impl->engine, 0, forward.x, forward.y, forward.z);
  ma_engine_listener_set_world_up(&impl->engine, 0, up.x, up.y, up.z);
}

void Audio::setMasterVolume(float volume) { impl->master = (std::max)(0.0f, volume); }

void Audio::setGroupVolume(const std::string &group, float volume) {
  ma_sound_group_set_volume(&impl->group(group).volume, (std::max)(0.0f, volume));
}

std::vector<std::string> Audio::getGroups() const {
  std::vector<std::string> names;
  for (const auto &[name, group] : impl->groups)
    names.push_back(name);
  return names;
}

void Audio::setPaused(bool paused) {
  if (paused == impl->paused)
    return;
  impl->paused = paused;
  for (const auto &[name, group] : impl->groups)
    paused ? ma_sound_group_stop(&group->world) : ma_sound_group_start(&group->world);
  for (const auto &voice : impl->voices) { // tiếng phát thẳng vào tai nằm ngoài tầng world
    if (paused && !voice->placed && ma_sound_is_playing(&voice->sound)) {
      ma_sound_stop(&voice->sound);
      voice->held = true;
    } else if (!paused && std::exchange(voice->held, false)) {
      ma_sound_start(&voice->sound);
    }
  }
}

bool Audio::isPaused() const { return impl->paused; }

void Audio::replace(Sound &place, Sound &&next) {
  // dời vector đi thì các mẫu tiếng vẫn nằm nguyên địa chỉ cũ, luồng phát tiếng không hay biết gì
  const auto old = std::make_shared<const Sound>(std::move(place));
  for (const auto *list : {&impl->voices, &impl->dying})
    for (const auto &voice : *list)
      if (voice->data.get() == &place)
        voice->data = old;
  place = std::move(next);
}

void Audio::stopAll() {
  for (auto &voice : std::exchange(impl->voices, {}))
    impl->cut(std::move(voice));
}

void Audio::update(float seconds) {
  // không có loa thì không ai kéo thời gian đi, phải tự kéo
  if (impl->silent) {
    const std::vector<float> heard = mix((std::min)(static_cast<int>(RATE), static_cast<int>(seconds * RATE + 0.5f)));
    if (impl->captured.is_open())
      impl->captured.write(reinterpret_cast<const char *>(heard.data()), static_cast<std::streamsize>(heard.size() * sizeof(float)));
  }
  const auto over = [](const auto &voice) {
    return !voice->held && (!ma_sound_is_playing(&voice->sound) || ma_sound_at_end(&voice->sound));
  };
  std::erase_if(impl->voices, over);
  std::erase_if(impl->dying, over);
  std::erase_if(impl->leaving, [](const auto &music) { return !ma_sound_is_playing(&music->sound); });
}

void Audio::capture(const std::filesystem::path &path) {
  if (!impl->silent)
    throw std::logic_error("Audio::capture only works without speakers");
  impl->captured.open(path, std::ios::binary);
  if (!impl->captured)
    throw std::runtime_error("Không tạo được file tiếng " + path.string());
}

std::vector<float> Audio::mix(int frames) {
  if (!impl->silent)
    throw std::logic_error("Audio::mix only works without speakers");
  std::vector<float> out(static_cast<size_t>((std::max)(0, frames)) * 2);
  if (frames > 0)
    ma_engine_read_pcm_frames(&impl->engine, out.data(), frames, nullptr);
  return out;
}
