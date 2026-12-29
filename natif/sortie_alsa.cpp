#include "commun.hpp"
#include <alsa/asoundlib.h>
#include <thread>
struct Alsa : Sortie {
  snd_pcm_t* p = nullptr; std::thread th; std::atomic<bool> fin{false}; std::atomic<int> manques{0}; std::atomic<long> retard{0};
  bool demarre(Rendu& r) override {
    if (snd_pcm_open(&p, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) return false;
    if (snd_pcm_set_params(p, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 1, 60000) < 0) return false;
    th = std::thread([this, &r] {
      std::vector<float> b(480 * 2);
      while (!fin) {
        snd_pcm_sframes_t d = 0;
        int64_t t = 0;
        if (snd_pcm_state(p) == SND_PCM_STATE_RUNNING && snd_pcm_delay(p, &d) == 0) {
          t = maintenant() + int64_t(d * 1e9 / 48000); retard = d;
        }
        r.rendre(b.data(), 480, t, 48000);
        snd_pcm_sframes_t e = snd_pcm_writei(p, b.data(), 480);
        if (e < 0) { manques++; snd_pcm_recover(p, int(e), 1); }
      }
    });
    return true;
  }
  void arrete() override { fin = true; if (th.joinable()) th.join(); if (p) snd_pcm_close(p); p = nullptr; }
  std::string info() override { return "alsa retard=" + std::to_string(retard * 1000 / 48000) + "ms manques=" + std::to_string(manques); }
};
Sortie* cree_sortie() { return new Alsa; }
struct MicroAlsa : Micro {
  bool enregistre(double d, std::vector<float>& x, int64_t& t0) override {
    snd_pcm_t* p = nullptr;
    if (snd_pcm_open(&p, "default", SND_PCM_STREAM_CAPTURE, 0) < 0) return false;
    if (snd_pcm_set_params(p, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 1, 48000, 1, 100000) < 0) { snd_pcm_close(p); return false; }
    size_t n = size_t(d * 48000), lu = 0; x.assign(n, 0); t0 = 0;
    while (lu < n) {
      auto r = snd_pcm_readi(p, &x[lu], std::min<size_t>(480, n - lu));
      if (r < 0) { if (snd_pcm_recover(p, int(r), 1) < 0) break; continue; }
      if (!t0 && r) t0 = maintenant() - int64_t(r * 1e9 / 48000);
      lu += r;
    }
    snd_pcm_close(p); return lu == n;
  }
};
Micro* cree_micro() { return new MicroAlsa; }
