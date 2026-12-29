// Musync : un appareil, hôte ou invité. Pilotage par ordres texte, état rendu en JSON (interface, ligne de commande, tests).
#pragma once
#include "reseau.hpp"
#include "decode.hpp"
#include <condition_variable>
#include <functional>
#include <map>
#include <set>
#include <thread>

using Octets = std::vector<uint8_t>;
uint32_t empreinte(const Octets&);
bool lit_fichier(const std::string& chemin, Octets&);

// Télécharge un morceau par petits bouts, en redemandant ceux qui se perdent. Même port que le reste.
class Telechargement {
  Octets f_; std::vector<bool> la_; std::deque<std::pair<uint32_t, int64_t>> attendus_; uint32_t suivant_ = 0, recus_ = 0;
public:
  uint32_t id = 0;
  int pourcent() const { return la_.empty() ? 0 : int(uint64_t(recus_) * 100 / la_.size()); }
  void commence(uint32_t id, uint32_t taille);
  void arrete() { id = 0; f_.clear(); la_.clear(); attendus_.clear(); }
  void demande(Prise&, const sockaddr_in& hote, int64_t t, size_t fenetre = 48);
  bool ajoute(const Bout&, Octets& complet);
};

struct Resultat { double retard_ms = 0, nettete = 0, dispersion_ms = 0; int clics = 0; };
// Retard de chaque créneau par rapport au créneau 0, d'après un enregistrement du micro. `debut` : clic 0 (heure locale).
std::vector<Resultat> analyse_clics(const std::vector<float>& x, int64_t t0, int64_t debut, int creneaux);

struct Reglages {
  std::string id, nom, cache; float retard_ms = 0; uint16_t port = PORT;
  std::function<Sortie*()> sortie = cree_sortie; std::function<Micro*()> micro = cree_micro;
  std::vector<sockaddr_in> voisins;     // tests : adresses à appeler au lieu de balayer le réseau
  double perte = 0;                     // tests : part des paquets reçus jetés
};

class Moteur {
public:
  explicit Moteur(Reglages);
  ~Moteur();
  std::string ordre(const std::string&);  // rend "" ou un message d'erreur à montrer
  std::string etat();
  Rendu rendu;
private:
  enum Role { REPOS, CHERCHE, HOTE, INVITE };
  struct Titre { int cle; uint32_t id = 0, taille = 0; std::string chemin, titre; double duree = 0; bool rate = false, ici = false; };
  struct Pair { sockaddr_in a{}; int64_t vu = 0; Question q; float volume = 0.8f, ordre = 0; bool a_ordre = false, calibre = false; int creneau = 0, voie = 0; uint32_t cmd = 0; int64_t vue = 0; };
  struct Proposition { int cle; std::string qui, nom, titre; uint32_t n, id, taille; uint8_t avis = EN_ATTENTE; };
  struct Groupe { sockaddr_in a{}; int64_t vu = 0; Reponse r; };

  // réseau et horloge
  void boucle(); void tour_hote(int64_t); void tour_invite(int64_t); void recu(const char*, int, const sockaddr_in&, int64_t);
  void remplit(Reponse&, const Pair*); void pousse(); bool absent(const Pair& p, int64_t t) const { return t - p.vu > 4000000000LL; }
  // hôte
  int64_t position(int64_t t) const; void coupe(int64_t t); void lance(int64_t t); void choisit(int i, double pos_s, bool joue);
  bool partout(uint32_t id, int64_t t) const; int suivant_index() const; int affiche(int64_t t) const;
  const Segment& actif(int64_t t) const { return t < cour_.de && prec_.id ? prec_ : cour_; }
  void calibre(); void quitte(bool prevenir); void tour_passe(int64_t t); void bascule(int64_t t); bool prends_la_main(const Reponse&, bool seul); void envoie_file(int64_t t); void deviens_invite(const sockaddr_in&, const Reponse&, int64_t t); int manque(); int actifs(int64_t t) const { int n = 0; for (auto& [_, p] : pairs_) n += !absent(p, t); return n; } void suis(const sockaddr_in&, int64_t t); void tour_propositions(int64_t t); void montre_file(Pair& p, int64_t t); uint32_t version_file() const; std::string commande(const std::string& o, const std::string& r); void execute(const std::string&);
  int64_t heure() const { return maintenant() + decal_; }      // heure du groupe, quand on est hôte
  Pair* pair(const std::string& id) { for (auto& [k, p] : pairs_) if (k == id || std::string(p.q.nom, strnlen(p.q.nom, sizeof p.q.nom)) == id) return &p; return nullptr; }
  // morceaux
  void travaille(); void confie(std::function<void()>); void assure(uint32_t id, const std::string& chemin); void charge(uint32_t id, const std::string& chemin); void range(const std::set<uint32_t>&);
  std::string cache(uint32_t id) const; void scene(); void son(bool); void dit(const std::string& s) { message_ = s; nmessage_++; }

  Reglages g_; mutable std::recursive_mutex m_; std::atomic<bool> fin_{false};
  std::thread net_, dec_; std::vector<std::function<void()>> travaux_; std::condition_variable_any reveil_;
  std::unique_ptr<Sortie> sortie_; int64_t reouvre_ = 0, voisin_ = 0; Horloge horloge_; Prise prise_;
  Role role_ = REPOS; uint32_t session_ = 0; std::string groupe_, message_; int nmessage_ = 0;
  std::map<uint32_t, std::shared_ptr<const Morceau>> pcm_; std::map<uint32_t, std::shared_ptr<const Octets>> fichiers_; std::set<uint32_t> encours_, charges_;
  Segment prec_, cour_; float volume_ = 0.8f, vol_local_ = 1;
  // hôte
  std::vector<Titre> file_; int cles_ = 0, index_ = 0, index_prec_ = 0; bool veut_ = false, attente_ = false, boucle_ = false;
  double pause_s_ = 0; int64_t limite_ = 0, libre_ = 0, cree_ = 0; std::map<std::string, Pair> pairs_;
  int64_t decal_ = 0; int voie_ = 0; std::string code_; std::set<std::string> exclus_;
  std::string passe_, heritier_; uint8_t gen_ = 0; bool passe_part_ = false; int64_t ligne_ = 0; uint32_t leg_ = 0; sockaddr_in succ_{}; int64_t succ_fin_ = 0; Reponse releve_;   // passage de main
  std::vector<Proposition> props_; int cles_prop_ = 0; bool auto_ = false, tous_ = false; sockaddr_in source_{};
  int calibrage_ = 0, calib_n_ = 0; bool calib_vit_ = false; std::thread calib_; int creneaux_ = 4;     // 0 rien, 1 en cours
  // invité
  std::map<std::string, Groupe> groupes_; sockaddr_in hote_{}; Reponse derniere_; int64_t vu_ = 0, question_ = 0; Telechargement dl_; bool perdu_ = false;
  std::vector<Titre> legs_; uint32_t legs_v_ = 0; float vol_app_ = -1; std::vector<Titre> vue_, arrive_; uint32_t vue_v_ = 0, vue_ok_ = 0, cmd_ = 0; std::deque<std::pair<uint32_t, std::string>> cmds_; std::deque<Titre> offres_; uint32_t offre_ = 0; uint8_t avis_ = 0;
};
std::string js(const std::string&);
