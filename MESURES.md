# Mesures et leçons

Résumé dans `README.md`. Outils : `outils/mesure.py` (clics) et `outils/mesure_musique.py` (vrai morceau).

## Mesures au micro avec l'appli, 29/12/2026 (écart médian à l'hôte, un PC Linux en ligne de commande)
| Appareil | Clics | Vrai morceau |
|---|---|---|
| Honor, appli | −0,16 ms | +0,25 ms, écran éteint |
| Windows sur la télé, appli | +0,10 ms | −0,28 ms |
| Redmi, moteur en ligne de commande | | +0,37 ms |

Avec un morceau répétitif, l'outil donne parfois un extrait faux de plus de 100 ms, y compris pour l'hôte lui-même : regarder la médiane.
Honor hôte par l'appli, avec Redmi, Linux et Windows invités : lecture et pause vérifiées, écart non mesuré au micro.

## Téléphone hôte, 29/12/2026 après-midi (version réseau 4)
Honor hôte par l'appli, PC Linux invité, vrai morceau, chacun entendu seul à tour de rôle : 0,2 à 0,4 ms d'écart selon le tri des extraits. Outil : `outils/mesure_invite.py`.

## Mesures au micro du premier prototype, 29/12/2026, 4 appareils en WiFi, après redémarrage complet (30 s)
| Appareil | Retard fixe retiré | Écart restant à l'hôte (médiane) | Extrêmes |
|---|---|---|---|
| Honor CLK-NX1 | 46,2 ms | +0,04 ms | −0,16 / +0,08 |
| Redmi A5 | 24,95 ms | −0,25 ms | −0,50 / +0,06 |
| PC Windows (télé Philips en HDMI) | 73,4 ms | +0,14 ms | −0,12 / +0,72 |

## Premier prototype, avec un vrai morceau (MP3 de 5,9 Mo, reçu en moins de 3 s par chacun)
Chaque appareil mesuré seul pendant 8 s, écart médian à l'hôte : Honor +0,42 ms, Redmi +0,47 ms, Windows −0,37 ms.
Seuls 2 à 4 extraits de 2 s sont exploitables par appareil ; un extrait isolé du Redmi donne −2,34 ms (non expliqué).

## Appris en route
- Ne jamais appeler les 254 adresses du réseau d'un coup : la file d'envoi se bloque plusieurs secondes.
- Hôte et invités s'appellent mutuellement depuis le même port : aucun pare-feu à ouvrir.
- Au micro, dater un clic par son maximum confond son direct et échos : caler le profil entier.
- Les retards fixes incluent la distance au micro (3 ms par mètre) : calibrer appareils côte à côte.
