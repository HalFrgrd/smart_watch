import 'package:flutter/material.dart';
import 'package:google_fonts/google_fonts.dart';

/// Daylight-readable light hardware design system for Hasio SW-rev13.
///
/// Features:
///   - Warm paper light scaffold (`#F3F2EE`) with crisp white flat tiles (`#FFFFFF`)
///   - Zero shadows / zero elevation (`1px` `#D2D0C8` borders)
///   - ~30% larger typography (`Space Grotesk` labels + `JetBrains Mono` tabular figures)
///   - Medium-to-dark technical blue (`#1D4ED8`) for plots & primary controls
class WatchTheme {
  static const bg = Color(0xFFF3F2EE);
  static const surface = Color(0xFFFFFFFF);
  static const surfaceSubtle = Color(0xFFEAE8E1);
  static const border = Color(0xFFD0CEC4);
  static const borderSubtle = Color(0xFFE2E0D8);
  static const gridLine = Color(0xFFD5D3C9);
  static const textPrimary = Color(0xFF141619);
  static const textMuted = Color(0xFF575D69);
  static const textDim = Color(0xFF888E99);
  static const plotBlue = Color(0xFF1D4ED8);
  static const statusGreen = Color(0xFF15803D);
  static const accentAmber = Color(0xFFD97706);
  static const alertRed = Color(0xFFC82829);

  static const List<FontFeature> tabular = [FontFeature.tabularFigures()];

  /// Uppercase tracked field label (~30% larger: `14px`, `w600`).
  static TextStyle label({Color color = textMuted, double fontSize = 14}) {
    return GoogleFonts.spaceGrotesk(
      fontSize: fontSize,
      fontWeight: FontWeight.w600,
      letterSpacing: 1.0,
      color: color,
      height: 1.25,
    );
  }

  /// Geometric sans UI text (`Space Grotesk`, default `16px`).
  static TextStyle sans({
    double fontSize = 16,
    FontWeight fontWeight = FontWeight.w600,
    Color color = textPrimary,
    double letterSpacing = 0.1,
  }) {
    return GoogleFonts.spaceGrotesk(
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
    );
  }

  /// Hero tabular numeral (`JetBrains Mono`, default `46px`).
  static TextStyle monoHero({
    double fontSize = 46,
    Color color = textPrimary,
  }) {
    return GoogleFonts.jetBrainsMono(
      fontSize: fontSize,
      fontWeight: FontWeight.w700,
      letterSpacing: -1.2,
      color: color,
      fontFeatures: tabular,
      height: 1.05,
    );
  }

  /// Standard tabular numeral / technical readout (`JetBrains Mono`, default `19px`).
  static TextStyle monoValue({
    double fontSize = 19,
    FontWeight fontWeight = FontWeight.w700,
    Color color = textPrimary,
    double letterSpacing = -0.4,
  }) {
    return GoogleFonts.jetBrainsMono(
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
      fontFeatures: tabular,
      height: 1.25,
    );
  }

  /// Technical micro-detail / status / axis label (`JetBrains Mono`, default `14px`).
  static TextStyle monoMicro({
    double fontSize = 14,
    FontWeight fontWeight = FontWeight.w600,
    Color color = textMuted,
    double letterSpacing = 0.4,
  }) {
    return GoogleFonts.jetBrainsMono(
      fontSize: fontSize,
      fontWeight: fontWeight,
      letterSpacing: letterSpacing,
      color: color,
      fontFeatures: tabular,
      height: 1.3,
    );
  }

