// Lien avec le moteur natif : on lui donne des ordres texte, il rend son état en JSON 4 fois par seconde.
import 'dart:async';
import 'dart:convert';
import 'dart:ffi';
import 'dart:io';
import 'dart:math';

import 'package:ffi/ffi.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart' show ThemeMode;
import 'package:flutter/services.dart';
import 'package:path_provider/path_provider.dart';
import 'package:shared_preferences/shared_preferences.dart';

typedef _Texte = Pointer<Utf8> Function();
typedef _Ordre = Pointer<Utf8> Function(Pointer<Utf8>);
typedef _OuvreC = Void Function(Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>, Double);
typedef _Ouvre = void Function(Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>, double);

/// Ce dont l'interface a besoin ; remplacé par un faux dans les tests.
abstract class Natif {
  void ouvre(String id, String nom, String cache, double retard);
  String ordre(String o);
  String etat();
}

class NatifReel implements Natif {
  final _lib = DynamicLibrary.open(Platform.isWindows ? 'musync.dll' : 'libmusync.so');
  late final _ouvre = _lib.lookupFunction<_OuvreC, _Ouvre>('ms_ouvre');
  late final _ordre = _lib.lookupFunction<_Ordre, _Ordre>('ms_ordre');
  late final _etat = _lib.lookupFunction<_Texte, _Texte>('ms_etat');
  static String _lit(Pointer<Utf8> p) => utf8.decode(p.cast<Uint8>().asTypedList(p.length), allowMalformed: true);
  @override
  void ouvre(String id, String nom, String cache, double retard) => using((a) =>
      _ouvre(id.toNativeUtf8(allocator: a), nom.toNativeUtf8(allocator: a), cache.toNativeUtf8(allocator: a), retard));
  @override
  String ordre(String o) => using((a) => _lit(_ordre(o.toNativeUtf8(allocator: a))));
  @override
  String etat() => _lit(_etat());
}

class Groupe {
  Groupe(Map j) : nom = j['nom'], hote = j['hote'], ip = j['ip'], port = j['port'], nb = j['nb'], titre = j['titre'], prive = j['prive'] == true;
  final String nom, hote, ip, titre;
  final int port, nb;
  final bool prive;
}

/// Un fichier connu de cet appareil : récents, listes, musique du téléphone.
class Titre {
  const Titre(this.chemin, this.titre, {this.dossier = '', this.duree = 0});
  Titre.lu(Map j) : this(j['chemin'], j['titre'], dossier: j['dossier'] ?? '', duree: (j['duree'] as num? ?? 0).toDouble());
  final String chemin, titre, dossier;
  final double duree;
  Map<String, String> get json => {'chemin': chemin, 'titre': titre};
}

class Proposition {
  Proposition(Map j) : cle = j['cle'], qui = j['qui'], titre = j['titre'], accepte = j['accepte'];
  final int cle;
  final String qui, titre;
  final bool accepte;
}

class Morceau {
  Morceau(Map j) : cle = j['cle'], titre = j['titre'], chemin = j['chemin'], duree = (j['duree'] as num).toDouble();
  final int cle;
  final String titre, chemin;
  final double duree;
}

class Appareil {
  Appareil(Map j)
      : id = j['id'], nom = j['nom'], absent = j['absent'], releve = j['releve'] == true, calibre = j['calibre'], etat = j['etat'], recu = j['recu'], voie = j['voie'] ?? 0,
        ecart = (j['ecart'] as num).toDouble(), retard = (j['retard'] as num).toDouble(), volume = (j['volume'] as num).toDouble();
  final String id, nom;
  final bool absent, calibre, releve;
  final int etat, recu, voie;
  final double ecart, retard, volume;
}

/// Retards déjà mesurés au micro pour ces modèles, le temps que chacun fasse son propre réglage.
const retardsConnus = {'CLK-NX1': 46.2, '25028RN03Y': 24.95};

