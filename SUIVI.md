# Suivi de Musync 2

À jour le 29/12/2026. Mode d'emploi et construction : `README.md`. Mesures : `MESURES.md`.

## Où on en est
Le Honor et le Redmi A5 ont la dernière version (réseau 4 : relève automatique, nouvelle interface). Les versions Android et Linux sont dans `sortie/appli`.
La version Windows est **à refaire** : l'ancienne (réseau 1) ne voit plus les autres. Le PC Windows a été nettoyé de tous les outils.

**Tous les appareils doivent avoir la même version.** Si un message réseau change dans `natif/reseau.hpp`, augmenter `VERSION`.

**Version 1.0.1 :** demandée par l'utilisateur après essai.
- Une croix « Retirer » sur chaque morceau de la file, aussi sur téléphone (avant : seulement en glissant, personne ne le devinait). Essayée par lui sur le Honor.
- Dans l'écran d'ajout, toucher un titre déjà ajouté l'enlève (avant : chaque appui le rajoutait). « Déjà dans la file » s'affiche si l'on revient plus tard.
- Retrait d'un seul morceau dans une liste gardée.

**Version 1.0.4 :** sous Linux en français, `atof` lisait « 0.99 » comme 0 : son muet dès que le volume de l'appareil n'était pas à fond (trouvé par l'utilisateur sur ce PC). L'hôte a maintenant aussi le curseur « Volume de cet appareil ». Essai dans `sortie/essais 0 quitte`.

**Version 1.0.3 :** audit du code, cinq bugs corrigés. Réseau 4, compatible avec la 1.0.1 et la 1.0.2.
- « Quitter » dans la notification : l'accueil se remet à chercher.
- Son pris par une autre appli : Musync se tait sur ce téléphone et ne le reprend plus tout seul ; il revient en rouvrant Musync ou avec lecture dans la notification. Pendant un appel, il attend. À essayer sur téléphone.
- « Précédent » en pause ne reste plus bloqué ; quitter pendant « Régler au micro » ne gêne plus l'écoute suivante ; mémoire rendue en quittant.
- Linux : `installer.sh` dans l'archive met Musync dans le menu des applications (`installer.sh retire` l'enlève).
- Banc : `sortie/essais 0 quitte`.

**Version 1.0.2 :** nouveau logo, rien d'autre ne change (réseau 4, compatible avec la 1.0.1). Logo changé le 29/12 (choix de l'utilisateur : deux « lecture » qui se rejoignent, cœur menthe). Dessiné par `app/outils/logo.py`, qui écrit toutes les icônes : Android, notification, Windows, README.

**Publication :** depuis la 1.0.0, APK signé avec la clé de publication (`~/.config/musync/`, hors du projet). Une appli installée avant, signée avec la clé de test, doit être désinstallée une fois.

## Fait
| Fonction | Vérifié comment |
|---|---|
| Même musique en même temps | au micro sur 4 appareils, moins de 0,5 ms d'écart médian avec un vrai morceau (version réseau 1) |
| Écran éteint | Honor, quelques minutes |
| Partage de connexion | par l'utilisateur, Honor et Redmi |
| Installer l'appli par QR code, avec interrupteur | par l'utilisateur |
| Code d'entrée (optionnel, éteint par défaut) | Honor et Redmi |
| Passer la main sans couper la musique | ce PC vers le Honor, Redmi invité ; simulation avec 15 % de pertes |
| Tout le monde a le contrôle (éteint à chaque nouvelle écoute) | Redmi invité pilotant ce PC : lecture, suivant, pause ; le reste en simulation |
| Relève automatique : l'hôte disparaît, un invité désigné d'avance mène après 5 s, sans coupure | simulation seulement, 0 et 15 % de pertes |
| Exclure, propositions des invités, mélange, gauche/droite | simulation |
| Ma musique (dossiers), listes, récents | essais d'interface pour les listes et les récents ; dossiers du téléphone pas vérifiés |
| M4A, AAC, OPUS convertis en WAV | sur ce PC avec ffmpeg, pour M4A et OPUS |

