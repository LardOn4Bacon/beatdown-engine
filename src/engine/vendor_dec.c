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

static int accept_pcm(int frames, int channels, int rate, short* samples) {
  if (frames <= 0 || samples == NULL) {
    free(samples);
    return -1;
  }
  if (channels != 1 && channels != 2) {
    free(samples);
    return -1;
  }
  if (rate < 1000 || rate > 192000) {
    free(samples);
    return -1;
  }
  return frames;
}

int bd_decode_vorbis(const unsigned char* data, int size, int* channels, int* rate, short** samples) {
  int ch = 0;
  int hz = 0;
  short* out = NULL;
  int frames;
  if (data == NULL || size <= 0 || channels == NULL || rate == NULL || samples == NULL) {
    return -1;
  }
  *samples = NULL;
  frames = stb_vorbis_decode_memory(data, size, &ch, &hz, &out);
  frames = accept_pcm(frames, ch, hz, out);
  if (frames < 0) {
    return -1;
  }
  *channels = ch;
  *rate = hz;
  *samples = out;
  return frames;
}

int bd_decode_flac(const unsigned char* data, int size, int* channels, int* rate, short** samples) {
  drflac* flac;
  drflac_uint64 frames;
  drflac_uint64 got;
  int ch;
  int hz;
  short* out;
  if (data == NULL || size <= 0 || channels == NULL || rate == NULL || samples == NULL) {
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
  if (ch != 1 && ch != 2) {
    drflac_close(flac);
    return -1;
  }
  if (hz < 1000 || hz > 192000) {
    drflac_close(flac);
    return -1;
  }
  /* A ripped track, not an unbounded stream. About 20 minutes at 48 kHz. */
  if (frames == 0 || frames > 48000ull * 60ull * 20ull) {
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
