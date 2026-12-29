// Hôte et invités sur un même port UDP. Chacun appelle l'autre : les pare-feux voient des réponses.
#pragma once
#include "commun.hpp"
#ifdef _WIN32
#include <ws2tcpip.h>
#include <iphlpapi.h>
typedef int taille_t;
#define FERME closesocket
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef socklen_t taille_t;
typedef int SOCKET;
#define FERME close
#endif
constexpr uint16_t PORT = 7895;
constexpr uint32_t MAGIE = 0x3359534D; constexpr uint8_t VERSION = 4;
enum Type : uint8_t { QUESTION = 1, REPONSE, APPEL, DEMANDE, DONNEES, QUI, ETAT, ADIEU, LIGNE, VUE };
enum Fin : uint8_t { CONTINUE = 0, ARRET, RELEVE, CODE, EXCLU, PLEIN };       // RELEVE : l'hôte est désormais `succ`
enum Avis : uint8_t { RIEN = 0, EN_ATTENTE, ACCEPTE, AJOUTE, REFUSE };       // sort d'un morceau proposé
#pragma pack(push, 1)
struct Tete { uint32_t magie = MAGIE; uint8_t version = VERSION, type = 0; };
struct Question : Tete {                // invité -> hôte, 10 fois par seconde
  char id[16] = {}, nom[40] = {}; int64_t t0 = 0;
  uint32_t prets[3] = {}; uint8_t pourcent = 0, etat = 0; int32_t sauts = 0;
  float ecart_ms = 0, rtt_ms = 0, disp_ms = 0, retard_ms = 0;
  float volume = -1; uint8_t voie = 0; char code[8] = {};          // rappelés à un hôte qui vient de prendre la main
  uint8_t legs = 0; uint32_t legs_v = 0;                           // file reçue pour prendre la main, en % (100 = tout, 99 = les 12 prochains), et sa version
  uint32_t vue = 0, cmd = 0; char ordre[48] = {};                  // file déjà affichée ; ordre donné à l'hôte, répété jusqu'à son accord
  uint32_t prop = 0, prop_id = 0, prop_taille = 0; char prop_titre[120] = {};
};
struct Reponse : Tete {                 // hôte -> invité : heure (REPONSE) + tout l'état (REPONSE et ETAT)
  uint32_t session = 0; char groupe[40] = {}, hote[40] = {}; uint8_t fin = 0, nb = 0;
  int64_t t0 = 0, t1 = 0, t2 = 0;
  Segment prec, cour; uint32_t suiv = 0, taille_cour = 0, taille_suiv = 0;
  uint8_t creneau = 0, creneaux = 4, lecture = 0, attente = 0;
  float volume = 0, retard_ordre = 0; uint8_t ordre = 0;   // ordre=1 : adopte ce retard et retiens-le
  float pos = 0, duree = 0; char titre[120] = {};
  uint16_t index = 0; uint8_t boucle = 0, voie = 0, prive = 0; float vol_app = 1, vol_groupe = 0; char code[8] = {};
  uint8_t tous = 0; uint32_t cmd = 0;                    // tout le monde a le contrôle ; dernier ordre exécuté
  uint32_t prop = 0; uint8_t avis = 0; uint32_t succ_ip = 0; uint16_t succ_port = 0;     // qui mènera ensuite ; avec RELEVE, succ_ip nul : c'est toi
  uint8_t heritier = 0, gen = 0, actifs = 0;             // heritier : 1 garde la suite au cas où, 2 prépare-toi à mener ; gen : nombre de relèves
};
struct Ligne : Tete { uint32_t session = 0, version = 0; int32_t cle = 0; uint16_t i = 0, n = 0; uint32_t id = 0, taille = 0; float duree = 0; char titre[120] = {}; };   // la file, pour qui prend la main
struct Bout : Tete { uint32_t morceau = 0, numero = 0; uint16_t n = 0; uint8_t d[1200]; };
#pragma pack(pop)

