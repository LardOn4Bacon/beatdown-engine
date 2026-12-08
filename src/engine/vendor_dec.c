/* Decoders for music the user ripped from their own CD.
   stb_vorbis is public domain. dr_flac is public domain or MIT-0.
   Both live under third_party/. This file is the only place they are compiled. */

#include "vendor_dec.h"

#include <stdlib.h>
#include <string.h>

#define STB_VORBIS_NO_STDIO
#include "stb_vorbis.c"

#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

void bd_free_samples(short* samples) { free(samples); }

/* A ripped track, not a stream. Also stops a short garbage file from being
   expanded without limit: on aarch64 that path ran until std::bad_alloc. */
enum { kMaxSeconds = 20 * 60 };

static int pcm_ok(int channels, int rate) {
  if (channels != 1 && channels != 2) {
    return 0;
  }
  if (rate < 1000 || rate > 192000) {
    return 0;
  }
  return 1;
}

int bd_decode_vorbis(const unsigned char* data, int size, int* channels, int* rate, short** samples) {
  int error = 0;
  int ch;
  int hz;
  int frames = 0;
  int offset = 0;
  int total;
  int cap_frames;
  int calls = 0;
  short* pcm;
  stb_vorbis* vorbis;
  if (data == NULL || size < 64 || channels == NULL || rate == NULL || samples == NULL) {
    return -1;
  }
  *samples = NULL;
  vorbis = stb_vorbis_open_memory(data, size, &error, NULL);
  if (vorbis == NULL) {
    return -1;
  }
  ch = vorbis->channels;
  hz = (int)vorbis->sample_rate;
  if (!pcm_ok(ch, hz)) {
    stb_vorbis_close(vorbis);
    return -1;
  }
  {
    long long cap64 = (long long)hz * (long long)kMaxSeconds;
    const long long by_size = (long long)size * 64LL;
    if (cap64 > by_size) {
      cap64 = by_size;
    }
    if (cap64 < ch) {
      cap64 = ch;
    }
    if (cap64 > 2000000000LL) {
      cap64 = 2000000000LL;
    }
    cap_frames = (int)cap64;
  }
  total = ch * 4096;
  if (total > cap_frames * ch) {
    total = cap_frames * ch;
  }
  pcm = (short*)malloc((size_t)total * sizeof(short));
  if (pcm == NULL) {
    stb_vorbis_close(vorbis);
    return -1;
  }
  for (;;) {
    int room;
    int n;
    if (frames >= cap_frames || ++calls > 200000) {
      free(pcm);
      stb_vorbis_close(vorbis);
      return -1;
    }
    room = total - offset;
    if (room < ch) {
      int next = total * 2;
      short* grown;
      if (next / ch > cap_frames) {
        next = cap_frames * ch;
      }
      if (next <= total) {
        free(pcm);
        stb_vorbis_close(vorbis);
        return -1;
      }
      grown = (short*)realloc(pcm, (size_t)next * sizeof(short));
      if (grown == NULL) {
        free(pcm);
        stb_vorbis_close(vorbis);
        return -1;
      }
      pcm = grown;
      total = next;
      room = total - offset;
    }
    n = stb_vorbis_get_frame_short_interleaved(vorbis, ch, pcm + offset, room);
    if (n <= 0) {
      break;
    }
    frames += n;
    offset += n * ch;
  }
  stb_vorbis_close(vorbis);
  if (frames <= 0) {
    free(pcm);
    return -1;
  }
  *channels = ch;
  *rate = hz;
  *samples = pcm;
  return frames;
}

int bd_decode_flac(const unsigned char* data, int size, int* channels, int* rate, short** samples) {
  drflac* flac;
  drflac_uint64 frames;
  drflac_uint64 got;
  int ch;
  int hz;
  short* out;
  if (data == NULL || size < 64 || channels == NULL || rate == NULL || samples == NULL) {
    return -1;
  }
  *samples = NULL;
  flac = drflac_open_memory(data, (size_t)size, NULL);
  if (flac == NULL) {
    return -1;
  }
  ch = (int)flac->channels;
  hz = (int)flac->sampleRate;
  frames = flac->totalPCMFrameCount;
  if (!pcm_ok(ch, hz)) {
    drflac_close(flac);
    return -1;
  }
  /* A ripped track, not an unbounded stream. A tiny file cannot expand without limit. */
  if (frames == 0 || frames > (drflac_uint64)hz * (drflac_uint64)kMaxSeconds || frames > (drflac_uint64)size * 64ull) {
    drflac_close(flac);
    return -1;
  }
  out = (short*)malloc((size_t)frames * (size_t)ch * sizeof(short));
  if (out == NULL) {
    drflac_close(flac);
    return -1;
  }
  got = drflac_read_pcm_frames_s16(flac, frames, out);
  drflac_close(flac);
  if (got == 0) {
    free(out);
    return -1;
  }
  *channels = ch;
  *rate = hz;
  *samples = out;
  return (int)got;
}