class Moteur extends ChangeNotifier {
  Moteur(this._n);
  final Natif _n;
  static const _sys = MethodChannel('musync/systeme');
  final messages = StreamController<String>.broadcast();
  Map<String, dynamic> _e = const {};
  String _brut = '';
  int _vus = 0;
  Timer? _tic;
  SharedPreferences? _prefs;
  bool pret = false, _auto = false;
  Directory? _ajouts;

  Future<void> demarre({bool auto = false}) async {
    _auto = auto;
    final p = _prefs = await SharedPreferences.getInstance();
    var nom = p.getString('nom'), modele = '';
    if (Platform.isAndroid) {
      final a = await _sys.invokeMapMethod<String, String>('appareil');
      nom ??= a?['nom'];
      modele = a?['modele'] ?? '';
    }
    nom ??= Platform.localHostname;
    final id = p.getString('id') ?? List.generate(12, (_) => 'abcdefghjkmnpqrstuvwxyz23456789'[Random.secure().nextInt(31)]).join();
    await p.setString('id', id);
    _lisListes();
    final cache = Directory('${(await getApplicationCacheDirectory()).path}/morceaux');
    final gardes = {for (final t in recents) t.chemin, for (final l in listes.values) for (final t in l) t.chemin};
    await _allege(cache, gardes);
    _n.ouvre(id, nom, cache.path, p.getDouble('retard') ?? retardsConnus[modele] ?? 0);
    final v = p.getDouble('vol_local');
    if (v != null) _n.ordre('vol_local $v');
    _ajouts = Directory('${(await getApplicationSupportDirectory()).path}/ajouts');
    commence();
    if (role == 'repos') {
      final conv = Directory('${(await getApplicationCacheDirectory()).path}/convertis');
      if (await conv.exists()) await conv.delete(recursive: true).catchError((_) => conv);
      // Les copies qui ne sont plus ni récentes ni dans une liste ne servent plus.
      if (await _ajouts!.exists()) await for (final f in _ajouts!.list(recursive: true)) { if (f is File && !gardes.contains(f.path)) await f.delete().catchError((_) => f); }
      ordre('cherche');
    }
  }

  /// Lit l'état tout de suite puis régulièrement.
  void commence() {
    pret = true;
    _lit();
    _tic = Timer.periodic(const Duration(milliseconds: 250), (_) => _lit());
  }

  /// Android rend parfois un fichier sans chemin (Drive, téléchargements) : le moteur en a besoin d'un, on le copie.
  Future<String> importe(String nom, Stream<List<int>> octets) async {
    final d = await Directory('${_ajouts!.path}/${DateTime.now().microsecondsSinceEpoch}').create(recursive: true);
    final f = File('${d.path}/${nom.replaceAll(RegExp(r'[/\\]'), '_')}');
    await octets.pipe(f.openWrite());
    return f.path;
  }

  // Garde les 500 Mo de morceaux reçus les plus récents.
  static Future<void> _allege(Directory d, Set<String> gardes) async {
    if (!await d.exists()) return;
    final f = <(File, FileStat)>[await for (final x in d.list()) if (x is File) (x, await x.stat())];
    f.sort((a, b) => b.$2.modified.compareTo(a.$2.modified));
    var total = 0;
    for (final (x, s) in f) {
      total += s.size;
      if (total > 500 << 20 && !gardes.contains(x.path)) await x.delete().catchError((_) => x);
    }
  }

  void _lit() {
    final s = _n.etat();
    if (s == _brut) return;
    _brut = s;
    final avant = role;
    _e = jsonDecode(s) as Map<String, dynamic>;
    final n = _e['nmessage'] as int? ?? 0;
    if (n > _vus) messages.add(_e['message'] as String);
    _vus = n;
    if (enEcoute && avant != role && Platform.isAndroid) _sys.invokeMethod('ecoute');
    final r = _d('retard');
    if (_prefs != null && r != (_prefs!.getDouble('retard') ?? 0) && role == 'invite') _prefs!.setDouble('retard', r);
    notifyListeners();
    // Quitté depuis la notification : l'accueil doit se remettre à chercher.
    if (role == 'repos' && (avant == 'hote' || avant == 'invite')) return ordre('cherche');
    if (_auto && role == 'cherche' && groupes.isNotEmpty) {
      ordre('rejoint ${groupes.first.ip} ${groupes.first.port}');
    }
  }

