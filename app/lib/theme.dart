import 'package:flutter/material.dart';

// Noir et blanc. Une seule couleur, la menthe : elle dit « synchronisé » et « en cours ».
ThemeData theme(Brightness b) {
  final n = b == Brightness.dark;
  final fond = n ? const Color(0xFF0F1214) : Colors.white, carte = n ? const Color(0xFF1A1E21) : const Color(0xFFF3F5F5), creux = n ? const Color(0xFF2B3135) : const Color(0xFFDFE4E5);
  final encre = n ? const Color(0xFFF4F6F6) : const Color(0xFF111517), doux = n ? const Color(0xFF9AA4A9) : const Color(0xFF59646A), menthe = n ? const Color(0xFF7FE0C3) : const Color(0xFF0B7560);
  final c = ColorScheme(
    brightness: b,
    primary: encre, onPrimary: fond,
    secondary: menthe, onSecondary: fond, secondaryContainer: carte, onSecondaryContainer: encre,
    error: n ? const Color(0xFFFFB0A3) : const Color(0xFFA32A1A), onError: fond,
    surface: fond, onSurface: encre, onSurfaceVariant: doux,
    surfaceContainerLowest: fond, surfaceContainerLow: carte, surfaceContainer: carte, surfaceContainerHigh: carte, surfaceContainerHighest: creux,
    outline: doux, outlineVariant: creux,
  );
  final t = ThemeData(colorScheme: c, fontFamily: 'Figtree', scaffoldBackgroundColor: fond);
  TextStyle g(double s, FontWeight w) => TextStyle(fontFamily: 'Figtree', fontSize: s, height: 1.2, letterSpacing: -s / 100, color: encre, fontWeight: w);
  const texte = TextStyle(fontFamily: 'Figtree', fontSize: 16, fontWeight: FontWeight.w600);
  return t.copyWith(
    textTheme: t.textTheme.copyWith(displaySmall: g(34, FontWeight.w700), headlineMedium: g(26, FontWeight.w700), titleLarge: g(22, FontWeight.w700), titleMedium: g(17, FontWeight.w600)),
    appBarTheme: AppBarTheme(backgroundColor: fond, surfaceTintColor: Colors.transparent, scrolledUnderElevation: 0, titleTextStyle: g(17, FontWeight.w600), centerTitle: false, titleSpacing: 24),
    filledButtonTheme: FilledButtonThemeData(style: FilledButton.styleFrom(minimumSize: const Size(64, 56), shape: const StadiumBorder(), textStyle: texte)),
    outlinedButtonTheme: OutlinedButtonThemeData(style: OutlinedButton.styleFrom(minimumSize: const Size(64, 56), shape: const StadiumBorder(), side: BorderSide(color: creux), textStyle: texte)),
    textButtonTheme: TextButtonThemeData(style: TextButton.styleFrom(foregroundColor: doux, minimumSize: const Size(48, 48), textStyle: texte.copyWith(fontSize: 15))),
    bottomSheetTheme: BottomSheetThemeData(backgroundColor: n ? const Color(0xFF15191B) : Colors.white, surfaceTintColor: Colors.transparent, showDragHandle: true, dragHandleColor: creux),
    dialogTheme: DialogThemeData(backgroundColor: n ? carte : Colors.white, surfaceTintColor: Colors.transparent, titleTextStyle: g(20, FontWeight.w700)),
    snackBarTheme: SnackBarThemeData(behavior: SnackBarBehavior.floating, backgroundColor: encre, actionTextColor: n ? const Color(0xFF0B7560) : const Color(0xFF7FE0C3), shape: const StadiumBorder(), contentTextStyle: TextStyle(fontFamily: 'Figtree', fontSize: 15, color: fond)),
    sliderTheme: SliderThemeData(trackHeight: 4, inactiveTrackColor: creux, thumbShape: const RoundSliderThumbShape(enabledThumbRadius: 7, elevation: 0, pressedElevation: 0), overlayShape: const RoundSliderOverlayShape(overlayRadius: 20)),
    navigationBarTheme: NavigationBarThemeData(
      height: 68, backgroundColor: fond, surfaceTintColor: Colors.transparent, indicatorColor: Colors.transparent, elevation: 0,
      iconTheme: WidgetStateProperty.resolveWith((s) => IconThemeData(size: 26, color: s.contains(WidgetState.selected) ? encre : doux)),
      labelTextStyle: WidgetStateProperty.resolveWith((s) => TextStyle(fontFamily: 'Figtree', fontSize: 13, fontWeight: FontWeight.w600, color: s.contains(WidgetState.selected) ? encre : doux)),
    ),
    segmentedButtonTheme: SegmentedButtonThemeData(style: SegmentedButton.styleFrom(selectedBackgroundColor: creux, selectedForegroundColor: encre, foregroundColor: doux, side: BorderSide(color: creux))),
    inputDecorationTheme: InputDecorationTheme(filled: true, fillColor: n ? creux : carte, border: const OutlineInputBorder(borderSide: BorderSide.none, borderRadius: BorderRadius.all(Radius.circular(16)))),
  );
}

String minutes(double s) {
  final t = s.isFinite && s > 0 ? s.floor() : 0;
  return '${t ~/ 60}:${(t % 60).toString().padLeft(2, '0')}';
}

/// Feuille qui monte du bas, avec les marges de l'appli.
Future<void> feuille(BuildContext context, Widget Function(BuildContext) f) => showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      useSafeArea: true,
      builder: (c) => SafeArea(child: SingleChildScrollView(padding: const EdgeInsets.fromLTRB(24, 0, 24, 24), child: f(c))),
    );
