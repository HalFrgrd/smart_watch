# Companion App UI Guidelines

## Direction
Design the Hasio companion app as a **precision Android utility / technical instrument**—calm, high-density, native Material 3. Favor clarity, tabular scanability, and quiet restraint over consumer-app decoration.

## Do
- **Flatten list surfaces:** Render lists of segments, logs, or records inside one continuous white surface (`14 dp` outer radius, `1 px` `WatchTheme.borderSubtle` hairline dividers) rather than separate floating cards per row.
- **Put primary data above the fold:** Show charts, status, and records immediately; collapse static reference/schema metadata (such as `HSSF Header`) by default.
- **Keep controls reachable:** Pin filter and sort headers (`SliverPersistentHeader(pinned: true)`) above long scrollable lists, and respect bottom system insets (`MediaQuery.paddingOf(context).bottom`).
- **Use `ModalBottomSheet` for detail inspection:** Open full-width draggable bottom sheets (`showDragHandle: true`) for record payloads, hex dumps, and secondary inspection instead of narrow `AlertDialog` popups. Reserve dialogs for interrupting confirmations or text input.
- **Show human values first, raw values second:** Decode scaled wire integers into real units (`29.24 °C`, `4.140 V`, formatted uptime) with the raw value muted underneath as secondary context.
- **Align numbers cleanly:** Use tabular figures (`WatchTheme.tabular`) for timestamps, sizes, voltages, counts, and fixed-width ID columns so rows scan like a table.

## Don't
- **No nested cards or pill soup:** Never put rounded cards inside rounded cards or wrap every schema field/metadata tag in its own bordered pill. Use flat hairline-divided rows and clean monospace lines.
- **No `CircleAvatar` bubbles on every list row:** Skip pastel circular icon badges and trailing chevrons on dense log/record/segment rows.
- **No rainbow accent colors:** Keep list typography in neutral ink (`WatchTheme.textPrimary`) and muted grey (`WatchTheme.textMuted` / `WatchTheme.textDim`). Reserve color strictly for real status (`ACTIVE`, `Synced`, `CRC ERR`, warnings) and interactive controls.
- **No redundant context in sheets/headers:** Don't repeat the parent filename or screen title inside a child detail sheet, and avoid dumping raw semicolon schema strings when structured formatting is available.

## Reference Screen
Use `lib/screens/hssf_segment_detail_screen.dart` as the baseline for list density, surface hierarchy, pinned controls, and bottom-sheet detail layout.
