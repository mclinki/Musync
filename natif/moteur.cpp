#include "moteur.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <locale>
#include <random>
#include <sstream>
namespace fs = std::filesystem;
constexpr int64_t MS = 1000000, S = 1000 * MS;
constexpr int64_t AVANCE = 450 * MS;     // délai d'un ordre : réseau (100 ms) + tampon du plus lent des téléphones (300 ms)
constexpr double DUREE_MAX = 15 * 60;    // un morceau est gardé décodé en mémoire (11 Mo par minute)
static double lit(const std::string& chemin, Octets& f, std::string& err) {       // rend la durée, ou 0 et la raison
  double d = 0; std::error_code ec; auto taille = fs::file_size(fs::u8path(chemin), ec);
  if (ec) err = "introuvable"; else if (taille > 100000000) err = "trop gros (100 Mo maximum)";
  else if (!lit_fichier(chemin, f) || (d = duree(f)) <= 0) err = "format non reconnu"; else if (d > DUREE_MAX) err = "trop long (15 min maximum)";
  return err.empty() ? d : 0;
}

uint32_t empreinte(const Octets& f) {
  uint64_t h = 1469598103934665603ULL; for (uint8_t c : f) h = (h ^ c) * 1099511628211ULL;
  uint32_t r = uint32_t(h ^ (h >> 32)); return r < 16 ? r + 16 : r;       // petits numéros réservés (CLICS)
}
bool lit_fichier(const std::string& c, Octets& f) {
  std::ifstream i(fs::u8path(c), std::ios::binary); f.assign(std::istreambuf_iterator<char>(i), {}); return !f.empty();
}
template <size_t N> static void copie(char (&d)[N], const std::string& s) {   // coupe sans casser un caractère accentué
  size_t n = std::min(s.size(), N - 1); while (n && n < s.size() && (s[n] & 0xC0) == 0x80) n--;
  memcpy(d, s.data(), n); memset(d + n, 0, N - n);
}
template <size_t N> static std::string texte(const char (&d)[N]) { return std::string(d, strnlen(d, N)); }
static std::string adresse(const sockaddr_in& a) { return inet_ntoa(a.sin_addr); }
static std::string cle(const sockaddr_in& a) { return adresse(a) + ":" + std::to_string(ntohs(a.sin_port)); }
static bool memes(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port; }

void Telechargement::commence(uint32_t i, uint32_t taille) { id = i; f_.assign(taille, 0); la_.assign((taille + 1199) / 1200, false); attendus_.clear(); suivant_ = recus_ = 0; }
void Telechargement::demande(Prise& p, const sockaddr_in& hote, int64_t t, size_t fenetre) {
  if (!id || recus_ == la_.size()) return;
  auto prend = [&](uint32_t i) { Bout b; b.type = DEMANDE; b.morceau = id; b.numero = i; p.envoie(b, hote); attendus_.push_back({i, t}); };
  while (!attendus_.empty() && la_[attendus_.front().first]) attendus_.pop_front();
  for (int k = 0; k < 24 && !attendus_.empty() && t - attendus_.front().second > 80 * MS; k++) {
    uint32_t i = attendus_.front().first; attendus_.pop_front(); if (!la_[i]) prend(i);
  }
  while (suivant_ < la_.size() && suivant_ - recus_ < fenetre) prend(suivant_++);
}
bool Telechargement::ajoute(const Bout& b, Octets& f) {
  if (!id || b.morceau != id || b.numero >= la_.size() || la_[b.numero]) return false;
  size_t o = size_t(b.numero) * 1200; if (b.n != std::min<size_t>(1200, f_.size() - o)) return false;
  memcpy(&f_[o], b.d, b.n); la_[b.numero] = true;
  if (++recus_ < la_.size()) return false;
  if (empreinte(f_) != id) { commence(id, uint32_t(f_.size())); return false; }
  f.swap(f_); arrete(); return true;
}

Moteur::Moteur(Reglages g) : g_(std::move(g)) {
  offre_ = std::random_device{}() | 1; cmd_ = uint32_t(maintenant() / (100 * MS));     // croît même si l'appli redémarre
  std::error_code e; fs::create_directories(fs::u8path(g_.cache), e);
  net_ = std::thread([this] { boucle(); }); dec_ = std::thread([this] { travaille(); });
}
Moteur::~Moteur() {
  { std::lock_guard<std::recursive_mutex> l(m_); quitte(true); }
  fin_ = true; reveil_.notify_all(); if (calib_.joinable()) calib_.join(); net_.join(); dec_.join(); son(false);
}

// ---------- morceaux : lecture et décodage hors du fil réseau ----------
void Moteur::confie(std::function<void()> f) { std::lock_guard<std::recursive_mutex> l(m_); travaux_.push_back(std::move(f)); reveil_.notify_all(); }
void Moteur::travaille() {
  while (true) {
    std::function<void()> f;
    { std::unique_lock<std::recursive_mutex> l(m_); reveil_.wait_for(l, std::chrono::milliseconds(200), [&] { return fin_ || !travaux_.empty(); });
      if (fin_) return;
      if (travaux_.empty()) continue;
      f = std::move(travaux_.front()); travaux_.erase(travaux_.begin()); }
    f();
  }
}
std::string Moteur::cache(uint32_t id) const { char b[16]; snprintf(b, sizeof b, "%08x.mus", id); return (fs::u8path(g_.cache) / b).u8string(); }
void Moteur::assure(uint32_t id, const std::string& chemin) {
  if (id <= CLICS || pcm_.count(id) || encours_.count(id)) return;
  encours_.insert(id);
  confie([this, id, chemin] {
    auto f = std::make_shared<Octets>(); auto x = std::make_shared<Morceau>(); x->id = id;
    bool ok = lit_fichier(chemin, *f) && empreinte(*f) == id && decode(*f, x->pcm);
    std::lock_guard<std::recursive_mutex> l(m_); encours_.erase(id);
    if (ok) { pcm_[id] = x; if (role_ == HOTE) fichiers_[id] = f; scene(); }
    else { std::error_code e; if (role_ == INVITE) fs::remove(fs::u8path(chemin), e); for (auto& t : file_) if (t.id == id) t.rate = true; dit("Morceau illisible"); }
  });
}
void Moteur::charge(uint32_t id, const std::string& chemin) {     // le fichier seul, à donner aux autres
  if (id <= CLICS || fichiers_.count(id) || !charges_.insert(id).second) return;
  confie([this, id, chemin] { auto f = std::make_shared<Octets>(); bool ok = lit_fichier(chemin, *f) && empreinte(*f) == id;
    std::lock_guard<std::recursive_mutex> l(m_); charges_.erase(id); if (ok && role_ != REPOS) fichiers_[id] = f; });
}
void Moteur::range(const std::set<uint32_t>& garde) {       // jamais libéré tant que le fil audio le tient encore
  for (auto i = pcm_.begin(); i != pcm_.end();) i = !garde.count(i->first) && i->second.use_count() == 1 ? pcm_.erase(i) : std::next(i);
  for (auto i = fichiers_.begin(); i != fichiers_.end();) i = !garde.count(i->first) ? fichiers_.erase(i) : std::next(i);
}
void Moteur::scene() {
  Scene s; s.active = role_ == HOTE || (role_ == INVITE && vu_); s.prec = prec_; s.cour = cour_;
  auto p = [&](uint32_t id) { auto i = pcm_.find(id); return i == pcm_.end() ? nullptr : i->second; };
  s.mprec = p(prec_.id); s.mcour = p(cour_.id); s.retard_ms = g_.retard_ms;
  s.creneaux = role_ == HOTE ? creneaux_ : std::max<int>(1, derniere_.creneaux); s.creneau = role_ == HOTE ? 0 : derniere_.creneau; s.voie = role_ == HOTE ? voie_ : derniere_.voie;
  s.volume = cour_.id == CLICS ? 0.8f : (role_ == HOTE ? volume_ : derniere_.volume) * vol_local_;
  rendu.scene(s);
}
void Moteur::son(bool marche) {
  if (!marche) { if (sortie_) { sortie_->arrete(); sortie_.reset(); rendu.vide(); } return; }
  int64_t t = maintenant(); if (sortie_ && !sortie_->perdue()) return;
  if (t < reouvre_) return;
  reouvre_ = t + S; if (sortie_) { sortie_->arrete(); sortie_.reset(); }
  rendu.repart(); sortie_.reset(g_.sortie());
  if (!sortie_->demarre(rendu)) { sortie_->arrete(); sortie_.reset(); dit("Pas de sortie son"); reouvre_ = t + 5 * S; }
}