  static ThemeData light() {
    final baseTextTheme = GoogleFonts.spaceGroteskTextTheme(
      ThemeData.light().textTheme,
    ).apply(
      bodyColor: textPrimary,
      displayColor: textPrimary,
    );

    return ThemeData(
      useMaterial3: true,
      brightness: Brightness.light,
      scaffoldBackgroundColor: bg,
      canvasColor: surface,
      splashFactory: NoSplash.splashFactory,
      splashColor: Colors.transparent,
      hoverColor: const Color(0x0A000000),
      highlightColor: const Color(0x12000000),
      textTheme: baseTextTheme,
      colorScheme: const ColorScheme.light(
        primary: plotBlue,
        onPrimary: Colors.white,
        secondary: plotBlue,
        onSecondary: Colors.white,
        surface: surface,
        onSurface: textPrimary,
        error: alertRed,
        onError: Colors.white,
        outline: border,
      ),
      iconTheme: const IconThemeData(
        color: textMuted,
        size: 18,
      ),
      appBarTheme: AppBarTheme(
        backgroundColor: surface,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        scrolledUnderElevation: 0,
        centerTitle: false,
        titleSpacing: 16,
        toolbarHeight: 58,
        shape: const Border(
          bottom: BorderSide(color: border, width: 1),
        ),
        titleTextStyle: GoogleFonts.jetBrainsMono(
          fontSize: 16,
          fontWeight: FontWeight.w700,
          letterSpacing: 0.8,
          color: textPrimary,
        ),
      ),
      cardTheme: CardThemeData(
        color: surface,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        shadowColor: Colors.transparent,
        margin: EdgeInsets.zero,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(6),
          side: const BorderSide(color: border, width: 1),
        ),
      ),
      dividerTheme: const DividerThemeData(
        color: border,
        thickness: 1,
        space: 1,
      ),
      filledButtonTheme: FilledButtonThemeData(
        style: FilledButton.styleFrom(
          backgroundColor: plotBlue,
          foregroundColor: Colors.white,
          disabledBackgroundColor: surfaceSubtle,
          disabledForegroundColor: textDim,
          elevation: 0,
          shadowColor: Colors.transparent,
          minimumSize: const Size(0, 44),
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 12),
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(6),
          ),
          textStyle: GoogleFonts.jetBrainsMono(
            fontSize: 14.5,
            fontWeight: FontWeight.w700,
            letterSpacing: 0.6,
          ),
        ),
      ),
      outlinedButtonTheme: OutlinedButtonThemeData(
        style: OutlinedButton.styleFrom(
          foregroundColor: textPrimary,
          backgroundColor: surface,
          elevation: 0,
          shadowColor: Colors.transparent,
          minimumSize: const Size(0, 44),
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
          side: const BorderSide(color: border, width: 1),
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(6),
          ),
          textStyle: GoogleFonts.jetBrainsMono(
            fontSize: 14.5,
            fontWeight: FontWeight.w700,
            letterSpacing: 0.5,
          ),
        ),
      ),
      snackBarTheme: SnackBarThemeData(
        backgroundColor: textPrimary,
        contentTextStyle: GoogleFonts.jetBrainsMono(
          fontSize: 14,
          color: Colors.white,
        ),
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(6),
        ),
        behavior: SnackBarBehavior.floating,
      ),
    );
  }
}

/// Crisp `8x8` hardware indicator dot (`#1D4ED8` active, `#C82829` alert, `#888E99` idle).
class HardwareStatusDot extends StatelessWidget {
  final Color color;
  final double size;

  const HardwareStatusDot({
    super.key,
    required this.color,
    this.size = 8,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      width: size,
      height: size,
      decoration: BoxDecoration(
        color: color,
        borderRadius: BorderRadius.circular(2),
      ),
    );
  }
}

/// Simple flat white tile with zero shadow, `6px` corners, and `1px` border.
class FlatTile extends StatelessWidget {
  final Widget child;
  final EdgeInsetsGeometry padding;
  final Color backgroundColor;
  final Color borderColor;

  const FlatTile({
    super.key,
    required this.child,
    this.padding = const EdgeInsets.all(16),
    this.backgroundColor = WatchTheme.surface,
    this.borderColor = WatchTheme.border,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: padding,
      decoration: BoxDecoration(
        color: backgroundColor,
        borderRadius: BorderRadius.circular(6),
        border: Border.all(color: borderColor, width: 1),
      ),
      child: child,
    );
  }
}

/// Compact rectangular hardware button / tab segment without Material ink ripples.
class HardwareSegmentButton extends StatelessWidget {
  final String label;
  final IconData? icon;
  final bool selected;
  final VoidCallback? onTap;
  final EdgeInsetsGeometry padding;

  const HardwareSegmentButton({
    super.key,
    required this.label,
    this.icon,
    this.selected = false,
    this.onTap,
    this.padding = const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
  });

  @override
  Widget build(BuildContext context) {
    final fg = selected ? Colors.white : WatchTheme.textPrimary;
    final borderCol = selected ? WatchTheme.plotBlue : WatchTheme.border;
    final bgCol = selected ? WatchTheme.plotBlue : WatchTheme.surface;

    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onTap,
      child: Container(
        padding: padding,
        decoration: BoxDecoration(
          color: bgCol,
          borderRadius: BorderRadius.circular(5),
          border: Border.all(color: borderCol, width: 1),
        ),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            if (icon != null) ...[
              Icon(icon, size: 15, color: fg),
              const SizedBox(width: 6),
            ],
            Flexible(
              child: Text(
                label,
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
                style: WatchTheme.monoMicro(
                  fontSize: 13,
                  fontWeight: FontWeight.w700,
                  color: fg,
                  letterSpacing: 0.4,
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}
