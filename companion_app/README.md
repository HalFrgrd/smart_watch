# Hasio Companion App

Flutter BLE companion application for the `rev13` SmartWatch ("Hasio").

## Development & Building

```bash
cd companion_app
nix develop

# Build Android APK
flutter build apk --debug

# Install onto a connected Android device via ADB
adb install -r build/app/outputs/flutter-apk/app-debug.apk
```
