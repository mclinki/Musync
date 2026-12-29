import 'package:flutter/material.dart';

/// Trois écrans, montrés au premier lancement, et à la demande depuis les réglages.
class Presentation extends StatefulWidget {
  const Presentation(this.fini, {super.key});
  final VoidCallback fini;
  @override
  State<Presentation> createState() => _PresentationState();
}

class _PresentationState extends State<Presentation> {
  static const _pages = [
    ('Tous tes téléphones,\nune seule enceinte', 'Musync joue la même musique, au même instant, sur chaque appareil.'),
    ('Le même WiFi,\nc’est tout', 'Pas de compte, pas d’internet. Sans WiFi, le partage de connexion d’un téléphone suffit.'),
    ('L’un lance,\nles autres rejoignent', 'Celui qui lance choisit la musique sur son appareil. Les autres touchent « Rejoindre » et peuvent proposer des morceaux.'),
  ];
  final _vue = PageController();
  var _i = 0;

  @override
  void dispose() {
    _vue.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context), c = t.colorScheme, fin = _i == _pages.length - 1, calme = MediaQuery.disableAnimationsOf(context);
    return Scaffold(
      body: SafeArea(
        child: Center(
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 480),
            child: Column(children: [
              Align(alignment: Alignment.centerRight, child: Padding(padding: const EdgeInsets.only(right: 12, top: 4), child: Visibility.maintain(visible: !fin, child: TextButton(onPressed: widget.fini, child: const Text('Passer'))))),
              Expanded(
                child: PageView(
                  controller: _vue,
                  onPageChanged: (i) => setState(() => _i = i),
                  children: [
                    for (final (i, (titre, texte)) in _pages.indexed)
                      LayoutBuilder(
                        builder: (_, b) => SingleChildScrollView(
                          padding: const EdgeInsets.symmetric(horizontal: 32),
                          child: ConstrainedBox(
                            constraints: BoxConstraints(minHeight: b.maxHeight),
                            child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                              if (b.maxHeight > 300) ...[ExcludeSemantics(child: SizedBox(width: 280, height: (b.maxHeight * 0.42).clamp(110, 240), child: CustomPaint(painter: _Dessin(i, c)))), const SizedBox(height: 40)],
                              Text(titre, textAlign: TextAlign.center, style: t.textTheme.headlineMedium),
                              const SizedBox(height: 14),
                              Text(texte, textAlign: TextAlign.center, style: TextStyle(fontSize: 17, height: 1.45, color: c.onSurfaceVariant)),
                            ]),
                          ),
                        ),
                      ),
                  ],
                ),
              ),
              Row(mainAxisAlignment: MainAxisAlignment.center, children: [
                for (var i = 0; i < _pages.length; i++) Container(width: 8, height: 8, margin: const EdgeInsets.all(5), decoration: BoxDecoration(shape: BoxShape.circle, color: i == _i ? c.onSurface : c.surfaceContainerHighest)),
              ]),
              Padding(
                padding: const EdgeInsets.fromLTRB(24, 16, 24, 20),
                child: SizedBox(
                  width: double.infinity,
                  child: FilledButton(
                    onPressed: fin ? widget.fini : () => calme ? _vue.jumpToPage(_i + 1) : _vue.nextPage(duration: const Duration(milliseconds: 280), curve: Curves.easeOutCubic),
                    child: Text(fin ? 'C’est parti' : 'Suivant'),
                  ),
                ),
              ),
            ]),
          ),
        ),
      ),
    );
  }
}

/// Des téléphones et des ondes : ensemble, reliés, puis un qui mène.
class _Dessin extends CustomPainter {
  _Dessin(this.page, this.c);
  final int page;
  final ColorScheme c;
  @override
  void paint(Canvas t, Size s) {
    final h = s.height * 0.62, l = h * 0.5, o = s.center(Offset.zero);
    void ondes(Offset p, double r, int n) {
      for (var i = 1; i <= n; i++) {
        t.drawCircle(p, r * i / n, Paint()..style = PaintingStyle.stroke..strokeWidth = 2..color = c.secondary.withValues(alpha: 0.7 - 0.55 * i / n));
      }
    }
    void tel(Offset p, double e, {bool plein = false}) {
      final r = RRect.fromRectAndRadius(Rect.fromCenter(center: p, width: l * e, height: h * e), Radius.circular(l * e * 0.18));
      t.drawRRect(r, Paint()..color = plein ? c.secondary : c.surface);
      t.drawRRect(r, Paint()..style = PaintingStyle.stroke..strokeWidth = 2.5..color = plein ? c.secondary : c.onSurface);
      final b = Paint()..color = plein ? c.onSecondary : c.secondary;
      for (final (i, v) in const [0.18, 0.34, 0.24].indexed) {
        t.drawRRect(RRect.fromRectAndRadius(Rect.fromCenter(center: p.translate((i - 1) * l * e * 0.2, 0), width: l * e * 0.09, height: h * e * v), const Radius.circular(4)), b);
      }
    }
    switch (page) {
      case 0:
        ondes(o, s.height * 0.5, 3);
        tel(o.translate(-l * 1.15, h * 0.08), 0.8);
        tel(o.translate(l * 1.15, h * 0.08), 0.8);
        tel(o, 1);
      case 1:
        final bas = Offset(o.dx, s.height * 0.38);
        for (final (i, r) in [0.12, 0.23, 0.34].indexed) {
          t.drawArc(Rect.fromCircle(center: bas, radius: s.height * r), -2.36, 1.57, false, Paint()..style = PaintingStyle.stroke..strokeCap = StrokeCap.round..strokeWidth = 6..color = c.secondary.withValues(alpha: 1 - i * 0.22));
        }
        t.drawCircle(bas, 6, Paint()..color = c.secondary);
        tel(Offset(o.dx - l * 1.2, s.height * 0.7), 0.85);
        tel(Offset(o.dx + l * 1.2, s.height * 0.7), 0.85);
      default:
        final a = o.translate(-l * 1.1, 0);
        for (final y in const [-0.42, 0.42]) {
          final b = o.translate(l * 1.25, h * y * 1.15);
          t.drawLine(a, b, Paint()..strokeWidth = 2..color = c.secondary.withValues(alpha: 0.5));
          tel(b, 0.62);
        }
        tel(a, 1, plein: true);
    }
  }

  @override
  bool shouldRepaint(_Dessin o) => o.page != page || o.c != c;
}
