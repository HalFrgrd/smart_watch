# SmartWatch Project Guidelines

## Companion App
- Always build and install the Android companion app as a **release** APK (`flutter build apk --release` and `adb install -r build/app/outputs/flutter-apk/app-release.apk`) inside `companion_app/` via `nix develop`—never use debug APKs—so upgrades stay in-place and preserve local synced HSSF data and settings.
