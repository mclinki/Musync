import 'dart:math';

import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';

import 'ecoute.dart' show ensemble;
import 'moteur.dart';
import 'partage.dart';
import 'theme.dart';
import 'unisson.dart';

const cotes = ['Les deux côtés', 'Côté gauche', 'Côté droit'];

/// Comment faire entrer quelqu'un : même WiFi, ou l'appli par QR code s'il ne l'a pas.
void invite(BuildContext context, Moteur m) => feuille(
      context,
      (c) => ListenableBuilder(
        listenable: m,
        builder: (c, _) {
          final t = Theme.of(c), doux = TextStyle(fontSize: 16, height: 1.45, color: t.colorScheme.onSurfaceVariant);
          return Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
            Text('Inviter', style: t.textTheme.titleLarge),
            const SizedBox(height: 8),
            Text('Sur le même WiFi, il suffit d’ouvrir Musync : « ${m.groupe} » apparaît, puis « Rejoindre ».', style: doux),
            if (m.code.isNotEmpty) ...[const SizedBox(height: 16), Text('Code : ${m.code}', style: t.textTheme.headlineMedium)],
            const SizedBox(height: 12),
            Text('Rien n’apparaît ? Adresse à entrer : ${m.estHote ? (m.adresses.isEmpty ? 'aucun réseau' : m.adresses) : 'demande-la à ${m.hote}'}', style: doux.copyWith(fontSize: 14)),
            if (defaultTargetPlatform == TargetPlatform.android) ...[const Divider(height: 40), Partage(m)],
          ]);
        },
      ),
    );

/// Qui écoute, et à quel volume. Les réglages rares sont derrière chaque appareil.
class Appareils extends StatelessWidget {
  const Appareils(this.m, {super.key});
  final Moteur m;

  static String statut(Appareil a) => a.absent
      ? 'Ne répond plus'
      : a.recu < 100
          ? 'Reçoit le morceau · ${a.recu} %'
          : a.etat < 2
              ? 'Se cale…'
              : 'Synchronisé';

  Future<void> _regle(BuildContext context) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (c) => AlertDialog(
        title: const Text('Régler au micro'),
        content: const Text('Chaque appareil a un petit retard bien à lui. Colle-les les uns aux autres, au calme, volume à moitié ou plus. Ils vont siffler à tour de rôle pendant une quinzaine de secondes.\n\nÀ faire une fois par appareil.'),
        actions: [TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Annuler')), FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Commencer'))],
      ),
    );
    if (ok != true) return;
    if (await m.micro()) {
      m.ordre('calibre');
    } else {
      m.messages.add('Sans le micro, règle le décalage de chaque appareil à la main');
    }
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme, l = m.appareils, hote = m.estHote;
    final ecarts = [
      if (hote) ...[0.0, for (final a in l) if (!a.absent) a.etat == 2 ? a.ecart : null]
      else ...[0.0, m.etat == 2 && !m.perdu ? m.ecart : null],
    ];
    Widget section(String s) => Padding(padding: const EdgeInsets.only(top: 28, bottom: 4), child: Text(s, style: t.textTheme.titleMedium));
    Widget bascule(String titre, String aide, bool v, ValueChanged<bool> f) => SwitchListTile(contentPadding: EdgeInsets.zero, title: Text(titre), subtitle: Text(aide, style: TextStyle(color: c.onSurfaceVariant)), value: v, onChanged: f);
    return ListView(padding: const EdgeInsets.fromLTRB(24, 8, 24, 24), children: [
      if (m.nb > 1) ...[
        Unisson(ecarts),
        const SizedBox(height: 10),
        Text(ensemble(m), textAlign: TextAlign.center, style: t.textTheme.titleMedium?.copyWith(color: m.perdu ? c.error : null)),
      ] else ...[
        Text('Seul pour l’instant', textAlign: TextAlign.center, style: t.textTheme.titleLarge),
        const SizedBox(height: 6),
        Text('Chaque appareil qui entre devient une enceinte de plus.', textAlign: TextAlign.center, style: TextStyle(fontSize: 16, height: 1.4, color: c.onSurfaceVariant)),
      ],
      const SizedBox(height: 20),
      FilledButton.icon(onPressed: () => invite(context, m), icon: const Icon(Icons.person_add_alt_rounded), label: const Text('Inviter')),
      if (!hote) ...[
        section('Cet appareil'),
        Glissiere(valeur: m.volLocal, nom: 'Volume de cet appareil', icone: Icons.volume_up_rounded, change: m.regleVolLocal),
        if (m.pilote) ...[section('Volume de tous'), Glissiere(valeur: m.volume, nom: 'Volume de tous', icone: Icons.speaker_group_rounded, change: (v) => m.ordre('volume ${v.toStringAsFixed(3)}'))],
      ] else ...[
        // Gardé d'une écoute à l'autre : sans ce curseur, un hôte resté bas ne saurait pas pourquoi.
        section('Cet appareil'),
        Glissiere(valeur: m.volLocal, nom: 'Volume de cet appareil', icone: Icons.volume_up_rounded, change: m.regleVolLocal),
        if (l.isNotEmpty) section('Les autres'),
        for (final a in l) _Ligne(m, a, key: ValueKey(a.id)),
        section('Qui peut faire quoi'),
        bascule('Tout le monde a le contrôle', 'Lecture, file et volume du groupe', m.tous, (v) => m.ordre('tous ${v ? 1 : 0}')),
        if (!m.tous) bascule('Accepter toutes les propositions', 'Sinon, tu valides chaque morceau', m.auto, (v) => m.ordre('auto ${v ? 1 : 0}')),
        bascule(m.code.isEmpty ? 'Code d’entrée' : 'Code d’entrée : ${m.code}', m.code.isEmpty ? 'Tout le WiFi peut rejoindre' : 'Demandé aux nouveaux venus', m.code.isNotEmpty, (v) => m.ordre(v ? 'code ${1000 + Random.secure().nextInt(9000)}' : 'code')),
        if (l.isNotEmpty) ...[
          section('Son'),
          ListTile(
            contentPadding: EdgeInsets.zero,
            title: const Text('Régler au micro'),
            subtitle: Text(m.calibrage ? 'J’écoute les appareils…' : 'Si tu entends un écho entre les appareils', style: TextStyle(color: c.onSurfaceVariant)),
            trailing: m.calibrage ? const SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2)) : const Icon(Icons.mic_none_rounded),
            onTap: m.calibrage ? null : () => _regle(context),
          ),
          PopupMenuButton<int>(
            tooltip: 'Côté joué par cet appareil',
            onSelected: (v) => m.ordre('voie moi $v'),
            itemBuilder: (_) => [for (var i = 0; i < 3; i++) CheckedPopupMenuItem(value: i, checked: m.voie == i, child: Text(cotes[i]))],
            child: ListTile(contentPadding: EdgeInsets.zero, title: const Text('Cet appareil joue'), subtitle: Text(cotes[m.voie], style: TextStyle(color: c.onSurfaceVariant)), trailing: const Icon(Icons.surround_sound_outlined)),
          ),
        ],
      ],
    ]);
  }
}

