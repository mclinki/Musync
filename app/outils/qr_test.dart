// Image de la feuille de partage : flutter test outils/qr_test.dart --update-goldens
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:musync2/moteur.dart';
import 'package:musync2/partage.dart';
import 'package:musync2/theme.dart';
import '../test/widget_test.dart' show Faux;
import 'captures_test.dart' show police;

void main() => testWidgets('feuille de partage', (t) async {
      await t.runAsync(() async { await police('Figtree', 'polices/Figtree.ttf'); });
      t.view.physicalSize = const Size(390, 640); t.view.devicePixelRatio = 1; addTearDown(t.view.reset);
      t.binding.defaultBinaryMessenger.setMockMethodCallHandler(const MethodChannel('musync/systeme'), (_) async => Platform.environment['APK'] ?? 'rien');
      final m = Moteur(Faux()..e = {'role': 'cherche', 'nom': 'S', 'adresses': '192.168.1.20', 'groupes': []})..commence();
      await t.pumpWidget(MaterialApp(debugShowCheckedModeBanner: false, theme: theme(Brightness.dark), home: Scaffold(body: Padding(padding: const EdgeInsets.all(24), child: Partage(m)))));
      await t.tap(find.byType(Switch)); await t.pump();
      await t.runAsync(() => Future.delayed(const Duration(milliseconds: 200))); await t.pump(); await t.pump(const Duration(seconds: 1));
      await expectLater(find.byType(MaterialApp), matchesGoldenFile('captures/partage.png'));
      if (Platform.environment['APK'] != null) await t.runAsync(() async { final r = await Process.run('sh', ['-c', 'curl -s http://127.0.0.1:7896/musync.apk | sha256sum; sha256sum < "\$APK"']); debugPrint(r.stdout as String); });
      await t.pumpWidget(const SizedBox()); m.dispose();
    });
