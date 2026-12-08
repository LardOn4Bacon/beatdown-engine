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

  void BindSfx(SfxId id, PcmBuffer pcm, int copies = 1);
  void ClearSfx();
  // Flat, full gain, one shot. The first free copy plays. If every copy is
  // busy, copy 0 restarts. docs/rules/audio-video.md 0x40c4b0.
  void PlaySfx(SfxId id);
  void PlaySfx(SfxId id, float left, float right, bool loop);
  void StopSfx(SfxId id);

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
  static constexpr int kMaxCopies = 3;
  struct Copy {
    double cursor = 0;
    bool on = false;
    bool loop = false;
    float left = 1.f;
    float right = 1.f;
  };
  struct Bank {
    PcmBuffer pcm;
    int copies = 1;
    Copy voice[kMaxCopies]{};
  };

  int16_t At(const PcmBuffer& pcm, int channel, double frame) const;
  void MixSource(const PcmBuffer& pcm, double& cursor, bool loop, int gain, float left, float right, int frames,
                 int32_t* acc);
  void StartCopy(SfxId id, float left, float right, bool loop);

  mutable std::mutex mu_;
  int sfx_volume_ = 100;
  int music_volume_ = 100;
  Bank bank_[static_cast<int>(SfxId::Count)];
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
// music_dir, when set, mixes CD track 2 from that folder into the same WAV.
std::string WriteAudioTest(const std::string& path, const std::string& music_dir = {});

}  // namespace bd
