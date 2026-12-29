// Musync en ligne de commande : haut-parleur sans écran, et banc d'essai.
//   musync2 hote|invite [--nom x] [--etat fichier.json] [--duree s] [--retard ms]   (ordres sur l'entrée standard)
//   musync2 decode morceau.mp3 sortie.raw
#include "moteur.hpp"
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
static std::atomic<bool> stop{false};
int main(int n, char** v) {
  signal(SIGINT, [](int) { stop = true; }); signal(SIGTERM, [](int) { stop = true; });
  if (n == 4 && !strcmp(v[1], "decode")) {
    Octets f; std::vector<int16_t> s; if (!lit_fichier(v[2], f) || !decode(f, s)) return 1;
    std::ofstream(v[3], std::ios::binary).write((const char*)s.data(), std::streamsize(s.size() * 2)); return 0;
  }
  bool hote = n > 1 && !strcmp(v[1], "hote"); std::string nom, fichier; int duree = 0; Reglages g;
  for (int i = 1; i + 1 < n; i++) { std::string a = v[i], b = v[i + 1];
    if (a == "--nom") nom = b; else if (a == "--etat") fichier = b; else if (a == "--duree") duree = atoi(b.c_str()); else if (a == "--retard") g.retard_ms = float(atof(b.c_str())); }
  if (nom.empty()) { char b[64] = "appareil";
#ifdef _WIN32
    DWORD l = sizeof b; GetComputerNameA(b, &l);
#else
    gethostname(b, sizeof b);
#endif
    nom = b; }
  g.nom = nom; g.id = nom.substr(0, 15);
#ifdef __ANDROID__
  g.cache = "/data/local/tmp/musync2-cache";
#else
  g.cache = (std::filesystem::temp_directory_path() / "musync2-cache").u8string();
#endif
  auto m = std::make_unique<Moteur>(g); m->ordre(hote ? "cree " + nom : "cherche");
  std::thread([&] { std::string l; while (std::getline(std::cin, l)) { if (l == "fin") { stop = true; break; } auto r = m->ordre(l); if (!r.empty()) std::cout << "! " << r << std::endl; } }).detach();
  int64_t fin = duree ? maintenant() + duree * 1000000000LL : INT64_MAX;
  for (int k = 0; !stop && maintenant() < fin; k++) {
    auto e = m->etat();
    if (!hote && e.find("\"role\":\"cherche\"") != std::string::npos) {     // rejoint le premier groupe venu
      auto i = e.find("\"ip\":\"", e.find("\"groupes\"")), j = i == std::string::npos ? i : e.find('"', i + 6), p = j == std::string::npos ? j : e.find("\"port\":", j);
      if (p != std::string::npos) m->ordre("rejoint " + e.substr(i + 6, j - i - 6) + " " + std::to_string(atoi(e.c_str() + p + 7)));
    }
    if (k % 4 == 0) { std::cout << e << std::endl;
      if (!fichier.empty()) { { std::ofstream o(fichier + ".tmp"); o << e; } std::error_code x; std::filesystem::rename(fichier + ".tmp", fichier, x); } }
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
  m.reset(); std::cout.flush(); _Exit(0);
}