class _Ligne extends StatelessWidget {
  const _Ligne(this.m, this.a, {super.key});
  final Moteur m;
  final Appareil a;

  void _details(BuildContext context) => feuille(
        context,
        (c) => ListenableBuilder(
          listenable: m,
          builder: (c, _) {
            final t = Theme.of(c), x = m.appareils.where((x) => x.id == a.id).firstOrNull;
            if (x == null) return const Padding(padding: EdgeInsets.all(24), child: Text('Cet appareil est parti.', textAlign: TextAlign.center));
            return Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
              Text(x.nom, style: t.textTheme.titleLarge),
              const SizedBox(height: 4),
              Text(x.releve && !x.absent ? '${Appareils.statut(x)}. Prend la relève si tu disparais.' : Appareils.statut(x), style: TextStyle(fontSize: 15, color: t.colorScheme.onSurfaceVariant)),
              const SizedBox(height: 20),
              Text('Il joue', style: t.textTheme.titleMedium),
              const SizedBox(height: 10),
SegmentedButton<int>(showSelectedIcon: false, segments: const [ButtonSegment(value: 0, label: Text('Tout')), ButtonSegment(value: 1, label: Text('Gauche')), ButtonSegment(value: 2, label: Text('Droite'))], selected: {x.voie}, onSelectionChanged: (s) => m.ordre('voie ${x.id} ${s.first}')),
              const SizedBox(height: 12),
              ListTile(contentPadding: EdgeInsets.zero, leading: const Icon(Icons.timer_outlined), title: const Text('Régler le décalage à la main'), subtitle: Text('${x.retard.round()} ms'), onTap: x.absent ? null : () => _main(c)),
              ListTile(contentPadding: EdgeInsets.zero, leading: const Icon(Icons.swap_horiz_rounded), title: const Text('Lui passer la main'), subtitle: const Text('Il choisira la musique à ta place'), enabled: !x.absent && m.file.isNotEmpty, onTap: () { Navigator.pop(c); m.ordre('passe ${x.id}'); }),
              ListTile(contentPadding: EdgeInsets.zero, leading: Icon(Icons.person_remove_outlined, color: t.colorScheme.error), title: Text('Retirer de l’écoute', style: TextStyle(color: t.colorScheme.error)), onTap: () { Navigator.pop(c); _exclut(context); }),
            ]);
          },
        ),
      );

  @override
  Widget build(BuildContext context) {
    final c = Theme.of(context).colorScheme, ok = !a.absent && a.etat == 2 && a.recu >= 100;
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Column(children: [
        InkWell(
          onTap: () => _details(context),
          borderRadius: BorderRadius.circular(16),
          child: ConstrainedBox(
            constraints: const BoxConstraints(minHeight: 52),
            child: Row(children: [
              Container(width: 8, height: 8, margin: const EdgeInsets.fromLTRB(6, 0, 18, 0), decoration: BoxDecoration(shape: BoxShape.circle, color: a.absent ? c.error : ok ? c.secondary : c.outline)),
              Expanded(
                child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                  Text(a.nom, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600)),
                  Text(Appareils.statut(a), style: TextStyle(color: a.absent ? c.error : c.onSurfaceVariant)),
                ]),
              ),
              Icon(Icons.chevron_right_rounded, semanticLabel: 'Plus pour ${a.nom}', color: c.outline),
            ]),
          ),
        ),
        Glissiere(valeur: a.volume, nom: 'Volume de ${a.nom}', icone: Icons.volume_up_rounded, change: a.absent ? null : (v) => m.ordre('volume_de ${a.id} ${v.toStringAsFixed(3)}')),
      ]),
    );
  }

  Future<void> _exclut(BuildContext context) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (c) => AlertDialog(
        title: Text('Retirer ${a.nom} ?'),
        content: const Text('Cet appareil ne pourra plus rejoindre cette écoute.'),
        actions: [TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Annuler')), FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Retirer'))],
      ),
    );
    if (ok == true) m.ordre('exclut ${a.id}');
  }

  Future<void> _main(BuildContext context) => showDialog<void>(
        context: context,
        builder: (c) => ListenableBuilder(
          listenable: m,
          builder: (c, _) {
            final x = m.appareils.where((x) => x.id == a.id).firstOrNull;
            if (x == null) return const AlertDialog(content: Text('Cet appareil est parti.'));
            Widget b(String s, double d) => OutlinedButton(style: OutlinedButton.styleFrom(minimumSize: const Size(56, 48), padding: EdgeInsets.zero), onPressed: () => m.ordre('retard ${x.id} ${(x.retard + d).toStringAsFixed(2)}'), child: Text(s));
            return AlertDialog(
              scrollable: true,
              title: Text('Décalage de ${x.nom}'),
              content: Column(mainAxisSize: MainAxisSize.min, children: [
                Text('${x.retard.toStringAsFixed(0)} ms', style: Theme.of(c).textTheme.headlineMedium),
                const SizedBox(height: 16),
                Wrap(spacing: 8, runSpacing: 8, alignment: WrapAlignment.center, children: [b('−10', -10), b('−1', -1), b('+1', 1), b('+10', 10)]),
                const SizedBox(height: 16),
                const Text('Si tu l’entends en retard sur les autres, augmente. En avance, diminue.'),
              ]),
              actions: [FilledButton(onPressed: () => Navigator.pop(c), child: const Text('Terminé'))],
            );
          },
        ),
      );
}