Après les derniers essais, l'utilisateur dit que l'appli est « niquel ».

## Interface (refaite le 29/12/2026)
Choix de l'utilisateur : très épuré, trois onglets en bas, pensé pour des amis en soirée.
- Noir et blanc ; la menthe veut dire « synchronisé » ou « en cours », rien d'autre. Une seule police, Figtree.
- `accueil.dart` rejoindre ou lancer ; `ecoute.dart` onglets et lecture sans défilement ; `file.dart` file (la croix ou glisser de côté retire, avec « Annuler ») ; `appareils.dart` volumes, puis réglages rares derrière chaque appareil.
- `reglages.dart` roue dentée partout : nom, apparence, QR code, explication, signature @Linki37_. `presentation.dart` : explication en trois écrans au premier lancement.
- Ajout de morceaux : la feuille reste ouverte, recherche par titre, « Ma musique » s'ouvre seule une fois l'accès donné.
- Vérifié en images, par 26 essais automatiques, et par l'utilisateur sur ses téléphones : « ça marche niquel » (29/12, sans préciser si la relève a été essayée).

## À faire
1. Version Windows : remettre Flutter là-bas, compiler, puis tout nettoyer. Y prévoir la conversion M4A/OPUS sans ffmpeg.
2. Relève automatique : l'essayer sur de vrais téléphones (couper le WiFi de l'hôte, puis le remettre).

## Essai du 29/12/2026 après-midi (réseau 4)
- L'appli tournait sur le Honor, dans une écoute déjà lancée. Ce PC l'a rejointe en ligne de commande : morceau reçu, lecture et pause suivies, aucun saut, écart calculé sous 0,2 ms (pas mesuré au micro).
- Écart au micro, Honor hôte par l'appli et ce PC invité, vrai morceau : 0,2 à 0,4 ms selon le tri des extraits (PC en avance), aucun saut, 40 s. Muets tous les deux, le micro n'entend plus le morceau : mesure valable.
- Une première mesure était fausse : un troisième appareil jouait à côté. L'outil refuse maintenant ce cas.
- Outil : `outils/mesure_invite.py` (le téléphone mène, ce PC est invité). Le Honor ignore `cmd media_session volume --set` : passer par les touches de volume.

## Pas encore essayé
- Bluetooth, appel reçu pendant l'écoute, écran éteint longtemps, WiFi chargé, plus de 4 appareils
- « Ma musique » et conversion M4A/OPUS sur un vrai téléphone
- « Régler au micro » depuis l'écran de l'appli (essayé seulement en ligne de commande)
- Gauche/droite à l'oreille, boutons de la notification chez un invité qui a le contrôle
- Choix de fichiers sur ordinateur
- Écart au micro à plus de deux appareils depuis la version réseau 2

## Relève automatique, comment ça marche
- L'hôte désigne un remplaçant, qui reçoit la file et garde les 12 prochains morceaux. « Appareils » l'affiche : « prêt à prendre la relève ».
- Les morceaux que le remplaçant n'a pas encore reçus sont perdus pour la file. Si le morceau en cours n'est pas chez lui, il ne prend pas la main.
- L'ancien hôte revient : l'écoute la plus suivie gagne ; à égalité (par exemple à deux appareils), l'hôte d'origine reprend la main.
- Si l'hôte fait le partage de connexion et s'éteint, le réseau disparaît avec lui : chaque appareil reste seul, le remplaçant continue de jouer.
- Quitter volontairement ne déclenche pas de relève.

## Décisions
- Reparti de zéro plutôt que de réparer la première version : son lecteur ne donne pas l'instant exact de sortie du son.
- Le code d'entrée reste optionnel : il doit rarement servir.
- Proposés, pas retenus pour l'instant : volume de départ plus doux (80 % aujourd'hui), minuterie de sommeil.
- Pas de Spotify ni de YouTube (musique protégée), pas d'écoute à distance par internet.
- La nuit : volume à zéro pour les essais, ni clics ni sifflements.
