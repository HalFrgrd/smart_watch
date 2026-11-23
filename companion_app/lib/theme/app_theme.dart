import 'package:flutter/material.dart';

/// Material 3 Android System Settings theme for Hasio SW-rev13.
class WatchTheme {
  static const bg = Color(0xFFF2F4F8);
  static const surface = Color(0xFFFFFFFF);
  static const surfaceSubtle = Color(0xFFE8ECF4);
  static const border = Color(0xFFDADCE0);
  static const borderSubtle = Color(0xFFE8EAED);
  static const gridLine = Color(0xFFE0E3E9);
  static const textPrimary = Color(0xFF1F1F1F);
  static const textMuted = Color(0xFF444746);
  static const textDim = Color(0xFF747775);
  static const plotBlue = Color(0xFF0B57D0);
  static const statusGreen = Color(0xFF146C2E);
  static const accentAmber = Color(0xFFB06000);
  static const alertRed = Color(0xFFB3261E);

  static const List<FontFeature> tabular = [FontFeature.tabularFigures()];

  static TextStyle label({Color color = textMuted, double fontSize = 14}) {
    return TextStyle(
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
      fontSize: fontSize,
      fontWeight: FontWeight.w600,
      letterSpacing: -0.8,
      color: color,
      fontFeatures: tabular,
      height: 1.1,
    );
  }

  static TextStyle monoValue({
    double fontSize = 17,
    FontWeight fontWeight = FontWeight.w600,
    Color color = textPrimary,
    double letterSpacing = 0.0,
  }) {
    return TextStyle(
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
    double letterSpacing = 0.1,
    bool monospace = false,
  }) {
    return TextStyle(
      fontFamily: monospace ? 'monospace' : null,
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
      error: alertRed,
    );

    return ThemeData(
      useMaterial3: true,
      brightness: Brightness.light,
      colorScheme: scheme,
      scaffoldBackgroundColor: bg,
      appBarTheme: const AppBarTheme(
        backgroundColor: bg,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        scrolledUnderElevation: 0,
        centerTitle: false,
        titleSpacing: 16,
        toolbarHeight: 60,
        titleTextStyle: TextStyle(
          fontSize: 22,
          fontWeight: FontWeight.w500,
          color: textPrimary,
        ),
      ),
      cardTheme: CardThemeData(
        color: surface,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        margin: EdgeInsets.zero,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(20),
        ),
      ),
      listTileTheme: const ListTileThemeData(
        contentPadding: EdgeInsets.symmetric(horizontal: 18, vertical: 2),
        titleTextStyle: TextStyle(
          fontSize: 16,
          fontWeight: FontWeight.w500,
          color: textPrimary,
        ),
        subtitleTextStyle: TextStyle(
          fontSize: 13.5,
          fontWeight: FontWeight.w400,
          color: textMuted,
        ),
        leadingAndTrailingTextStyle: TextStyle(
          fontSize: 14.5,
          fontWeight: FontWeight.w600,
          color: textPrimary,
          fontFeatures: tabular,
        ),
      ),
      navigationBarTheme: NavigationBarThemeData(
        backgroundColor: surface,
        surfaceTintColor: Colors.transparent,
        indicatorColor: const Color(0xFFD3E3FD),
        height: 68,
        labelTextStyle: WidgetStateProperty.resolveWith((states) {
          final sel = states.contains(WidgetState.selected);
          return TextStyle(
            fontSize: 13,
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
      padding: const EdgeInsets.only(left: 16, right: 16, top: 16, bottom: 8),
      child: Text(
        title,
        style: const TextStyle(
          fontSize: 14,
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
