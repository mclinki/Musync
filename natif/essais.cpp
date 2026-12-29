// Banc simulé : plusieurs moteurs dans un même programme, cartes son et micro fabriqués, réseau à trous.
// On juge ce qui « sort des haut-parleurs », jamais ce que le moteur dit de lui-même.
#include "moteur.hpp"
#include <filesystem>
#include <fstream>
#include <random>
struct Air { std::mutex m; std::vector<std::vector<std::pair<int64_t, float>>> v; } air;   // par appareil : (instant réel, son)
struct SortieSim : Sortie {
  int k; double cache_ms, ppm; int bloc; std::thread th; std::atomic<bool> fin{false};
  SortieSim(int k, double c, double p, int b) : k(k), cache_ms(c), ppm(p), bloc(b) {}
  bool demarre(Rendu& r) override {
    th = std::thread([this, &r] {
      std::minstd_rand al(k + 1); std::normal_distribution<double> bruit(0, 0.3e6); std::vector<float> b(bloc * 2);
      double pas = 1e9 / (48000 * (1 + ppm * 1e-6)), t = double(maintenant()) + bloc * pas * 2;
      while (!fin) {
        while (!fin && double(maintenant()) < t - bloc * pas * 2) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        r.rendre(b.data(), bloc, int64_t(t + bruit(al)), 48000);
        { std::lock_guard<std::mutex> g(air.m); for (int i = 0; i < bloc; i++) air.v[k].push_back({int64_t(t + i * pas + cache_ms * 1e6), b[2 * i]}); }
        t += bloc * pas;
      } });
    return true; }
  void arrete() override { fin = true; if (th.joinable()) th.join(); }
  std::string info() override { return "simulee"; }
};
static std::vector<float> ecoute(int k, int64_t t0, double s) {          // son de l'appareil k sur une grille régulière
  std::lock_guard<std::mutex> g(air.m); auto& v = air.v[k]; std::vector<float> x(size_t(s * 48000)); size_t j = std::lower_bound(v.begin(), v.end(), std::pair<int64_t, float>{t0, -9}) - v.begin(); if (j) j--;
  for (size_t i = 0; i < x.size(); i++) { double t = double(t0) + double(i) * 1e9 / 48000; while (j + 1 < v.size() && double(v[j + 1].first) <= t) j++;
    if (j + 1 >= v.size() || double(v[j].first) > t) continue;
    double f = (t - double(v[j].first)) / double(v[j + 1].first - v[j].first); if (f <= 1) x[i] = float(v[j].second * (1 - f) + v[j + 1].second * f); }
  return x; }
struct MicroSim : Micro {
  bool enregistre(double s, std::vector<float>& x, int64_t& t0) override {
    int64_t d = maintenant(); std::this_thread::sleep_for(std::chrono::milliseconds(int(s * 1000) + 500)); x.assign(size_t(s * 48000), 0); t0 = d + 20000000;   // se trompe de 20 ms, comme un vrai
    std::minstd_rand al(5); std::normal_distribution<float> b(0, 0.004f);
    for (size_t k = 0; k < air.v.size(); k++) { auto y = ecoute(int(k), d, s); float g = k ? 0.3f : 1; int echo = 300 + 200 * int(k);     // écho plus fort que le son direct
      for (size_t i = 0; i < x.size(); i++) x[i] += g * (0.7f * y[i] + (i >= size_t(echo) ? y[i - echo] : 0)); }
    for (auto& z : x) z += b(al);
    return true; }
};
static double decalage(const std::vector<float>& a, const std::vector<float>& b) {      // retard de b sur a, en ms
  double best = -1; int l0 = 0; std::map<int, double> s; for (int l = -4800; l <= 4800; l++) { double c = 0, e = 0; for (int i = 4800; i < int(a.size()) - 4800; i += 3) { c += a[i] * b[i + l]; e += b[i + l] * b[i + l]; } c /= sqrt(e) + 1e-9; s[l] = c; if (c > best) { best = c; l0 = l; } }
  if (best < 0.1) return 999;
  double p = (s[l0 - 1] - s[l0 + 1]) / (2 * (s[l0 - 1] - 2 * s[l0] + s[l0 + 1])); return (l0 + (std::isfinite(p) ? p : 0)) / 48.0; }
