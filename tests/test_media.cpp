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
  mixer.BindSfx(bd::SfxId::Whoosh, Constant(bd::Mixer::kRate, 4, 1, 500));
  mixer.PlaySfx(bd::SfxId::Click);
  mixer.PlaySfx(bd::SfxId::Whoosh);
  int16_t out[8] = {};
  mixer.Render(out, 4);
  for (int i = 0; i < 8; ++i) {
    CHECK(out[i] == 1500);
  }

  mixer.SetSfxVolume(50);
  mixer.PlaySfx(bd::SfxId::Click);
  mixer.PlaySfx(bd::SfxId::Whoosh);
  mixer.Render(out, 4);
  for (int i = 0; i < 8; ++i) {
    CHECK(out[i] == 750);
  }

  mixer.SetSfxVolume(100);
  mixer.BindSfx(bd::SfxId::Explosion, Constant(bd::Mixer::kRate, 2, 1, 30000), 2);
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

void TestSpec() {
  CHECK(bd::SfxEntry(bd::SfxId::Gunshot) == 38);
  CHECK(bd::SfxEntry(bd::SfxId::Burst) == 39);
  CHECK(bd::SfxEntry(bd::SfxId::HeavyShot) == 41);
  CHECK(bd::SfxEntry(bd::SfxId::Flame) == 36);
  CHECK(bd::SfxEntry(bd::SfxId::Whoosh) == 46);
  CHECK(bd::SfxEntry(bd::SfxId::HitMelee) == 40);
  CHECK(bd::SfxEntry(bd::SfxId::HitQueen) == 42);
  CHECK(bd::SfxEntry(bd::SfxId::Explosion) == 35);
  CHECK(bd::SfxEntry(bd::SfxId::DeathOther) == 34);
  CHECK(bd::SfxEntry(bd::SfxId::DeathFemale) == 33);
  CHECK(bd::SfxEntry(bd::SfxId::Click) == 32);
  CHECK(bd::SfxEntry(bd::SfxId::Cash) == 31);
  CHECK(bd::SfxEntry(bd::SfxId::Whistle) == 48);
  CHECK(bd::SfxEntry(bd::SfxId::UnderAttack) == 22);
  CHECK(bd::SfxEntry(bd::SfxId::Recruit) == 58);
  CHECK(bd::SfxEntry(bd::SfxId::GiveCash) == 47);
  CHECK(bd::SfxEntry(bd::SfxId::AmmoClick) == 37);
  CHECK(bd::SfxEntry(bd::SfxId::ShopOpen) == 28);
  CHECK(bd::SfxEntry(bd::SfxId::Nopain) == 29);
  CHECK(bd::SfxEntry(bd::SfxId::Crazz) == 25);
  CHECK(bd::SfxEntry(bd::SfxId::HealV) == 26);
  CHECK(bd::SfxEntry(bd::SfxId::HealX) == 27);
  CHECK(bd::SfxEntry(bd::SfxId::MenuHold) == 30);
  CHECK(bd::SfxEntry(bd::SfxId::MenuConfirm) == 43);
  CHECK(bd::SfxEntry(bd::SfxId::MenuClick) == 44);
  CHECK(bd::SfxCopies(bd::SfxId::MenuClick) == 3);
  CHECK(bd::SfxEntry(bd::SfxId::Typing) == 45);
  for (int id = 0; id < static_cast<int>(bd::SfxId::Count); ++id) {
    CHECK(bd::SfxEntry(static_cast<bd::SfxId>(id)) != 24);
  }

  const bd::PanVolume centre = bd::PositionalPan(9, 4, 0, 4 * 33, 640);
  CHECK(centre.play);
  CHECK(std::fabs(centre.left - 1.0) < 1e-9);
  CHECK(std::fabs(centre.right - 1.0) < 1e-9);
  const bd::PanVolume wide = bd::PositionalPan(9, 4, 800, 600, 800);
  CHECK(wide.play);
  const bd::PanVolume far = bd::PositionalPan(9 + 334, 4, 0, 4 * 33, 640);
  CHECK(!far.play);
  const bd::PanVolume one = bd::PositionalPan(11, 4, 0, 4 * 33, 640);
  CHECK(one.play);
  CHECK(one.left < one.right);

  CHECK(bd::kMenuTrack == 2);
  CHECK(bd::kWinTrack == 3);
  CHECK(bd::kLossTrack == 4);
  CHECK(bd::kDiscTracks == 15);
  int count[16] = {};
  for (uint32_t t = 0; t < 15; ++t) {
    const int track = bd::RandomCdTrack(t, bd::kDiscTracks);
    CHECK(track >= 5);
    CHECK(track <= 14);
    count[track] += 1;
  }
  for (int track = 5; track <= 9; ++track) {
    CHECK(count[track] == 2);
  }
  for (int track = 10; track <= 14; ++track) {
    CHECK(count[track] == 1);
  }
  CHECK(bd::RandomCdTrack(0, 4) == 0);
  CHECK(bd::MissionCdTrack(0, 3, 15) == 8);
  CHECK(bd::MissionCdTrack(1, 12, 15) == 12);
  CHECK(bd::MissionCdTrack(7, 0, 15) == 7);
  CHECK(bd::MissionCdTrack(0x10007, 0, 15) == 7);
  CHECK(bd::MissionCdTrack(15, 0, 15) == 15);
  CHECK(bd::MissionCdTrack(16, 0, 15) == 0);

  CHECK(std::string(bd::kStartupMovies[0]) == "HOT_B.SMK");
  CHECK(std::string(bd::kStartupMovies[1]) == "SOAR.SMK");
  CHECK(std::string(bd::kStartupMovies[2]) == "STANSUNG.SMK");
  CHECK(bd::kStartupMovieCount == 3);
  CHECK(std::string(bd::kEndingMovie) == "NICHODON.SMK");
}

