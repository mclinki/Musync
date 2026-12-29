import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';

import 'accueil.dart' show demande, rejointAdresse;
import 'moteur.dart';
import 'partage.dart';
import 'presentation.dart';
import 'theme.dart';

/// Ce qui concerne cet appareil. Les options d'une écoute sont dans son onglet « Appareils ».
void reglages(BuildContext context, Moteur m) => feuille(
      context,
      (c) => ListenableBuilder(
        listenable: m,
        builder: (c, _) {
          final t = Theme.of(c), doux = TextStyle(color: t.colorScheme.onSurfaceVariant);
          Widget l(IconData i, String titre, String aide, VoidCallback f) => ListTile(contentPadding: EdgeInsets.zero, leading: Icon(i), title: Text(titre), subtitle: Text(aide, style: doux), onTap: f);
          return Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
            Text('Réglages', style: t.textTheme.titleLarge),
            const SizedBox(height: 8),
            l(Icons.edit_outlined, 'Nom de cet appareil', m.nom, () async {
              final n = await demande(c, titre: 'Nom de cet appareil', bouton: 'Enregistrer', valeur: m.nom);
              if (n != null) m.renomme(n);
            }),
            const SizedBox(height: 8),
            Text('Apparence', style: t.textTheme.titleMedium),
            const SizedBox(height: 10),
            SegmentedButton<ThemeMode>(
              showSelectedIcon: false,
              segments: const [ButtonSegment(value: ThemeMode.system, label: Text('Auto')), ButtonSegment(value: ThemeMode.light, label: Text('Clair')), ButtonSegment(value: ThemeMode.dark, label: Text('Sombre'))],
              selected: {m.apparence},
              onSelectionChanged: (s) => m.regleApparence(s.first),
            ),
            const SizedBox(height: 12),
            if (!m.enEcoute) l(Icons.dialpad_rounded, 'Rejoindre par adresse', 'Si une écoute n’apparaît pas toute seule', () { Navigator.pop(c); rejointAdresse(context, m); }),
            if (defaultTargetPlatform == TargetPlatform.android) l(Icons.qr_code_rounded, 'Donner Musync à quelqu’un', 'Par QR code, sans internet', () { Navigator.pop(c); partage(context, m); }),
            l(Icons.help_outline_rounded, 'Comment ça marche', 'Revoir l’explication du début', () { Navigator.pop(c); Navigator.push(context, MaterialPageRoute<void>(builder: (p) => Presentation(() => Navigator.pop(p)))); }),
            if (m.enEcoute) Padding(padding: const EdgeInsets.only(top: 8), child: Text('Volumes, code d’entrée et contrôle partagé sont dans l’onglet « Appareils ».', style: doux)),
            const SizedBox(height: 20),
            Text('@Linki37_', textAlign: TextAlign.center, style: doux.copyWith(fontWeight: FontWeight.w600)),
          ]);
        },
      ),
    );
