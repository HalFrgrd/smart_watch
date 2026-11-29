import 'dart:typed_data';

class HasioUuids {
  static const String watchDeviceName = 'Hasio Rev13 A';
  static const String prevWatchDeviceName = 'Hasio Rev13 Alpha';
  static const String legacyWatchDeviceName = 'SW-rev13';

  static bool matchesWatchName(String? name) {
    if (name == null || name.isEmpty) return false;
    return name == watchDeviceName ||
        name == prevWatchDeviceName ||
        name == legacyWatchDeviceName;
  }

  // Standard Bluetooth SIG Services
  static const String basService = '180f';
  static const String basBatteryLevelChar = '2a19';

  // Hasio Companion GATT Service ("HASIO\x01REV13HALFR")
  static const String hasioService = '48415349-4f01-5245-5631-3348414c4652';
  static const String hasioTelemetryChar = '48415349-4f02-5245-5631-3348414c4652';
  static const String hasioCommandChar = '48415349-4f03-5245-5631-3348414c4652';
  static const String hasioLogStreamChar = '48415349-4f04-5245-5631-3348414c4652';
  static const String hasioTimeSyncChar = '48415349-4f05-5245-5631-3348414c4652';
}

enum HasioTune {
  morningMood(0, 'Grieg — Morning Mood'),
  sandstorm(1, 'Darude — Sandstorm'),
  imperialMarch(2, 'Star Wars — Imperial March'),
  mcSweden(3, 'C418 — Minecraft: Sweden'),
  mcWetHands(4, 'C418 — Minecraft: Wet Hands'),
  maxLoud4k(5, '4435 Hz — Resonant Siren');

  final int id;
  final String label;
  const HasioTune(this.id, this.label);
}

class HasioLiveTelemetry {
  final double sohPct;
  final int chgState;
  final bool usbPresent;
  final int tteMin;
  final int ttfMin;
  final int steps;
  final int rssiDbm;
  final int connIntervalMs;
  final int connLatency;
  final int fsUsedKb;
  final bool findingWatch;
  final int watchUtcEpochMs;
  final int watchTzOffsetMin;
  final DateTime timestamp;

  const HasioLiveTelemetry({
    required this.sohPct,
    required this.chgState,
    required this.usbPresent,
    required this.tteMin,
    required this.ttfMin,
    required this.steps,
    required this.rssiDbm,
    required this.connIntervalMs,
    required this.connLatency,
    required this.fsUsedKb,
    required this.findingWatch,
    required this.watchUtcEpochMs,
    required this.watchTzOffsetMin,
    required this.timestamp,
  });

  /// Clock error in seconds (Watch UTC - Phone UTC at snapshot reception).
  double get clockErrorSec {
    if (watchUtcEpochMs <= 0) return 0.0;
    return (watchUtcEpochMs - timestamp.millisecondsSinceEpoch) / 1000.0;
  }

  /// What the watch thinks its local wall-clock time is (extrapolated to [now]).
  DateTime watchLocalTimeAt(DateTime now) {
    final elapsedMs = now.difference(timestamp).inMilliseconds.clamp(0, 60000);
    final baseUtcMs = watchUtcEpochMs > 0
        ? (watchUtcEpochMs + elapsedMs)
        : now.millisecondsSinceEpoch;
    return DateTime.fromMillisecondsSinceEpoch(
      baseUtcMs + watchTzOffsetMin * 60000,
      isUtc: true,
    );
  }

  String get chgStateLabel {
    switch (chgState) {
      case 1:
        return 'TRICKLE';
      case 2:
        return 'CC FAST';
      case 3:
        return 'CV TOP-OFF';
      case 4:
        return 'COMPLETE';
      default:
        return usbPresent ? 'USB IDLE' : 'DISCHARGING';
    }
  }

  factory HasioLiveTelemetry.fromJson(Map<String, dynamic> j) {
    return HasioLiveTelemetry(
      sohPct: ((j['soh'] as num?)?.toDouble() ?? 1000.0) / 10.0,
      chgState: (j['chg'] as num?)?.toInt() ?? 0,
      usbPresent: ((j['usb'] as num?)?.toInt() ?? 0) != 0,
      tteMin: (j['tte'] as num?)?.toInt() ?? -1,
      ttfMin: (j['ttf'] as num?)?.toInt() ?? -1,
      steps: (j['st'] as num?)?.toInt() ?? 0,
      rssiDbm: (j['rssi'] as num?)?.toInt() ?? -127,
      connIntervalMs: (j['int'] as num?)?.toInt() ?? 0,
      connLatency: (j['lat'] as num?)?.toInt() ?? 0,
      fsUsedKb: (j['kb'] as num?)?.toInt() ?? 0,
      findingWatch: ((j['find'] as num?)?.toInt() ?? 0) != 0,
      watchUtcEpochMs: (j['ep'] as num?)?.toInt() ?? 0,
      watchTzOffsetMin: (j['tz'] as num?)?.toInt() ?? 0,
      timestamp: DateTime.now(),
    );
  }
}

class HasioDebugLogEntry {
  final DateTime timestamp;
  final String category; // BLE, CTS, SYNC, CMD, TELEM, ERR
  final String message;

  const HasioDebugLogEntry({
    required this.timestamp,
    required this.category,
    required this.message,
  });
}

class HasioInstalledApp {
  final String packageName;
  final String name;
  final Uint8List? iconBytes;
  final bool isSystem;

  const HasioInstalledApp({
    required this.packageName,
    required this.name,
    this.iconBytes,
    this.isSystem = false,
  });
}

class HasioGattCharInfo {
  final String name;
  final String uuidDisplay;
  final String propertiesLabel;

  const HasioGattCharInfo({
    required this.name,
    required this.uuidDisplay,
    required this.propertiesLabel,
  });
}

class HasioGattServiceInfo {
  final String name;
  final String uuidDisplay;
  final bool isPrimary;
  final List<HasioGattCharInfo> characteristics;

  const HasioGattServiceInfo({
    required this.name,
    required this.uuidDisplay,
    this.isPrimary = true,
    required this.characteristics,
  });
}

class HasioSentNotification {
  final DateTime timestamp;
  final bool urgent;
  final bool silent;
  final String source;
  final String title;
  final String body;
  final String? packageName;

  const HasioSentNotification({
    required this.timestamp,
    required this.urgent,
    required this.silent,
    required this.source,
    required this.title,
    required this.body,
    this.packageName,
  });
}

class HasioClockErrorPoint {
  final DateTime timestamp;
  final double errorSec;
  final double? rttMs;
  final double? uncertaintyMs;
  final bool? boundaryHit;
  final bool? committed;

  const HasioClockErrorPoint({
    required this.timestamp,
    required this.errorSec,
    this.rttMs,
    this.uncertaintyMs,
    this.boundaryHit,
    this.committed,
  });
}
