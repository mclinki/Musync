import 'dart:convert';

import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:musync2/main.dart';
import 'package:musync2/moteur.dart';
import 'package:musync2/presentation.dart';
import 'package:shared_preferences/shared_preferences.dart';

class Faux implements Natif {
  Map<String, dynamic> e = {'role': 'cherche', 'nom': 'Salon', 'groupes': []};
  final ordres = <String>[];
  @override
  void ouvre(String id, String nom, String cache, double retard) {}
  @override
  String ordre(String o) { ordres.add(o); return ''; }
  @override
  String etat() => jsonEncode(e);
}

Map<String, dynamic> hote({List appareils = const [], List file = const [], bool lecture = false}) => {
      'role': 'hote', 'groupe': 'Chez Salon', 'nom': 'Salon', 'etat': 2, 'index': file.isEmpty ? -1 : 0, 'titre': file.isEmpty ? '' : 'Un titre vraiment très long qui ne tient pas sur une seule ligne du téléphone',
      'duree': 147.0, 'position': 12.0, 'lecture': lecture, 'attente': false, 'boucle': false, 'volume': 0.8, 'calibrage': false, 'adresses': '192.168.1.2', 'file': file, 'appareils': appareils,
    };
final morceaux = [for (var i = 0; i < 3; i++) {'cle': i, 'titre': 'Morceau $i', 'chemin': '', 'duree': 100.0 + i}];
Map appareil(String n, {bool absent = false, int etat = 2, int recu = 100, double ecart = 0.1}) =>
    {'id': n, 'nom': n, 'absent': absent, 'calibre': true, 'etat': etat, 'recu': recu, 'ecart': ecart, 'retard': 46.0, 'volume': 0.8};

