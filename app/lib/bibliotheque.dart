import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';

import 'moteur.dart';
import 'pochette.dart';
import 'theme.dart';

const _formats = [...Moteur.lus, ...Moteur.convertis];

/// Choix de la musique : récents, listes, dossiers. L'hôte ajoute à la file, l'invité propose.
Future<void> bibliotheque(BuildContext context, Moteur m) => showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      builder: (_) => DraggableScrollableSheet(expand: false, initialChildSize: 0.75, maxChildSize: 0.92, builder: (_, s) => Bibliotheque(m, s)),
    );

Future<Titre> _titre(Moteur m, String chemin, String nom) async {
  final t = (await infosDe(chemin)).titre;
  return Titre(chemin, t.isNotEmpty ? t : nom.replaceFirst(RegExp(r'\.\w{2,4}$'), ''));
}

class Bibliotheque extends StatefulWidget {
  const Bibliotheque(this.m, this.defile, {super.key});
  final Moteur m;
  final ScrollController defile;
  @override
  State<Bibliotheque> createState() => _BibliothequeState();
}

class _BibliothequeState extends State<Bibliotheque> {
  Map<String, List<Titre>>? _dossiers;
  var _occupe = false, _cherche = '';
  final _pris = <String>{};
  Moteur get m => widget.m;

  @override
  void initState() {
    super.initState();
    if (m.musiqueConnue) WidgetsBinding.instance.addPostFrameCallback((_) => _telephone());
  }

  /// Un morceau : la feuille reste ouverte pour en prendre d'autres. Plusieurs d'un coup : elle se ferme.
  void _prends(List<Titre> l, {bool reste = false}) {
    if (reste) { setState(() => _pris.add(l.first.chemin)); } else if (mounted) { Navigator.pop(context); }
    if (l.any((t) => Moteur.convertis.contains(t.chemin.split('.').last.toLowerCase()))) m.messages.add('Conversion en cours, quelques secondes…');
    m.ajoute(l);
    if (!reste && (l.length > 1 || !m.pilote)) m.messages.add(m.pilote ? '${l.length} morceaux ajoutés' : 'Proposé à ${m.hote}');
  }

  /// Deuxième appui : on enlève ce qu'on vient d'ajouter, jamais de doublon par erreur. Une proposition déjà envoyée reste.
  void _touche(Titre t) {
    if (!_pris.contains(t.chemin)) return _prends([t], reste: true);
    if (!m.estHote) return;
    final i = m.file.lastIndexWhere((x) => m.origine(x.chemin) == t.chemin);
    if (i < 0) return;                                               // conversion en cours : pas encore dans la file
    m.ordre('retire $i');
    setState(() => _pris.remove(t.chemin));
  }

  Future<void> _fait(Future<void> Function() f) async {
    if (_occupe) return;
    setState(() => _occupe = true);
    try {
      await f();
    } catch (_) {
      m.messages.add('Impossible d’ouvrir ces fichiers');
    }
    if (mounted) setState(() => _occupe = false);
  }

  Future<void> _fichiers() => _fait(() async {
        final f = await FilePicker.pickFiles(type: FileType.custom, allowedExtensions: _formats);
        final l = [for (final x in f) await _titre(m, x.path ?? await m.importe(x.name, x.readAsByteStream()), x.name)];
        if (l.isNotEmpty) _prends(l);
      });

  Future<void> _dossier() => _fait(() async {
        final u = await FilePicker.pickDirectory();
        if (u == null) return;
        final d = u.toFilePath();
        final f = [await for (final x in Directory(d).list(recursive: true, followLinks: false).handleError((_) {})) if (x is File && _formats.contains(x.path.split('.').last.toLowerCase())) x.path]..sort();
        if (f.isEmpty) return m.messages.add('Aucun morceau lisible dans ce dossier');
        _prends([for (final c in f.take(300)) await _titre(m, c, c.split(Platform.pathSeparator).last)]);
      });

  Future<void> _telephone() => _fait(() async {
        final l = await m.musique();
        if (l == null) return m.messages.add('Autorise l’accès à la musique pour voir tes dossiers');
        final d = <String, List<Titre>>{};
        for (final t in l) {
          (d[t.dossier] ??= []).add(t);
        }
        if (mounted) setState(() => _dossiers = d);
      });

  Widget _ligne(Titre t, {VoidCallback? retire}) {
    final pris = _pris.contains(t.chemin), c = Theme.of(context).colorScheme;
    final dedans = !pris && m.estHote && m.file.any((x) => m.origine(x.chemin) == t.chemin);
    return ListTile(
      contentPadding: EdgeInsets.only(left: 24, right: retire == null ? 24 : 12),
      title: Text(t.titre, maxLines: 1, overflow: TextOverflow.ellipsis),
      subtitle: pris ? Text(m.estHote ? 'Ajouté, touche pour enlever' : m.pilote ? 'Ajouté' : 'Proposé', maxLines: 1, overflow: TextOverflow.ellipsis, style: TextStyle(color: c.secondary)) : dedans ? Text('Déjà dans la file', style: TextStyle(color: c.onSurfaceVariant)) : t.duree > 0 ? Text(minutes(t.duree), style: TextStyle(color: c.onSurfaceVariant)) : null,
      trailing: Row(mainAxisSize: MainAxisSize.min, children: [
        Icon(!pris ? Icons.add_rounded : m.estHote ? Icons.remove_circle_outline_rounded : Icons.check_rounded, color: pris ? c.secondary : c.onSurfaceVariant),
        if (retire != null) IconButton(tooltip: 'Retirer de la liste', onPressed: retire, icon: Icon(Icons.close_rounded, size: 20, color: c.onSurfaceVariant)),
      ]),
      onTap: () => _touche(t),
    );
  }

