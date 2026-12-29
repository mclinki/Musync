import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import 'appareils.dart';
import 'bibliotheque.dart';
import 'file.dart';
import 'moteur.dart';
import 'pochette.dart';
import 'reglages.dart';
import 'theme.dart';

/// L'écoute en cours : trois onglets sur téléphone, deux colonnes sur ordinateur.
class Ecoute extends StatefulWidget {
  const Ecoute(this.m, {super.key});
  final Moteur m;
  @override
  State<Ecoute> createState() => _EcouteState();
}

class _EcouteState extends State<Ecoute> {
  var _onglet = 0;
  Moteur get m => widget.m;

  Future<void> _quitte() async {
    final autres = m.nb - 1, la = [for (final a in m.appareils) if (!a.absent) a];
    if (m.estHote && autres > 0) {
      final suite = await showDialog<String>(
        context: context,
        builder: (c) => SimpleDialog(
          title: const Text('Tu pars ?'),
          children: [
            if (m.file.isNotEmpty)
              for (final a in la)
                ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24), leading: const Icon(Icons.swap_horiz_rounded), title: Text('Passer la main à ${a.nom}'), subtitle: const Text('La musique continue sans toi'), onTap: () => Navigator.pop(c, a.id)),
            ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24), leading: const Icon(Icons.stop_rounded), title: const Text('Arrêter pour tout le monde'), onTap: () => Navigator.pop(c, '')),
            ListTile(contentPadding: const EdgeInsets.symmetric(horizontal: 24), leading: const Icon(Icons.close_rounded), title: const Text('Rester'), onTap: () => Navigator.pop(c)),
          ],
        ),
      );
      if (suite == null) return;
      if (suite.isNotEmpty) return m.ordre('passe $suite 1');
    }
    m.ordre('quitte');
    m.ordre('cherche');
  }

  void _va(int i) => setState(() => _onglet = i);

  @override
  Widget build(BuildContext context) {
    final large = MediaQuery.sizeOf(context).width >= 840 && MediaQuery.sizeOf(context).height >= 500;
    final attend = m.propositions.where((p) => !p.accepte).length;
    final lecture = Lecture(m, appareils: () => _va(2)), pages = [lecture, FileAttente(m), Appareils(m)];
    return CallbackShortcuts(
      bindings: m.pilote
          ? {
              const SingleActivator(LogicalKeyboardKey.space): () => m.ordre('lecture ${m.lecture ? 0 : 1}'),
              const SingleActivator(LogicalKeyboardKey.arrowRight, control: true): () => m.ordre('suivant'),
              const SingleActivator(LogicalKeyboardKey.arrowLeft, control: true): () => m.ordre('precedent'),
            }
          : const {},
      child: Focus(
        autofocus: true,
        child: PopScope(
          canPop: large || _onglet == 0,
          onPopInvokedWithResult: (parti, _) { if (!parti) _va(0); },
          child: Scaffold(
            appBar: AppBar(
              title: Text(m.groupe.isEmpty ? 'Connexion…' : m.groupe),
              actions: [IconButton(tooltip: 'Réglages', onPressed: () => reglages(context, m), icon: Icon(Icons.settings_outlined, color: Theme.of(context).colorScheme.onSurfaceVariant)), TextButton(onPressed: _quitte, child: Text(m.estHote ? 'Arrêter' : 'Quitter')), const SizedBox(width: 12)],
            ),
            body: SafeArea(
              top: false,
              child: large
                  ? Row(children: [
                      Expanded(child: Center(child: SizedBox(width: 440, child: lecture))),
                      Expanded(
                        child: Center(
                          child: ConstrainedBox(
                            constraints: const BoxConstraints(maxWidth: 560),
                            child: Column(children: [
                              Padding(
                                padding: const EdgeInsets.symmetric(vertical: 8),
                                child: SegmentedButton<int>(
                                  showSelectedIcon: false,
                                  segments: [ButtonSegment(value: 1, label: Text(attend > 0 ? 'File ($attend)' : 'File')), const ButtonSegment(value: 2, label: Text('Appareils'))],
                                  selected: {_onglet == 2 ? 2 : 1},
                                  onSelectionChanged: (s) => _va(s.first),
                                ),
                              ),
                              Expanded(child: pages[_onglet == 2 ? 2 : 1]),
                            ]),
                          ),
                        ),
                      ),
                    ])
                  : Center(child: ConstrainedBox(constraints: BoxConstraints(maxWidth: _onglet == 0 ? 860 : 560), child: pages[_onglet])),
            ),
            bottomNavigationBar: large
                ? null
                : NavigationBar(
                    selectedIndex: _onglet,
                    height: MediaQuery.sizeOf(context).height < 420 ? 52 : null,
                    labelBehavior: MediaQuery.sizeOf(context).height < 420 ? NavigationDestinationLabelBehavior.alwaysHide : null,
                    onDestinationSelected: _va,
                    destinations: [
                      const NavigationDestination(icon: Icon(Icons.play_circle_outline_rounded), selectedIcon: Icon(Icons.play_circle_rounded), label: 'Lecture', tooltip: ''),
                      NavigationDestination(icon: Badge(isLabelVisible: attend > 0, label: Text('$attend'), backgroundColor: Theme.of(context).colorScheme.secondary, textColor: Theme.of(context).colorScheme.onSecondary, child: const Icon(Icons.queue_music_rounded)), label: 'File', tooltip: ''),
                      const NavigationDestination(icon: Icon(Icons.speaker_group_outlined), selectedIcon: Icon(Icons.speaker_group_rounded), label: 'Appareils', tooltip: ''),
                    ],
                  ),
          ),
        ),
      ),
    );
  }
}

