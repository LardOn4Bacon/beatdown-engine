#pragma once

#include "engine/pcm.hpp"
#include "engine/sfx.hpp"

#include <cstdint>
#include <mutex>
#include <vector>

namespace bd {

// Software mixer. SDL pulls Render() from the audio callback. --audio-test
// calls Render() with no device. Volumes are 0-100.

class Mixer {
 public:
  static constexpr int kRate = 44100;
  static constexpr int kChannels = 2;

  void SetSfxVolume(int percent);
  void SetMusicVolume(int percent);
  int sfx_volume() const;
  int music_volume() const;

  void BindSfx(SfxId id, PcmBuffer pcm);
  void ClearSfx();
  void PlaySfx(SfxId id);

  // Replaces the music voice. loop keeps the track going (a mission CD track).
  void SetMusic(PcmBuffer pcm, bool loop);
  void ClearMusic();
  bool music_active() const;
  void SetMusicPaused(bool paused);

  // Extra stereo-or-mono PCM, resampled onto the music bus (video audio).
  void PushStream(const int16_t* interleaved, int frames, int rate, int channels);

  // Interleaved stereo int16, `frames` frames.
  void Render(int16_t* dst, int frames);

 private:
  struct Voice {
    SfxId id = SfxId::Click;
    double cursor = 0;
    bool on = false;
  };

  int16_t At(const PcmBuffer& pcm, int channel, double frame) const;
  void MixSource(const PcmBuffer& pcm, double& cursor, bool loop, int gain, int frames, int32_t* acc);

  mutable std::mutex mu_;
  int sfx_volume_ = 100;
  int music_volume_ = 100;
  PcmBuffer sfx_[static_cast<int>(SfxId::Count)];
  Voice voices_[12]{};
  PcmBuffer music_{};
  double music_cursor_ = 0;
  bool music_on_ = false;
  bool music_loop_ = false;
  bool music_paused_ = false;
  std::vector<int16_t> stream_;
  size_t stream_read_ = 0;
};

class AudioDevice {
 public:
  AudioDevice() = default;
  ~AudioDevice();

  AudioDevice(const AudioDevice&) = delete;
  AudioDevice& operator=(const AudioDevice&) = delete;

  // Failure is not fatal. The mixer still renders for --audio-test.
  std::string Open(Mixer& mixer);
  void Close();
  bool ok() const { return id_ != 0; }

 private:
  Mixer* mixer_ = nullptr;
  uint32_t id_ = 0;
};

// Quarter-second mix of two tones at half SFX volume and a quiet music tone.
// Written as 44100 Hz stereo 16-bit PCM. No device is opened.
std::string WriteAudioTest(const std::string& path);

}  // namespace bd
