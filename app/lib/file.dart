import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';

import 'accueil.dart' show demande;
import 'bibliotheque.dart';
import 'moteur.dart';
import 'pochette.dart';
import 'theme.dart';

/// La suite : propositions des invités, puis les morceaux. Toucher joue, glisser de côté retire.
class FileAttente extends StatelessWidget {
  const FileAttente(this.m, {super.key});
  final Moteur m;

  void _retire(BuildContext context, int i, Morceau x) {
    m.ordre('retire $i');
    if (!m.estHote) return;
    ScaffoldMessenger.of(context)
      ..hideCurrentSnackBar()
      ..showSnackBar(SnackBar(
        persist: false,
        content: Text('${x.titre} retiré', maxLines: 1, overflow: TextOverflow.ellipsis),
        action: SnackBarAction(label: 'Annuler', onPressed: () {
          final n = m.file.length;
          m.ordre('ajoute ${x.chemin}\t${x.titre}');
          if (m.file.length > n && i < n) m.ordre('deplace $n $i');
        }),
      ));
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme, f = m.file, bureau = defaultTargetPlatform != TargetPlatform.android;
    final propositions = [for (final p in m.propositions) _Proposition(m, p)];
    if (f.isEmpty && propositions.isEmpty) {
      return Center(
        child: SingleChildScrollView(
          padding: const EdgeInsets.all(32),
          child: Column(children: [
            Icon(Icons.queue_music_rounded, size: 56, color: c.outline),
            const SizedBox(height: 20),
            Text(m.pilote ? 'Rien dans la file' : '${m.hote.isEmpty ? 'L’hôte' : m.hote} choisit la musique', textAlign: TextAlign.center, style: t.textTheme.titleLarge),
            const SizedBox(height: 8),
            Text(m.pilote ? 'Les morceaux ajoutés s’enchaînent ici.' : 'Tu as une idée ? Propose un morceau.', textAlign: TextAlign.center, style: TextStyle(fontSize: 16, color: c.onSurfaceVariant)),
            const SizedBox(height: 24),
            if (m.pilote || m.connecte) FilledButton.icon(onPressed: () => bibliotheque(context, m), icon: const Icon(Icons.add_rounded), label: Text(m.pilote ? 'Ajouter des morceaux' : m.enProposition > 0 ? 'Proposition envoyée…' : 'Proposer un morceau')),
          ]),
        ),
      );
    }
    return Column(children: [
      Expanded(
        child: CustomScrollView(slivers: [
          SliverPadding(
            padding: const EdgeInsets.fromLTRB(24, 8, 12, 8),
            sliver: SliverList.list(children: [
              ...propositions,
              Row(children: [
                Expanded(child: Text('File d’attente', style: t.textTheme.titleLarge)),
                if (f.length > 2) IconButton(tooltip: 'Mélanger la suite', onPressed: () => m.ordre('melange'), icon: Icon(Icons.shuffle_rounded, color: c.onSurfaceVariant)),
                IconButton(tooltip: 'Tout rejouer en boucle', isSelected: m.boucle, onPressed: () => m.ordre('boucle ${m.boucle ? 0 : 1}'), icon: Icon(Icons.repeat_rounded, color: m.boucle ? c.secondary : c.onSurfaceVariant)),
                if (m.estHote && f.isNotEmpty) IconButton(
                  tooltip: 'Garder cette file en liste',
                  onPressed: () async {
                    final nom = await demande(context, titre: 'Garder en liste', bouton: 'Garder', aide: 'Tu la retrouveras en ajoutant des morceaux.');
                    if (nom != null) m.gardeListe(nom, [for (final x in f) Titre(m.origine(x.chemin), x.titre)]);
                  },
                  icon: Icon(Icons.bookmark_add_outlined, color: c.onSurfaceVariant),
                ),
              ]),
            ]),
          ),
          SliverReorderableList(
            itemCount: f.length,
            onReorderItem: (a, b) => m.ordre('deplace $a $b'),
            itemBuilder: (_, i) {
              final x = f[i], ici = i == m.index;
              return Dismissible(
                key: ValueKey(x.cle),
                background: Container(color: c.surfaceContainerHighest, padding: const EdgeInsets.symmetric(horizontal: 28), child: const Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [Icon(Icons.delete_outline_rounded), Icon(Icons.delete_outline_rounded)])),
                onDismissed: (_) => _retire(context, i, x),
                child: Material(
                  color: Colors.transparent,
                  child: ListTile(
                    contentPadding: const EdgeInsets.fromLTRB(24, 4, 12, 4),
                    leading: SizedBox(width: 48, child: Pochette(m.origine(x.chemin), titre: x.titre, rayon: 10)),
                    title: Text(x.titre, maxLines: 1, overflow: TextOverflow.ellipsis, style: TextStyle(fontWeight: FontWeight.w600, color: ici ? c.secondary : null)),
                    subtitle: Text(ici ? 'En cours' : x.duree > 0 ? minutes(x.duree) : 'Lecture du fichier…', style: TextStyle(color: c.onSurfaceVariant)),
                    trailing: Row(mainAxisSize: MainAxisSize.min, children: [
                      if (bureau) IconButton(tooltip: 'Retirer', onPressed: () => _retire(context, i, x), icon: Icon(Icons.close_rounded, size: 20, color: c.onSurfaceVariant)),
                      ReorderableDragStartListener(index: i, child: Padding(padding: const EdgeInsets.all(12), child: Icon(Icons.drag_handle_rounded, semanticLabel: 'Déplacer', color: c.outline))),
                    ]),
                    onTap: () => m.ordre('joue $i'),
                  ),
                ),
              );
            },
          ),
          const SliverToBoxAdapter(child: SizedBox(height: 12)),
        ]),
      ),
      Padding(padding: const EdgeInsets.fromLTRB(24, 8, 24, 12), child: SizedBox(width: double.infinity, child: FilledButton.icon(onPressed: () => bibliotheque(context, m), icon: const Icon(Icons.add_rounded), label: const Text('Ajouter des morceaux')))),
    ]);
  }
}

class _Proposition extends StatelessWidget {
  const _Proposition(this.m, this.p);
  final Moteur m;
  final Proposition p;
  @override
  Widget build(BuildContext context) {
    final c = Theme.of(context).colorScheme;
    return Container(
      margin: const EdgeInsets.only(right: 12, bottom: 12),
      padding: const EdgeInsets.fromLTRB(18, 10, 10, 10),
      decoration: BoxDecoration(color: c.surfaceContainer, borderRadius: BorderRadius.circular(20)),
      child: Row(children: [
        Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Text(p.titre, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600)),
          Text(p.accepte ? 'Réception…' : 'Proposé par ${p.qui}', maxLines: 1, overflow: TextOverflow.ellipsis, style: TextStyle(color: c.onSurfaceVariant)),
        ])),
        if (!p.accepte) ...[
          IconButton(tooltip: 'Refuser', onPressed: () => m.ordre('refuse ${p.cle}'), icon: Icon(Icons.close_rounded, color: c.onSurfaceVariant)),
          const SizedBox(width: 4),
          IconButton.filled(tooltip: 'Accepter', style: IconButton.styleFrom(backgroundColor: c.secondary, foregroundColor: c.onSecondary), onPressed: () => m.ordre('accepte ${p.cle}'), icon: const Icon(Icons.check_rounded)),
        ],
      ]),
    );
  }
}
