import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:musync2/moteur.dart';

import 'widget_test.dart' show Faux, hote;

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  for (final x in ['m4a', 'opus']) {
    test('$x : converti en WAV avant d’être ajouté, l’original reste dans les récents', () async {
      final d = await Directory.systemTemp.createTemp('musync');
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger.setMockMethodCallHandler(const MethodChannel('plugins.flutter.io/path_provider'), (_) async => d.path);
      final f = '${d.path}/a é.$x', r = await Process.run('ffmpeg', ['-loglevel', 'error', '-f', 'lavfi', '-i', 'sine=440:duration=2', f]);
      if (r.exitCode != 0) return markTestSkipped('ffmpeg ne sait pas fabriquer ce format ici : ${r.stderr}');
      final faux = Faux()..e = hote(), m = Moteur(faux)..commence();
      await m.ajoute([Titre(f, 'La')]);
      final o = RegExp(r'^ajoute (.*\.wav)\tLa$').firstMatch(faux.ordres.single)!;
      expect(await File(o[1]!).length(), closeTo(2 * 48000 * 4, 20000));
      expect(m.origine(o[1]!), f);
      expect(m.recents.single.chemin, f);
      m.dispose();
      await d.delete(recursive: true);
    }, skip: !Platform.isLinux);
  }
}