class Prise {
public:
  bool coupee = false;                   // essais : panne simulée, rien ne part
private:
  SOCKET s_ = -1; int64_t prochain_ = 0; uint32_t tour_ = 0; std::vector<uint32_t> moi_;
public:
  bool ouvre(uint16_t port = PORT) {
#ifdef _WIN32
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
    int oui = 1;
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port);
    if (s_ >= 0) FERME(s_);
    s_ = socket(AF_INET, SOCK_DGRAM, 0); setsockopt(s_, SOL_SOCKET, SO_BROADCAST, (const char*)&oui, sizeof oui);
    return ::bind(s_, (sockaddr*)&a, sizeof a) == 0;
  }
  void ferme() { if (s_ >= 0) FERME(s_); s_ = -1; }
  template <class T> void envoie(const T& p, const sockaddr_in& a) { if (coupee) return; sendto(s_, (const char*)&p, sizeof p, 0, (const sockaddr*)&a, sizeof a); }
  void envoie(const Bout& b, const sockaddr_in& a) { if (coupee) return; sendto(s_, (const char*)&b, int(sizeof b - sizeof b.d + b.n), 0, (const sockaddr*)&a, sizeof a); }
  // Rend la taille reçue dans z (0 si rien de valable).
  int recoit(char (&z)[1600], sockaddr_in& a, int64_t& t, int attente_us) {
    fd_set f; FD_ZERO(&f); FD_SET(s_, &f); timeval tv{0, attente_us};
    if (select(int(s_) + 1, &f, nullptr, nullptr, &tv) <= 0) return 0;
    taille_t l = sizeof a; int n = int(recvfrom(s_, z, sizeof z, 0, (sockaddr*)&a, &l));
    t = maintenant(); Tete e;
    return n >= int(sizeof e) && !memcmp(z, &e.magie, 4) ? n : 0;
  }
  // Cherche les autres : diffusion, puis 5 adresses toutes les 100 ms (marche même si la box bloque
  // la diffusion). Jamais tout d'un coup : les adresses muettes rempliraient la file d'envoi (3 s chacune).
  template <class T> void balaie(const T& p, int ms = 100) {
    int64_t t = maintenant(); if (t < prochain_) return;
    prochain_ = t + ms * 1000000LL;
    if (tour_ % 50 == 0) moi_ = adresses();
    for (uint32_t moi : moi_) {
      auto vers = [&](uint32_t i) {
        uint32_t ip = (moi & 0xFFFFFF00) | i; if (ip == moi) return;
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(PORT); a.sin_addr.s_addr = htonl(ip);
        envoie(p, a);
      };
      if (tour_ % 10 == 0) vers(255);
      for (uint32_t i = 0; i < 5; i++) vers(1 + (tour_ * 5 + i) % 254);
    }
    tour_++;
  }
  static bool cellulaire(const char* n) { for (auto* p : {"rmnet", "ccmni", "tun", "dummy", "docker", "veth", "virbr", "tailscale"}) if (!strncmp(n, p, strlen(p))) return true; return false; }
  static std::vector<uint32_t> adresses() {
    std::vector<uint32_t> v;
    auto garde = [&](uint32_t ip) { if ((ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8) v.push_back(ip); };
#ifdef _WIN32
    ULONG l = 32768; std::vector<char> b(l); auto* x = (IP_ADAPTER_ADDRESSES*)b.data();
    if (GetAdaptersAddresses(AF_INET, 0, nullptr, x, &l) == 0)
      for (; x; x = x->Next) if (x->OperStatus == IfOperStatusUp)
        for (auto* u = x->FirstUnicastAddress; u; u = u->Next) garde(ntohl(((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr));
#else
    ifaddrs* l = nullptr;
    if (getifaddrs(&l) == 0) {
      for (auto* i = l; i; i = i->ifa_next)
        if (i->ifa_addr && !cellulaire(i->ifa_name) && i->ifa_addr->sa_family == AF_INET && !(i->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT)))
          garde(ntohl(((sockaddr_in*)i->ifa_addr)->sin_addr.s_addr));
      freeifaddrs(l);
    }
#endif
    return v;
  }
};
