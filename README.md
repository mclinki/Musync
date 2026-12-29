<img src="app/outils/logo.png" width="96" alt="">

# Musync

La même musique, au même instant, sur plusieurs appareils du même WiFi.
Pose des téléphones et des ordinateurs dans la pièce : ils jouent ensemble, comme une seule enceinte.

**Sans internet, sans compte, sans serveur.** Android, Linux et Windows.

<p>
<img src="app/outils/captures/tel-accueil.png" width="200" alt="Rejoindre une écoute">
<img src="app/outils/captures/tel-hote.png" width="200" alt="Lecture">
<img src="app/outils/captures/tel-propose-File.png" width="200" alt="File d'attente">
<img src="app/outils/captures/tel-propose-Appareils.png" width="200" alt="Appareils">
</p>

## Ce que ça fait
- Un appareil lance l'écoute, les autres la trouvent tout seuls et la rejoignent
- Volume de chaque appareil, gauche/droite, mélange, listes, dossiers
- Les invités proposent des morceaux, ou contrôlent tout si l'hôte le permet
- Passer la main à un autre appareil sans couper la musique, et relève automatique si l'hôte disparaît
- Installer l'appli Android sur un autre téléphone par QR code, sans internet
- Code d'entrée, si on veut

MP3, FLAC, WAV et OGG ; M4A, AAC et OPUS après conversion (sur ordinateur, il faut ffmpeg). 100 Mo et 15 min au plus par morceau.

## Installer
Tout est sur la [page de téléchargement](https://github.com/mclinki/Musync/releases/latest).
- **Android** (9 ou plus, arm64) : ouvrir `Musync-android.apk` et autoriser l'installation. Musync ne vient pas du Play Store, Android le signale : c'est normal
- **Linux** (x64, Ubuntu 24.04 ou équivalent) : décompresser `Musync-linux-x64.tar.gz`, puis lancer `musync/installer.sh` pour l'avoir dans le menu des applications (ou `musync/musync2` sans rien installer)
- **Windows** : pas encore à jour, à construire soi-même

## Est-ce vraiment synchronisé ?
Mesuré au micro le 29/12/2026, sur 4 appareils en WiFi : moins de 0,5 ms d'écart médian à l'hôte avec un vrai morceau. Détails et limites : [MESURES.md](MESURES.md).

Le moteur est en C++, le même partout (AAudio, ALSA, WASAPI). Chaque appareil connaît l'heure de l'hôte et l'instant où chaque échantillon sort de sa carte son ; il varie sa vitesse de 0,4 % au plus pour rester calé, sans saut.

## État du projet
Projet personnel, jeune. La version Windows de l'appli est à recompiler, et le Bluetooth n'est pas essayé. Le détail de ce qui est fait, vérifié et à faire : [SUIVI.md](SUIVI.md).
Tous les appareils d'une écoute doivent avoir la même version.

## Construire
Il faut Flutter ; pour Android, le SDK et le NDK (Android 9 ou plus, arm64).

```sh
cd app
flutter build apk --release --target-platform android-arm64
flutter build linux --release
```

- Windows : `./construire.sh` depuis Linux produit d'abord `app/windows/musync.dll`, puis `flutter build windows --release` sur un PC Windows
- `./construire.sh` compile aussi la ligne de commande et le banc simulé. Il attend le NDK dans `~/Android/ndk` et zig (`ziglang`) dans `.venv`
- `musync2 --rejoint` (Linux, Windows) entre tout seul dans l'écoute trouvée : pour un PC qui sert d'enceinte

## Essayer sans appareils
- `cd app && flutter test`
- `sortie/essais 0`, `sortie/essais 0 roles`, `sortie/essais 0 panne`, `sortie/essais 0 quitte` (0.15 pour perdre 15 % des paquets)

## Dans le code
- `natif/` le moteur : `commun.hpp` horloge et rendu calé, `reseau.hpp` UDP 7895, `moteur.*` hôte et invités, `calibrage.cpp` réglage au micro, `sortie_*.cpp` cartes son, `api.cpp` pont vers l'appli, `principal.cpp` ligne de commande, `essais.cpp` banc simulé
- `app/` l'appli Flutter : `moteur.dart` parle au moteur, `ecoute.dart` les trois onglets, `bibliotheque.dart` choix de la musique, `partage.dart` QR code (HTTP, port 7896, seulement quand l'interrupteur est allumé), `theme.dart`, `reglages.dart`, `presentation.dart` ; `Ecoute.kt` garde l'écoute vivante écran éteint
- `outils/` `essai.sh` mène une écoute depuis un PC, `mesure*.py` mesurent au micro ; `app/outils/captures_test.dart` dessine tous les écrans

## Code d'autres auteurs
[miniaudio](https://miniaud.io) (David Reid), [stb_vorbis](http://nothings.org/stb_vorbis/) (Sean Barrett), police [Figtree](app/polices/OFL-Figtree.txt) (licence OFL).

## Licence
[MIT](LICENSE), sauf le code et la police d'autres auteurs cités ci-dessus, qui gardent leur propre licence.
