#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$APP_DIR"

if ! command -v flutter >/dev/null 2>&1 || ! command -v adb >/dev/null 2>&1; then
  exec nix develop "$APP_DIR" --command "$SCRIPT_DIR/$(basename "${BASH_SOURCE[0]}")" "$@"
fi

APK_PATH="build/app/outputs/flutter-apk/app-release.apk"

echo "Building release APK..."
flutter build apk --release

echo "Installing $APK_PATH (in-place upgrade)..."
adb "$@" install -r "$APK_PATH"