// ---------- hôte ----------
int64_t Moteur::position(int64_t t) const { auto& s = actif(t); return s.id ? std::clamp<int64_t>(std::min(t, s.a) - s.debut, 0, JAMAIS) : int64_t(pause_s_ * 1e9); }
int Moteur::affiche(int64_t t) const { return t < cour_.de && prec_.id ? index_prec_ : index_; }
int Moteur::suivant_index() const { int n = int(file_.size()); for (int k = 1; k <= n; k++) { int i = index_ + k; if (i >= n) { if (!boucle_) return -1; i %= n; } if (!file_[i].rate) return i; } return -1; }
bool Moteur::partout(uint32_t id, int64_t t) const {
  if (id && !pcm_.count(id)) return false;
  for (auto& [_, p] : pairs_) if (!absent(p, t) && std::find(p.q.prets, p.q.prets + 3, id) == p.q.prets + 3) return false;
  return id != 0;
}
void Moteur::coupe(int64_t t) {          // tout s'arrête à t ; un enchaînement prévu après t est annulé
  if (cour_.id && t < cour_.de && prec_.id) { cour_ = prec_; index_ = index_prec_; prec_ = {}; }
  if (cour_.id && cour_.a > t) cour_.a = std::max(t, cour_.de);
}
void Moteur::lance(int64_t t) {
  auto& x = file_[index_]; auto deb = t - int64_t(pause_s_ * 1e9);
  if (cour_.id && cour_.a > cour_.de) prec_ = cour_; else prec_ = {};
  prec_.a = std::min(prec_.a, t); cour_ = {x.id, deb, t, deb + int64_t(x.duree * 1e9)}; attente_ = false; pousse();
}
void Moteur::choisit(int i, double pos, bool joue) {
  int64_t t = heure();
  if (cour_.id && cour_.a > t) { index_prec_ = affiche(t); coupe(t + AVANCE); libre_ = t + AVANCE; }
  index_prec_ = affiche(t); index_ = std::clamp(i, 0, std::max(0, int(file_.size()) - 1)); pause_s_ = std::max(0.0, pos); veut_ = joue; attente_ = joue; limite_ = t + 15 * S;
}
void Moteur::tour_hote(int64_t t) {
  for (auto i = pairs_.begin(); i != pairs_.end();) i = t - i->second.vu > 30 * S ? pairs_.erase(i) : std::next(i);
  if (calibrage_) return;
  tour_propositions(t); envoie_file(t); if (!passe_.empty()) { tour_passe(t); if (role_ != HOTE) return; }
  std::set<uint32_t> garde{prec_.a > t ? prec_.id : 0, cour_.id, leg_};
  if (index_ < int(file_.size())) {
    auto& x = file_[index_]; garde.insert(x.id); assure(x.id, x.chemin); if (pcm_.count(x.id)) charge(x.id, x.chemin);
    int s = suivant_index(); if (s >= 0) { garde.insert(file_[s].id); if (pcm_.count(x.id)) assure(file_[s].id, file_[s].chemin); if (pcm_.count(file_[s].id)) charge(file_[s].id, file_[s].chemin); }
    if (attente_ && x.rate) { if (s >= 0 && s != index_) choisit(s, 0, true); else veut_ = attente_ = false; }
    else if (attente_ && x.id && pcm_.count(x.id) && (partout(x.id, t) || t > limite_)) lance(std::max(t + AVANCE, libre_));
    else if (veut_ && !attente_ && t >= cour_.de) {
      bool naturel = cour_.a >= cour_.debut + int64_t(x.duree * 1e9);
      if (naturel && s >= 0 && t > cour_.a - 3 * S && t < cour_.a - AVANCE && pcm_.count(file_[s].id) && (partout(file_[s].id, t) || t > cour_.a - AVANCE - 200 * MS)) {
        // Enchaînement sans blanc. Un retardataire ne bloque personne : il prendra le morceau en route.
        index_prec_ = index_; index_ = s; pause_s_ = 0; lance(cour_.a);
      } else if (t >= cour_.a) { if (s >= 0) { index_ = s; pause_s_ = 0; attente_ = true; limite_ = t + 2 * S; } else { veut_ = false; index_ = 0; pause_s_ = 0; cour_ = prec_ = {}; } pousse(); }
    }
  } else if (veut_ || attente_) veut_ = attente_ = false;
  range(garde);
}
void Moteur::calibre() {
  if (calib_vit_) { dit("Le réglage d'avant se termine, réessaie dans quelques secondes"); return; }
  std::vector<std::string> qui; int64_t t = heure(); int k = 0;
  for (auto& [id, p] : pairs_) { p.creneau = 0; if (!absent(p, t) && k < 7) { p.creneau = ++k; qui.push_back(id); } }
  if (!k) { dit("Personne à régler : fais d'abord rejoindre un appareil"); return; }
  if (cour_.id && cour_.a > t && veut_) { pause_s_ = double(position(t + AVANCE)) / 1e9; index_ = affiche(t); }
  veut_ = attente_ = false; creneaux_ = k + 1; calibrage_ = 1; prec_ = {};
  int64_t deb = t + 1500 * MS; cour_ = {CLICS, deb, deb, JAMAIS}; pousse();
  if (calib_.joinable()) calib_.join();
  calib_vit_ = true;
  calib_ = std::thread([this, qui, n = ++calib_n_, deb = deb - decal_] {      // le micro, lui, est à l'heure locale
    auto dors = [&](int64_t jusque) { while (!fin_ && maintenant() < jusque) std::this_thread::sleep_for(std::chrono::milliseconds(20)); };
    dors(deb + 1500 * MS);               // le temps que chacun se cale
    std::unique_ptr<Micro> mic(g_.micro()); std::vector<float> x; int64_t t0 = 0;
    bool ok = !fin_ && mic->enregistre(0.5 * (qui.size() + 1) * 7 + 0.6, x, t0);
    { std::lock_guard<std::recursive_mutex> l(m_); if (n != calib_n_) { calib_vit_ = false; return; } cour_ = prec_ = {}; pousse(); }      // écoute quittée entre-temps
    std::vector<Resultat> r; if (ok) r = analyse_clics(x, t0, deb, int(qui.size()) + 1);
    std::lock_guard<std::recursive_mutex> l(m_); calib_vit_ = false; if (n != calib_n_) return; calibrage_ = 0; int bons = 0; std::string rates;
    for (size_t i = 0; i < qui.size(); i++) {
      auto p = pairs_.find(qui[i]); if (p == pairs_.end()) continue;
      if (ok && r[i + 1].clics) { p->second.ordre = p->second.q.retard_ms + float(r[i + 1].retard_ms); p->second.a_ordre = p->second.calibre = true; bons++; }
      else rates += (rates.empty() ? "" : ", ") + texte(p->second.q.nom);
    }
    if (!ok) dit("Micro indisponible : autorise-le dans les réglages");
    else if (!bons && r[0].nettete < 4) dit("Je ne m'entends pas : monte le volume de cet appareil");
    else if (!rates.empty()) dit("Pas entendu : " + rates + ". Monte son volume et rapproche-le");
    else dit(bons > 1 ? "Réglé : " + std::to_string(bons) + " appareils" : "Appareil réglé");
    pousse();
  });
}
void Moteur::quitte(bool prevenir) {
  if (prevenir && role_ == HOTE) for (int i = 0; i < 5; i++) { for (auto& [_, p] : pairs_) { Reponse r; remplit(r, &p); r.type = ETAT; r.fin = ARRET; prise_.envoie(r, p.a); } std::this_thread::sleep_for(std::chrono::milliseconds(15)); }
  if (prevenir && role_ == INVITE) for (int i = 0; i < 3; i++) { Question q; q.type = ADIEU; copie(q.id, g_.id); prise_.envoie(q, hote_); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
  if (calibrage_) { calibrage_ = 0; calib_n_++; }
  role_ = REPOS; prec_ = cour_ = {}; veut_ = attente_ = perdu_ = false; vu_ = 0; derniere_ = {}; pairs_.clear(); groupes_.clear(); dl_.arrete(); passe_.clear(); heritier_.clear(); leg_ = 0; legs_v_ = 0; props_.clear(); legs_.clear(); offres_.clear(); exclus_.clear(); code_.clear(); tous_ = false; vue_.clear(); vue_v_ = vue_ok_ = 0; cmds_.clear(); vol_app_ = -1; voie_ = 0; decal_ = 0; rendu.decal = 0; scene();
}

// ---------- passer la main : le nouvel hôte reçoit toute la file, puis on bascule sans arrêter la musique ----------
// Un invité est toujours désigné : il connaît la file et garde les prochains morceaux, au cas où l'hôte disparaîtrait.
void Moteur::envoie_file(int64_t t) {
  auto h = pair(heritier_);
  if (!h || absent(*h, t)) { heritier_.clear(); h = nullptr; for (auto& [id, p] : pairs_) if (!absent(p, t)) { heritier_ = id; h = &p; break; } }
  if (!h || t - ligne_ < 500 * MS) return;
  ligne_ = t; uint32_t v = version_file(); if (h->q.legs_v == v) return;
  std::vector<const Titre*> l; for (auto& x : file_) if (x.id) l.push_back(&x);
  Ligne x; x.type = LIGNE; x.session = session_; x.version = v; x.n = uint16_t(l.size());
  for (size_t i = 0; i < l.size(); i++) { x.i = uint16_t(i); x.id = l[i]->id; x.taille = l[i]->taille; x.duree = float(l[i]->duree); copie(x.titre, l[i]->titre); prise_.envoie(x, h->a); }
}
int Moteur::manque() {                   // prochain fichier à aller chercher, ou -1
  size_t de = 0, a = legs_.size(); std::error_code e;
  if (derniere_.heritier != 2) { de = std::min<size_t>(derniere_.index, a); a = std::min(a, de + 12); }
  for (size_t i = de; i < a; i++) { auto& x = legs_[i]; if (x.ici) continue; if (x.id && !encours_.count(x.id) && fs::file_size(fs::u8path(x.chemin), e) == x.taille && !e) { x.ici = true; continue; } return int(i); }
  return -1;
}
void Moteur::tour_passe(int64_t t) {
  auto p = pair(passe_); if (!p || absent(*p, t)) { passe_.clear(); dit("L'autre appareil ne répond plus, tu gardes la main"); return; }
  if (p->q.legs >= 100 && p->q.legs_v == version_file() && !attente_ && t >= cour_.de + 500 * MS && (cour_.a <= t || cour_.a > t + 3 * S)) bascule(t);
}
void Moteur::bascule(int64_t t) {
  auto elu = *pair(passe_); auto nom = texte(elu.q.nom); bool part = passe_part_;
  for (int i = 0; i < 4; i++) { for (auto& [id, p] : pairs_) { Reponse r; remplit(r, &p); r.type = ETAT; r.fin = RELEVE; r.succ_ip = 0; if (id != passe_) { r.succ_ip = elu.a.sin_addr.s_addr; r.succ_port = elu.a.sin_port; } else releve_ = r; prise_.envoie(r, p.a); } std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
  succ_ = elu.a;
  if (part) { quitte(false); file_.clear(); index_ = index_prec_ = 0; pause_s_ = 0; role_ = CHERCHE; }
  else { Reponse r; remplit(r, nullptr); r.volume = volume_; r.voie = uint8_t(voie_); deviens_invite(elu.a, r, t); }
  succ_fin_ = maintenant() + 15 * S; dit(nom + " mène l'écoute maintenant");
}
void Moteur::deviens_invite(const sockaddr_in& a, const Reponse& vue, int64_t) {      // l'heure du groupe et le son continuent
  Reponse r = vue; if (r.type == APPEL) { r.volume = volume_; r.voie = uint8_t(voie_); }
  int64_t d = decal_; auto prec = prec_, cour = cour_; auto code = code_; bool nouveau = r.type == APPEL;
  quitte(false); file_.clear(); index_ = index_prec_ = 0; pause_s_ = 0;
  horloge_.reprend(d); role_ = INVITE; hote_ = a; code_ = code; derniere_ = r; vol_app_ = 1; prec_ = prec; cour_ = cour; vu_ = cree_ = maintenant(); groupe_ = texte(r.groupe); tous_ = r.tous; rendu.horloge = &horloge_; scene();
  if (nouveau) dit(texte(r.hote) + " mène l'écoute maintenant");
}
bool Moteur::prends_la_main(const Reponse& r0, bool seul) {        // seul : l'hôte a disparu, on fait avec ce qu'on a
  Reponse r = r0; std::vector<Titre> f; int ici = -1, avant = -1; std::error_code e;
  uint32_t cour = r.cour.id > CLICS ? r.cour.id : 0;
  if (!seul) { if (legs_.empty()) return false; for (auto& x : legs_) if (!x.ici) return false; }
  // Un même morceau peut être deux fois dans la file : on prend la place la plus proche de celle annoncée.
  auto mieux = [&](int& k, int i) { if (k < 0) k = i; };
  for (size_t i = 0; i < legs_.size(); i++) {
    auto x = legs_[i]; bool la = x.id && (x.ici || (fs::file_size(fs::u8path(x.chemin), e) == x.taille && !e)); if (!la) continue;
    f.push_back(x); int k = int(f.size()) - 1; if (x.id == cour && i + 1 >= r.index) mieux(ici, k); if (x.id == r.prec.id && i + 1 >= r.index) mieux(avant, k);
  }
  if (f.empty()) return false;
  if (cour && ici < 0) for (size_t k = 0; k < f.size(); k++) if (f[k].id == cour) ici = int(k);
  if (cour && ici < 0) return false;      // le morceau en cours n'est pas chez nous
  int64_t l = maintenant(); decal_ = horloge_.vers_hote(l) - l; rendu.decal = decal_; rendu.horloge = nullptr;
  session_ = r.session; groupe_ = texte(r.groupe); code_ = texte(r.code); file_ = f; legs_.clear(); legs_v_ = 0; cles_ = 0; for (auto& x : file_) cles_ = std::max(cles_, x.cle);
  pairs_.clear(); props_.clear(); exclus_.clear(); offres_.clear(); cmds_.clear(); tous_ = r.tous; dl_.arrete(); passe_.clear(); heritier_.clear(); leg_ = 0; gen_ = uint8_t(r.gen + 1);
  index_ = std::max(0, ici); index_prec_ = avant >= 0 ? avant : index_; boucle_ = r.boucle; veut_ = r.lecture; attente_ = r.lecture && r.attente; limite_ = heure() + 15 * S; pause_s_ = r.lecture && !r.attente ? 0 : r.pos; volume_ = r.vol_groupe; vol_local_ *= r.vol_app; voie_ = r.voie; creneaux_ = 4; libre_ = 0;
  prec_ = r.prec; cour_ = r.cour; if (cour_.a <= cour_.de) cour_ = prec_ = {};
  if (cour_.id == CLICS) { cour_ = prec_ = {}; veut_ = attente_ = false; }
  role_ = HOTE; cree_ = l; succ_fin_ = 0; perdu_ = false; scene(); dit(seul ? "L'hôte a disparu : c'est toi qui mènes l'écoute" : "C'est toi qui mènes l'écoute maintenant"); return true;
}
void Moteur::suis(const sockaddr_in& s, int64_t t) { hote_ = s; horloge_.change_hote(); vu_ = t; vue_ok_ = vue_v_ = 0; legs_.clear(); legs_v_ = 0; dl_.arrete(); question_ = 0; }

// ---------- tout le monde a le contrôle : les invités voient la file et envoient leurs ordres à l'hôte ----------
uint32_t Moteur::version_file() const { Octets o; for (auto& x : file_) for (uint32_t v : {uint32_t(x.cle), x.id}) for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i))); return empreinte(o); }
void Moteur::montre_file(Pair& p, int64_t t) {
  if (t - p.vue < 400 * MS) return;
  uint32_t v = version_file(); if (p.q.vue == v || file_.empty()) return;
  p.vue = t; Ligne x; x.type = VUE; x.session = session_; x.version = v; x.n = uint16_t(file_.size());
  for (size_t i = 0; i < file_.size(); i++) { auto& y = file_[i]; x.i = uint16_t(i); x.cle = y.cle; x.id = y.id; x.taille = y.taille; x.duree = float(y.duree); copie(x.titre, y.titre); prise_.envoie(x, p.a); }
}
// Les places dans la file voyagent sous forme de numéro de morceau : la file a pu bouger entre-temps.
static bool a_places(const std::string& o) { return o == "joue" || o == "retire" || o == "deplace"; }
std::string Moteur::commande(const std::string& o, const std::string& r) {
  static const std::set<std::string> ok{"lecture", "suivant", "precedent", "va", "joue", "retire", "deplace", "melange", "boucle", "volume"};
  if (!ok.count(o)) return "Réservé à l'hôte";
  std::string x = o;
  if (a_places(o)) { int a = -1, b = -1, n = sscanf(r.c_str(), "%d %d", &a, &b); for (int i : {a, b}) if (n-- > 0) { if (i < 0 || i >= int(vue_.size())) return ""; x += " " + std::to_string(vue_[i].cle); } }
  else if (!r.empty()) x += " " + r;
  if ((o == "va" || o == "volume") && cmds_.size() > 1 && !cmds_.back().second.rfind(o + " ", 0)) cmds_.back().second = x;     // curseur qui glisse : seule la fin compte
  else if (cmds_.size() < 30) { if (!++cmd_) ++cmd_; cmds_.push_back({cmd_, x}); }
  question_ = 0; return "";
}
void Moteur::execute(const std::string& l) {
  size_t e = l.find(' '); std::string o = l.substr(0, e), r = e == std::string::npos ? "" : l.substr(e + 1);
  static const std::set<std::string> ok{"lecture", "suivant", "precedent", "va", "joue", "retire", "deplace", "melange", "boucle", "volume"};
  if (!ok.count(o)) return;
  if (!a_places(o)) { ordre(l); return; }
  int c[2] = {-1, -1}, n = sscanf(r.c_str(), "%d %d", &c[0], &c[1]); std::string x = o;
  for (int i = 0; i < n; i++) { auto k = std::find_if(file_.begin(), file_.end(), [&](auto& y) { return y.cle == c[i]; }); if (k == file_.end()) return; x += " " + std::to_string(k - file_.begin()); }
  ordre(x);
}

