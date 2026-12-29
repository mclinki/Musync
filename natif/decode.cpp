#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define STB_VORBIS_HEADER_ONLY
#include "tiers/stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "tiers/miniaudio.h"
#include "decode.hpp"
// MP3, FLAC, WAV, OGG -> stéréo 16 bits 48 kHz. Le même décodeur partout : mêmes échantillons, au même endroit.
bool decode(const std::vector<uint8_t>& f, std::vector<int16_t>& s) {
  ma_decoder_config c = ma_decoder_config_init(ma_format_s16, 2, 48000);
  ma_decoder d; if (ma_decoder_init_memory(f.data(), f.size(), &c, &d) != MA_SUCCESS) return false;
  s.clear(); std::vector<int16_t> b(2 * 48000);
  while (true) { ma_uint64 n = 0; ma_decoder_read_pcm_frames(&d, b.data(), 48000, &n); if (!n) break; s.insert(s.end(), b.begin(), b.begin() + 2 * n); }
  ma_decoder_uninit(&d); return !s.empty();
}
double duree(const std::vector<uint8_t>& f) {
  ma_decoder_config c = ma_decoder_config_init(ma_format_s16, 2, 48000);
  ma_decoder d; if (ma_decoder_init_memory(f.data(), f.size(), &c, &d) != MA_SUCCESS) return 0;
  ma_uint64 n = 0; ma_decoder_get_length_in_pcm_frames(&d, &n); ma_decoder_uninit(&d); return double(n) / 48000;
}
#undef STB_VORBIS_HEADER_ONLY
#include "tiers/stb_vorbis.c"