/// Ce qui se passe dans le groupe, en quelques mots.
String ensemble(Moteur m) {
  if (m.perdu) return 'L’hôte ne répond plus, je réessaie…';
  if (!m.estHote && !m.connecte) return 'Connexion…';
  if (!m.estHote && m.recu < 100) return 'Réception du morceau · ${m.recu} %';
  if (m.passe.isNotEmpty) return 'Je passe la main à ${m.passe}… ${m.passePc} %';
  if (m.calibrage) return 'Réglage en cours, ça va siffler';
  if (m.attente) return 'J’attends que tout le monde ait le morceau…';
  if (m.nb == 1) return m.estHote ? 'Inviter un appareil' : 'Synchronisé avec ${m.hote}';
  return m.estHote && m.appareils.any((a) => !a.absent && a.etat < 2) ? 'Les appareils se calent…' : '${m.nb} appareils ensemble';
}

/// Rien que l'essentiel, sur un écran sans défilement : pochette, titre, commandes, un volume.
class Lecture extends StatelessWidget {
  const Lecture(this.m, {super.key, required this.appareils});
  final Moteur m;
  final VoidCallback appareils;

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme, pilote = m.pilote, vide = m.titre.isEmpty && m.file.isEmpty;
    final cale = !m.perdu && (m.estHote ? m.nb > 1 && !m.appareils.any((a) => !a.absent && a.etat < 2) : m.connecte && m.etat == 2 && m.recu >= 100);
    final groupe = Center(
      child: TextButton.icon(
        onPressed: appareils,
        icon: m.estHote && m.nb == 1 ? const Icon(Icons.person_add_alt_rounded, size: 20) : Container(width: 8, height: 8, decoration: BoxDecoration(shape: BoxShape.circle, color: m.perdu ? c.error : cale ? c.secondary : c.outline)),
        label: Text(ensemble(m), textAlign: TextAlign.center, style: TextStyle(color: m.perdu ? c.error : null)),
      ),
    );
    final bas = Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.stretch, children: vide
        ? [
            Text(pilote ? 'On écoute quoi ?' : 'Bientôt de la musique', textAlign: TextAlign.center, style: t.textTheme.headlineMedium),
            const SizedBox(height: 8),
            Text(pilote ? 'Choisis des morceaux sur cet appareil.' : m.connecte ? '${m.hote} choisit. Tu peux proposer un morceau.' : 'J’entre dans l’écoute.', textAlign: TextAlign.center, style: TextStyle(fontSize: 16, color: c.onSurfaceVariant)),
            const SizedBox(height: 24),
            if (pilote || m.connecte) FilledButton.icon(onPressed: () => bibliotheque(context, m), icon: const Icon(Icons.add_rounded), label: Text(pilote ? 'Choisir des morceaux' : 'Proposer un morceau')),
            const SizedBox(height: 8),
            groupe,
          ]
        : [
            Text(m.titre.isEmpty ? 'Pas encore de musique' : m.titre, style: t.textTheme.headlineMedium, maxLines: 2, overflow: TextOverflow.ellipsis),
            FutureBuilder(
              future: infosDe(m.fichier),
              builder: (_, s) => s.data?.artiste.isNotEmpty ?? false ? Padding(padding: const EdgeInsets.only(top: 4), child: Text(s.data!.artiste, maxLines: 1, overflow: TextOverflow.ellipsis, style: TextStyle(fontSize: 17, color: c.onSurfaceVariant))) : const SizedBox.shrink(),
            ),
            const SizedBox(height: 8),
            if (pilote) Glissiere(valeur: m.position, max: m.duree, nom: 'Position', bord: 0, fin: (v) => m.ordre('va ${v.toStringAsFixed(2)}'))
            else SizedBox(height: 44, child: Center(child: LinearProgressIndicator(value: m.duree > 0 ? (m.position / m.duree).clamp(0, 1) : 0, minHeight: 4, borderRadius: BorderRadius.circular(2), backgroundColor: c.surfaceContainerHighest))),
            Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
              for (final s in [m.position, m.duree]) Text(minutes(s), style: TextStyle(fontSize: 13, color: c.onSurfaceVariant, fontFeatures: const [FontFeature.tabularFigures()])),
            ]),
            if (pilote) Padding(
              padding: const EdgeInsets.symmetric(vertical: 8),
              child: Row(mainAxisAlignment: MainAxisAlignment.center, children: [
                IconButton(tooltip: 'Précédent', iconSize: 44, onPressed: () => m.ordre('precedent'), icon: const Icon(Icons.skip_previous_rounded)),
                const SizedBox(width: 20),
                SizedBox.square(
                  dimension: 76,
                  child: IconButton.filled(
                    tooltip: m.lecture ? 'Pause' : 'Lecture',
                    iconSize: 44,
                    onPressed: m.calibrage ? null : () { HapticFeedback.selectionClick(); m.ordre('lecture ${m.lecture ? 0 : 1}'); },
                    icon: m.attente ? SizedBox(width: 26, height: 26, child: CircularProgressIndicator(strokeWidth: 3, color: c.onPrimary)) : Icon(m.lecture ? Icons.pause_rounded : Icons.play_arrow_rounded),
                  ),
                ),
                const SizedBox(width: 20),
                IconButton(tooltip: 'Suivant', iconSize: 44, onPressed: () => m.ordre('suivant'), icon: const Icon(Icons.skip_next_rounded)),
              ]),
            )
            else if (m.connecte) Padding(
              padding: const EdgeInsets.symmetric(vertical: 12),
              child: OutlinedButton.icon(onPressed: () => bibliotheque(context, m), icon: const Icon(Icons.add_rounded), label: Text(m.enProposition > 0 ? 'Proposition envoyée…' : 'Proposer un morceau')),
            ),
            m.estHote
                ? Glissiere(valeur: m.volume, nom: 'Volume de tous', icone: Icons.volume_up_rounded, change: (v) => m.ordre('volume ${v.toStringAsFixed(3)}'))
                : Glissiere(valeur: m.volLocal, nom: 'Volume de cet appareil', icone: Icons.volume_up_rounded, change: m.regleVolLocal),
            groupe,
          ]);
    return LayoutBuilder(builder: (context, b) {
      final couche = b.maxWidth >= 600 && b.maxHeight < 500, texte = MediaQuery.textScalerOf(context).scale(16) / 16;
      if (couche) {
        return Padding(
          padding: const EdgeInsets.symmetric(horizontal: 24),
          child: Row(children: [
            SizedBox.square(dimension: (b.maxHeight - 24).clamp(80, b.maxWidth * 0.4), child: Pochette(m.fichier, titre: m.titre)),
            const SizedBox(width: 32),
            Expanded(child: Center(child: SingleChildScrollView(child: bas))),
          ]),
        );
      }
      // La pochette prend la place qui reste sous le titre et les commandes.
      final cote = (b.maxHeight - (vide ? 290 : 350) * texte).clamp(120.0, b.maxWidth - 48);
      return SingleChildScrollView(
        padding: const EdgeInsets.symmetric(horizontal: 24),
        child: ConstrainedBox(
          constraints: BoxConstraints(minHeight: b.maxHeight),
          child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
            SizedBox.square(dimension: vide ? cote.clamp(120, 220) : cote, child: Pochette(m.fichier, titre: m.titre)),
            const SizedBox(height: 24),
            bas,
          ]),
        ),
      );
    });
  }
}
