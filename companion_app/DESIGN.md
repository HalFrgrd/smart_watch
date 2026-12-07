# Companion App UI Guidelines

## Direction
Keep the familiar, calm structure of **Android System Settings** (grouped Material 3 cards, clear section headers, standard navigation), tinted with a **reflective MIP LCD palette** (`LPM013M126A` silver-sage ground, crisp carbon ink, and deep MIP cobalt) and technical typography.

## Color Palette (`WatchTheme`)
- **Background (`bg`):** `#EAEDE8` (pale reflective MIP silver-sage)
- **Surface (`surface`):** `#F7F9F6` (sunlit MIP panel face, `16 dp` card radius with `1 px` `borderSubtle`)
- **Subtle well (`surfaceSubtle`):** `#E0E5DD`
- **Borders:** `#CFD6CB` (`border`) / `#DFE4DC` (`borderSubtle`)
- **Text:** `#161A16` (`textPrimary`), `#4B534B` (`textMuted`), `#555E55` (`textDim`, WCAG AA everywhere)
- **Accent & Semantic Status:** `#15578A` (`plotBlue` MIP cobalt), `#1B6B38` (`statusGreen`), `#9A5B00` (`accentAmber`), `#B42318` (`alertRed`), plus semantic tints (`accentTint`, `statusGreenTint`, `accentAmberTint`, `alertRedTint`). Never hardcode raw Google pastel hexes (`#D3E3FD`, `#E6F4EA`, `#FCE8E6`) inline.

## Typography
Bundled locally in `assets/fonts/` (never fall back to stock `Roboto` for display/data):
- **Display / AppBar / Hero numerals:** `SpaceGrotesk` (`WatchTheme.displayFont`, `monoHero`)
- **Body / Labels / Controls:** `IBMPlexSans` (`WatchTheme.bodyFont`, default `ThemeData.fontFamily`)
- **Data / Filenames / Timestamps / Console / Hex:** `IBMPlexMono` (`WatchTheme.monoFont`, `monoValue`, `monoMicro(monospace: true)`)

## Do
- **Flatten dense lists:** Render lists of segments, logs, or records inside one continuous surface (`14 dp` outer radius, `1 px` hairline dividers) rather than separate floating cards per row.
- **Lead with live watch data:** Put Battery & Sensors near the top of the Watch tab, and collapse static reference/schema metadata (such as `HSSF Header`) by default so records start above the fold.
- **Keep controls reachable:** Pin filter and sort headers (`SliverPersistentHeader(pinned: true)`) above long scrollable lists, and respect bottom system insets (`MediaQuery.paddingOf(context).bottom`).
- **Use `ModalBottomSheet` for detail inspection:** Open full-width draggable bottom sheets (`showDragHandle: true`) for record payloads and hex dumps instead of narrow `AlertDialog` popups. Reserve dialogs for interrupting confirmations or text input.
- **Show human values first, raw values second:** Decode scaled wire integers into real units (`29.24 °C`, `4.140 V`, formatted uptime) with the raw value muted underneath.
- **Keep the AppBar quiet:** Show `Hasio` on the left and a single minimal inline status/sync readout on the right (dot + mono text, no competing pastel pills).

## Don't
- **No nested cards or pill soup:** Never put rounded cards inside rounded cards or wrap every schema field/metadata tag in its own bordered pill.
- **No pastel `CircleAvatar` icon bubbles on settings or log rows:** Use clean bare `20–22 dp` icons (`WatchTheme.textMuted` or semantic status color). Only use circular avatars where representing an app icon fallback (e.g. notification history).
- **No rainbow accent colors:** Keep list typography in neutral ink and muted grey; reserve color strictly for real status (`ACTIVE`, `Synced`, `CRC ERR`, warnings) and interactive controls.
- **No redundant context in sheets/headers:** Don't repeat the parent filename inside a child detail sheet, and avoid dumping raw semicolon schema strings when structured formatting is available.

## Reference Screen
Use `lib/screens/hssf_segment_detail_screen.dart` as the baseline for list density, surface hierarchy, pinned controls, and bottom-sheet detail layout.
