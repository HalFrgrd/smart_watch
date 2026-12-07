import 'package:flutter/material.dart';

/// Material 3 Android System Settings theme tinted like a reflective MIP LCD
/// (LPM013M126A silver-sage ground, crisp carbon ink, and deep MIP cobalt).
class WatchTheme {
  static const bg = Color(0xFFEAEDE8);
  static const surface = Color(0xFFF7F9F6);
  static const surfaceSubtle = Color(0xFFE0E5DD);
  static const border = Color(0xFFCFD6CB);
  static const borderSubtle = Color(0xFFDFE4DC);
  static const gridLine = Color(0xFFD8DFD5);
  static const textPrimary = Color(0xFF161A16);
  static const textMuted = Color(0xFF4B534B);
  static const textDim = Color(0xFF555E55);
  static const plotBlue = Color(0xFF15578A);
  static const statusGreen = Color(0xFF1B6B38);
  static const accentAmber = Color(0xFF9A5B00);
  static const alertRed = Color(0xFFB42318);

  static const accentTint = Color(0xFFDCE7F0);
  static const statusGreenTint = Color(0xFFDCF0E2);
  static const accentAmberTint = Color(0xFFF6ECD4);
  static const alertRedTint = Color(0xFFF8E0DE);

  static const String displayFont = 'SpaceGrotesk';
  static const String bodyFont = 'IBMPlexSans';
  static const String monoFont = 'IBMPlexMono';

  static const List<FontFeature> tabular = [FontFeature.tabularFigures()];

  static TextStyle label({Color color = textMuted, double fontSize = 14}) {
    return TextStyle(
      fontFamily: bodyFont,
      fontSize: fontSize,
      fontWeight: FontWeight.w500,
      color: color,
      height: 1.3,
    );
  }

  static TextStyle sans({
    double fontSize = 16,
    FontWeight fontWeight = FontWeight.w500,
    Color color = textPrimary,
    double letterSpacing = 0.0,
  }) {
    return TextStyle(
      fontFamily: bodyFont,
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
      fontFeatures: tabular,
    );
  }

  static TextStyle monoHero({
    double fontSize = 40,
    Color color = textPrimary,
  }) {
    return TextStyle(
      fontFamily: displayFont,
      fontSize: fontSize,
      fontWeight: FontWeight.w600,
      letterSpacing: -1.0,
      color: color,
      fontFeatures: tabular,
      height: 1.08,
    );
  }

  static TextStyle monoValue({
    double fontSize = 16,
    FontWeight fontWeight = FontWeight.w600,
    Color color = textPrimary,
    double letterSpacing = -0.2,
  }) {
    return TextStyle(
      fontFamily: monoFont,
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
      fontFeatures: tabular,
      height: 1.25,
    );
  }

  static TextStyle monoMicro({
    double fontSize = 13,
    FontWeight fontWeight = FontWeight.w500,
    Color color = textMuted,
    double letterSpacing = 0.0,
    bool monospace = false,
  }) {
    return TextStyle(
      fontFamily: monospace ? monoFont : bodyFont,
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
      fontFeatures: tabular,
      height: 1.3,
    );
  }

  static ThemeData light() {
    final scheme = ColorScheme.fromSeed(
      seedColor: plotBlue,
      brightness: Brightness.light,
      primary: plotBlue,
      surface: surface,
      onSurface: textPrimary,
      onSurfaceVariant: textMuted,
      outline: border,
      outlineVariant: borderSubtle,
      surfaceContainerHighest: surfaceSubtle,
      error: alertRed,
    );

    return ThemeData(
      useMaterial3: true,
      brightness: Brightness.light,
      fontFamily: bodyFont,
      colorScheme: scheme,
      scaffoldBackgroundColor: bg,
      appBarTheme: const AppBarTheme(
        backgroundColor: bg,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        scrolledUnderElevation: 0,
        centerTitle: false,
        titleSpacing: 16,
        toolbarHeight: 58,
        titleTextStyle: TextStyle(
          fontFamily: displayFont,
          fontSize: 21,
          fontWeight: FontWeight.w600,
          letterSpacing: -0.3,
          color: textPrimary,
        ),
      ),
      cardTheme: CardThemeData(
        color: surface,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        margin: EdgeInsets.zero,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(16),
          side: const BorderSide(color: borderSubtle),
        ),
      ),
      chipTheme: ChipThemeData(
        backgroundColor: surface,
        selectedColor: accentTint,
        side: const BorderSide(color: border),
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(10),
        ),
        labelStyle: const TextStyle(
          fontFamily: bodyFont,
          fontSize: 13,
          fontWeight: FontWeight.w500,
          color: textPrimary,
        ),
      ),
      listTileTheme: const ListTileThemeData(
        contentPadding: EdgeInsets.symmetric(horizontal: 16, vertical: 2),
        titleTextStyle: TextStyle(
          fontFamily: bodyFont,
          fontSize: 15.5,
          fontWeight: FontWeight.w500,
          color: textPrimary,
        ),
        subtitleTextStyle: TextStyle(
          fontFamily: bodyFont,
          fontSize: 13,
          fontWeight: FontWeight.w400,
          color: textMuted,
        ),
        leadingAndTrailingTextStyle: TextStyle(
          fontFamily: monoFont,
          fontSize: 14,
          fontWeight: FontWeight.w600,
          color: textPrimary,
          fontFeatures: tabular,
        ),
      ),
      navigationBarTheme: NavigationBarThemeData(
        backgroundColor: surface,
        surfaceTintColor: Colors.transparent,
        indicatorColor: accentTint,
        height: 66,
        labelTextStyle: WidgetStateProperty.resolveWith((states) {
          final sel = states.contains(WidgetState.selected);
          return TextStyle(
            fontFamily: bodyFont,
            fontSize: 12.5,
            fontWeight: sel ? FontWeight.w600 : FontWeight.w500,
            color: sel ? textPrimary : textMuted,
          );
        }),
      ),
      dividerTheme: const DividerThemeData(
        color: borderSubtle,
        thickness: 1,
        space: 1,
      ),
      snackBarTheme: SnackBarThemeData(
        behavior: SnackBarBehavior.floating,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(12),
        ),
      ),
    );
  }
}

/// Android Settings-style section title above a grouped Material card.
class SettingsSectionHeader extends StatelessWidget {
  final String title;

  const SettingsSectionHeader(this.title, {super.key});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(left: 16, right: 16, top: 16, bottom: 7),
      child: Text(
        title,
        style: const TextStyle(
          fontFamily: WatchTheme.bodyFont,
          fontSize: 13.5,
          fontWeight: FontWeight.w600,
          color: WatchTheme.textMuted,
          letterSpacing: 0.1,
        ),
      ),
    );
  }
}

/// Rounded Material 3 grouped settings container matching Android System Settings.
class SettingsGroupCard extends StatelessWidget {
  final Widget child;
  final EdgeInsetsGeometry? padding;
  final Color? color;

  const SettingsGroupCard({
    super.key,
    required this.child,
    this.padding,
    this.color,
  });

  @override
  Widget build(BuildContext context) {
    return Card(
      color: color ?? WatchTheme.surface,
      clipBehavior: Clip.antiAlias,
      child: padding != null ? Padding(padding: padding!, child: child) : child,
    );
  }
}
