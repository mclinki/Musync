// Images des écrans : flutter test outils/captures_test.dart --update-goldens
import 'dart:convert';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:musync2/main.dart';
import 'package:musync2/moteur.dart';
import 'package:musync2/presentation.dart';
import 'package:musync2/theme.dart';
import '../test/widget_test.dart' show Faux, hote, appareil;

Future<void> police(String nom, String f) async => (FontLoader(nom)..addFont(Future.value(ByteData.sublistView(File(f).readAsBytesSync())))).load();

Future<void> images(WidgetTester t) async {
  for (var i = 0; i < 4; i++) { await t.runAsync(() => Future.delayed(const Duration(milliseconds: 60))); await t.pump(const Duration(milliseconds: 250)); }
}

void main() {
  // Pochette et artiste lus dans outils/pochette.mp3 (pas dans le dépôt) ; sans lui, le disque dessiné.
  final musique = File('outils/pochette.mp3').existsSync() ? 'outils/pochette.mp3' : '';
  final file = [for (final (i, (n, d)) in [('Wassup (feat. Linki)', 161.0), ('Linki _ stonoomic - Yell…', 156.0), ('Seumeur', 135.0), ('Babtous In Paris (Freest…', 72.0), ('03 - NTMTRESFORT - B…', 92.0), ('02 - 02 - Sale Etat', 94.0)].indexed) {'cle': i, 'titre': n, 'chemin': i == 0 ? musique : '', 'duree': d}];
  final l = [appareil('Honor'), appareil('Redmi A5', ecart: -0.4), appareil('Télé du salon', etat: 1, recu: 62)];
  var essai = 0;   // un chemin différent par essai : la lecture gardée en mémoire ne sert pas d'un essai à l'autre
  final ecrans = {
    'accueil': {'role': 'cherche', 'nom': 'Redmi A5', 'groupes': [{'nom': 'Chez Linki', 'hote': 'Linki', 'ip': '192.168.1.9', 'port': 7895, 'nb': 3, 'titre': 'Wassup (feat. Linki)'}]},
    'seul': {'role': 'cherche', 'nom': 'Redmi A5', 'groupes': []},
    'vide': hote(),
    'hote': {...hote(file: file, appareils: l, lecture: true), 'groupe': 'Chez Linki', 'hote': 'Linki', 'titre': 'Wassup (feat. Linki)', 'duree': 161.0, 'position': 52.0},
    'propose': {...hote(file: file, appareils: l, lecture: true), 'groupe': 'Chez Linki', 'hote': 'Linki', 'titre': 'Wassup (feat. Linki)', 'duree': 161.0, 'position': 52.0, 'code': '4821', 'propositions': [{'cle': 7, 'qui': 'Redmi A5', 'titre': 'Poisson Rouge', 'accepte': false}]},
    'invite': {'role': 'invite', 'groupe': 'Chez Linki', 'hote': 'Linki', 'connecte': true, 'titre': 'Wassup (feat. Linki)', 'fichier': musique, 'duree': 161.0, 'position': 52.0, 'nb': 4, 'recu': 100, 'vol_local': 0.9, 'etat': 2, 'ecart': 0.2, 'lecture': true},
  };
  for (final (nom, taille, mode) in [('tel', const Size(390, 844), Brightness.dark), ('clair', const Size(390, 844), Brightness.light), ('pc', const Size(1180, 1100), Brightness.dark), ('paysage', const Size(800, 360), Brightness.dark)]) {
    for (final e in ecrans.entries) {
      testWidgets('$nom ${e.key}', (t) async {
        await t.runAsync(() async {
          await police('Figtree', 'polices/Figtree.ttf');
          await police('MaterialIcons', '${Platform.environment['HOME']}/flutter/bin/cache/artifacts/material_fonts/MaterialIcons-Regular.otf');
        });
        t.view.physicalSize = taille; t.view.devicePixelRatio = 1; t.platformDispatcher.platformBrightnessTestValue = mode;
        addTearDown(t.view.reset); addTearDown(t.platformDispatcher.clearPlatformBrightnessTestValue);
        final m = Moteur(Faux()..e = jsonDecode(jsonEncode(e.value).replaceAll('outils/pochette', '${'./' * ++essai}outils/pochette')) as Map<String, dynamic>)..commence();
        await t.pumpWidget(Musync(m));
        await images(t);
        await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/$nom-${e.key}.png'));
        if (e.key == 'propose' || (e.key == 'hote' && nom != 'tel')) {
          for (final o in ['File', 'Appareils']) {
            final b = find.text(o); if (b.evaluate().isEmpty) continue;
            await t.tap(b.last); await t.pump(); await images(t);
            await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/$nom-${e.key}-$o.png'));
          }
          if (nom == 'tel') { await t.tap(find.text('Redmi A5')); await t.pump(); await t.pump(const Duration(seconds: 1)); await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/tel-detail.png')); }
        }
        if (nom == 'tel' && (e.key == 'accueil' || e.key == 'vide')) {
          await t.tap(e.key == 'vide' ? find.text('Choisir des morceaux') : find.byTooltip('Réglages')); await t.pump(); await t.pump(const Duration(seconds: 1));
          await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/tel-${e.key == 'vide' ? 'choix' : 'reglages'}.png'));
        }
        await t.pumpWidget(const SizedBox()); m.dispose();
      });
    }
  }
  for (final mode in Brightness.values) {
    testWidgets('explication ${mode.name}', (t) async {
      t.view.physicalSize = const Size(390, 844); t.view.devicePixelRatio = 1; addTearDown(t.view.reset);
      await t.pumpWidget(MaterialApp(debugShowCheckedModeBanner: false, theme: theme(mode), home: Presentation(() {})));
      for (var i = 0; i < 3; i++) { await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/explication-${mode.name}-$i.png')); if (i < 2) { await t.tap(find.text('Suivant')); await t.pumpAndSettle(); } }
    });
  }
}