// ---------- morceaux proposés par les invités ----------
void Moteur::tour_propositions(int64_t t) {
  for (auto i = props_.begin(); i != props_.end();) {       // réponse lue, ou invité parti
    auto p = pair(i->qui); bool fini = !p || (p->q.prop != i->n && i->avis >= AJOUTE) || (absent(*p, t) && i->avis < AJOUTE);
    if (fini && i->avis == ACCEPTE && dl_.id == i->id) dl_.arrete();
    i = fini ? props_.erase(i) : std::next(i);
  }
  for (auto& x : props_) {
    if (x.avis != ACCEPTE) continue;
    auto c = cache(x.id); std::error_code e;
    if (dl_.id != x.id) {
      if (fs::file_size(fs::u8path(c), e) == x.taille && !e) { if (!passe_.empty()) return; x.avis = AJOUTE; ordre("ajoute " + c + "\t" + x.titre); continue; }
      dl_.commence(x.id, x.taille);
    }
    source_ = pair(x.qui)->a; dl_.demande(prise_, source_, t); return;       // un seul à la fois
  }
}

// ---------- réseau ----------
void Moteur::remplit(Reponse& r, const Pair* p) {
  int64_t t = heure(); r.session = session_; r.prive = !code_.empty(); r.index = uint16_t(affiche(t)); r.boucle = boucle_; r.vol_groupe = volume_; r.tous = tous_; copie(r.groupe, groupe_); copie(r.hote, g_.nom); r.nb = uint8_t(pairs_.size());
  r.prec = prec_; r.cour = cour_; r.creneaux = uint8_t(creneaux_); r.lecture = veut_; r.attente = attente_; r.pos = float(veut_ && !attente_ ? position(t) / 1e9 : pause_s_); r.gen = gen_; r.actifs = uint8_t(actifs(t));
  if (index_ < int(file_.size())) {
    auto& v = file_[std::min(affiche(t), int(file_.size()) - 1)]; copie(r.titre, v.titre); r.duree = float(v.duree);
    auto& x = file_[index_]; if (!r.cour.id || (attente_ && r.cour.a < t)) { r.prec = {}; r.cour = {x.id, 0, 0, 0}; }   // à préparer, rien à jouer encore
    auto taille = [&](uint32_t id) { for (auto& f : file_) if (f.id == id) return f.taille; return 0u; };
    r.taille_cour = taille(r.cour.id); int s = suivant_index(); r.suiv = x.id != r.cour.id ? x.id : s >= 0 ? file_[s].id : 0; r.taille_suiv = taille(r.suiv);
  }
  if (p) { r.creneau = uint8_t(p->creneau); r.volume = p->volume * volume_; r.vol_app = p->volume; r.voie = uint8_t(p->voie); copie(r.code, code_); r.cmd = p->cmd;
    if (auto h = pair(heritier_)) { if (h == p) r.heritier = passe_.empty() ? 1 : 2; else { r.succ_ip = h->a.sin_addr.s_addr; r.succ_port = h->a.sin_port; } }
    if (p->q.prop) { r.prop = p->q.prop; for (auto& x : props_) if (x.n == r.prop) r.avis = x.avis; } r.ordre = p->a_ordre; r.retard_ordre = p->ordre; }
  if (p && cour_.id == CLICS && !p->creneau) r.cour = {};
}
void Moteur::pousse() { for (auto& [_, p] : pairs_) { Reponse r; remplit(r, &p); r.type = ETAT; prise_.envoie(r, p.a); } scene(); }

