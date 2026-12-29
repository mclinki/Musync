// Bases communes : heure monotone en ns, horloge partagée, rendu calé sur l'heure de l'hôte.
#pragma once
#include <algorithm>
#include <atomic>
#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <time.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
constexpr double FS = 48000.0;      // fréquence du contenu

inline int64_t maintenant() {
#ifdef _WIN32
  static const int64_t f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q.QuadPart; }();
  LARGE_INTEGER c; QueryPerformanceCounter(&c);
  return c.QuadPart / f * 1000000000LL + c.QuadPart % f * 1000000000LL / f;
#else
  timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
#endif
}

// Convertit l'heure locale en heure de l'hôte. Garde le meilleur aller-retour de chaque seconde
// (le moins retardé par le WiFi), puis ajuste une droite : décalage + dérive des quartz.
class Horloge {
  struct Point { double t, off, rtt; };
  struct Droite { double tref = 0, off = 0, pente = 0; };
  std::deque<Point> pts_;
  Droite d_;
  mutable std::mutex m_;
  int64_t base_ = maintenant();
  int n_ = 0, tenue_ = 0;
  double base_off_ = 0, rtt_min_ = 0, dispersion_ = 0;
public:
  void reset() { std::lock_guard<std::mutex> g(m_); pts_.clear(); d_ = {}; n_ = tenue_ = 0; }
  // L'hôte change mais son heure continue : on garde la droite actuelle le temps de mesurer le nouveau.
  void change_hote() { std::lock_guard<std::mutex> g(m_); pts_.clear(); tenue_ = 12; }
  void reprend(int64_t decalage) { std::lock_guard<std::mutex> g(m_); pts_.clear(); d_ = {}; base_off_ = double(decalage); n_ = tenue_ = 12; }
  void ajoute(int64_t t0, int64_t t1, int64_t t2, int64_t t3) {
    double rtt = double((t3 - t0) - (t2 - t1));
    if (rtt < 0 || rtt > 500e6) return;
    double t = double((t0 + t3) / 2 - base_) * 1e-9;
    std::lock_guard<std::mutex> g(m_);
    double off = double(((t1 - t0) + (t2 - t3)) / 2);   // hôte - local, en ns
    if (n_++ == 0) base_off_ = off;
    off -= base_off_;
    if (pts_.empty() || floor(pts_.back().t) != floor(t)) pts_.push_back({t, off, rtt});
    else if (rtt < pts_.back().rtt) pts_.back() = {t, off, rtt};
    while (pts_.size() > 60) pts_.pop_front();
    if (tenue_ > 0 && --tenue_ > 0) return;
    rtt_min_ = 1e18;
    for (auto& p : pts_) rtt_min_ = std::min(rtt_min_, p.rtt);
    double sw = 0, st = 0, so = 0;
    auto poids = [&](const Point& p) { double x = (p.rtt - rtt_min_) / 1e6; return 1 / (1 + x * x); };
    for (auto& p : pts_) { double w = poids(p); sw += w; st += w * p.t; so += w * p.off; }
    st /= sw; so /= sw;
    double a = 0, b = 0;
    for (auto& p : pts_) { double w = poids(p); a += w * (p.t - st) * (p.off - so); b += w * (p.t - st) * (p.t - st); }
    double pente = (pts_.back().t - pts_.front().t > 15 && b > 0) ? std::clamp(a / b, -200e3, 200e3) : 0; // ns/s
    d_ = {st, so, pente};
    double s = 0;
    for (auto& p : pts_) { double e = p.off - so - pente * (p.t - st); s += poids(p) * e * e; }
    dispersion_ = sqrt(s / sw);
  }
  bool prete() const { std::lock_guard<std::mutex> g(m_); return n_ >= 12; }
  int64_t vers_hote(int64_t local) const {
    std::lock_guard<std::mutex> g(m_);
    return local + int64_t(base_off_ + d_.off + d_.pente * (double(local - base_) * 1e-9 - d_.tref));
  }
  double rtt_ms() const { std::lock_guard<std::mutex> g(m_); return rtt_min_ / 1e6; }
  double dispersion_ms() const { std::lock_guard<std::mutex> g(m_); return dispersion_ / 1e6; }
  double derive_ppm() const { std::lock_guard<std::mutex> g(m_); return d_.pente / 1e3; }
};

