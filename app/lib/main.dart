import 'dart:async';

import 'package:flutter/material.dart';

import 'accueil.dart';
import 'ecoute.dart';
import 'moteur.dart';
import 'presentation.dart';
import 'theme.dart';

/// `--rejoint` : entre dans la première écoute trouvée, pour un PC qui sert d'enceinte.
void main(List<String> args) {
  WidgetsFlutterBinding.ensureInitialized();
  final m = Moteur(NatifReel());
  runApp(Musync(m));
  m.demarre(auto: args.contains('--rejoint'));
}

class Musync extends StatefulWidget {
  const Musync(this.moteur, {super.key});
  final Moteur moteur;
  @override
  State<Musync> createState() => _MusyncState();
}

class _MusyncState extends State<Musync> {
  final _barre = GlobalKey<ScaffoldMessengerState>();
  final _nav = GlobalKey<NavigatorState>();
  late final StreamSubscription _sub;
  final _clair = theme(Brightness.light), _sombre = theme(Brightness.dark);
  var _enEcoute = false;

  @override
  void initState() {
    super.initState();
    _sub = widget.moteur.messages.stream.listen((s) => _barre.currentState
      ?..hideCurrentSnackBar()
      ..showSnackBar(SnackBar(content: Text(s))));
    widget.moteur.addListener(_change);
  }

  // Écoute finie pendant qu'une feuille est ouverte : on la referme.
  void _change() {
    if (_enEcoute && !widget.moteur.enEcoute) _nav.currentState?.popUntil((r) => r.isFirst);
    _enEcoute = widget.moteur.enEcoute;
  }

  @override
  void dispose() {
    widget.moteur.removeListener(_change);
    _sub.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => ListenableBuilder(
        listenable: widget.moteur,
        builder: (_, _) => MaterialApp(
          title: 'Musync',
          debugShowCheckedModeBanner: false,
          scaffoldMessengerKey: _barre,
          navigatorKey: _nav,
          theme: _clair,
          darkTheme: _sombre,
          themeMode: widget.moteur.apparence,
          home: !widget.moteur.pret
              ? const Scaffold()
              : widget.moteur.enEcoute
                  ? Ecoute(widget.moteur)
                  : widget.moteur.nouveau
                      ? Presentation(widget.moteur.presente)
                      : Accueil(widget.moteur),
        ),
      );
}