void Moteur::recu(const char* z, int n, const sockaddr_in& a, int64_t t) {
  Tete e; memcpy(&e, z, sizeof e); if (e.version != VERSION) return;
  auto lit = [&](auto& p) { if (n != int(sizeof p)) return false; memcpy((char*)&p, z, sizeof p); return true; };
  // Un paquet de l'ancien hôte peut s'être perdu : on redit à qui s'adresser.
  if (role_ != HOTE && e.type == QUESTION && t < succ_fin_) { Reponse r; if (memes(a, succ_)) r = releve_; else { r.type = ETAT; r.fin = RELEVE; r.succ_ip = succ_.sin_addr.s_addr; r.succ_port = succ_.sin_port; } prise_.envoie(r, a); return; }
  if (e.type == DEMANDE && role_ == INVITE && !memes(a, hote_)) return;
  if (role_ == HOTE || (role_ == INVITE && e.type == DEMANDE)) {
    t += decal_;
    if (e.type == DEMANDE) {
      if (role_ == HOTE && std::none_of(pairs_.begin(), pairs_.end(), [&](auto& p) { return memes(p.second.a, a); })) return;
      Bout b; memcpy((char*)&b, z, std::min<size_t>(n, sizeof b));
      if (role_ == HOTE && !fichiers_.count(b.morceau)) for (auto& x : file_) if (x.id == b.morceau) { leg_ = x.id; charge(x.id, x.chemin); break; }
      auto f = fichiers_.find(b.morceau); size_t o = size_t(b.numero) * 1200;
      if (n < int(sizeof b - sizeof b.d) || f == fichiers_.end() || o >= f->second->size()) return;
      b.type = DONNEES; b.n = uint16_t(std::min<size_t>(1200, f->second->size() - o)); memcpy(b.d, &(*f->second)[o], b.n); prise_.envoie(b, a);
    } else if (e.type == QUESTION || e.type == ADIEU) {
      Question q; if (!lit(q)) return; auto id = texte(q.id); if (id.empty()) return;
      if (e.type == ADIEU) { pairs_.erase(id); return; }
      auto i = pairs_.find(id);
      uint8_t non = exclus_.count(id) ? EXCLU : i != pairs_.end() ? CONTINUE : !code_.empty() && texte(q.code) != code_ ? CODE : pairs_.size() >= 16 ? PLEIN : CONTINUE;
      if (non) { Reponse r; r.type = ETAT; r.fin = non; copie(r.groupe, groupe_); prise_.envoie(r, a); return; }
      if (i == pairs_.end()) { i = pairs_.emplace(id, Pair{}).first; if (q.volume >= 0 && q.volume <= 1) i->second.volume = q.volume; if (q.voie < 3) i->second.voie = q.voie; }
      auto& p = i->second; p.a = a; p.vu = t; p.q = q;
      if (p.a_ordre && fabs(q.retard_ms - p.ordre) < 0.01) p.a_ordre = false;
      if (q.prop && q.prop_id > CLICS && q.prop_taille && q.prop_taille <= 100000000 && props_.size() < 50 && std::none_of(props_.begin(), props_.end(), [&](auto& x) { return x.n == q.prop; }))
        props_.push_back({++cles_prop_, id, texte(q.nom), texte(q.prop_titre), q.prop, q.prop_id, q.prop_taille, uint8_t(auto_ || tous_ ? ACCEPTE : EN_ATTENTE)});
      if (q.cmd && int32_t(q.cmd - p.cmd) > 0) { p.cmd = q.cmd; if (tous_) execute(texte(q.ordre)); }
      if (tous_) montre_file(p, t);
      Reponse r; remplit(r, &p); r.type = REPONSE; r.t0 = q.t0; r.t1 = t; r.t2 = heure(); prise_.envoie(r, a);
    } else if (e.type == QUI) { Reponse r; remplit(r, nullptr); r.type = APPEL; prise_.envoie(r, a); }
    else if (e.type == APPEL) {           // deux hôtes pour une même écoute, après une coupure : le moins suivi se range ; à égalité, le premier garde la main
      Reponse r; if (!lit(r) || r.session != session_ || calibrage_) return;
      int moi = actifs(t); if (r.actifs > moi || (r.actifs == moi && r.gen < gen_)) deviens_invite(a, r, t);
    }
    else if (e.type == DONNEES && dl_.id && memes(a, source_)) {          // morceau proposé par un invité
      Bout b; if (n < int(sizeof b - sizeof b.d) || n > int(sizeof b)) return;
      memcpy((char*)&b, z, n); Octets f; uint32_t id = dl_.id;
      if (n == int(sizeof b - sizeof b.d) + b.n && dl_.ajoute(b, f)) { std::ofstream(fs::u8path(cache(id)), std::ios::binary).write((const char*)f.data(), std::streamsize(f.size())); }
    }
    return;
  }
  Reponse r;
  if (role_ == CHERCHE && e.type == APPEL && lit(r)) { auto& x = groupes_[cle(a)]; x = {a, t, r}; return; }
  if (role_ == INVITE && !memes(a, hote_)) {       // l'hôte s'est tu et son remplaçant répond
    if (!perdu_ || (e.type != REPONSE && e.type != ETAT) || a.sin_addr.s_addr != derniere_.succ_ip || a.sin_port != derniere_.succ_port || !lit(r) || r.fin || r.session != derniere_.session) return;
    suis(a, t); dit(texte(r.hote) + " a pris la relève");
  }
  if (role_ != INVITE) return;
  if (e.type == VUE) {
    Ligne x; if (!lit(x) || x.i >= x.n || x.n > 2000) return;
    if (x.version == vue_ok_) return;
    if (x.version != vue_v_ || arrive_.size() != x.n) { vue_v_ = x.version; arrive_.assign(x.n, {}); }
    auto& y = arrive_[x.i]; y.cle = x.cle; y.id = x.id; y.duree = x.duree; y.titre = texte(x.titre); y.chemin = x.id ? cache(x.id) : "";
    if (std::all_of(arrive_.begin(), arrive_.end(), [](auto& z) { return z.cle; })) { vue_.swap(arrive_); arrive_.clear(); vue_ok_ = vue_v_; }      // l'ancienne reste affichée jusque-là
    return;
  }
  if (e.type == LIGNE) {
    Ligne x; if (!lit(x) || !x.n || x.i >= x.n || x.n > 2000 || x.id <= CLICS || !x.taille || x.taille > 100000000) return;
    if (legs_v_ != x.version || legs_.size() != x.n) { legs_v_ = x.version; legs_.assign(x.n, {}); }
    auto& y = legs_[x.i]; if (y.id) return;
    y.cle = x.i + 1; y.id = x.id; y.taille = x.taille; y.duree = x.duree; y.titre = texte(x.titre); y.chemin = cache(x.id); return;
  }
  if (e.type == DONNEES) {
    Bout b; if (n < int(sizeof b - sizeof b.d) || n > int(sizeof b)) return;
    memcpy((char*)&b, z, n); Octets f; uint32_t id = dl_.id;
    if (n == int(sizeof b - sizeof b.d) + b.n && dl_.ajoute(b, f)) {
      auto c = cache(id); encours_.insert(id); bool joue = id == cour_.id || id == derniere_.suiv || id == prec_.id;
      confie([this, id, c, joue, f = std::move(f)] {
        { std::ofstream o(fs::u8path(c), std::ios::binary); o.write((const char*)f.data(), std::streamsize(f.size())); }
        if (!joue) { std::lock_guard<std::recursive_mutex> l(m_); encours_.erase(id); return; }       // pour plus tard : gardé sur le disque
        auto x = std::make_shared<Morceau>(); x->id = id; bool ok = decode(f, x->pcm);
        std::lock_guard<std::recursive_mutex> l(m_); encours_.erase(id); if (ok) { pcm_[id] = x; scene(); } else { pcm_[id] = x; dit("Morceau illisible sur cet appareil"); }
      });
    }
  } else if ((e.type == REPONSE || e.type == ETAT) && lit(r)) {
    if (r.fin == RELEVE) {
      if (!r.succ_ip) { if (r.session == derniere_.session) prends_la_main(r, false); return; }
      sockaddr_in s{}; s.sin_family = AF_INET; s.sin_addr.s_addr = r.succ_ip; s.sin_port = r.succ_port; suis(s, t); return;
    }
    if (r.fin > ARRET) { quitte(false); role_ = CHERCHE; dit(r.fin == CODE ? "Code demandé par l'hôte, ou code faux" : r.fin == EXCLU ? "L'hôte t'a retiré de cette écoute" : "Cette écoute est complète"); return; }
    if (r.fin) { quitte(false); role_ = CHERCHE; dit("L'hôte a arrêté l'écoute"); return; }
    if (r.session != derniere_.session) horloge_.reset();
    if (e.type == REPONSE) horloge_.ajoute(r.t0, r.t1, r.t2, t);
    vu_ = t; perdu_ = false; derniere_ = r; groupe_ = texte(r.groupe); prec_ = r.prec; cour_ = r.cour;
    vol_app_ = r.vol_app; code_ = texte(r.code); tous_ = r.tous;
    while (!cmds_.empty() && (!tous_ || int32_t(r.cmd - cmds_.front().first) >= 0)) { cmds_.pop_front(); question_ = 0; }
    if (r.prop == offre_ && !offres_.empty() && r.avis != avis_) {
      avis_ = r.avis; auto x = offres_.front().titre;
      if (avis_ == AJOUTE || avis_ == REFUSE) { dit(avis_ == AJOUTE ? x + " : ajouté à la file" : x + " : refusé par l'hôte"); offres_.pop_front(); offre_++; if (!offre_) offre_ = 1; avis_ = 0; }
    }
    if (r.ordre) g_.retard_ms = r.retard_ordre;
    std::error_code err;
    for (auto [id, taille] : {std::pair{r.cour.id, r.taille_cour}, std::pair{r.suiv, r.taille_suiv}}) {
      if (id <= CLICS || !taille || pcm_.count(id) || encours_.count(id)) continue;
      auto c = cache(id);
      if (fs::file_size(fs::u8path(c), err) == taille && !err) { assure(id, c); continue; }
      if (dl_.id != id) dl_.commence(id, taille);
      break;
    }
    range({prec_.id, cour_.id, r.suiv, offres_.empty() ? 0 : offres_.front().id}); scene();
  }
}
void Moteur::tour_invite(int64_t t) {
  if (!dl_.id && !legs_.empty()) {        // on se prépare à mener : il faut toute la file ici
    int i = manque(); if (i >= 0 && legs_[i].id && !encours_.count(legs_[i].id)) dl_.commence(legs_[i].id, legs_[i].taille);
  }
  bool presse = dl_.id == cour_.id || dl_.id == derniere_.suiv || derniere_.heritier != 1;
  dl_.demande(prise_, hote_, t, presse ? 48 : 8);     // au cas où : sans gêner le WiFi
  if (t >= question_) {
    question_ = t + 100 * MS; Question q; q.type = QUESTION; copie(q.id, g_.id); copie(q.nom, g_.nom); q.t0 = maintenant();
    int k = 0; for (uint32_t id : {cour_.id, derniere_.suiv, prec_.id}) if (id && pcm_.count(id) && k < 3) q.prets[k++] = id;
    q.pourcent = uint8_t(dl_.id ? dl_.pourcent() : 100); q.etat = uint8_t(rendu.etat); q.sauts = rendu.sauts; q.ecart_ms = rendu.ecart_ms;
    q.rtt_ms = float(horloge_.rtt_ms()); q.disp_ms = float(horloge_.dispersion_ms()); q.retard_ms = g_.retard_ms;
    q.volume = vol_app_; q.voie = derniere_.voie; copie(q.code, code_); { size_t la = 0, connus = 0; for (auto& x : legs_) { la += x.ici; connus += x.id != 0; }
      if (!legs_.empty() && connus == legs_.size()) { q.legs_v = legs_v_; q.legs = uint8_t(la == legs_.size() ? 100 : manque() < 0 ? 99 : std::min<size_t>(98, la * 100 / legs_.size())); } }
    q.vue = vue_ok_; if (!cmds_.empty()) { q.cmd = cmds_.front().first; copie(q.ordre, cmds_.front().second); }
    if (!offres_.empty() && offres_.front().id) { auto& x = offres_.front(); charge(x.id, x.chemin); q.prop = offre_; q.prop_id = x.id; q.prop_taille = x.taille; copie(q.prop_titre, x.titre); }
    prise_.envoie(q, hote_);
    if (perdu_ && derniere_.succ_ip) { sockaddr_in s{}; s.sin_family = AF_INET; s.sin_addr.s_addr = derniere_.succ_ip; s.sin_port = derniere_.succ_port; prise_.envoie(q, s); }
  }
  if (vu_ && derniere_.heritier && t - vu_ > 5 * S && prends_la_main(derniere_, true)) return;
  // L'hôte ne répond plus : la musique continue sur sa lancée, on insiste 30 s.
  int64_t ref = vu_ ? vu_ : cree_; perdu_ = vu_ && t - vu_ > 4 * S;
  if (t - ref > (vu_ ? 30 : 8) * S) { quitte(false); role_ = CHERCHE; dit(vu_ ? "Hôte injoignable" : "Pas de réponse : même WiFi ?"); }
}
void Moteur::boucle() {
  std::minstd_rand alea(7); std::uniform_real_distribution<double> u; int64_t ouvre = 0; bool ouvert = false;
  while (!fin_) {
    { std::lock_guard<std::recursive_mutex> l(m_); int64_t t = maintenant();
      if (!ouvert && t >= ouvre) { ouvert = prise_.ouvre(g_.port); ouvre = t + 2 * S; if (!ouvert) dit("Musync tourne déjà sur cet appareil"); }
      son(role_ == HOTE || role_ == INVITE); rendu.horloge = role_ == INVITE ? &horloge_ : nullptr;
      if (role_ == HOTE) tour_hote(t + decal_);
      if (role_ == INVITE) tour_invite(t);
      if (role_ == REPOS || role_ == CHERCHE) range({});       // plus d'écoute : les morceaux rendent la mémoire
      if (ouvert && (role_ == HOTE || role_ == CHERCHE)) {
        Reponse r; Question q; q.type = QUI; copie(q.id, g_.id); if (role_ == HOTE) { remplit(r, nullptr); r.type = APPEL; }
        auto vers = [&](auto& p) { if (g_.voisins.empty()) prise_.balaie(p, role_ == HOTE && t - cree_ > 20 * S ? 200 : 100); else if (t - voisin_ > 20 * MS) { voisin_ = t; for (auto& v : g_.voisins) prise_.envoie(p, v); } };
        if (role_ == HOTE) vers(r); else vers(q);
        for (auto i = groupes_.begin(); i != groupes_.end();) i = t - i->second.vu > 15 * S ? groupes_.erase(i) : std::next(i);
      } }
    if (!ouvert) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); continue; }
    char z[1600]; sockaddr_in a{}; int64_t t = 0;
    for (int k = 0; k < 64; k++) {
      int n = prise_.recoit(z, a, t, k ? 0 : 4000); if (!n) break;
      if (prise_.coupee) continue;
      if (g_.perte > 0 && u(alea) < g_.perte) continue;
      std::lock_guard<std::recursive_mutex> l(m_); recu(z, n, a, t);
    }
  }
  prise_.ferme();
}

