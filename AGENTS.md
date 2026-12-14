# SmartWatch Project Guidelines

## Hardware design
- `pcb/kicad_assets/` is where I keep my kicad footprints for various ICs and components
- `pcb/kicad_assets/datasheets` contains reference datasheets.

## Companion App
- Always build and install the Android companion app as a **release** APK (`flutter build apk --release` and `adb install -r build/app/outputs/flutter-apk/app-release.apk`) inside `companion_app/` via `nix develop`—never use debug APKs—so upgrades stay in-place and preserve local synced HSSF data and settings.
- Before making UI changes in `companion_app/`, read `companion_app/DESIGN.md` and follow its layout, density, and styling rules.

## Watch Firmware
- Before making watch UI changes in `firmware/`, read `firmware/DESIGN.md` and follow its rules.

