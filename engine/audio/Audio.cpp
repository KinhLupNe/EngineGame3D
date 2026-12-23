#include "engine/audio/Audio.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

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

  ma_engine engine{};
  bool silent = false;
  bool paused = false;
  VoiceId lastId = NO_VOICE;
  // thư viện giữ địa chỉ nên mỗi tiếng nằm yên một chỗ
  std::vector<std::unique_ptr<Voice>> voices; // cũ trước, mới sau
  std::unique_ptr<Music> music;
  std::vector<std::unique_ptr<Music>> leaving; // bài cũ đang nhỏ dần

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
      // tiếng lặp thường là tiếng nền nên giữ lại, bỏ tiếng ngắn cũ nhất
      const auto oldest = std::find_if(voices.begin(), voices.end(),
                                       [](const auto &voice) { return !voice->loop; });
      if (oldest == voices.end())
        return NO_VOICE;
      voices.erase(oldest);
    }
    auto voice = std::make_unique<Voice>();
    ma_audio_buffer_ref_init(ma_format_f32, data->channels, data->samples.data(),
                             data->samples.size() / data->channels, &voice->source);
    voice->source.sampleRate = data->rate;
    if (ma_sound_init_from_data_source(&engine, &voice->source,
                                       position ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr,
                                       &voice->sound) != MA_SUCCESS)
      return NO_VOICE;
    voice->id = ++lastId;
    voice->data = std::move(data);
    voice->loop = settings.loop;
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
  impl->silent = output == Output::NONE;
  if (!impl->silent && ma_engine_init(&config, &impl->engine) == MA_SUCCESS)
    return;
  impl->silent = true;
  config.noDevice = MA_TRUE;
  if (ma_engine_init(&config, &impl->engine) != MA_SUCCESS)
    throw std::runtime_error("Could not start audio");
}

Audio::~Audio() {
  impl->voices.clear();
  impl->leaving.clear();
  impl->music.reset();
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
  if (Impl::Voice *voice = impl->find(id))
    ma_sound_set_position(&voice->sound, position.x, position.y, position.z);
}

void Audio::setVolume(VoiceId id, float volume) {
  if (Impl::Voice *voice = impl->find(id))
    ma_sound_set_volume(&voice->sound, volume);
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
                                MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr,
                                nullptr, &next->sound) != MA_SUCCESS)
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
  ma_engine_listener_set_position(&impl->engine, 0, position.x, position.y, position.z);
  ma_engine_listener_set_direction(&impl->engine, 0, forward.x, forward.y, forward.z);
  ma_engine_listener_set_world_up(&impl->engine, 0, up.x, up.y, up.z);
}

void Audio::setMasterVolume(float volume) {
  ma_engine_set_volume(&impl->engine, (std::max)(0.0f, volume));
}

void Audio::setPaused(bool paused) {
  if (paused == impl->paused)
    return;
  impl->paused = paused;
  if (impl->silent)
    return;
  if (paused)
    ma_engine_stop(&impl->engine);
  else
    ma_engine_start(&impl->engine);
}

bool Audio::isPaused() const { return impl->paused; }

void Audio::replace(Sound &place, Sound &&next) {
  // dời vector đi thì các mẫu tiếng vẫn nằm nguyên địa chỉ cũ, luồng phát tiếng không hay biết gì
  const auto old = std::make_shared<const Sound>(std::move(place));
  for (const auto &voice : impl->voices)
    if (voice->data.get() == &place)
      voice->data = old;
  place = std::move(next);
}

void Audio::stopAll() { impl->voices.clear(); }

void Audio::update(float seconds) {
  // không có loa thì không ai kéo thời gian đi, phải tự kéo
  if (impl->silent && !impl->paused)
    mix((std::min)(static_cast<int>(RATE), static_cast<int>(seconds * RATE)));
  std::erase_if(impl->voices, [](const auto &voice) {
    return !ma_sound_is_playing(&voice->sound) || ma_sound_at_end(&voice->sound);
  });
  std::erase_if(impl->leaving, [](const auto &music) { return !ma_sound_is_playing(&music->sound); });
}

std::vector<float> Audio::mix(int frames) {
  if (!impl->silent)
    throw std::logic_error("Audio::mix only works without speakers");
  std::vector<float> out(static_cast<size_t>((std::max)(0, frames)) * 2);
  if (frames > 0)
    ma_engine_read_pcm_frames(&impl->engine, out.data(), frames, nullptr);
  return out;
}
