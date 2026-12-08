#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Frames per channel, interleaved int16 in *samples. Negative on failure.
   *samples is malloc'd and owned by the caller (bd_free_samples). */
int bd_decode_vorbis(const unsigned char* data, int size, int* channels, int* rate, short** samples);
int bd_decode_flac(const unsigned char* data, int size, int* channels, int* rate, short** samples);
void bd_free_samples(short* samples);

#ifdef __cplusplus
}
#endif