  Widget _groupe(String nom, List<Titre> l, {VoidCallback? oublie, void Function(int)? retire}) => ExpansionTile(
        key: PageStorageKey(nom),
        tilePadding: const EdgeInsets.symmetric(horizontal: 24),
        shape: const Border(),
        title: Text(nom, maxLines: 1, overflow: TextOverflow.ellipsis),
        subtitle: Text(l.length == 1 ? '1 morceau' : '${l.length} morceaux'),
        children: [
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 24),
            child: OverflowBar(spacing: 8, children: [
              if (m.estHote || (m.pilote && l.length <= 20)) FilledButton.tonal(onPressed: () => _prends(l), child: const Text('Tout ajouter')),
              if (oublie != null) TextButton(onPressed: oublie, child: const Text('Supprimer la liste')),
            ]),
          ),
          for (final (i, t) in l.take(200).indexed) _ligne(t, retire: retire == null ? null : () => retire(i)),
        ],
      );

  @override
  Widget build(BuildContext context) => ListenableBuilder(
        listenable: m,
        builder: (context, _) {
          final t = Theme.of(context), d = _dossiers, q = _cherche.trim().toLowerCase();
          Widget titre(String s) => Padding(padding: const EdgeInsets.fromLTRB(24, 24, 24, 4), child: Text(s, style: t.textTheme.titleMedium));
          final tout = <String, Titre>{for (final x in [...?d?.values.expand((l) => l), ...m.listes.values.expand((l) => l), ...m.recents]) x.chemin: x};
          final trouves = q.isEmpty ? const <Titre>[] : [for (final x in tout.values) if (x.titre.toLowerCase().contains(q)) x];
          return ListView(controller: widget.defile, padding: EdgeInsets.only(bottom: 24 + MediaQuery.viewInsetsOf(context).bottom), children: [
            Padding(
              padding: const EdgeInsets.fromLTRB(24, 0, 12, 0),
              child: Row(children: [
                Expanded(child: Text(m.pilote ? 'Ajouter des morceaux' : 'Proposer un morceau', style: t.textTheme.titleLarge)),
                TextButton(onPressed: () => Navigator.pop(context), child: const Text('Terminé')),
              ]),
            ),
            const SizedBox(height: 12),
            if (tout.length > 8) Padding(
              padding: const EdgeInsets.fromLTRB(24, 0, 24, 12),
              child: TextField(onChanged: (v) => setState(() => _cherche = v), decoration: const InputDecoration(hintText: 'Chercher un titre', prefixIcon: Icon(Icons.search_rounded))),
            ),
            if (q.isNotEmpty) ...[
              if (trouves.isEmpty) const Padding(padding: EdgeInsets.fromLTRB(24, 12, 24, 0), child: Text('Aucun titre trouvé.')),
              for (final x in trouves.take(100)) _ligne(x),
            ] else ...[
              if (Platform.isAndroid && d == null)
                ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24, vertical: 4), leading: const Icon(Icons.library_music_outlined), title: const Text('Ma musique'), subtitle: const Text('Tout ce qui est sur ce téléphone'), onTap: _occupe ? null : _telephone)
              else if (!Platform.isAndroid && m.estHote)
                ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24, vertical: 4), leading: const Icon(Icons.folder_outlined), title: const Text('Un dossier'), subtitle: const Text('Tous ses morceaux d’un coup'), onTap: _occupe ? null : _dossier),
              ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24, vertical: 4), leading: const Icon(Icons.audio_file_outlined), title: const Text('Des fichiers'), subtitle: const Text('Téléchargements, clé USB, Drive…'), onTap: _occupe ? null : _fichiers),
              if (_occupe) const Padding(padding: EdgeInsets.fromLTRB(24, 16, 24, 0), child: LinearProgressIndicator()),
              if (m.recents.isNotEmpty) ...[titre('Récents'), for (final x in m.recents.take(5)) _ligne(x)],
              if (m.listes.isNotEmpty) ...[
                titre('Mes listes'),
                for (final e in m.listes.entries) _groupe(e.key, e.value, oublie: () => m.oublieListe(e.key), retire: (i) => m.retireDeListe(e.key, i)),
              ],
              if (d != null) ...[
                titre('Ma musique'),
                if (d.isEmpty) const Padding(padding: EdgeInsets.symmetric(horizontal: 24), child: Text('Aucun morceau trouvé.')),
                for (final e in d.entries) _groupe(e.key, e.value),
              ],
            ],
          ]);
        },
      );
}