static int rates = 0; static void verifie(bool ok, const std::string& quoi) { printf("%s %s\n", ok ? "  ok   " : "  RATE ", quoi.c_str()); fflush(stdout); rates += !ok; }
static void dors(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static double num(const std::string& e, const std::string& c, size_t de = 0) { auto i = e.find("\"" + c + "\":", de); return i == std::string::npos ? NAN : atof(e.c_str() + i + c.size() + 3); }
static bool attend(std::function<bool()> f, int ms) { for (int i = 0; i < ms / 20; i++) { if (f()) return true; dors(20); } return f(); }
static void wav(const std::string& f, double s, int graine, bool large = false) {      // bruit coloré : son décalage est sans ambiguïté ; large : droite différente de la gauche
  std::minstd_rand al(graine); std::normal_distribution<double> g(0, 6000); int n = int(s * 48000); std::vector<int16_t> x(n * 2); double y = 0, w = 0;
  for (int i = 0; i < n; i++) { y = 0.7 * y + 0.5 * g(al); x[2 * i] = x[2 * i + 1] = int16_t(std::clamp(y, -30000.0, 30000.0)); if (large) { w = 0.7 * w + 0.5 * g(al); x[2 * i + 1] = int16_t(std::clamp(w, -30000.0, 30000.0)); } }
  std::ofstream o(f, std::ios::binary); uint32_t d = n * 4, r = d + 36, seize = 16, hz = 48000, oct = 192000; uint16_t un = 1, deux = 2, quatre = 4, b = 16;
  o.write("RIFF", 4).write((char*)&r, 4).write("WAVEfmt ", 8).write((char*)&seize, 4).write((char*)&un, 2).write((char*)&deux, 2).write((char*)&hz, 4).write((char*)&oct, 4).write((char*)&quatre, 2).write((char*)&b, 2).write("data", 4).write((char*)&d, 4).write((char*)x.data(), d); }
static sockaddr_in ici(uint16_t p) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(p); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a; }

