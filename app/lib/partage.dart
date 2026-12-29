import 'dart:async';
import 'dart:io';

import 'package:flutter/material.dart';
import 'package:qr/qr.dart';

import 'moteur.dart';

/// Donne l'APK aux téléphones du même réseau, sans internet. N'existe que tant que l'interrupteur est allumé.
class Serveur {
  Serveur._(this._http, this._apk) {
    _http.listen(_sert, onError: (_) {});
  }
  final HttpServer _http;
  final File _apk;

  /// Téléchargements en cours, et terminés.
  final etat = ValueNotifier((enCours: 0, finis: 0));
  int get port => _http.port;

  static Future<Serveur> ouvre(String apk, {int port = 7896}) async {
    final h = await HttpServer.bind(InternetAddress.anyIPv4, port).catchError((_) => HttpServer.bind(InternetAddress.anyIPv4, 0));
    return Serveur._(h, File(apk));
  }

  Future<void> _sert(HttpRequest q) async {
    final r = q.response;
    var compte = false, fini = false;
    try {
      if (q.uri.path != '/musync.apk' || (q.method != 'GET' && q.method != 'HEAD')) {
        r.statusCode = HttpStatus.notFound;
        return;
      }
      r.headers
        ..set(HttpHeaders.contentTypeHeader, 'application/vnd.android.package-archive')
        ..set('Content-Disposition', 'attachment; filename="Musync.apk"');
      r.contentLength = await _apk.length();
      if (q.method == 'HEAD') return;
      compte = true;
      etat.value = (enCours: etat.value.enCours + 1, finis: etat.value.finis);
      await r.addStream(_apk.openRead());
      await r.close();
      fini = true;
    } catch (_) {
      // Téléchargement abandonné par l'autre téléphone : il lui suffit de scanner à nouveau.
    } finally {
      if (compte) etat.value = (enCours: etat.value.enCours - 1, finis: etat.value.finis + (fini ? 1 : 0));
      await r.close().catchError((_) {});
    }
  }

  /// N'accepte plus personne, mais laisse finir les téléchargements commencés.
  Future<void> ferme() => _http.close();
}

/// Ouvre la feuille du QR code. Android seulement : c'est le téléphone qui donne sa propre copie de l'appli.
Future<void> partage(BuildContext context, Moteur m) => showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      builder: (_) => SafeArea(child: SingleChildScrollView(padding: const EdgeInsets.fromLTRB(24, 0, 24, 24), child: Partage(m))),
    );

/// Rien n'est partagé avant d'allumer l'interrupteur. Fermer la feuille, quitter l'appli ou éteindre l'écran l'éteint.
class Partage extends StatefulWidget {
  const Partage(this.m, {super.key});
  final Moteur m;
  @override
  State<Partage> createState() => _PartageState();
}

class _PartageState extends State<Partage> {
  Serveur? _s;
  bool _voulu = false;
  int _choix = 0;
  late final _vie = AppLifecycleListener(onHide: () => _regle(false));

  @override
  void initState() {
    super.initState();
    _vie;
  }

  @override
  void dispose() {
    _vie.dispose();
    _voulu = false;
    _s?.ferme();
    super.dispose();
  }

  Future<void> _regle(bool on) async {
    if (on == _voulu) return;
    setState(() => _voulu = on);
    if (!on) {
      final s = _s;
      setState(() => _s = null);
      await s?.ferme();
      return;
    }
    try {
      final s = await Serveur.ouvre(await widget.m.apk());
      // Éteint, ou déjà rallumé, pendant l'ouverture : celui-ci ne sert plus.
      if (!mounted || !_voulu || _s != null) return await s.ferme();
      setState(() => _s = s);
    } catch (_) {
      if (mounted) setState(() => _voulu = false);
      widget.m.messages.add('Impossible de partager l’appli depuis ce téléphone');
    }
  }

  @override
  Widget build(BuildContext context) => ListenableBuilder(
        listenable: Listenable.merge([widget.m, _s?.etat]),
        builder: (context, _) {
          final t = Theme.of(context), doux = t.colorScheme.onSurfaceVariant, s = _s;
          final ips = widget.m.adresses.split(' · ').where((x) => x.isNotEmpty).toList(), e = s?.etat.value ?? (enCours: 0, finis: 0);
          final lien = ips.isEmpty || s == null ? '' : 'http://${ips[_choix % ips.length]}:${s.port}/musync.apk';
          return Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
            Text('Il n’a pas Musync ?', style: t.textTheme.titleLarge),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Partage par QR code'),
              subtitle: Text(_voulu ? 'Activé, s’éteint quand tu fermes cet écran' : 'Désactivé'),
              value: _voulu,
              onChanged: _regle,
            ),
            const SizedBox(height: 4),
            Text(
              _voulu && ips.isEmpty
                  ? 'Ce téléphone n’est sur aucun réseau. Active le WiFi ou le partage de connexion, le code apparaîtra ici.'
                  : 'L’autre téléphone n’a besoin ni de Musync ni d’internet. Il doit être sur le même WiFi que toi, ou sur ton partage de connexion, puis scanner le code avec son appareil photo.',
              style: TextStyle(color: doux, height: 1.4),
            ),
            if (lien.isNotEmpty) ...[
              const SizedBox(height: 20),
              Center(child: CodeQr(lien)),
              const SizedBox(height: 12),
              SelectableText(lien, textAlign: TextAlign.center, style: TextStyle(color: doux)),
              if (ips.length > 1) TextButton(onPressed: () => setState(() => _choix++), child: const Text('Le lien ne s’ouvre pas ? Essayer l’autre réseau')),
              const SizedBox(height: 12),
              Text(
                e.enCours > 0
                    ? 'Téléchargement en cours, garde cet écran ouvert…'
                    : e.finis > 0
                        ? 'Envoyé. Il reste à ouvrir le fichier sur l’autre téléphone et à accepter l’installation.'
                        : 'Android demandera d’autoriser l’installation depuis le navigateur : c’est normal, Musync ne vient pas du Play Store.',
                textAlign: TextAlign.center,
                style: TextStyle(height: 1.4, color: e.enCours + e.finis > 0 ? t.colorScheme.secondary : null),
              ),
            ],
          ]);
        },
      );
}

/// Toujours noir sur blanc, même en thème sombre : certains appareils photo ne lisent pas un code inversé.
class CodeQr extends StatelessWidget {
  const CodeQr(this.texte, {super.key});
  final String texte;
  @override
  Widget build(BuildContext context) => Semantics(
        label: 'QR code pour télécharger Musync',
        image: true,
        child: SizedBox.square(dimension: 240, child: CustomPaint(painter: _Points(texte))),
      );
}

class _Points extends CustomPainter {
  _Points(this.texte) : _image = QrImage(QrCode(payload: QrPayload.fromString(texte)));
  final String texte;
  final QrImage _image;
  @override
  void paint(Canvas c, Size s) {
    c.drawRRect(RRect.fromRectAndRadius(Offset.zero & s, const Radius.circular(14)), Paint()..color = Colors.white);
    final n = _image.moduleCount, u = s.width / (n + 8), noir = Paint()..color = Colors.black..isAntiAlias = false; // marge de 4 modules, exigée par la norme
    for (var y = 0; y < n; y++) {
      for (var x = 0; x < n; x++) {
        if (_image.isDark(y, x)) c.drawRect(Rect.fromLTWH((x + 4) * u, (y + 4) * u, u, u), noir);
      }
    }
  }

  @override
  bool shouldRepaint(_Points o) => o.texte != texte;
}
