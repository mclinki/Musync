import 'package:flutter/material.dart';

import 'moteur.dart';
import 'reglages.dart';

Future<String?> demande(BuildContext c, {required String titre, required String bouton, String valeur = '', String aide = '', TextInputType? clavier}) {
  final t = TextEditingController(text: valeur);
  return showDialog<String>(
    context: c,
    builder: (c) => AlertDialog(
      scrollable: true,
      title: Text(titre),
      content: TextField(controller: t, autofocus: true, keyboardType: clavier, maxLength: 30, decoration: InputDecoration(helperText: aide.isEmpty ? null : aide, helperMaxLines: 4, counterText: ''), onSubmitted: (v) => Navigator.pop(c, v)),
      actions: [TextButton(onPressed: () => Navigator.pop(c), child: const Text('Annuler')), FilledButton(onPressed: () => Navigator.pop(c, t.text), child: Text(bouton))],
    ),
  ).then((v) => v?.trim().isEmpty ?? true ? null : v!.trim());
}

Future<void> rejointAdresse(BuildContext context, Moteur m) async {
  final ip = await demande(context, titre: 'Rejoindre par adresse', bouton: 'Rejoindre', clavier: TextInputType.text, aide: 'Elle est affichée chez celui qui a lancé l’écoute, dans « Inviter ». S’il y a un code, ajoute-le après un espace.');
  if (ip == null) return;
  final x = ip.split(RegExp(r'\s+'));
  m.ordre(x.length > 1 ? 'rejoint ${x[0]} 7895 ${x[1]}' : 'rejoint $ip');
}

/// Deux gestes possibles : rejoindre l'écoute d'à côté, ou lancer la sienne.
class Accueil extends StatelessWidget {
  const Accueil(this.m, {super.key});
  final Moteur m;

  Future<void> _rejoint(BuildContext context, Groupe g) async {
    final code = g.prive ? await demande(context, titre: 'Code de l’écoute', bouton: 'Entrer', clavier: TextInputType.number, aide: 'Demande-le à ${g.hote}.') : '';
    if (code != null) m.ordre('rejoint ${g.ip} ${g.port} $code'.trim());
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme, groupes = m.groupes;
    final lance = [const Icon(Icons.play_arrow_rounded), const Text('Lancer une écoute')];
    void cree() => m.ordre('cree Chez ${m.nom}');
    return Scaffold(
      appBar: AppBar(title: const Text('Musync'), actions: [IconButton(tooltip: 'Réglages', onPressed: () => reglages(context, m), icon: Icon(Icons.settings_outlined, color: c.onSurfaceVariant)), const SizedBox(width: 12)]),
      body: SafeArea(
        child: Center(
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 480),
            child: Column(children: [
              Expanded(
                child: LayoutBuilder(
                  builder: (_, b) => SingleChildScrollView(
                    padding: const EdgeInsets.symmetric(horizontal: 24),
                    child: ConstrainedBox(
                      constraints: BoxConstraints(minHeight: b.maxHeight),
                      child: groupes.isEmpty
                          ? Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                              if (b.maxHeight > 320) ...[SizedBox.square(dimension: (b.maxHeight * 0.42).clamp(120, 240), child: CustomPaint(painter: _Ondes(c))), const SizedBox(height: 36)],
                              Text('La même musique,\npartout en même temps', textAlign: TextAlign.center, style: t.textTheme.headlineMedium),
                              const SizedBox(height: 12),
                              Text('Les écoutes de ton WiFi s’affichent ici.', textAlign: TextAlign.center, style: TextStyle(fontSize: 16, height: 1.45, color: c.onSurfaceVariant)),
                            ])
                          : Column(mainAxisAlignment: MainAxisAlignment.center, crossAxisAlignment: CrossAxisAlignment.stretch, children: [
                              Text(groupes.length == 1 ? 'Une écoute est en cours' : 'Quelle écoute rejoindre ?', style: t.textTheme.headlineMedium),
                              const SizedBox(height: 20),
                              for (final g in groupes) Padding(padding: const EdgeInsets.only(bottom: 12), child: _Carte(g, () => _rejoint(context, g))),
                            ]),
                    ),
                  ),
                ),
              ),
              Padding(
                padding: const EdgeInsets.fromLTRB(24, 12, 24, 20),
                child: SizedBox(width: double.infinity, child: groupes.isEmpty ? FilledButton.icon(onPressed: cree, icon: lance[0], label: lance[1]) : OutlinedButton.icon(onPressed: cree, icon: lance[0], label: lance[1])),
              ),
            ]),
          ),
        ),
      ),
    );
  }
}

class _Carte extends StatelessWidget {
  const _Carte(this.g, this.rejoint);
  final Groupe g;
  final VoidCallback rejoint;
  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme;
    return Material(
      color: c.surfaceContainer,
      borderRadius: BorderRadius.circular(24),
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: rejoint,
        child: Padding(
          padding: const EdgeInsets.all(20),
          child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
            Text(g.nom, maxLines: 2, overflow: TextOverflow.ellipsis, style: t.textTheme.titleLarge),
            const SizedBox(height: 4),
            Text([if (g.titre.isNotEmpty) g.titre, g.nb > 1 ? '${g.nb} appareils' : '1 appareil'].join(' · '), maxLines: 1, overflow: TextOverflow.ellipsis, style: TextStyle(fontSize: 15, color: c.onSurfaceVariant)),
            const SizedBox(height: 18),
            FilledButton.icon(onPressed: rejoint, icon: g.prive ? const Icon(Icons.lock_outline_rounded, size: 20, semanticLabel: 'Code demandé') : null, label: const Text('Rejoindre')),
          ]),
        ),
      ),
    );
  }
}

/// Plusieurs sources, une seule onde. Image fixe : une animation sans fin viderait la batterie.
class _Ondes extends CustomPainter {
  _Ondes(this.c);
  final ColorScheme c;
  @override
  void paint(Canvas t, Size s) {
    final o = s.center(Offset.zero), r = s.width / 2;
    for (var i = 4; i > 0; i--) {
      t.drawCircle(o, r * (0.2 + i * 0.195), Paint()..style = PaintingStyle.stroke..strokeWidth = 2..color = c.secondary.withValues(alpha: 0.75 - i * 0.15));
    }
    t.drawCircle(o, r * 0.2, Paint()..color = c.secondary);
  }

  @override
  bool shouldRepaint(_Ondes o) => o.c != c;
}