int main(int argc, char** argv) {
  double perte = argc > 1 ? atof(argv[1]) : 0; uint16_t P = uint16_t(20000 + getpid() % 5000 * 8); auto T = std::filesystem::temp_directory_path() / ("musync-essai-" + std::to_string(getpid())); std::filesystem::create_directories(T);
  std::string a = (T / "un.wav").string(), b = (T / "deux é.wav").string(); wav(a, 14, 1); wav(b, 9, 2); air.v.resize(4);
  struct D { double cache, ppm; int bloc; } prof[4] = {{0, 20, 480}, {50, -60, 1026}, {25, 90, 3844}, {73, 10, 480}}; std::vector<std::unique_ptr<Moteur>> m;
  auto cree = [&](int k) { Reglages g; g.id = "app" + std::to_string(k); g.nom = "Appareil " + std::to_string(k); g.cache = (T / ("c" + std::to_string(k))).string(); g.port = uint16_t(P + k); g.perte = perte;
    for (int j = 0; j < 4; j++) if (j != k) g.voisins.push_back(ici(uint16_t(P + j)));
    auto p = prof[k]; g.sortie = [=] { return new SortieSim(k, p.cache, p.ppm, p.bloc); }; g.micro = [] { return new MicroSim; }; m.push_back(std::make_unique<Moteur>(g)); };
  auto rejoint = [&](int k) { m[k]->ordre("cherche"); bool vu = attend([&] { return m[k]->etat().find("\"nom\":\"Salon\"") != std::string::npos; }, 3000); m[k]->ordre("rejoint 127.0.0.1 " + std::to_string(P)); return vu; };
  auto ecarts = [&](int n, const char* quoi, bool cache) { dors(600); int64_t t = maintenant() - 1700000000LL; auto r = ecoute(0, t, 1.0); for (int k = 1; k < n; k++) { double d = decalage(r, ecoute(k, t, 1.0)) - (cache ? prof[k].cache : 0); verifie(fabs(d) < 1, std::string(quoi) + " : appareil " + std::to_string(k) + " à " + std::to_string(d) + " ms"); } };
  printf("pertes réseau : %.0f %%\n", perte * 100);
  auto a_dans = [&](int k, const char* s) { return m[k]->etat().find(s) != std::string::npos; };
  auto finit = [&] { m.clear(); std::filesystem::remove_all(T); printf(rates ? "%d RATE(S)\n" : "tout est bon\n", rates); fflush(stdout); _Exit(rates ? 1 : 0); };
  if (argc > 2 && std::string(argv[2]) == "quitte") {     // pause puis précédent, réglage interrompu, mémoire rendue
    std::string L = (T / "long.wav").string(); wav(L, 180, 3); for (int k = 0; k < 2; k++) cree(k);
    auto memoire = [] { std::ifstream f("/proc/self/statm"); long x = 0, y = 0; f >> x >> y; return y * 4 / 1024; };       // en Mo
    m[0]->ordre("cree Salon"); m[0]->ordre("ajoute " + a + "\tUn"); m[0]->ordre("ajoute " + L + "\tLong"); attend([&] { return a_dans(0, "\"duree\":180"); }, 3000);
    bool fr = setlocale(LC_NUMERIC, "fr_FR.UTF-8") && atof("0.5") == 0; m[0]->ordre("vol_local 0.5"); setlocale(LC_NUMERIC, "C"); verifie(fr && num(m[0]->etat(), "vol_local") == 0.5, "système en français : 0.5 reste 0.5"); m[0]->ordre("vol_local 1");
    m[0]->ordre("joue 1"); attend([&] { return num(m[0]->etat(), "position") > 3.6; }, 9000); m[0]->ordre("lecture 0"); dors(600);
    m[0]->ordre("precedent"); verifie(num(m[0]->etat(), "index") == 1 && num(m[0]->etat(), "position") == 0, "en pause, précédent revient au début");
    m[0]->ordre("precedent"); verifie(num(m[0]->etat(), "index") == 0, "en pause, précédent encore : morceau d'avant");
    rejoint(1); attend([&] { return a_dans(0, "Appareil 1"); }, 4000); dors(800); long plein = memoire(); m[0]->ordre("calibre"); verifie(a_dans(0, "\"calibrage\":true"), "réglage lancé"); dors(400);
    m[0]->ordre("quitte"); m[0]->ordre("cherche"); verifie(attend([&] { return memoire() < plein - 30; }, 2000), "mémoire rendue en quittant : " + std::to_string(plein) + " puis " + std::to_string(memoire()) + " Mo");
    m[0]->ordre("cree Salon"); m[0]->ordre("ajoute " + L + "\tLong"); dors(300); verifie(m[0]->ordre("lecture 1").empty(), "nouvelle écoute : lecture acceptée tout de suite");
    rejoint(1); attend([&] { return a_dans(0, "Appareil 1"); }, 4000); m[0]->ordre("calibre"); verifie(a_dans(0, "se termine"), "deuxième réglage trop tôt : refusé sans bloquer");
    verifie(attend([&] { return num(m[0]->etat(), "position") > 1; }, 9000), "la musique part"); double p0 = num(m[0]->etat(), "position"); dors(9000); verifie(fabs(num(m[0]->etat(), "position") - p0 - 9) < 0.5, "la fin de l'ancien réglage ne coupe pas la musique");
    m[0]->ordre("calibre"); verifie(a_dans(0, "\"calibrage\":true"), "un nouveau réglage est possible ensuite"); finit();
  }
  if (argc > 2 && std::string(argv[2]) == "panne") {      // l'hôte disparaît sans prévenir, puis revient
    std::string L = (T / "long.wav").string(), c = (T / "trois.wav").string(); wav(L, 22, 3); wav(c, 25, 4); for (int k = 0; k < 4; k++) { cree(k); m[k]->ordre("retard_local " + std::to_string(prof[k].cache)); }
    auto trous = [&](const char* q, int64_t t, double s, std::vector<int> qui) { for (int k : qui) { auto x = ecoute(k, t, s); int trou = 0, max = 0; for (float y : x) { trou = fabs(y) < 1e-3 ? trou + 1 : 0; max = std::max(max, trou); } verifie(max < 48 * 12, std::string(q) + ", appareil " + std::to_string(k) + " (trou " + std::to_string(max / 48) + " ms)"); } };
    auto entre = [&](int k, int kk, double lim, const char* q) { int64_t t = maintenant() - 1700000000LL; double d = decalage(ecoute(k, t, 1), ecoute(kk, t, 1)); verifie(fabs(d) < lim, std::string(q) + " : " + std::to_string(d) + " ms"); };
    auto est = [&](int k, const char* r) { return a_dans(k, (std::string("\"role\":\"") + r + "\"").c_str()); };
    m[0]->ordre("cree Salon"); for (int k = 1; k < 4; k++) rejoint(k); attend([&] { return a_dans(0, "Appareil 3"); }, 4000); m[0]->ordre("volume_de app2 0.5");
    m[0]->ordre("ajoute " + L + "\tLong"); m[0]->ordre("ajoute " + c + "\tTrois"); m[0]->ordre("ajoute " + b + "\tDeux"); attend([&] { return num(m[0]->etat(), "duree") > 1; }, 3000); dors(800); m[0]->ordre("joue 0");
    verifie(attend([&] { return num(m[1]->etat(), "position") > 0.1 && num(m[3]->etat(), "position") > 0.1; }, 15000), "départ"); verifie(attend([&] { return a_dans(0, "\"releve\":true"); }, 25000), "un remplaçant est prêt"); dors(5000);
    int64_t t0 = maintenant(); m[0]->ordre("panne 1"); { bool la = attend([&] { return est(1, "hote"); }, 8000); verifie(la, "l'hôte disparaît : l'appareil 1 prend la relève en " + std::to_string((maintenant() - t0) / 1000000) + " ms"); }
    verifie(attend([&] { return a_dans(1, "Appareil 2") && a_dans(1, "Appareil 3"); }, 4000), "les autres le suivent"); dors(1500); trous("musique sans coupure", t0, double(maintenant() - t0) / 1e9 - 0.3, {1, 2, 3}); entre(1, 2, 1, "calés après la relève"); entre(1, 3, 1, "calés après la relève");
    { auto e = m[1]->etat(); verifie(num(e, "volume", e.find("Appareil 2")) == 0.5 && a_dans(1, "\"Trois\"") && a_dans(1, "\"Deux\""), "file et volumes conservés"); }
    verifie(attend([&] { return num(m[1]->etat(), "index") == 1 && num(m[2]->etat(), "position") > 1 && a_dans(2, "\"titre\":\"Trois\""); }, 20000), "le morceau suivant s'enchaîne"); dors(1500); entre(1, 2, 1, "calés sur le suivant"); entre(1, 3, 1, "calés sur le suivant");
    verifie(est(0, "hote"), "l'ancien hôte se croit encore hôte"); m[0]->ordre("panne 0"); verifie(attend([&] { return est(0, "invite"); }, 6000), "il revient : il se range derrière le nouveau"); verifie(attend([&] { return a_dans(1, "Appareil 0"); }, 3000) && est(1, "hote"), "un seul hôte"); dors(4000); entre(1, 0, 1, "l'ancien hôte est recalé");
    // cette fois c'est le remplaçant qui perd le réseau : il ne doit pas voler l'écoute
    verifie(attend([&] { return a_dans(1, "\"releve\":true"); }, 25000), "un nouveau remplaçant est prêt"); int r = -1; { auto e = m[1]->etat(); auto i = e.rfind("\"id\":\"app", e.find("\"releve\":true")); r = e[i + 9] - '0'; } m[r]->ordre("panne 1"); attend([&] { return est(r, "hote"); }, 8000);
    verifie(est(1, "hote") && est(r, "hote"), "coupé seul, le remplaçant continue de son côté"); m[r]->ordre("panne 0"); verifie(attend([&] { return est(r, "invite"); }, 6000) && est(1, "hote"), "réseau revenu : il rentre dans le groupe");
    m[1]->ordre("quitte"); verifie(attend([&] { return est(0, "cherche") && est(2, "cherche") && est(3, "cherche"); }, 3000), "arrêt voulu : personne ne prend la relève"); finit();
  }
  if (argc > 2) {                        // code, exclusion, propositions, mélange, gauche/droite, passage de main
    std::string L = (T / "large.wav").string(), c = (T / "trois.wav").string(); wav(L, 40, 3, true); wav(c, 6, 4); for (int k = 0; k < 4; k++) { cree(k); m[k]->ordre("retard_local " + std::to_string(prof[k].cache)); }
    m[0]->ordre("cree Salon"); m[0]->ordre("code 4821"); m[1]->ordre("cherche"); verifie(attend([&] { return a_dans(1, "\"prive\":true"); }, 3000), "écoute privée annoncée");
    auto va = [&](int k, const char* code) { m[k]->ordre("rejoint 127.0.0.1 " + std::to_string(P) + code); };
    va(1, " 1111"); verifie(attend([&] { return a_dans(1, "Code demandé"); }, 3000) && !a_dans(0, "Appareil 1"), "mauvais code : dehors, avec un message");
    for (int k = 1; k < 4; k++) va(k, " 4821");
    verifie(attend([&] { return a_dans(0, "Appareil 1") && a_dans(0, "Appareil 2") && a_dans(0, "Appareil 3"); }, 4000), "bon code : les trois entrent");
    m[0]->ordre("exclut Appareil 3"); verifie(attend([&] { return a_dans(3, "retiré de cette écoute"); }, 3000), "exclu : prévenu et dehors"); va(3, " 4821"); dors(1500); verifie(!a_dans(0, "Appareil 3"), "l'exclu ne revient pas, même avec le code");
    m[0]->ordre("ajoute " + L + "\tLarge"); m[0]->ordre("ajoute " + a + "\tUn"); m[0]->ordre("ajoute " + b + "\tDeux"); attend([&] { return num(m[0]->etat(), "duree") > 1; }, 3000); dors(800);
    m[0]->ordre("joue 0"); verifie(attend([&] { return num(m[1]->etat(), "position") > 0.1 && num(m[2]->etat(), "position") > 0.1; }, 15000), "départ"); dors(2500);
    m[0]->ordre("voie app1 2"); m[0]->ordre("voie app2 2"); dors(2500); { int64_t t = maintenant() - 1500000000LL; auto r = ecoute(0, t, 1); auto x1 = ecoute(1, t, 1), x2 = ecoute(2, t, 1); double g = decalage(x1, x2), d = decalage(r, x2); verifie(fabs(g) < 1 && fabs(d) > 5, "côté droit sur les appareils 1 et 2, autre son que l'hôte (" + std::to_string(g) + " / " + std::to_string(d) + ")"); }
    m[0]->ordre("voie app1 0"); m[0]->ordre("voie app2 0");
    verifie(!m[1]->ordre("suivant").empty(), "un invité ne pilote pas"); m[1]->ordre("propose " + c + "\tTrois"); verifie(attend([&] { return a_dans(0, "\"titre\":\"Trois\",\"accepte\":false"); }, 4000), "proposition reçue"); verifie(m[0]->etat().find("\"titre\":\"Trois\",\"duree\"") == std::string::npos, "rien n'entre sans l'accord de l'hôte");
    { auto e = m[0]->etat(); m[0]->ordre("accepte " + std::to_string(int(num(e, "cle", e.find("propositions"))))); } verifie(attend([&] { return a_dans(0, "\"titre\":\"Trois\",\"duree\":6") && a_dans(1, "ajouté à la file"); }, 15000), "acceptée : dans la file, l'invité est prévenu");
    m[1]->ordre("propose " + b + "\tRefusé"); attend([&] { return a_dans(0, "\"titre\":\"Refusé\",\"accepte\""); }, 4000); { auto e = m[0]->etat(); m[0]->ordre("refuse " + std::to_string(int(num(e, "cle", e.find("propositions"))))); } verifie(attend([&] { return a_dans(1, "refusé par l'hôte"); }, 4000), "refusée : l'invité est prévenu");
    m[0]->ordre("melange"); { auto e = m[0]->etat(); verifie(num(e, "index") == 0 && a_dans(0, "\"file\":[{\"cle\":1,") && a_dans(0, "Trois") && a_dans(0, "\"Deux\""), "mélange : le morceau en cours ne bouge pas, rien ne se perd"); }
    m[0]->ordre("tous 1"); verifie(attend([&] { return a_dans(2, "\"tous\":true") && a_dans(2, "\"titre\":\"Trois\",\"duree\":6"); }, 4000), "contrôle à tous : l'invité voit la file");
    m[2]->ordre("lecture 0"); verifie(attend([&] { return a_dans(0, "\"lecture\":false"); }, 2000), "un invité met en pause"); m[1]->ordre("lecture 1"); verifie(attend([&] { return a_dans(0, "\"lecture\":true"); }, 2000), "un autre relance");
    m[2]->ordre("deplace 3 1"); m[2]->ordre("joue 1"); verifie(attend([&] { return num(m[0]->etat(), "index") == 2; }, 3000), "un invité réordonne, et choisit le morceau qu'il voyait"); verifie(attend([&] { return num(m[2]->etat(), "index") == 2; }, 8000), "l'invité suit la nouvelle place");
    { int s0 = 0; for (int k = 0; k < 5; k++) m[1]->ordre("suivant"); m[1]->ordre("joue 0"); (void)s0; } verifie(attend([&] { return num(m[0]->etat(), "index") == 0; }, 5000), "rafale d'ordres : tous exécutés, dans l'ordre");
    verifie(!m[1]->ordre("exclut app2").empty() && !m[1]->ordre("code 1").empty(), "code et exclusion restent à l'hôte"); m[1]->ordre("propose " + c + "\tQuatre"); verifie(attend([&] { return a_dans(0, "\"titre\":\"Quatre\",\"duree\":6"); }, 15000), "un ajout entre sans validation");
    m[0]->ordre("tous 0"); verifie(attend([&] { return a_dans(1, "\"tous\":false"); }, 2000) && !m[1]->ordre("suivant").empty(), "contrôle repris par l'hôte"); m[0]->ordre("tous 1"); dors(4500);
    double v1 = num(m[1]->etat(), "vol_local"); m[0]->ordre("volume_de app2 0.5"); dors(300); int64_t avant = maintenant();
    verifie(m[0]->ordre("passe app1").empty(), "passage de main demandé"); verifie(attend([&] { return a_dans(1, "\"role\":\"hote\"") && a_dans(0, "\"role\":\"invite\""); }, 40000), "l'appareil 1 mène, l'ancien hôte suit (" + std::to_string((maintenant() - avant) / 1000000) + " ms)");
    int64_t bascule = maintenant(); dors(1700); for (int k = 0; k < 3; k++) { auto x = ecoute(k, bascule - 1200000000LL, 2.6); int trou = 0, max = 0; for (float y : x) { trou = fabs(y) < 1e-3 ? trou + 1 : 0; max = std::max(max, trou); } verifie(max < 48 * 12, "aucune coupure à la bascule, appareil " + std::to_string(k) + " (trou " + std::to_string(max / 48) + " ms)"); }
    ecarts(3, "juste après la bascule", false); auto e1 = m[1]->etat(); verifie(e1.find("Trois") != std::string::npos && e1.find("\"code\":\"4821\"") != std::string::npos && num(e1, "volume", e1.find("Appareil 2")) == 0.5 && num(e1, "vol_local") < v1 + 0.01, "file, code et volumes conservés"); verifie(e1.find("\"tous\":true") != std::string::npos, "le contrôle partagé aussi");
    dors(6000); ecarts(3, "6 s plus tard", false); m[1]->ordre("suivant"); dors(4500); ecarts(3, "le nouvel hôte change de morceau", false);
    m[1]->ordre("lecture 0"); dors(1200); verifie(m[1]->ordre("passe app0 1").empty() && attend([&] { return a_dans(0, "\"role\":\"hote\"") && a_dans(1, "\"role\":\"cherche\""); }, 40000), "en pause, repasse la main et part"); m[0]->ordre("lecture 1"); verifie(attend([&] { return num(m[2]->etat(), "position") > 0.5 && a_dans(2, "\"lecture\":true"); }, 8000), "la lecture reprend");
    m[0]->ordre("quitte"); finit();
  }
  for (int k = 0; k < 3; k++) cree(k);
  m[0]->ordre("cree Salon"); verifie(rejoint(1) && rejoint(2), "les invités voient le groupe et le rejoignent");
  verifie(attend([&] { auto e = m[0]->etat(); return e.find("Appareil 1") != std::string::npos && e.find("Appareil 2") != std::string::npos; }, 3000), "l'hôte voit les deux invités");
  verifie(!m[0]->ordre("joue 0").empty(), "lecture sans morceau : message clair");
  m[0]->ordre("ajoute " + a + "\tUn"); m[0]->ordre("ajoute " + b); attend([&] { return num(m[0]->etat(), "duree") > 1; }, 3000); dors(1500);
  m[0]->ordre("joue 0"); verifie(attend([&] { return num(m[1]->etat(), "position") > 0.1 && num(m[2]->etat(), "position") > 0.1; }, 12000), "départ chez tout le monde");
  verifie(m[1]->etat().find("\"titre\":\"Un\"") != std::string::npos, "l'invité affiche le titre");
  dors(3500); ecarts(3, "lecture (retards cachés déduits)", true);
  // pause : la fin du son doit tomber au même instant partout
  int64_t tp = maintenant(); m[0]->ordre("lecture 0"); dors(1500); std::vector<double> fins;
  for (int k = 0; k < 3; k++) { auto x = ecoute(k, tp, 1.2); int d = 0; for (int i = 0; i < int(x.size()); i++) if (fabs(x[i]) > 1e-3) d = i; fins.push_back(d / 48.0 - prof[k].cache); }
  verifie(fabs(fins[1] - fins[0]) < 2 && fabs(fins[2] - fins[0]) < 2, "pause simultanée : " + std::to_string(fins[0]) + " / " + std::to_string(fins[1]) + " / " + std::to_string(fins[2]) + " ms");
  double p0 = num(m[0]->etat(), "position"); dors(500); verifie(fabs(num(m[0]->etat(), "position") - p0) < 0.01, "la position ne bouge pas en pause"); m[0]->ordre("lecture 1"); dors(1500);
  double p1 = num(m[0]->etat(), "position"); verifie(p1 > p0 + 0.4 && p1 < p0 + 1.7, "reprise au même endroit (" + std::to_string(p0) + " -> " + std::to_string(p1) + ")");
  m[0]->ordre("va 9"); dors(600); double p2 = num(m[0]->etat(), "position"), p3 = num(m[1]->etat(), "position"); verifie(p2 > 9 && p2 < 9.5 && fabs(p3 - p2) < 0.1, "saut à 9 s : hôte " + std::to_string(p2) + ", invité " + std::to_string(p3));
  // un retardataire arrive en pleine lecture
  cree(3); int64_t arr = maintenant(); rejoint(3);
  attend([&] { return num(m[0]->etat(), "index") == 1; }, 9000); verifie(num(m[0]->etat(), "index") == 1 && m[0]->etat().find("\"titre\":\"deux é\"") != std::string::npos, "passage automatique au morceau suivant");
  int64_t jonction = maintenant(); dors(1500); for (int k = 0; k < 3; k++) { auto x = ecoute(k, jonction - 1000000000LL, 2); int trou = 0, max = 0; for (float y : x) { trou = fabs(y) < 1e-3 ? trou + 1 : 0; max = std::max(max, trou); } verifie(max < 48 * 12, "enchaînement sans blanc, appareil " + std::to_string(k) + " (trou " + std::to_string(max / 48) + " ms)"); }
  attend([&] { return maintenant() - arr > 4500000000LL; }, 5000); ecarts(4, "après enchaînement et arrivée tardive", true);
  // calibrage au micro : doit retrouver les retards cachés
  m[0]->ordre("calibre"); verifie(!m[0]->ordre("joue 0").empty(), "ordres refusés pendant le réglage"); verifie(attend([&] { return m[0]->etat().find("\"calibrage\":true") == std::string::npos; }, 40000), "réglage terminé : " + m[0]->etat().substr(0, 160)); dors(600);
  for (int k = 1; k < 4; k++) { double r = num(m[k]->etat(), "retard"); verifie(fabs(r - prof[k].cache) < 0.6, "retard retrouvé, appareil " + std::to_string(k) + " : " + std::to_string(r) + " pour " + std::to_string(prof[k].cache)); }
  m[0]->ordre("joue 1"); dors(4500); ecarts(4, "après réglage, à l'oreille", false);
  m[0]->ordre("volume 0"); dors(1500); { auto x = ecoute(1, maintenant() - 600000000LL, 0.4); float h = 0; for (float y : x) h = std::max(h, (float)fabs(y)); verifie(h < 1e-3, "volume du groupe à zéro : silence"); }
  m[0]->ordre("retire 0"); verifie(num(m[0]->etat(), "index") == 0 && m[0]->etat().find("deux é") != std::string::npos, "retirer un autre morceau ne change pas le courant");
  m[0]->ordre("quitte"); verifie(attend([&] { for (int k = 1; k < 4; k++) if (m[k]->etat().find("\"role\":\"cherche\"") == std::string::npos) return false; return true; }, 2000), "l'hôte part : les invités reviennent à la recherche");
  m.clear(); std::filesystem::remove_all(T); printf(rates ? "%d RATE(S)\n" : "tout est bon\n", rates); fflush(stdout); _Exit(rates ? 1 : 0);
}