struct Morceau { uint32_t id = 0; std::vector<int16_t> pcm; double duree() const { return pcm.size() / 2 / FS; } };   // stéréo 48 kHz
constexpr uint32_t CLICS = 1;          // faux morceau : un balayage par appareil, à tour de rôle (calibrage)
constexpr int64_t JAMAIS = INT64_MAX / 4;

// « Joue ce morceau comme s'il avait commencé à `debut`, mais seulement entre `de` et `a` » (heure de l'hôte, ns).
// Deux segments suffisent pour tout : pause, saut et changement de titre tombent au même échantillon partout.
struct Segment { uint32_t id = 0; int64_t debut = 0, de = 0, a = 0; };
struct Scene {
  Segment prec, cour;
  std::shared_ptr<const Morceau> mprec, mcour;
  int creneau = 0, creneaux = 4, voie = 0;   // voie : 0 stéréo, 1 gauche seule, 2 droite seule
  float volume = 0, retard_ms = 0;     // retard propre à l'appareil (mesuré au micro), à rattraper
  bool active = false;
};

inline const std::vector<float>& balayage() {      // 1,5 -> 7 kHz en 30 ms, facile à dater au micro
  static const std::vector<float> c = [] {
    std::vector<float> v; int n = int(0.030 * FS);
    for (int i = 0; i < n; i++) { double t = i / FS, k = 5500 / 0.030;
      v.push_back(float(sin(2 * M_PI * (1500 * t + k * t * t / 2)) * (0.5 - 0.5 * cos(2 * M_PI * i / n)))); }
    return v;
  }();
  return c;
}

