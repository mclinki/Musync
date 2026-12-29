import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:musync2/moteur.dart';
import 'package:musync2/partage.dart';
import 'package:musync2/theme.dart';

import 'widget_test.dart' show Faux;

void main() {
  test('donne l’APK entier, et rien d’autre', () async {
    HttpOverrides.global = null; // le banc de test bloque le réseau par défaut
    final d = await Directory.systemTemp.createTemp('musync'), f = File('${d.path}/a.apk');
    await f.writeAsBytes(List.generate(3000000, (i) => i % 251));
    final s = await Serveur.ouvre(f.path, port: 0), c = HttpClient();
    Future<HttpClientResponse> va(String p) async => (await c.get('127.0.0.1', s.port, p)).close();
    final r = await va('/musync.apk'), o = await r.fold(<int>[], (a, b) => a..addAll(b));
    expect(o, await f.readAsBytes());
    expect(r.headers.contentType?.mimeType, 'application/vnd.android.package-archive');
    expect((await va('/../../etc/passwd')).statusCode, 404);
    expect((await va('/')).statusCode, 404);
    expect(s.etat.value, (enCours: 0, finis: 1));
    c.close(force: true);
    await s.ferme();
    await d.delete(recursive: true);
  });

  Future<bool> repond(WidgetTester t) async => (await t.runAsync(() => Socket.connect('127.0.0.1', 7896).then((s) { s.destroy(); return true; }).catchError((_) => false)))!;

  for (final (ips, nb) in [('', 0), ('192.168.1.5', 1), ('192.168.1.5 · 192.168.43.1', 2)]) {
    testWidgets('interrupteur, avec $nb réseau', (t) async {
      t.view.physicalSize = const Size(320, 900);
      t.view.devicePixelRatio = 1;
      addTearDown(t.view.reset);
      t.binding.defaultBinaryMessenger.setMockMethodCallHandler(const MethodChannel('musync/systeme'), (_) async => 'rien.apk');
      final m = Moteur(Faux()..e = {'role': 'cherche', 'nom': 'S', 'adresses': ips, 'groupes': []})..commence();
      Future<void> attends() async { await t.runAsync(() => Future.delayed(const Duration(milliseconds: 80))); await t.pump(); await t.pump(const Duration(milliseconds: 300)); }
      Future<void> bascule() async { await t.tap(find.byType(Switch)); await t.pump(); await attends(); }
      await t.pumpWidget(MaterialApp(theme: theme(Brightness.dark), home: Scaffold(body: SingleChildScrollView(child: Partage(m)))));
      expect(find.byType(CodeQr), findsNothing);
      expect(await repond(t), isFalse, reason: 'rien ne doit être partagé avant d’allumer');
      await bascule();
      expect(await repond(t), isTrue);
      expect(find.byType(CodeQr), nb == 0 ? findsNothing : findsOneWidget);
      final autre = find.textContaining('l’autre réseau');
      expect(autre, nb == 2 ? findsOneWidget : findsNothing);
      if (nb == 2) {
        await t.tap(autre);
        await t.pump();
        expect(find.textContaining('192.168.43.1'), findsOneWidget);
      }
      await bascule();
      expect(find.byType(CodeQr), findsNothing);
      expect(await repond(t), isFalse);
      await bascule();
      expect(await repond(t), isTrue);
      if (nb == 1) {
        t.binding.handleAppLifecycleStateChanged(AppLifecycleState.inactive);
        t.binding.handleAppLifecycleStateChanged(AppLifecycleState.hidden);
        await attends();
        expect(await repond(t), isFalse, reason: 'quitter l’appli coupe le partage');
        t.binding.handleAppLifecycleStateChanged(AppLifecycleState.inactive);
        t.binding.handleAppLifecycleStateChanged(AppLifecycleState.resumed);
        await attends();
      }
      await t.pumpWidget(const SizedBox());
      await attends();
      expect(await repond(t), isFalse, reason: 'fermer la feuille coupe le partage');
      m.dispose();
    });
  }
}
