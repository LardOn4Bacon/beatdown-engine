#include "engine/mixer.hpp"
#include "engine/music.hpp"
#include "engine/pcm.hpp"
#include "engine/settings.hpp"
#include "engine/smk.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

void Check(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << ": " << text << '\n';
    ++g_failed;
  }
}

#define CHECK(cond) Check(static_cast<bool>(cond), #cond, __LINE__)

bd::PcmBuffer Constant(int rate, int frames, int channels, int16_t value) {
  bd::PcmBuffer pcm;
  pcm.rate = rate;
  pcm.channels = channels;
  pcm.samples.assign(static_cast<size_t>(frames * channels), value);
  return pcm;
}

void TestMixer() {
  bd::Mixer mixer;
  mixer.SetSfxVolume(100);
  mixer.BindSfx(bd::SfxId::Click, Constant(bd::Mixer::kRate, 4, 1, 1000));
  mixer.BindSfx(bd::SfxId::Swing, Constant(bd::Mixer::kRate, 4, 1, 500));
  mixer.PlaySfx(bd::SfxId::Click);
  mixer.PlaySfx(bd::SfxId::Swing);
  int16_t out[8] = {};
  mixer.Render(out, 4);
  for (int i = 0; i < 8; ++i) {
    CHECK(out[i] == 1500);
  }

  mixer.SetSfxVolume(50);
  mixer.PlaySfx(bd::SfxId::Click);
  mixer.PlaySfx(bd::SfxId::Swing);
  mixer.Render(out, 4);
  for (int i = 0; i < 8; ++i) {
    CHECK(out[i] == 750);
  }

  mixer.SetSfxVolume(100);
  mixer.BindSfx(bd::SfxId::Explosion, Constant(bd::Mixer::kRate, 2, 1, 30000));
  mixer.PlaySfx(bd::SfxId::Explosion);
  mixer.PlaySfx(bd::SfxId::Explosion);
  mixer.Render(out, 2);
  CHECK(out[0] == 32767);
  CHECK(out[1] == 32767);

  mixer.ClearSfx();
  mixer.PlaySfx(bd::SfxId::Click);
  mixer.Render(out, 2);
  CHECK(out[0] == 0);
  CHECK(out[1] == 0);

  bd::PcmBuffer wav = Constant(22050, 2, 2, 1000);
  const auto path = std::filesystem::temp_directory_path() / "beatdown-mix.wav";
  CHECK(bd::WriteWav(path.string(), wav).empty());
  bd::PcmBuffer back;
  {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(bd::ReadWav(bytes.data(), bytes.size(), back).empty());
  }
  CHECK(back.rate == 22050);
  CHECK(back.channels == 2);
  CHECK(back.frames() == 2);
  CHECK(back.samples[0] == 1000);
  CHECK(back.samples[3] == 1000);
  std::filesystem::remove(path);

  const uint8_t junk[] = {'O', 'g', 'g', 'S', 0, 0, 0, 0};
  bd::PcmBuffer ogg;
  CHECK(!bd::LoadPcmBytes(junk, sizeof junk, "ogg", ogg).empty());
  const uint8_t flac[] = {'f', 'L', 'a', 'C', 0, 0, 0, 0};
  CHECK(!bd::LoadPcmBytes(flac, sizeof flac, "flac", ogg).empty());
}

void TestMusicPick() {
  std::vector<bd::MusicFile> files(3);
  files[0].number = 1;
  files[0].path = "track01.wav";
  files[1].number = 5;
  files[1].path = "track05.ogg";
  files[2].number = 12;
  files[2].path = "track12.flac";
  std::string why;
  CHECK(bd::PickMissionTrack(files, 0, 0, &why) == "track05.ogg");
  CHECK(why.empty());
  CHECK(bd::PickMissionTrack(files, 1, 1, &why) == "track12.flac");
  CHECK(bd::PickMissionTrack(files, 5, 0, &why) == "track05.ogg");
  CHECK(bd::PickMissionTrack(files, 7, 0, &why).empty());
  CHECK(!why.empty());

  const auto dir = std::filesystem::temp_directory_path() / "beatdown-music-scan";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  {
    std::ofstream(dir / "track02.wav") << "x";
    std::ofstream(dir / "note.txt") << "no";
    std::ofstream(dir / "song.ogg") << "x";
  }
  const bd::MusicLibrary library = bd::ScanMusicDir(dir.string());
  CHECK(library.error.empty());
  CHECK(library.files.size() == 2);
  CHECK(library.files[0].number == 2);
  CHECK(library.files[1].number == -1);
  std::filesystem::remove_all(dir);
}

void TestSettings() {
  const auto dir = std::filesystem::temp_directory_path() / "beatdown-settings-roundtrip";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::string previous = std::getenv("BEATDOWN_CONFIG_DIR") ? std::getenv("BEATDOWN_CONFIG_DIR") : "";
  setenv("BEATDOWN_CONFIG_DIR", dir.string().c_str(), 1);
  {
    std::ofstream out(dir / "settings.cfg");
    out << "# keep\n";
    out << "data=/games/Beatdown\n";
    out << "music_volume=1\n";
  }
  bd::Settings settings;
  settings.music_volume = 40;
  settings.sfx_volume = 70;
  settings.skip_intro = true;
  settings.scale_mode = 2;
  settings.show_fps = false;
  settings.show_fps_set = true;
  std::string error;
  CHECK(bd::SaveSettings(settings, &error));
  CHECK(error.empty());
  const bd::Settings loaded = bd::LoadSettings(&error);
  CHECK(loaded.music_volume == 40);
  CHECK(loaded.sfx_volume == 70);
  CHECK(loaded.skip_intro);
  CHECK(loaded.scale_mode == 2);
  CHECK(!loaded.show_fps);
  CHECK(loaded.show_fps_set);
  std::ifstream in(dir / "settings.cfg");
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(text.find("data=/games/Beatdown") != std::string::npos);
  CHECK(text.find("# keep") != std::string::npos);
  CHECK(bd::ConfValue(text, "music") == "");
  CHECK(bd::ConfValue("music = \"/rips\"\n", "music") == "/rips");
  if (previous.empty()) {
    unsetenv("BEATDOWN_CONFIG_DIR");
  } else {
    setenv("BEATDOWN_CONFIG_DIR", previous.c_str(), 1);
  }
  std::filesystem::remove_all(dir);
}

void TestSmackerFailure() {
  bd::SmackerMovie movie;
  const std::string missing = movie.Open("/no/such/beatdown-movie.smk");
  CHECK(!missing.empty());
  CHECK(!movie.open());
  const auto path = std::filesystem::temp_directory_path() / "beatdown-bad.smk";
  {
    std::ofstream out(path, std::ios::binary);
    const char junk[] = "SMK2not-a-real-movie";
    out.write(junk, sizeof junk - 1);
  }
  bd::SmackerMovie bad;
  CHECK(!bad.Open(path.string()).empty());
  CHECK(!bad.open());
  const auto png = std::filesystem::temp_directory_path() / "beatdown-bad-frame.png";
  CHECK(!bd::WriteVideoTest(path.string(), 1, png.string()).empty());
  CHECK(!std::filesystem::exists(png));
  std::filesystem::remove(path);
}

}  // namespace

int TestMedia() {
  TestMixer();
  TestMusicPick();
  TestSettings();
  TestSmackerFailure();
  return g_failed;
}
