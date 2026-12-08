#include "engine/mixer.hpp"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bd {
namespace {

int ClampPercent(int percent) {
  if (percent < 0) {
    return 0;
  }
  if (percent > 100) {
    return 100;
  }
  return percent;
}

int16_t Clamp16(int value) {
  if (value > 32767) {
    return 32767;
  }
  if (value < -32768) {
    return -32768;
  }
  return static_cast<int16_t>(value);
}

void AudioCallback(void* user, Uint8* stream, int len) {
  auto* mixer = static_cast<Mixer*>(user);
  if (mixer == nullptr || stream == nullptr || len < 4) {
    if (stream != nullptr && len > 0) {
      std::memset(stream, 0, static_cast<size_t>(len));
    }
    return;
  }
  const int frames = len / (static_cast<int>(sizeof(int16_t)) * Mixer::kChannels);
  mixer->Render(reinterpret_cast<int16_t*>(stream), frames);
  const int used = frames * Mixer::kChannels * static_cast<int>(sizeof(int16_t));
  if (used < len) {
    std::memset(stream + used, 0, static_cast<size_t>(len - used));
  }
}

PcmBuffer Tone(int rate, int frames, int16_t amp, int cycles) {
  PcmBuffer pcm;
  pcm.rate = rate;
  pcm.channels = 1;
  pcm.samples.resize(static_cast<size_t>(frames));
  for (int i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(rate);
    const double w = std::sin(2.0 * 3.141592653589793 * cycles * t);
    pcm.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(w * amp));
  }
  return pcm;
}

}  // namespace

void Mixer::SetSfxVolume(int percent) {
  std::lock_guard<std::mutex> lock(mu_);
  sfx_volume_ = ClampPercent(percent);
}

void Mixer::SetMusicVolume(int percent) {
  std::lock_guard<std::mutex> lock(mu_);
  music_volume_ = ClampPercent(percent);
}

int Mixer::sfx_volume() const {
  std::lock_guard<std::mutex> lock(mu_);
  return sfx_volume_;
}

int Mixer::music_volume() const {
  std::lock_guard<std::mutex> lock(mu_);
  return music_volume_;
}

void Mixer::BindSfx(SfxId id, PcmBuffer pcm) {
  std::lock_guard<std::mutex> lock(mu_);
  const int index = static_cast<int>(id);
  if (index < 0 || index >= static_cast<int>(SfxId::Count)) {
    return;
  }
  sfx_[index] = std::move(pcm);
}

void Mixer::ClearSfx() {
  std::lock_guard<std::mutex> lock(mu_);
  for (PcmBuffer& pcm : sfx_) {
    pcm = {};
  }
  for (Voice& voice : voices_) {
    voice.on = false;
  }
}

void Mixer::PlaySfx(SfxId id) {
  std::lock_guard<std::mutex> lock(mu_);
  const int index = static_cast<int>(id);
  if (index < 0 || index >= static_cast<int>(SfxId::Count) || sfx_[index].frames() < 1) {
    return;
  }
  Voice* slot = nullptr;
  for (Voice& voice : voices_) {
    if (!voice.on) {
      slot = &voice;
      break;
    }
  }
  if (slot == nullptr) {
    slot = &voices_[0];
    for (Voice& voice : voices_) {
      if (voice.cursor > slot->cursor) {
        slot = &voice;
      }
    }
  }
  slot->id = id;
  slot->cursor = 0;
  slot->on = true;
}

void Mixer::SetMusic(PcmBuffer pcm, bool loop) {
  std::lock_guard<std::mutex> lock(mu_);
  music_ = std::move(pcm);
  music_cursor_ = 0;
  music_loop_ = loop;
  music_on_ = music_.frames() > 0;
}

void Mixer::ClearMusic() {
  std::lock_guard<std::mutex> lock(mu_);
  music_ = {};
  music_on_ = false;
  music_cursor_ = 0;
}

bool Mixer::music_active() const {
  std::lock_guard<std::mutex> lock(mu_);
  return music_on_ && !music_paused_;
}

void Mixer::SetMusicPaused(bool paused) {
  std::lock_guard<std::mutex> lock(mu_);
  music_paused_ = paused;
}

