// Pont vers Flutter (dart:ffi). Une seule instance ; les textes rendus sont valables jusqu'à l'appel suivant.
#include "moteur.hpp"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif
static std::unique_ptr<Moteur> m; static std::string etat_, reponse_;
EXPORT void ms_ouvre(const char* id, const char* nom, const char* cache, double retard) {
  if (m) return;
  Reglages g; g.id = id; g.nom = nom; g.cache = cache; g.retard_ms = float(retard); m = std::make_unique<Moteur>(g);
}
EXPORT const char* ms_ordre(const char* o) { reponse_ = m ? m->ordre(o) : ""; return reponse_.c_str(); }
EXPORT const char* ms_etat() { etat_ = m ? m->etat() : "{}"; return etat_.c_str(); }
EXPORT void ms_ferme() { m.reset(); }
#ifdef __ANDROID__   // la notification et les appels entrants pilotent le moteur même si l'écran de l'appli est fermé
#include <jni.h>
extern "C" JNIEXPORT void JNICALL Java_com_musync_musync2_Pont_ordre(JNIEnv* e, jobject, jstring o) {
  const char* c = e->GetStringUTFChars(o, nullptr); if (m) m->ordre(c); e->ReleaseStringUTFChars(o, c);
}
// En octets : NewStringUTF n'accepte pas les emojis d'un titre.
extern "C" JNIEXPORT jbyteArray JNICALL Java_com_musync_musync2_Pont_etat(JNIEnv* e, jobject) {
  std::string s = m ? m->etat() : "{}"; jbyteArray r = e->NewByteArray(jsize(s.size())); e->SetByteArrayRegion(r, 0, jsize(s.size()), (const jbyte*)s.data()); return r;
}
#endif