  void ordre(String o) {
    if (o == 'quitte') _auto = false; // parti exprès : on ne le ramène pas
    final r = _n.ordre(o);
    if (r.isNotEmpty) messages.add(r);
    _lit();
  }

  double _d(String c) => (_e[c] as num?)?.toDouble() ?? 0;
  bool _b(String c) => _e[c] == true;
  String _s(String c) => _e[c] as String? ?? '';
  List<T> _l<T>(String c, T Function(Map) f) => [for (final x in _e[c] as List? ?? const []) f(x as Map)];

  String get role => _s('role').isEmpty ? 'repos' : _s('role');
  bool get estHote => role == 'hote';
  /// L'hôte a donné le contrôle à tout le monde.
  bool get tous => _b('tous');

  /// Cet appareil peut choisir la musique.
  bool get pilote => estHote || (tous && role == 'invite');
  bool get enEcoute => role == 'hote' || role == 'invite';
  String get groupe => _s('groupe');
  String get nom => _s('nom');
  String get hote => _s('hote');
  String get titre => _s('titre');
  String get adresses => _s('adresses');
  double get duree => _d('duree');
  double get position => _d('position');
  double get volume => _d('volume');
  double get volLocal => _d('vol_local');
  double get ecart => _d('ecart');
  int get voie => _e['voie'] as int? ?? 0;
  String get code => _s('code');
  bool get auto => _b('auto');
  String get passe => _s('passe');
  int get passePc => _e['passe_pc'] as int? ?? 0;
  int get enProposition => _e['propose'] as int? ?? 0;
  List<Proposition> get propositions => _l('propositions', Proposition.new);
  bool get lecture => _b('lecture');
  bool get attente => _b('attente');
  bool get boucle => _b('boucle');
  bool get calibrage => _b('calibrage');
  bool get connecte => _b('connecte');
  bool get perdu => _b('perdu');
  int get etat => _e['etat'] as int? ?? 0;
  int get recu => _e['recu'] as int? ?? 100;
  int get index => _e['index'] as int? ?? -1;
  int get nb => estHote ? appareils.where((a) => !a.absent).length + 1 : _e['nb'] as int? ?? 1;
  List<Groupe> get groupes => _l('groupes', Groupe.new);
  List<Morceau> get file => _l('file', Morceau.new);
  List<Appareil> get appareils => _l('appareils', Appareil.new);

  /// Fichier du morceau en cours sur cet appareil : on y lit la pochette et l'artiste.
  String get fichier => estHote ? (index >= 0 && index < file.length ? origine(file[index].chemin) : '') : _s('fichier');

  // ---- musique de cet appareil ----
  List<Titre> recents = [];
  Map<String, List<Titre>> listes = {};

  void _lisListes() {
    List<Titre> t(Object? l) => [for (final x in l as List) Titre.lu(x as Map)];
    try {
      recents = t(jsonDecode(_prefs?.getString('recents') ?? '[]'));
      listes = (jsonDecode(_prefs?.getString('listes') ?? '{}') as Map).map((k, v) => MapEntry(k as String, t(v)));
    } catch (_) {
      recents = [];
      listes = {};
    }
  }

  void _ecrisListes() {
    _prefs?.setString('recents', jsonEncode([for (final t in recents) t.json]));
    _prefs?.setString('listes', jsonEncode(listes.map((k, v) => MapEntry(k, [for (final t in v) t.json]))));
    notifyListeners();
  }

  /// Formats que le moteur lit partout, et ceux qu'on convertit d'abord ici.
  static const lus = ['mp3', 'flac', 'wav', 'ogg'], convertis = ['m4a', 'aac', 'opus'];

  /// Fichier converti -> original : pour la pochette, les listes et les récents.
  final _origines = <String, String>{};
  String origine(String chemin) => _origines[chemin] ?? chemin;

