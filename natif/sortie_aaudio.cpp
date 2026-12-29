#include "commun.hpp"
#include <aaudio/AAudio.h>
struct AAudio : Sortie {
  AAudioStream* s = nullptr; Rendu* r = nullptr; double fs = 48000; std::atomic<int> retard_ms{0}, sans_heure{0};
  std::atomic<bool> perdu{false};
  static aaudio_data_callback_result_t cb(AAudioStream* s, void* u, void* data, int32_t n) {
    auto* a = static_cast<AAudio*>(u);
    int64_t pos = 0, t = 0, quand = 0;
    if (AAudioStream_getTimestamp(s, CLOCK_MONOTONIC, &pos, &t) == AAUDIO_OK && pos > 0) {
      quand = t + int64_t((AAudioStream_getFramesWritten(s) - pos) * 1e9 / a->fs);
      a->retard_ms = int((quand - maintenant()) / 1000000);
    } else a->sans_heure++;
    a->r->rendre(static_cast<float*>(data), n, quand, a->fs);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
  }
  static void err(AAudioStream*, void* u, aaudio_result_t) { static_cast<AAudio*>(u)->perdu = true; }
  bool demarre(Rendu& rendu) override {
    r = &rendu;
    AAudioStreamBuilder* b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 2);
    // Tout est programmé à l'avance : la latence nous est égale, on préfère le mode normal, plus sobre et
    // tolérant. Mesuré au micro sur le Redmi A5 : aussi stable que LOW_LATENCY (±0,3 ms).
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_MEDIA);
    AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_MUSIC);
    AAudioStreamBuilder_setDataCallback(b, cb, this);
    AAudioStreamBuilder_setErrorCallback(b, err, this);
    auto e = AAudioStreamBuilder_openStream(b, &s);
    AAudioStreamBuilder_delete(b);
    if (e != AAUDIO_OK) { fprintf(stderr, "AAudio : %s\n", AAudio_convertResultToText(e)); return false; }
    fs = AAudioStream_getSampleRate(s);
    return AAudioStream_requestStart(s) == AAUDIO_OK;
  }
  bool perdue() override { return perdu; }
  void arrete() override { if (s) { AAudioStream_requestStop(s); AAudioStream_close(s); s = nullptr; } }
  std::string info() override {
    if (!s) return "aaudio arrete";
    return "aaudio fs=" + std::to_string(int(fs)) + " rafale=" + std::to_string(AAudioStream_getFramesPerBurst(s)) +
           " mode=" + std::to_string(AAudioStream_getPerformanceMode(s)) + " retard=" + std::to_string(retard_ms) +
           "ms manques=" + std::to_string(AAudioStream_getXRunCount(s)) + " sansheure=" + std::to_string(sans_heure) + (perdu ? " PERDU" : "");
  }
};
Sortie* cree_sortie() { return new AAudio; }
struct MicroAAudio : Micro {
  bool enregistre(double d, std::vector<float>& x, int64_t& t0) override {
    AAudioStreamBuilder* b; AAudioStream* s = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 1); AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setInputPreset(b, AAUDIO_INPUT_PRESET_VOICE_RECOGNITION);   // sans annulation d'écho
    auto e = AAudioStreamBuilder_openStream(b, &s); AAudioStreamBuilder_delete(b);
    if (e != AAUDIO_OK || AAudioStream_requestStart(s) != AAUDIO_OK) { if (s) AAudioStream_close(s); return false; }
    size_t n = size_t(d * 48000), lu = 0; x.assign(n, 0); t0 = 0;
    while (lu < n) {
      auto r = AAudioStream_read(s, &x[lu], int32_t(std::min<size_t>(960, n - lu)), 1000000000LL);
      if (r <= 0) break;
      if (!t0) t0 = maintenant() - int64_t(r * 1e9 / 48000);
      lu += r;
    }
    AAudioStream_requestStop(s); AAudioStream_close(s); return lu == n;
  }
};
Micro* cree_micro() { return new MicroAAudio; }