void TestMusicPick() {

  const auto dir = std::filesystem::temp_directory_path() / "beatdown-music-scan";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  {
    std::ofstream(dir / "TRACK02.WAV") << "x";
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
  settings.skirmish_difficulty = 0;
  settings.skirmish_difficulty_set = true;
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
  CHECK(loaded.skirmish_difficulty == 0);
  CHECK(loaded.skirmish_difficulty_set);
  std::ifstream in(dir / "settings.cfg");
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(text.find("skirmish_difficulty=easy") != std::string::npos);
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

void TestAudioTestMusic() {
  const auto root = std::filesystem::temp_directory_path() / "beatdown-audio-test-music";
  std::filesystem::remove_all(root);
  const auto quiet = root / "quiet";
  const auto loud = root / "loud";
  std::filesystem::create_directories(quiet);
  std::filesystem::create_directories(loud);
  const int frames = bd::Mixer::kRate / 4;
  bd::PcmBuffer tone = Constant(bd::Mixer::kRate, frames, bd::Mixer::kChannels, 0);
  CHECK(bd::WriteWav((quiet / "TRACK02.WAV").string(), tone).empty());
  tone = Constant(bd::Mixer::kRate, frames, bd::Mixer::kChannels, 16000);
  CHECK(bd::WriteWav((loud / "TRACK02.WAV").string(), tone).empty());
  const auto quiet_out = root / "quiet.wav";
  const auto loud_out = root / "loud.wav";
  CHECK(bd::WriteAudioTest(quiet_out.string(), quiet.string()).empty());
  CHECK(bd::WriteAudioTest(loud_out.string(), loud.string()).empty());
  bd::PcmBuffer quiet_pcm;
  bd::PcmBuffer loud_pcm;
  const auto read = [](const std::filesystem::path& path, bd::PcmBuffer& pcm) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return bd::ReadWav(bytes.data(), bytes.size(), pcm);
  };
  CHECK(read(quiet_out, quiet_pcm).empty());
  CHECK(read(loud_out, loud_pcm).empty());
  CHECK(quiet_pcm.samples != loud_pcm.samples);
  std::filesystem::remove_all(root);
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
  {
    std::ofstream out(path, std::ios::binary);
    const unsigned char header[] = {'S', 'M', 'K', '2', 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    out.write(reinterpret_cast<const char*>(header), sizeof header);
  }
  bd::SmackerMovie partial;
  CHECK(!partial.Open(path.string()).empty());
  CHECK(!partial.open());
  {
    std::vector<unsigned char> header(104, 0);
    header[0] = 'S';
    header[1] = 'M';
    header[2] = 'K';
    header[3] = '2';
    header[4] = 1;
    header[8] = 1;
    header[12] = 1;
    header[16] = 1;
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
  }
  bd::SmackerMovie allocated;
  CHECK(!allocated.Open(path.string()).empty());
  CHECK(!allocated.open());
  const auto png = std::filesystem::temp_directory_path() / "beatdown-bad-frame.png";
  CHECK(!bd::WriteVideoTest(path.string(), 1, png.string()).empty());
  CHECK(!std::filesystem::exists(png));
  std::filesystem::remove(path);
}

}  // namespace

void MediaPhase(const char* name) {
  if (std::getenv("BEATDOWN_TEST_TRACE") == nullptr) {
    return;
  }
  std::cerr << "phase media-" << name << '\n';
  std::cerr.flush();
}

int TestMedia() {
  MediaPhase("mixer");
  TestMixer();
  MediaPhase("spec");
  TestSpec();
  MediaPhase("music");
  TestMusicPick();
  MediaPhase("audio-test");
  TestAudioTestMusic();
  MediaPhase("settings");
  TestSettings();
  MediaPhase("smacker");
  TestSmackerFailure();
  MediaPhase("done");
  return g_failed;
}
