import 'dart:convert';
import 'dart:typed_data';

class HasioUuids {
  static const String watchDeviceName = 'Hasio Rev13 Alpha';
  static const String legacyWatchDeviceName = 'SW-rev13';

  // Standard Bluetooth SIG Services
  static const String ctsService = '1805';
  static const String ctsCurrentTimeChar = '2a2b';
  static const String ctsLocalTimeInfoChar = '2a0f';
  static const String basService = '180f';
  static const String basBatteryLevelChar = '2a19';

  // Hasio Companion GATT Service ("HASIO\x01REV13HALFR")
  static const String hasioService = '48415349-4f01-5245-5631-3348414c4652';
  static const String hasioTelemetryChar = '48415349-4f02-5245-5631-3348414c4652';
  static const String hasioCommandChar = '48415349-4f03-5245-5631-3348414c4652';
  static const String hasioLogStreamChar = '48415349-4f04-5245-5631-3348414c4652';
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
  final int vbatMv;
  final int ibatUa;
  final double socPct;
  final double sohPct;
  final int chgState;
  final bool usbPresent;
  final int tteMin;
  final int ttfMin;
  final double tempC;
  final double rhPct;
  final int steps;
  final int rssiDbm;
  final int connIntervalMs;
  final int connLatency;
  final int bootId;
  final int uptimeSec;
  final int nextSeq;
  final int fsUsedKb;
  final bool findingWatch;
  final int watchUtcEpochMs;
  final int watchTzOffsetMin;
  final DateTime timestamp;

  const HasioLiveTelemetry({
    required this.vbatMv,
    required this.ibatUa,
    required this.socPct,
    required this.sohPct,
    required this.chgState,
    required this.usbPresent,
    required this.tteMin,
    required this.ttfMin,
    required this.tempC,
    required this.rhPct,
    required this.steps,
    required this.rssiDbm,
    required this.connIntervalMs,
    required this.connLatency,
    required this.bootId,
    required this.uptimeSec,
    required this.nextSeq,
    required this.fsUsedKb,
    required this.findingWatch,
    required this.watchUtcEpochMs,
    required this.watchTzOffsetMin,
    required this.timestamp,
  });

  double get vbatV => vbatMv / 1000.0;
  double get ibatMa => ibatUa / 1000.0;
  double get powerMw => (vbatMv * ibatUa.abs()) / 1000000.0;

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
      vbatMv: (j['v'] as num?)?.toInt() ?? 0,
      ibatUa: (j['i'] as num?)?.toInt() ?? 0,
      socPct: ((j['soc'] as num?)?.toDouble() ?? 0.0) / 10.0,
      sohPct: ((j['soh'] as num?)?.toDouble() ?? 1000.0) / 10.0,
      chgState: (j['chg'] as num?)?.toInt() ?? 0,
      usbPresent: ((j['usb'] as num?)?.toInt() ?? 0) != 0,
      tteMin: (j['tte'] as num?)?.toInt() ?? -1,
      ttfMin: (j['ttf'] as num?)?.toInt() ?? -1,
      tempC: ((j['t'] as num?)?.toDouble() ?? 0.0) / 100.0,
      rhPct: ((j['rh'] as num?)?.toDouble() ?? 0.0) / 10.0,
      steps: (j['st'] as num?)?.toInt() ?? 0,
      rssiDbm: (j['rssi'] as num?)?.toInt() ?? -127,
      connIntervalMs: (j['int'] as num?)?.toInt() ?? 0,
      connLatency: (j['lat'] as num?)?.toInt() ?? 0,
      bootId: (j['boot'] as num?)?.toInt() ?? 0,
      uptimeSec: (j['up'] as num?)?.toInt() ?? 0,
      nextSeq: (j['seq'] as num?)?.toInt() ?? 0,
      fsUsedKb: (j['kb'] as num?)?.toInt() ?? 0,
      findingWatch: ((j['find'] as num?)?.toInt() ?? 0) != 0,
      watchUtcEpochMs: (j['ep'] as num?)?.toInt() ?? 0,
      watchTzOffsetMin: (j['tz'] as num?)?.toInt() ?? 0,
      timestamp: DateTime.now(),
    );
  }
}

class HasioLogRecord {
  final String rawJson;
  final String type; // "sensor", "boot", "time_anchor"
  final int seq;
  final int bootId;
  final int unixSec;
  final int uptimeSec;
  final double? tempC;
  final double? rhPct;
  final int? stepsDelta;
  final String? activity;
  final int? socPct;
  final int? vbatMv;
  final bool? usbPresent;
  final DateTime? receivedAt;

  const HasioLogRecord({
    required this.rawJson,
    required this.type,
    required this.seq,
    required this.bootId,
    required this.unixSec,
    required this.uptimeSec,
    this.tempC,
    this.rhPct,
    this.stepsDelta,
    this.activity,
    this.socPct,
    this.vbatMv,
    this.usbPresent,
    this.receivedAt,
  });

  String get dedupKey => '$bootId:$seq:$type:$uptimeSec';

  HasioLogRecord withReceivedAt(DateTime? ts) => HasioLogRecord(
        rawJson: rawJson,
        type: type,
        seq: seq,
        bootId: bootId,
        unixSec: unixSec,
        uptimeSec: uptimeSec,
        tempC: tempC,
        rhPct: rhPct,
        stepsDelta: stepsDelta,
        activity: activity,
        socPct: socPct,
        vbatMv: vbatMv,
        usbPresent: usbPresent,
        receivedAt: ts,
      );

  DateTime get dateTime => unixSec > 1700000000
      ? DateTime.fromMillisecondsSinceEpoch(unixSec * 1000, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(uptimeSec * 1000);

  static HasioLogRecord? tryParse(String line, {DateTime? receivedAt}) {
    final trimmed = line.trim();
    if (trimmed.isEmpty || !trimmed.startsWith('{')) return null;
    try {
      final j = jsonDecode(trimmed) as Map<String, dynamic>;
      final type = (j['type'] as String?) ?? 'unknown';
      if (type == 'sync_done') return null;
      final rawUsb = j['usb'];
      final bool? usbVal = rawUsb is bool
          ? rawUsb
          : (rawUsb is num ? rawUsb.toInt() != 0 : null);
      return HasioLogRecord(
        rawJson: trimmed,
        type: type,
        seq: (j['seq'] as num?)?.toInt() ?? 0,
        bootId: (j['boot'] as num?)?.toInt() ?? 0,
        unixSec: (j['unix_s'] as num?)?.toInt() ?? 0,
        uptimeSec: ((j['uptime_s'] ?? j['up_s']) as num?)?.toInt() ?? 0,
        tempC: (j['temp_c'] as num?)?.toDouble(),
        rhPct: (j['rh_pct'] as num?)?.toDouble(),
        stepsDelta: (j['steps'] as num?)?.toInt(),
        activity: j['act'] as String?,
        socPct: ((j['soc_pct'] ?? j['soc']) as num?)?.toInt(),
        vbatMv: (j['vbat_mv'] as num?)?.toInt(),
        usbPresent: usbVal,
        receivedAt: receivedAt,
      );
    } catch (_) {
      return null;
    }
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

  const HasioClockErrorPoint({
    required this.timestamp,
    required this.errorSec,
  });
}