// ---------- ordres ----------
std::string Moteur::ordre(const std::string& l) {
  std::lock_guard<std::recursive_mutex> v(m_); int64_t t = heure();
  size_t e = l.find(' '); std::string o = l.substr(0, e), r = e == std::string::npos ? "" : l.substr(e + 1);
  // Les nombres arrivent avec un point. atof, lui, suit la langue du système : en français il lit « 0.99 » comme 0.
  auto nombre = [&](const std::string& s) { std::istringstream f(s); f.imbue(std::locale::classic()); double x = 0; f >> x; return x; };
  auto deux = [&] { size_t i = r.find(' '); return std::pair{r.substr(0, i), i == std::string::npos ? "" : r.substr(i + 1)}; };
  if (o == "cree") { if (role_ != REPOS) quitte(true); horloge_.reset(); session_ = std::random_device{}() | 1; groupe_ = r.empty() ? g_.nom : r; role_ = HOTE; gen_ = 0; cree_ = maintenant(); succ_fin_ = 0; creneaux_ = 4; scene(); }
  else if (o == "cherche") { if (role_ != REPOS && role_ != CHERCHE) quitte(true); role_ = CHERCHE; }
  else if (o == "rejoint") {
    auto [ip, reste] = deux(); size_t esp = reste.find(' '); auto port = reste.substr(0, esp), code = esp == std::string::npos ? "" : reste.substr(esp + 1); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(port.empty() ? PORT : atoi(port.c_str())));
    if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) return "Adresse invalide";
    if (role_ == HOTE || role_ == INVITE) quitte(true);
    hote_ = a; horloge_.reset(); vu_ = 0; cree_ = maintenant(); code_ = code; groupe_ = ""; role_ = INVITE; }
  else if (o == "quitte") { quitte(true); file_.clear(); index_ = 0; pause_s_ = 0; }
  else if (o == "nom") g_.nom = r;
  else if (o == "panne") prise_.coupee = r == "1";      // essais seulement : plus rien n'entre ni ne sort
  else if (o == "vol_local") { vol_local_ = float(std::clamp(nombre(r), 0.0, 1.0)); scene(); }
  else if (o == "muet") rendu.muet = r == "1";
  else if (o == "retard_local") { g_.retard_ms = float(std::clamp(nombre(r), -500.0, 1000.0)); scene(); }
  else if (role_ == INVITE && o == "propose") {      // chemin<TAB>titre
    if (offres_.size() >= 20) return "Attends la réponse de l'hôte";
    size_t i = r.find('\t'); Titre x; x.cle = ++cles_; x.chemin = r.substr(0, i); x.titre = i == std::string::npos ? fs::u8path(x.chemin).stem().u8string() : r.substr(i + 1); offres_.push_back(x);
    confie([this, x] { Octets f; std::string err; uint32_t id = 0; double d = lit(x.chemin, f, err); if (d > 0) id = empreinte(f);
      std::lock_guard<std::recursive_mutex> g(m_); auto k = std::find_if(offres_.begin(), offres_.end(), [&](auto& y) { return y.cle == x.cle; }); if (k == offres_.end()) return;
      if (!id) { dit(x.titre + " : " + err); offres_.erase(k); return; }
      k->id = id; k->taille = uint32_t(f.size()); }); }
  else if (role_ == INVITE && tous_) return commande(o, r);
  else if (role_ != HOTE) return "Réservé à l'hôte";
  else if (o == "tous") { tous_ = r == "1"; if (tous_) for (auto& x : props_) if (x.avis == EN_ATTENTE) x.avis = ACCEPTE; pousse(); }
  else if (!passe_.empty() && (o == "ajoute" || o == "retire" || o == "deplace" || o == "melange" || o == "passe" || o == "calibre" || o == "exclut")) return "Je passe la main, un instant";
  else if (o == "code") { code_ = r.substr(0, 7); pousse(); }
  else if (o == "auto") auto_ = r == "1";
  else if (o == "accepte" || o == "refuse") { for (auto& x : props_) if (x.cle == atoi(r.c_str()) && x.avis == EN_ATTENTE) x.avis = o == "accepte" ? ACCEPTE : REFUSE; }
  else if (o == "ajoute") {              // chemin<TAB>titre
    size_t i = r.find('\t'); Titre x; x.cle = ++cles_; x.chemin = r.substr(0, i); x.titre = i == std::string::npos ? fs::u8path(x.chemin).stem().u8string() : r.substr(i + 1);
    file_.push_back(x);
    confie([this, x] {
      Octets f; std::string err; double d = lit(x.chemin, f, err);
      uint32_t id = err.empty() ? empreinte(f) : 0;
      std::lock_guard<std::recursive_mutex> g(m_); auto k = std::find_if(file_.begin(), file_.end(), [&](auto& y) { return y.cle == x.cle; });
      if (k == file_.end()) return;
      if (!err.empty()) { dit(x.titre + " : " + err); int i = int(k - file_.begin()); file_.erase(k); if (i < index_) index_--; if (i < index_prec_) index_prec_--; return; }
      k->id = id; k->taille = uint32_t(f.size()); k->duree = d; });
  } else if (calibrage_) return "Réglage en cours";
  else if (o == "calibre") calibre();
  else if (o == "passe") {               // id [1 : je pars ensuite]
    auto [id, part] = deux(); auto p = pair(id); if (!p || absent(*p, t)) return "Appareil parti"; if (file_.empty()) return "Ajoute d'abord un morceau";
    for (auto& x : file_) if (!x.id) return "Je lis encore les morceaux, réessaie dans un instant";
    passe_ = heritier_ = texte(p->q.id); passe_part_ = part == "1"; ligne_ = 0; leg_ = 0; }
  else if (o == "exclut") { auto p = pair(r); if (!p) return "Appareil parti"; auto id = texte(p->q.id); exclus_.insert(id); Reponse f; f.type = ETAT; f.fin = EXCLU; for (int i = 0; i < 3; i++) prise_.envoie(f, p->a); pairs_.erase(id); }
  else if (o == "voie") { auto [id, x] = deux(); int y = std::clamp(atoi(x.c_str()), 0, 2); if (id == "moi") voie_ = y; else if (auto p = pair(id)) p->voie = y; else return "Appareil parti"; pousse(); }
  else if (o == "melange") {             // le morceau entendu (et celui déjà enchaîné) restent devant, le reste est battu
    if (file_.size() < 3) return "";
    int ici = affiche(t); std::vector<Titre> f{file_[ici]}, reste; if (index_ != ici) f.push_back(file_[index_]);
    for (int k = 0; k < int(file_.size()); k++) if (k != ici && k != index_) reste.push_back(file_[k]);
    std::shuffle(reste.begin(), reste.end(), std::mt19937(std::random_device{}())); index_prec_ = 0; index_ = int(f.size()) - 1; f.insert(f.end(), reste.begin(), reste.end()); file_.swap(f); pousse(); }
  else if (o == "boucle") boucle_ = r == "1";
  else if (o == "volume") { volume_ = float(std::clamp(nombre(r), 0.0, 1.0)); pousse(); }
  else if (o == "volume_de" || o == "retard") {
    auto [id, x] = deux(); float y = float(nombre(x)); Pair* p = pair(id);
    if (!p) return "Appareil parti";
    if (o == "retard") { p->ordre = std::clamp(y, -500.f, 1000.f); p->a_ordre = true; } else p->volume = std::clamp(y, 0.f, 1.f);
    pousse(); }
  else if (o == "clics") {               // banc de mesure externe (outils/mesure.py) : clics en continu
    int k = 0; for (auto& [_, p] : pairs_) p.creneau = ++k;
    creneaux_ = std::max(4, k + 1); veut_ = attente_ = false; prec_ = {}; if (r == "0") cour_ = {}; else cour_ = {CLICS, t + S, t + S, JAMAIS}; pousse(); }
  else if (o == "retire" || o == "deplace") {
    auto [a, b] = deux(); int i = atoi(a.c_str()), j = atoi(b.c_str()), n = int(file_.size()); if (i < 0 || i >= n || j < 0 || j >= n) return "";
    int ici = file_[affiche(t)].cle, prevu = file_[index_].cle; bool joue = veut_;
    auto place = [&](int c) { for (int k = 0; k < int(file_.size()); k++) if (file_[k].cle == c) return k; return -1; };
    if (o == "deplace") { auto x = file_[i]; file_.erase(file_.begin() + i); file_.insert(file_.begin() + j, x); index_ = place(prevu); index_prec_ = place(ici); }
    else if (file_[i].cle == prevu || file_[i].cle == ici) {
      bool courant = file_[i].cle == ici; if (courant || index_ != index_prec_) { if (cour_.id && cour_.a > t) { coupe(t + AVANCE); libre_ = t + AVANCE; } }
      file_.erase(file_.begin() + i);
      if (courant) { bool reste = i < int(file_.size()); index_ = index_prec_ = reste ? i : 0; pause_s_ = 0; veut_ = attente_ = joue && reste; limite_ = t + 15 * S; }
      else index_ = index_prec_ = std::max(0, place(ici));
      pousse(); }
    else { file_.erase(file_.begin() + i); index_ = place(prevu); index_prec_ = std::max(0, place(ici)); } }
  else if (file_.empty()) return o == "lecture" || o == "joue" ? "Ajoute d'abord un morceau" : "";
  else if (o == "joue") { choisit(atoi(r.c_str()), 0, true); tour_hote(t); pousse(); }
  else if (o == "suivant") { int i = affiche(t), s = i + 1; if (s >= int(file_.size())) { if (!boucle_) return "Fin de la file"; s = 0; } choisit(s, 0, veut_); tour_hote(t); pousse(); }
  else if (o == "precedent") { int i = affiche(t); double p = veut_ && !attente_ ? double(position(t)) / 1e9 : pause_s_; choisit(p > 3 || i == 0 ? i : i - 1, 0, veut_); tour_hote(t); pousse(); }
  else if (o == "va") { choisit(affiche(t), nombre(r), veut_); if (!veut_) cour_ = prec_ = {}; tour_hote(t); pousse(); }
  else if (o == "lecture") {
    if ((r == "1") == veut_) return "";
    if (r == "1") choisit(affiche(t), pause_s_, true);
    else { double p = pause_s_; int i = affiche(t); if (cour_.id && cour_.a > t && !attente_) { coupe(t + AVANCE); p = double(position(t + AVANCE)) / 1e9; } libre_ = t + AVANCE; index_ = index_prec_ = i; pause_s_ = p; veut_ = attente_ = false; }
    tour_hote(t); pousse(); }
  else return "Ordre inconnu";
  return "";
}

