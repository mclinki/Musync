import 'dart:io';

import 'package:audio_metadata_reader/audio_metadata_reader.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';

class Infos {
  const Infos({this.titre = '', this.artiste = '', this.image});
  final String titre, artiste;
  final Uint8List? image;
}

final _connues = <String, Future<Infos>>{};

/// Titre, artiste et pochette écrits dans le fichier (lus une fois, hors du fil d'affichage).
Future<Infos> infosDe(String chemin) {
  if (chemin.isEmpty) return Future.value(const Infos());
  if (_connues.length > 60) _connues.remove(_connues.keys.first);
  return _connues[chemin] ??= compute(_lit, chemin).catchError((_) => const Infos());
}

Infos _lit(String chemin) {
  try {
    final m = readMetadata(File(chemin), getImage: true);
    final p = m.pictures.where((p) => p.bytes.length > 100);
    return Infos(titre: m.title?.trim() ?? '', artiste: m.artist?.trim() ?? '', image: p.isEmpty ? null : p.first.bytes);
  } catch (_) {
    return const Infos();
  }
}

class Pochette extends StatelessWidget {
  const Pochette(this.chemin, {super.key, required this.titre, this.rayon = 20});
  final String chemin, titre;
  final double rayon;
  @override
  Widget build(BuildContext context) => FutureBuilder(
        future: infosDe(chemin),
        builder: (c, s) => ClipRRect(
          borderRadius: BorderRadius.circular(rayon),
          child: AspectRatio(
            aspectRatio: 1,
            child: s.data?.image != null
                ? Image.memory(s.data!.image!, fit: BoxFit.cover, gaplessPlayback: true, cacheWidth: rayon > 12 ? 900 : 120, errorBuilder: (_, _, _) => _Sillons(titre))
                : _Sillons(titre),
          ),
        ),
      );
}

/// Sans pochette : une couleur et un disque tirés du titre, toujours les mêmes pour un même morceau.
class _Sillons extends StatelessWidget {
  const _Sillons(this.titre);
  final String titre;
  @override
  Widget build(BuildContext context) => CustomPaint(painter: _Disque(titre, Theme.of(context).colorScheme), child: const SizedBox.expand());
}

class _Disque extends CustomPainter {
  _Disque(this.titre, this.c);
  final String titre;
  final ColorScheme c;
  static const _teintes = [(0xFF2F6F73, 0xFF9FE3D0), (0xFF8A4B3C, 0xFFFFC3A1), (0xFF3D4F8F, 0xFFB9C8FF), (0xFF7A3F66, 0xFFF7B8DA), (0xFF5F6B2D, 0xFFDDE79A), (0xFF8C6420, 0xFFFFDD94), (0xFF44607A, 0xFFBFE0F5), (0xFF6A4A8C, 0xFFDCC4FA)];
  @override
  void paint(Canvas t, Size s) {
    var h = 17;
    for (final u in titre.codeUnits) {
      h = (h * 31 + u) & 0x3fffffff;
    }
    final (a, b) = _teintes[(h >> 4) % _teintes.length];
    final vide = titre.isEmpty;
    final fond = vide ? c.surfaceContainer : Color(a), clair = vide ? c.outlineVariant : Color(b);
    t..save()..clipRect(Offset.zero & s)..drawRect(Offset.zero & s, Paint()..color = fond);
    final o = Offset(s.width * (vide ? 0.5 : [0.5, 0.18, 0.82][(h >> 9) % 3]), s.height * (vide ? 0.5 : [0.5, 0.2, 0.8][(h >> 13) % 3]));
    for (final (r, f) in const [(0.86, 0.16), (0.62, 0.26), (0.38, 0.45), (0.14, 1.0)]) {
      t.drawCircle(o, s.width * r * (vide ? 0.5 : 1), Paint()..color = Color.lerp(fond, clair, f)!);
    }
    t.restore();
  }

  @override
  bool shouldRepaint(_Disque o) => o.titre != titre || o.c != c;
}
