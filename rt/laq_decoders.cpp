// LAQ (Lossless Audio Quality, rt/laq.inc): the decoders for the player's own soundtrack files - FLAC (dr_flac),
// WAV (dr_wav) and Ogg Vorbis (stb_vorbis). MP3 comes from dr_mp3, already in audio.cpp.
#ifndef __PSP__
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "../third_party/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "../third_party/dr_wav.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "../third_party/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