void Mixer::PushStream(const int16_t* interleaved, int frames, int rate, int channels) {
  if (interleaved == nullptr || frames < 1 || rate < 1000 || (channels != 1 && channels != 2)) {
    return;
  }
  PcmBuffer pcm;
  pcm.rate = rate;
  pcm.channels = channels;
  pcm.samples.assign(interleaved, interleaved + static_cast<size_t>(frames) * static_cast<size_t>(channels));
  const double step = static_cast<double>(rate) / static_cast<double>(kRate);
  const int out_frames = std::max(1, static_cast<int>(std::lround(static_cast<double>(frames) / step)));
  std::vector<int16_t> converted(static_cast<size_t>(out_frames) * kChannels);
  double cursor = 0;
  for (int i = 0; i < out_frames; ++i) {
    const int16_t left = At(pcm, 0, cursor);
    const int16_t right = channels == 2 ? At(pcm, 1, cursor) : left;
    converted[static_cast<size_t>(i) * 2] = left;
    converted[static_cast<size_t>(i) * 2 + 1] = right;
    cursor += step;
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (stream_read_ > 0 && stream_read_ == stream_.size()) {
    stream_.clear();
    stream_read_ = 0;
  }
  stream_.insert(stream_.end(), converted.begin(), converted.end());
}

int16_t Mixer::At(const PcmBuffer& pcm, int channel, double frame) const {
  const int frames = pcm.frames();
  if (frames <= 0) {
    return 0;
  }
  if (frame < 0) {
    frame = 0;
  }
  int i0 = static_cast<int>(frame);
  if (i0 >= frames) {
    i0 = frames - 1;
  }
  int i1 = i0 + 1;
  if (i1 >= frames) {
    i1 = i0;
  }
  const double frac = frame - static_cast<double>(i0);
  int ch = channel;
  if (ch >= pcm.channels) {
    ch = 0;
  }
  const int a = pcm.samples[static_cast<size_t>(i0) * static_cast<size_t>(pcm.channels) + static_cast<size_t>(ch)];
  const int b = pcm.samples[static_cast<size_t>(i1) * static_cast<size_t>(pcm.channels) + static_cast<size_t>(ch)];
  return static_cast<int16_t>(std::lround(static_cast<double>(a) + (static_cast<double>(b - a) * frac)));
}

void Mixer::MixSource(const PcmBuffer& pcm, double& cursor, bool loop, int gain, int frames, int32_t* acc) {
  if (pcm.frames() < 1 || gain == 0) {
    if (gain == 0 && pcm.frames() > 0) {
      const double step = static_cast<double>(pcm.rate) / static_cast<double>(kRate);
      cursor += step * frames;
      if (!loop && cursor >= pcm.frames()) {
        cursor = pcm.frames();
      }
      while (loop && cursor >= pcm.frames()) {
        cursor -= pcm.frames();
      }
    }
    return;
  }
  const double step = static_cast<double>(pcm.rate) / static_cast<double>(kRate);
  for (int i = 0; i < frames; ++i) {
    if (cursor >= pcm.frames()) {
      if (!loop) {
        cursor = pcm.frames();
        return;
      }
      cursor -= pcm.frames();
    }
    const int left = At(pcm, 0, cursor) * gain / 100;
    const int right = (pcm.channels == 2 ? At(pcm, 1, cursor) : At(pcm, 0, cursor)) * gain / 100;
    acc[static_cast<size_t>(i) * 2] += left;
    acc[static_cast<size_t>(i) * 2 + 1] += right;
    cursor += step;
  }
}

void Mixer::Render(int16_t* dst, int frames) {
  if (dst == nullptr || frames < 1) {
    return;
  }
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<int32_t> acc(static_cast<size_t>(frames) * kChannels, 0);
  for (Voice& voice : voices_) {
    if (!voice.on) {
      continue;
    }
    const PcmBuffer& pcm = sfx_[static_cast<int>(voice.id)];
    const double before = voice.cursor;
    MixSource(pcm, voice.cursor, false, sfx_volume_, frames, acc.data());
    if (voice.cursor >= pcm.frames() || (voice.cursor == before && pcm.frames() < 1)) {
      voice.on = false;
    }
  }
  if (music_on_ && !music_paused_) {
    MixSource(music_, music_cursor_, music_loop_, music_volume_, frames, acc.data());
    if (!music_loop_ && music_cursor_ >= music_.frames()) {
      music_on_ = false;
    }
  }
  int filled = 0;
  while (filled < frames && stream_read_ + 1 < stream_.size()) {
    const int gain = music_volume_;
    acc[static_cast<size_t>(filled) * 2] += stream_[stream_read_] * gain / 100;
    acc[static_cast<size_t>(filled) * 2 + 1] += stream_[stream_read_ + 1] * gain / 100;
    stream_read_ += 2;
    ++filled;
  }
  if (stream_read_ > 65536 && stream_read_ == stream_.size()) {
    stream_.clear();
    stream_read_ = 0;
  }
  for (int i = 0; i < frames * kChannels; ++i) {
    dst[i] = Clamp16(acc[static_cast<size_t>(i)]);
  }
}

AudioDevice::~AudioDevice() { Close(); }

std::string AudioDevice::Open(Mixer& mixer) {
  Close();
  mixer_ = &mixer;
  SDL_AudioSpec want{};
  want.freq = Mixer::kRate;
  want.format = AUDIO_S16SYS;
  want.channels = Mixer::kChannels;
  want.samples = 1024;
  want.callback = AudioCallback;
  want.userdata = &mixer;
  SDL_AudioSpec got{};
  const SDL_AudioDeviceID id = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
  if (id == 0) {
    mixer_ = nullptr;
    return std::string("audio device not opened: ") + SDL_GetError();
  }
  if (got.freq != Mixer::kRate || got.format != AUDIO_S16SYS || got.channels != Mixer::kChannels) {
    SDL_CloseAudioDevice(id);
    mixer_ = nullptr;
    return "audio device refused 44100 Hz stereo 16-bit";
  }
  id_ = id;
  SDL_PauseAudioDevice(id, 0);
  return {};
}

void AudioDevice::Close() {
  if (id_ != 0) {
    SDL_CloseAudioDevice(id_);
    id_ = 0;
  }
  mixer_ = nullptr;
}

std::string WriteAudioTest(const std::string& path) {
  Mixer mixer;
  mixer.SetSfxVolume(50);
  mixer.SetMusicVolume(25);
  const int frames = Mixer::kRate / 4;
  mixer.BindSfx(SfxId::Click, Tone(Mixer::kRate, frames, 8000, 440));
  mixer.BindSfx(SfxId::Swing, Tone(Mixer::kRate, frames, 6000, 660));
  mixer.PlaySfx(SfxId::Click);
  mixer.PlaySfx(SfxId::Swing);
  mixer.SetMusic(Tone(Mixer::kRate, frames, 4000, 220), false);
  PcmBuffer out;
  out.rate = Mixer::kRate;
  out.channels = Mixer::kChannels;
  out.samples.resize(static_cast<size_t>(frames) * Mixer::kChannels);
  mixer.Render(out.samples.data(), frames);
  return WriteWav(path, out);
}

}  // namespace bd