// ---------- état ----------
std::string js(const std::string& s) {
  std::string r = "\""; for (char c : s) { if (c == '"' || c == '\\') { r += '\\'; r += c; } else if ((unsigned char)c < 32) r += ' '; else r += c; } return r + "\"";
}
static std::string nb(double x) { char b[40]; snprintf(b, sizeof b, "%.3f", std::isfinite(x) ? x : 0); for (char* p = b; *p; p++) if (*p == ',') *p = '.'; return b; }
std::string Moteur::etat() {
  std::lock_guard<std::recursive_mutex> l(m_); int64_t t = heure(); static const char* R[] = {"repos", "cherche", "hote", "invite"};
  auto b = [](bool x) { return x ? "true" : "false"; };
  std::string o = "{\"role\":\"" + std::string(R[role_]) + "\",\"groupe\":" + js(groupe_) + ",\"nom\":" + js(g_.nom) + ",\"message\":" + js(message_) + ",\"nmessage\":" + std::to_string(nmessage_)
    + ",\"retard\":" + nb(g_.retard_ms) + ",\"etat\":" + std::to_string(rendu.etat) + ",\"ecart\":" + nb(rendu.ecart_ms) + ",\"sauts\":" + std::to_string(rendu.sauts) + ",\"son\":" + js(sortie_ ? sortie_->info() : "") + ",\"vol_local\":" + nb(vol_local_);
  std::string ips; for (uint32_t i : Prise::adresses()) { in_addr a; a.s_addr = htonl(i); ips += (ips.empty() ? "" : " · ") + std::string(inet_ntoa(a)); } o += ",\"adresses\":" + js(ips);
  if (role_ == CHERCHE) { o += ",\"groupes\":["; bool p = true; for (auto& [_, g] : groupes_) { o += (p ? "" : ",") + std::string("{\"nom\":") + js(texte(g.r.groupe)) + ",\"hote\":" + js(texte(g.r.hote)) + ",\"ip\":" + js(adresse(g.a)) + ",\"port\":" + std::to_string(ntohs(g.a.sin_port)) + ",\"nb\":" + std::to_string(g.r.nb + 1) + ",\"prive\":" + b(g.r.prive) + ",\"titre\":" + js(g.r.lecture ? texte(g.r.titre) : "") + "}"; p = false; } o += "]"; }
  if (role_ == INVITE) {
    int64_t th = horloge_.vers_hote(t); auto& s = th < cour_.de && prec_.id ? prec_ : cour_; bool joue = vu_ && s.id > CLICS && th >= s.de && th < s.a;
    o += ",\"hote\":" + js(texte(derniere_.hote)) + ",\"connecte\":" + b(vu_) + ",\"perdu\":" + b(perdu_) + ",\"titre\":" + js(texte(derniere_.titre)) + ",\"duree\":" + nb(derniere_.duree) + ",\"position\":" + nb(joue ? (th - s.debut) / 1e9 : derniere_.pos)
      + ",\"lecture\":" + b(derniere_.lecture) + ",\"attente\":" + b(derniere_.attente) + ",\"calibrage\":" + b(cour_.id == CLICS) + ",\"nb\":" + std::to_string(derniere_.nb + 1) + ",\"recu\":" + std::to_string(dl_.id ? dl_.pourcent() : 100)
      + ",\"rtt\":" + nb(horloge_.rtt_ms()) + ",\"disp\":" + nb(horloge_.dispersion_ms()) + ",\"fichier\":" + js(s.id > CLICS && pcm_.count(s.id) ? cache(s.id) : "") + ",\"voie\":" + std::to_string(derniere_.voie) + ",\"propose\":" + std::to_string(offres_.size()) + ",\"tous\":" + b(tous_);
    if (tous_) {
      o += ",\"index\":" + std::to_string(vue_.empty() ? -1 : int(derniere_.index)) + ",\"boucle\":" + b(derniere_.boucle) + ",\"volume\":" + nb(derniere_.vol_groupe) + ",\"file\":["; bool p = true;
      for (auto& x : vue_) { o += (p ? "" : ",") + std::string("{\"cle\":") + std::to_string(x.cle) + ",\"titre\":" + js(x.titre) + ",\"duree\":" + nb(x.duree) + ",\"chemin\":" + js(x.chemin) + "}"; p = false; }
      o += "]";
    }
  }
  if (role_ == HOTE) {
    int i = affiche(t); bool a = i < int(file_.size());
    o += ",\"index\":" + std::to_string(a ? i : -1) + ",\"titre\":" + js(a ? file_[i].titre : "") + ",\"duree\":" + nb(a ? file_[i].duree : 0) + ",\"position\":" + nb(veut_ && !attente_ ? position(t) / 1e9 : pause_s_) + ",\"lecture\":" + b(veut_) + ",\"attente\":" + b(attente_)
      + ",\"boucle\":" + b(boucle_) + ",\"volume\":" + nb(volume_) + ",\"calibrage\":" + b(calibrage_) + ",\"debut\":" + std::to_string(actif(t).debut) + ",\"file\":[";
    for (size_t k = 0; k < file_.size(); k++) o += (k ? "," : "") + std::string("{\"cle\":") + std::to_string(file_[k].cle) + ",\"titre\":" + js(file_[k].titre) + ",\"duree\":" + nb(file_[k].duree) + ",\"chemin\":" + js(file_[k].chemin) + "}";
    o += "],\"appareils\":["; bool p = true;
    for (auto& [id, x] : pairs_) { auto& q = x.q; o += (p ? "" : ",") + std::string("{\"id\":") + js(id) + ",\"nom\":" + js(texte(q.nom)) + ",\"absent\":" + b(absent(x, t)) + ",\"etat\":" + std::to_string(q.etat) + ",\"ecart\":" + nb(q.ecart_ms) + ",\"rtt\":" + nb(q.rtt_ms) + ",\"disp\":" + nb(q.disp_ms)
      + ",\"sauts\":" + std::to_string(q.sauts) + ",\"recu\":" + std::to_string(q.pourcent) + ",\"retard\":" + nb(x.a_ordre ? x.ordre : q.retard_ms) + ",\"calibre\":" + b(x.calibre) + ",\"volume\":" + nb(x.volume) + ",\"releve\":" + b(id == heritier_ && q.legs >= 99 && q.legs_v == version_file()) + ",\"voie\":" + std::to_string(x.voie) + ",\"creneau\":" + std::to_string(x.creneau) + ",\"ip\":" + js(adresse(x.a)) + "}"; p = false; }
    o += "],\"voie\":" + std::to_string(voie_) + ",\"code\":" + js(code_) + ",\"auto\":" + b(auto_) + ",\"tous\":" + b(tous_); auto h = passe_.empty() ? nullptr : pair(passe_);
    o += ",\"passe\":" + js(h ? texte(h->q.nom) : "") + ",\"passe_pc\":" + std::to_string(h ? h->q.legs : 0) + ",\"propositions\":["; p = true;
    for (auto& x : props_) if (x.avis == EN_ATTENTE || x.avis == ACCEPTE) { o += (p ? "" : ",") + std::string("{\"cle\":") + std::to_string(x.cle) + ",\"qui\":" + js(x.nom) + ",\"titre\":" + js(x.titre) + ",\"accepte\":" + b(x.avis == ACCEPTE) + "}"; p = false; }
    o += "]";
  }
  return o + "}";
}
