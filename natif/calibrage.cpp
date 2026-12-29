// Date les balayages entendus au micro. Leçon du prototype : le plus fort pic est souvent un écho. On moyenne donc
// tous les passages en un profil type, le son direct est son premier vrai pic, et chaque passage se cale sur le profil ENTIER.
#include "moteur.hpp"
#include <complex>
using C = std::complex<double>;
static void fft(std::vector<C>& a, bool inv) {
  size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; i++) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
  std::vector<C> w(n / 2); for (size_t i = 0; i < n / 2; i++) w[i] = std::polar(1.0, (inv ? 2 : -2) * M_PI * double(i) / double(n));
  for (size_t l = 2; l <= n; l <<= 1)
    for (size_t i = 0; i < n; i += l) for (size_t k = 0; k < l / 2; k++) { C u = a[i + k], v = a[i + k + l / 2] * w[k * (n / l)]; a[i + k] = u + v; a[i + k + l / 2] = u - v; }
  if (inv) for (auto& x : a) x /= double(n);
}
static double mediane(std::vector<double> v) { if (v.empty()) return 0; std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; }

std::vector<Resultat> analyse_clics(const std::vector<float>& x, int64_t t0, int64_t debut, int creneaux) {
  auto& c = balayage(); size_t N = 1; while (N < x.size() + c.size()) N <<= 1;
  std::vector<C> X(N), B(N); for (size_t i = 0; i < x.size(); i++) X[i] = x[i];
  for (size_t i = 0; i < c.size(); i++) B[i] = c[i];
  fft(X, false); fft(B, false);
  for (size_t i = 0; i < N; i++) X[i] = i < N / 2 ? 2.0 * X[i] * std::conj(B[i]) : C(0);     // signal analytique : son module est l'enveloppe
  fft(X, true);
  std::vector<float> env(x.size()); for (size_t i = 0; i < x.size(); i++) env[i] = float(std::abs(X[i]));
  const int PAS = 24000, AV = 4800; const int64_t periode = int64_t(creneaux) * PAS; double origine = double(debut - t0) * FS / 1e9;
  std::vector<std::map<int64_t, double>> dates(creneaux); std::vector<Resultat> res(creneaux);
  for (int k = 0; k < creneaux; k++) {
    double base = origine + double(k) * PAS; std::vector<std::pair<int64_t, int64_t>> f;   // (passage, début de fenêtre)
    for (int64_t j = int64_t(ceil((AV - base) / double(periode))); ; j++) {
      int64_t i = int64_t(floor(base + double(j * periode))) - AV; if (i + PAS > int64_t(x.size())) break;
      if (i >= 0) f.push_back({j, i});
    }
    if (f.size() < 3) continue;
    std::vector<double> typ(PAS), col(f.size());
    for (int i = 0; i < PAS; i++) { for (size_t q = 0; q < f.size(); q++) col[q] = env[f[q].second + i]; typ[i] = mediane(col); }
    double haut = *std::max_element(typ.begin(), typ.end()); res[k].nettete = haut / (mediane(typ) + 1e-12);
    if (res[k].nettete < 4) continue;
    int direct = -1;
    for (int i = 48; i < PAS - 48 && direct < 0; i++)
      if (typ[i] > 0.4 * haut && typ[i] >= *std::max_element(typ.begin() + i - 36, typ.begin() + i + 37)) direct = i;
    if (direct < 0) continue;
    int za = std::max(480, direct - 480), zb = std::min(PAS - 480, direct + 2880), n = zb - za;
    auto centre = [&](auto lit) { std::vector<double> v(n); double m = 0, e = 0; for (int i = 0; i < n; i++) m += v[i] = lit(i); m /= n; for (auto& y : v) { y -= m; e += y * y; } e = sqrt(e) + 1e-12; for (auto& y : v) y /= e; return v; };
    auto gab = centre([&](int i) { return typ[za + i]; });
    for (auto& ji : f) { const int64_t j = ji.first, i0 = ji.second;
      double best = -1, avant = 0, apres = 0, der = 0; int lag = 0;
      for (int l = -480; l <= 480; l += 1) {
        auto v = centre([&](int i) { return double(env[i0 + za + i + l]); }); double s = 0; for (int i = 0; i < n; i++) s += v[i] * gab[i];
        if (s > best) { best = s; lag = l; avant = der; apres = 0; } else if (l == lag + 1) apres = s;
        der = s;
      }
      if (best < 0.5 || abs(lag) == 480) continue;        // passage couvert par un bruit
      double p = (avant - apres) / (2 * (avant - 2 * best + apres));
      dates[k][j] = double(i0 + direct + lag) + p - (base + double(j * periode));
    }
  }
  for (int k = 0; k < creneaux; k++) {
    std::vector<double> v; for (auto [j, d] : dates[k]) if (dates[0].count(j)) v.push_back((d - dates[0][j]) / FS * 1e3);
    res[k].clics = int(v.size()); if (v.size() < 3) { res[k].clics = 0; continue; }
    res[k].retard_ms = mediane(v); std::sort(v.begin(), v.end()); res[k].dispersion_ms = v[v.size() * 9 / 10] - v[v.size() / 10];
  }
  return res;
}