  Future<String?> _lisible(String chemin) async {
    if (!convertis.contains(chemin.split('.').last.toLowerCase())) return chemin;
    final s = await File(chemin).stat();
    final d = await Directory('${(await getApplicationCacheDirectory()).path}/convertis').create(recursive: true);
    final but = '${d.path}/${Object.hash(chemin, s.size, s.modified).toUnsigned(32).toRadixString(16)}.wav';
    _origines[but] = chemin;
    if (await File(but).exists()) return but;
    if (Platform.isAndroid) return await _sys.invokeMethod<String>('convertit', {'de': chemin, 'vers': but}) == null ? but : null;
    try {
      final r = await Process.run('ffmpeg', ['-loglevel', 'error', '-y', '-i', chemin, '-vn', '-c:a', 'pcm_s16le', '-ar', '48000', '-ac', '2', '-fs', '99000000', but]);
      return r.exitCode == 0 ? but : null;
    } on ProcessException {
      return null;
    }
  }

  /// Hôte : dans la file. Invité : proposé à l'hôte.
  Future<void> ajoute(List<Titre> l) async {
    for (final t in l) {
      final c = await _lisible(t.chemin).catchError((_) => null);
      if (c == null) {
        messages.add(Platform.isAndroid || Platform.isLinux && !await File(t.chemin).exists() ? '${t.titre} : illisible ou trop long' : '${t.titre} : ce format demande ffmpeg sur cet ordinateur');
        continue;
      }
      if (!enEcoute) return;
      ordre('${estHote ? 'ajoute' : 'propose'} $c\t${t.titre.replaceAll(RegExp(r'[\t\n]'), ' ')}');
    }
    final neufs = {for (final t in l) t.chemin};
    recents = [...l.take(30), for (final t in recents) if (!neufs.contains(t.chemin)) t].take(30).toList();
    _ecrisListes();
  }

  void gardeListe(String nom, List<Titre> l) {
    listes = {...listes, nom: l};
    _ecrisListes();
  }

  /// Retire un seul morceau d'une liste gardée ; la dernière ligne partie, la liste disparaît.
  void retireDeListe(String nom, int i) {
    final l = listes[nom];
    if (l == null || i < 0 || i >= l.length) return;
    if (l.length == 1) return oublieListe(nom);
    gardeListe(nom, [...l]..removeAt(i));
  }

  void oublieListe(String nom) {
    listes = {...listes}..remove(nom);
    _ecrisListes();
  }

  /// L'accès a déjà été donné : on peut montrer sa musique tout de suite.
  bool get musiqueConnue => Platform.isAndroid && _prefs?.getBool('musique') == true;

  /// Toute la musique du téléphone, ou nul si l'accès est refusé.
  Future<List<Titre>?> musique() async {
    final l = await _sys.invokeListMethod<Map>('musique');
    _prefs?.setBool('musique', l != null);
    return l == null ? null : [for (final x in l) Titre.lu(x)];
  }

  /// Premier lancement : l'explication n'a pas encore été vue.
  bool get nouveau => !_auto && _prefs != null && _prefs!.getBool('presente') != true;
  void presente() {
    _prefs?.setBool('presente', true);
    notifyListeners();
  }

  ThemeMode get apparence => ThemeMode.values.asNameMap()[_prefs?.getString('apparence')] ?? ThemeMode.system;
  void regleApparence(ThemeMode a) {
    _prefs?.setString('apparence', a.name);
    notifyListeners();
  }

  void renomme(String n) {
    _prefs?.setString('nom', n);
    ordre('nom $n');
  }

  void regleVolLocal(double v) {
    _prefs?.setDouble('vol_local', v);
    ordre('vol_local ${v.toStringAsFixed(3)}');
  }

  /// Chemin de l'appli installée sur ce téléphone.
  Future<String> apk() async => (await _sys.invokeMethod<String>('apk'))!;

  Future<bool> micro() async => !Platform.isAndroid || await _sys.invokeMethod<bool>('micro') == true;

  @override
  void dispose() {
    _tic?.cancel();
    messages.close();
    super.dispose();
  }
}