// La carte son demande n échantillons qui sortiront du haut-parleur à t_ns (heure locale). On calcule quelle
// heure il est alors chez l'hôte, on y reste collé en variant la vitesse de 0,4 % au plus, et on lit la scène.
class Rendu {
  Scene scene_, sc_; std::mutex m_;
  int64_t origine_ = 0; double h_ = 0, lisse_ = 0; bool cale_ = false;
  double ligne_ = 0; bool ligne_ok_ = false; int64_t trames_ = 0; int stable_ = 0;
  float gain_ = 0;
  static float ech(const Segment& s, const Morceau* m, const Scene& sc, int64_t i, int voie) {
    if (i < 0) return 0;
    if (s.id == CLICS) {
      auto& c = balayage(); int64_t pas = 24000; i = i % (sc.creneaux * pas) - sc.creneau * pas;
      return i >= 0 && i < int64_t(c.size()) ? c[i] : 0;
    }
    if (sc.voie) voie = sc.voie - 1;
    return m && size_t(2 * i + 1) < m->pcm.size() ? m->pcm[2 * i + voie] / 32768.0f : 0;
  }
public:
  std::atomic<Horloge*> horloge{nullptr}; // nul chez l'hôte : il EST la référence
  std::atomic<int64_t> decal{0};          // hôte qui a repris la main : son heure locale + decal = heure du groupe
  std::atomic<float> ecart_ms{0};
  std::atomic<int> sauts{0}, etat{0};   // 0 attente, 1 calage, 2 calé
  std::atomic<bool> muet{false};
  void scene(const Scene& s) { std::lock_guard<std::mutex> g(m_); scene_ = s; }
  void vide() { std::lock_guard<std::mutex> g(m_); sc_ = {}; }     // son arrêté : rend la mémoire du dernier morceau
  void repart() { std::lock_guard<std::mutex> g(m_); ligne_ok_ = cale_ = false; trames_ = 0; stable_ = 0; gain_ = 0; }  // nouvelle carte son
  void rendre(float* s, int n, int64_t t_ns, double fs) {
    if (m_.try_lock()) { sc_ = scene_; m_.unlock(); }
    int64_t debut = trames_; trames_ += n; Horloge* horloge = this->horloge;
    double alpha = std::clamp(n / (fs * 0.4), 0.01, 0.2);
    if (t_ns) {                         // lisse le bruit des horodatages de la carte son
      double l = double(t_ns) - debut * 1e9 / fs;
      if (!ligne_ok_ || fabs(l - ligne_) > 20e6) { ligne_ = l; ligne_ok_ = true; stable_ = 0; }
      else { ligne_ += alpha * (l - ligne_); stable_ += n; }
    }
    if (!ligne_ok_ || !sc_.active || (horloge && !horloge->prete())) {
      memset(s, 0, sizeof(float) * 2 * n); etat = 0; cale_ = false; gain_ = 0; return;
    }
    int64_t local = int64_t(ligne_ + debut * 1e9 / fs);
    int64_t hote = (horloge ? horloge->vers_hote(local) : local + decal) + int64_t(sc_.retard_ms * 1e6);
    double e = cale_ ? double(hote - origine_) * 1e-9 * FS - h_ : 0;
    bool pose = stable_ >= 0.6 * fs;
    if (!cale_ || fabs(e) > 0.015 * FS || (!pose && fabs(e) > 0.002 * FS)) {
      if (cale_) sauts++;
      origine_ = hote; h_ = e = lisse_ = 0; cale_ = true; gain_ = 0;
    }
    lisse_ += alpha * (e - lisse_);
    double corr = std::clamp(lisse_ / FS / 2.0, -0.004, 0.004), pas = (1 + corr) * FS / fs;
    float but = pose && !muet ? sc_.volume * sc_.volume : 0;     // volume perçu, pas amplitude
    auto rel = [&](int64_t t) { return double(t - origine_) * 1e-9 * FS; };
    const double R = 0.005 * FS, de = rel(sc_.cour.de);
    struct V { const Segment* s; const Morceau* m; double debut, de, a; }
      vc{&sc_.cour, sc_.mcour.get(), rel(sc_.cour.debut), de, rel(sc_.cour.a)},
      vp{&sc_.prec, sc_.mprec.get(), rel(sc_.prec.debut), rel(sc_.prec.de), std::min(rel(sc_.prec.a), de)};
    for (int i = 0; i < n; i++, h_ += pas) {
      gain_ += 0.002f * (but - gain_);
      const V& v = h_ >= de ? vc : vp;
      s[2 * i] = s[2 * i + 1] = 0;
      if (!v.s->id || h_ < v.de || h_ >= v.a) continue;
      bool colle = &v == &vc && vp.s->id && vp.s->id != CLICS && fabs(vp.a - v.de) < 1 && fabs(rel(sc_.prec.a) - v.de) < 1 && v.debut == v.de;
      double env = std::min({1.0, colle ? 1.0 : (h_ - v.de) / R, (v.a - h_) / R});   // fondu de 5 ms : pas de « cloc »
      double x = h_ - v.debut, b = floor(x); float f = float(x - b); int64_t k = int64_t(b);
      for (int c = 0; c < 2; c++) {
        float a0 = ech(*v.s, v.m, sc_, k - 1, c), a1 = ech(*v.s, v.m, sc_, k, c), a2 = ech(*v.s, v.m, sc_, k + 1, c), a3 = ech(*v.s, v.m, sc_, k + 2, c);
        s[2 * i + c] = float(env) * gain_ * (a1 + 0.5f * f * (a2 - a0 + f * (2 * a0 - 5 * a1 + 4 * a2 - a3 + f * (3 * (a1 - a2) + a3 - a0))));
      }
    }
    ecart_ms = float(lisse_ / FS * 1e3); etat = pose ? 2 : 1;
  }
};

struct Sortie {                         // une par système : ALSA, AAudio, WASAPI
  virtual ~Sortie() = default;
  virtual bool demarre(Rendu&) = 0;
  virtual void arrete() = 0;
  virtual bool perdue() { return false; }   // casque débranché, carte son disparue : à rouvrir
  virtual std::string info() = 0;
};
struct Micro {                          // enregistre `s` secondes en mono 48 kHz ; t0 = heure locale du 1er échantillon (à ~50 ms près)
  virtual ~Micro() = default;
  virtual bool enregistre(double s, std::vector<float>& x, int64_t& t0) = 0;
};
Sortie* cree_sortie();
Micro* cree_micro();