void main() {
  late Faux f;
  late Moteur m;
  Future<void> ouvre(WidgetTester t, {Size taille = const Size(360, 720), double texte = 1}) async {
    t.view.physicalSize = taille;
    t.view.devicePixelRatio = 1;
    t.platformDispatcher.textScaleFactorTestValue = texte;
    addTearDown(t.view.reset);
    addTearDown(t.platformDispatcher.clearTextScaleFactorTestValue);
    m = Moteur(f)..commence();
    await t.pumpWidget(Musync(m));
    await t.pump(const Duration(milliseconds: 300));
  }

  Future<void> ferme(WidgetTester t) async { await t.pumpWidget(const SizedBox()); m.dispose(); }
  Future<void> onglet(WidgetTester t, String n) async {
    await t.tap(find.descendant(of: find.byType(NavigationBar), matching: find.text(n)));
    await t.pump();
    await t.pump(const Duration(milliseconds: 400));
  }
  setUp(() => f = Faux());

  testWidgets('file : glisser un morceau le retire, et on peut annuler', (t) async {
    f.e = hote(file: morceaux);
    await ouvre(t);
    await onglet(t, 'File');
    await t.drag(find.text('Morceau 1'), const Offset(-400, 0));
    await t.pump();
    await t.pump(const Duration(milliseconds: 400));
    f.e = hote(file: [morceaux[0], morceaux[2]]);
    await t.pump(const Duration(milliseconds: 500));
    await t.pump(const Duration(seconds: 1));
    expect(f.ordres.last, 'retire 1');
    await t.tap(find.text('Annuler'));
    expect(f.ordres.last, startsWith('ajoute '));
    await ferme(t);
  });

  testWidgets('quitté depuis la notification : l’accueil cherche à nouveau', (t) async {
    f.e = hote(file: morceaux);
    await ouvre(t);
    f.e = {'role': 'repos', 'nom': 'Salon'};
    await t.pump(const Duration(milliseconds: 300));
    expect(f.ordres, ['cherche']);
    await ferme(t);
  });

  testWidgets('file : la croix retire un morceau, sur téléphone aussi', (t) async {
    f.e = hote(file: morceaux);
    await ouvre(t, taille: const Size(320, 640));
    await onglet(t, 'File');
    expect(find.byTooltip('Retirer'), findsNWidgets(3));
    await t.tap(find.byTooltip('Retirer').at(1));
    expect(f.ordres.last, 'retire 1');
    f.e = hote(file: [morceaux[0], morceaux[2]]);
    await t.pump(const Duration(milliseconds: 500));
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Annuler'));
    expect(f.ordres.last, startsWith('ajoute '));
    await ferme(t);
  });

  testWidgets('ajout : toucher deux fois le même titre l’enlève, sans doublon', (t) async {
    SharedPreferences.setMockInitialValues({});
    f.e = hote();
    await ouvre(t, taille: const Size(320, 720));
    m.gardeListe('Soirée', const [Titre('/a.mp3', 'Alpha'), Titre('/b.mp3', 'Bravo')]);
    await t.tap(find.text('Choisir des morceaux'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Soirée'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    Future<void> touche() async {
      await t.ensureVisible(find.text('Bravo').last);
      await t.pump(const Duration(milliseconds: 300));
      await t.tap(find.text('Bravo').last);
      await t.pump();
      await t.pump(const Duration(milliseconds: 500));
    }
    f.ordres.clear();
    await touche();
    await touche();                                                  // pas encore dans la file : rien de plus
    expect(f.ordres, ['ajoute /b.mp3\tBravo']);
    f.e = hote(file: [{'cle': 1, 'titre': 'Alpha', 'chemin': '/a.mp3', 'duree': 9.0}, {'cle': 2, 'titre': 'Bravo', 'chemin': '/b.mp3', 'duree': 9.0}]);
    await t.pump(const Duration(milliseconds: 500));
    expect(find.text('Ajouté, touche pour enlever'), findsWidgets);
    expect(find.text('Déjà dans la file'), findsWidgets);
    await touche();
    expect(f.ordres.last, 'retire 1');
    f.e = hote(file: [{'cle': 1, 'titre': 'Alpha', 'chemin': '/a.mp3', 'duree': 9.0}]);
    await t.pump(const Duration(milliseconds: 500));
    expect(find.text('Ajouté, touche pour enlever'), findsNothing);
    await touche();
    expect(f.ordres.last, 'ajoute /b.mp3\tBravo');
    await ferme(t);
  });

  testWidgets('liste gardée : on retire un seul morceau', (t) async {
    SharedPreferences.setMockInitialValues({});
    f.e = hote();
    await ouvre(t, taille: const Size(320, 720));
    m.gardeListe('Soirée', const [Titre('/a.mp3', 'Alpha'), Titre('/b.mp3', 'Bravo')]);
    await t.tap(find.text('Choisir des morceaux'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Soirée'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    f.ordres.clear();
    await t.ensureVisible(find.byTooltip('Retirer de la liste').first);
    await t.pump(const Duration(milliseconds: 300));
    await t.tap(find.byTooltip('Retirer de la liste').first);
    await t.pump(const Duration(milliseconds: 300));
    expect([for (final x in m.listes['Soirée']!) x.titre], ['Bravo']);
    expect(find.text('Alpha'), findsNothing);
    expect(f.ordres, isEmpty);
    await t.tap(find.byTooltip('Retirer de la liste'));
    await t.pump(const Duration(milliseconds: 300));
    expect(m.listes, isEmpty);
    await ferme(t);
  });

  testWidgets('réglages : apparence, accessibles pendant l’écoute', (t) async {
    f.e = hote(file: morceaux);
    await ouvre(t);
    await t.tap(find.byTooltip('Réglages'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    expect(find.text('Apparence'), findsOneWidget);
    expect(find.text('@Linki37_'), findsOneWidget);
    expect(find.text('Rejoindre par adresse'), findsNothing);
    await ferme(t);
  });

  for (final taille in const [Size(320, 560), Size(740, 340)]) {
    testWidgets('explication du début : trois écrans puis fini $taille', (t) async {
      t.view.physicalSize = taille;
      t.view.devicePixelRatio = 1;
      addTearDown(t.view.reset);
      var fini = false;
      await t.pumpWidget(MaterialApp(home: Presentation(() => fini = true)));
      for (var i = 0; i < 2; i++) {
        await t.tap(find.text('Suivant'));
        await t.pumpAndSettle();
      }
      expect(t.takeException(), isNull);
      await t.tap(find.text('C’est parti'));
      expect(fini, isTrue);
    });
  }

  testWidgets('accueil : liste les écoutes et rejoint celle qu’on touche', (t) async {
    f.e['groupes'] = [{'nom': 'Chez Léa', 'hote': 'Léa', 'ip': '192.168.1.9', 'port': 7895, 'nb': 2, 'titre': ''}];
    await ouvre(t);
    await t.tap(find.text('Chez Léa'));
    expect(f.ordres, ['rejoint 192.168.1.9 7895']);
    await t.tap(find.text('Lancer une écoute'));
    expect(f.ordres.last, 'cree Chez Salon');
    await ferme(t);
  });

  testWidgets('hôte : lecture, pause, choix d’un titre', (t) async {
    f.e = hote(file: morceaux, appareils: [appareil('Redmi')]);
    await ouvre(t);
    await t.tap(find.byTooltip('Lecture'));
    expect(f.ordres.last, 'lecture 1');
    f.e = hote(file: morceaux, appareils: [appareil('Redmi')], lecture: true);
    await t.pump(const Duration(milliseconds: 300));
    expect(find.byTooltip('Pause'), findsOneWidget);
    expect(find.text('2 appareils ensemble'), findsOneWidget);
    await onglet(t, 'File');
    await t.tap(find.text('Morceau 2'));
    expect(f.ordres.last, 'joue 2');
    await ferme(t);
  });

  testWidgets('invité avec le contrôle : mêmes commandes que l’hôte', (t) async {
    f.e = {...hote(file: morceaux), 'role': 'invite', 'hote': 'Léa', 'connecte': true, 'nb': 2, 'recu': 100, 'vol_local': 1.0, 'tous': true};
    await ouvre(t, taille: const Size(390, 1500));
    await t.tap(find.byTooltip('Lecture'));
    expect(f.ordres.last, 'lecture 1');
    await onglet(t, 'File');
    await t.tap(find.text('Morceau 2'));
    expect(f.ordres.last, 'joue 2');
    f.e = {...f.e, 'tous': false};
    await t.pump(const Duration(milliseconds: 300));
    await onglet(t, 'Lecture');
    expect(find.byTooltip('Suivant'), findsNothing);
    expect(find.text('Proposer un morceau'), findsOneWidget);
    await ferme(t);
  });

  testWidgets('écoute privée : demande le code', (t) async {
    f.e['groupes'] = [{'nom': 'Chez Léa', 'hote': 'Léa', 'ip': '192.168.1.9', 'port': 7895, 'nb': 2, 'titre': '', 'prive': true}];
    await ouvre(t);
    await t.tap(find.text('Chez Léa'));
    await t.pump(const Duration(seconds: 1));
    expect(f.ordres, isEmpty);
    await t.enterText(find.byType(TextField), '4821');
    await t.tap(find.text('Entrer'));
    await t.pump(const Duration(seconds: 1));
    expect(f.ordres, ['rejoint 192.168.1.9 7895 4821']);
    await ferme(t);
  });

  testWidgets('hôte : propositions, mélange, départ en passant la main', (t) async {
    f.e = {...hote(file: morceaux, appareils: [appareil('Redmi')]), 'propositions': [{'cle': 7, 'qui': 'Léa', 'titre': 'Sa chanson', 'accepte': false}]};
    await ouvre(t, taille: const Size(390, 1500));
    await onglet(t, 'File');
    expect(find.text('Proposé par Léa'), findsOneWidget);
    await t.tap(find.byTooltip('Accepter'));
    expect(f.ordres.last, 'accepte 7');
    await t.tap(find.byTooltip('Mélanger la suite'));
    expect(f.ordres.last, 'melange');
    await t.tap(find.text('Arrêter'));
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Passer la main à Redmi'));
    await t.pump(const Duration(seconds: 1));
    expect(f.ordres.last, 'passe Redmi 1');
    await ferme(t);
  });

  testWidgets('récents et listes : gardés, et rejouables', (t) async {
    SharedPreferences.setMockInitialValues({});
    f.e = hote();
    await ouvre(t);
    await m.ajoute(const [Titre('/a.mp3', 'Alpha'), Titre('/b.mp3', 'Bravo')]);
    m.gardeListe('Soirée', const [Titre('/a.mp3', 'Alpha'), Titre('/b.mp3', 'Bravo')]);
    expect(f.ordres, ['ajoute /a.mp3\tAlpha', 'ajoute /b.mp3\tBravo']);
    f.ordres.clear();
    await t.tap(find.text('Choisir des morceaux'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Soirée'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    await t.ensureVisible(find.text('Tout ajouter'));
    await t.pump(const Duration(milliseconds: 300));
    await t.tap(find.text('Tout ajouter'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    expect(f.ordres, ['ajoute /a.mp3\tAlpha', 'ajoute /b.mp3\tBravo']);
    f.e = {'role': 'invite', 'groupe': 'G', 'hote': 'Léa', 'connecte': true, 'titre': '', 'nb': 2, 'vol_local': 1.0};
    await t.pump(const Duration(milliseconds: 300));
    await m.ajoute(const [Titre('/a.mp3', 'Alpha')]);
    expect(f.ordres.last, 'propose /a.mp3\tAlpha');
    await ferme(t);
  });

  testWidgets('une feuille ouverte se ferme quand l’écoute s’arrête', (t) async {
    f.e = hote(file: morceaux, appareils: [appareil('Redmi')]);
    await ouvre(t);
    await t.tap(find.text('2 appareils ensemble'));
    await t.pump(const Duration(seconds: 1));
    await t.tap(find.text('Redmi'));
    await t.pump();
    await t.pump(const Duration(seconds: 1));
    expect(find.text('Lui passer la main'), findsOneWidget);
    f.e = {'role': 'cherche', 'nom': 'Salon', 'groupes': []};
    await t.pump(const Duration(milliseconds: 300));
    await t.pump(const Duration(seconds: 1));
    expect(find.text('Lui passer la main'), findsNothing);
    expect(find.text('Lancer une écoute'), findsOneWidget);
    await ferme(t);
  });

  for (final (nom, taille, texte) in [('petit téléphone', const Size(320, 560), 1.0), ('gros texte', const Size(360, 720), 1.6), ('paysage', const Size(740, 340), 1.0), ('ordinateur', const Size(1200, 760), 1.0)]) {
    testWidgets('rien ne déborde : $nom', (t) async {
      final a = [appareil('Un nom d’appareil beaucoup trop long pour tenir ici'), appareil('B', absent: true), appareil('C', etat: 1, recu: 40)];
      for (final e in [hote(), hote(file: morceaux, appareils: a, lecture: true), {'role': 'invite', 'groupe': 'Chez Léa', 'hote': 'Léa', 'connecte': true, 'titre': 'Titre', 'duree': 100.0, 'position': 3.0, 'nb': 3, 'recu': 40, 'vol_local': 1.0, 'etat': 1}, {'role': 'cherche', 'nom': 'Salon', 'groupes': []}]) {
        f.e = Map<String, dynamic>.from(e);
        await ouvre(t, taille: taille, texte: texte);
        for (final o in find.byType(NavigationBar).evaluate().isEmpty ? [''] : ['File', 'Appareils', 'Lecture']) {
          if (o.isNotEmpty) { t.widget<NavigationBar>(find.byType(NavigationBar)).onDestinationSelected!(const ['Lecture', 'File', 'Appareils'].indexOf(o)); await t.pump(); }
          if (find.byType(Scrollable).evaluate().isNotEmpty) await t.drag(find.byType(Scrollable).first, const Offset(0, -500), warnIfMissed: false);
          await t.pump();
          expect(t.takeException(), isNull, reason: o);
        }
        await ferme(t);
      }
    });
  }
}