/// Curseur qui suit le doigt sans attendre l'aller-retour avec le moteur.
class Glissiere extends StatefulWidget {
  const Glissiere({super.key, required this.valeur, required this.nom, this.max = 1, this.icone, this.change, this.fin, this.bord = 10});
  final double bord;
  final double valeur, max;
  final String nom;
  final IconData? icone;
  final ValueChanged<double>? change, fin;
  @override
  State<Glissiere> createState() => _GlissiereState();
}

class _GlissiereState extends State<Glissiere> {
  double? _doigt;
  @override
  Widget build(BuildContext context) {
    final max = widget.max > 0 ? widget.max : 1.0, actif = widget.change != null || widget.fin != null;
    return SizedBox(height: 44, child: Row(children: [
      if (widget.icone != null) Icon(widget.icone, size: 20, color: Theme.of(context).colorScheme.outline),
      Expanded(
        child: Slider(
          padding: EdgeInsets.symmetric(horizontal: widget.bord), value: (_doigt ?? widget.valeur).clamp(0, max), max: max,
          semanticFormatterCallback: (v) => '${widget.nom} : ${(v / max * 100).round()} %',
          onChanged: !actif ? null : (v) { setState(() => _doigt = v); widget.change?.call(v); },
          onChangeEnd: !actif ? null : (v) { widget.fin?.call(v); Future.delayed(const Duration(milliseconds: 600), () { if (mounted) setState(() => _doigt = null); }); },
        ),
      ),
    ]));
  }
}
