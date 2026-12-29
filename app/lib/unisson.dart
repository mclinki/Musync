import 'package:flutter/material.dart';

/// Un trait par appareil, placé selon son écart réel. Accordés, ils ne font plus qu'une ligne.
class Unisson extends StatelessWidget {
  const Unisson(this.ecarts, {super.key});

  /// Écart de chaque appareil en ms ; nul tant qu'il n'est pas calé.
  final List<double?> ecarts;

  @override
  Widget build(BuildContext context) {
    final c = Theme.of(context).colorScheme, calme = MediaQuery.disableAnimationsOf(context);
    return ExcludeSemantics(
      child: SizedBox(
        height: 48,
        child: LayoutBuilder(
          builder: (_, b) => Stack(children: [
            Positioned.fill(child: Center(child: Container(height: 1, color: c.outlineVariant))),
            for (final (i, e) in ecarts.indexed)
              AnimatedPositioned(
                duration: Duration(milliseconds: calme ? 0 : 600),
                curve: Curves.easeOutCubic,
                // Pas calé : dispersé sur la ligne. Calé : 1 ms d'écart = 4 points.
                left: b.maxWidth * (e == null ? (i + 1) / (ecarts.length + 1) : 0.5) + (e ?? 0).clamp(-30, 30) * 4 - 1.5,
                top: 0,
                bottom: 0,
                child: Center(child: Container(width: 4, height: e == null ? 14 : 48, decoration: BoxDecoration(color: e == null ? c.outline : c.secondary, borderRadius: BorderRadius.circular(2)))),
              ),
          ]),
        ),
      ),
    );
  }
}
