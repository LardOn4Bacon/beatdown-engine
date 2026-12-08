#include "engine/sfx.hpp"

#include "engine/log.hpp"

namespace bd {

const char* SfxName(SfxId id) {
  switch (id) {
    case SfxId::Click:
      return "click";
    case SfxId::Swing:
      return "swing";
    case SfxId::HitQueen:
      return "hit-queen";
    case SfxId::HitMelee:
      return "hit-melee";
    case SfxId::Explosion:
      return "explosion";
    case SfxId::DeathFemale:
      return "death-female";
    case SfxId::DeathOther:
      return "death-other";
    case SfxId::Whistle:
      return "whistle";
    case SfxId::Cash:
      return "cash";
    case SfxId::Count:
      break;
  }
  return "sfx";
}

void LogSoundBankGap() {
  // TODO(docs/formats/sprite-container.md): BEATDOWN.DAT has 27 PCM WAV
  // entries and no index table. docs/rules names the events (click, swing,
  // hit, explosion, death, whistle, cash) without a sample id. PlaySfx is
  // called at those points and stays silent until a mapping exists.
  Log("sfx: sound events are hooked; no spec maps them to BEATDOWN.DAT WAV indexes");
}

}  // namespace bd
