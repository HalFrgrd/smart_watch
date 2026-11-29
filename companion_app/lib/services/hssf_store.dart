import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';
import 'package:hssf/hssf.dart';

abstract final class HasioHssfIds {
  static const int sht41 = 16;
  static const int bmi270Steps = 17;
  static const int npm1300Power = 18;

  static const String hardwareDescription =
      'HalFgrd,rev13smartwatch,nrf54l15,bmi270imu,sht41env,bmm150mag,npm1300pmic,w25q512jv';

  static const List<HssfUserSchemaDef> watchSchemas = [
    HssfUserSchemaDef(
      id: sht41,
      payloadLength: 12,
      bodySpec: 'sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16',
    ),
    HssfUserSchemaDef(
      id: bmi270Steps,
      payloadLength: 12,
      bodySpec: 'bmi270_steps;ts:i64;steps:u16;activity:u8;dur_s:u8',
    ),
    HssfUserSchemaDef(
      id: npm1300Power,
      payloadLength: 12,
      bodySpec: 'npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:bool',
    ),
  ];

  static String activityLabel(int code) => switch (code) {
        0 => 'STILL',
        1 => 'WALK',
        2 => 'RUN',
        _ => 'UNK',
      };

  static int parseActivityCode(String? label) => switch (label) {
        'STILL' => 0,
        'WALK' => 1,
        'RUN' => 2,
        _ => 3,
      };
}

class HssfEnvSample {
  final int bootId;
  final int tsMs;
  final int? utcMs;
  final double tempC;
  final double rhPct;

  const HssfEnvSample({
    required this.bootId,
    required this.tsMs,
    required this.utcMs,
    required this.tempC,
    required this.rhPct,
  });

  DateTime get dateTime => utcMs != null && utcMs! >= 1700000000000
      ? DateTime.fromMillisecondsSinceEpoch(utcMs!, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(tsMs);
}

class HssfPowerSample {
  final int bootId;
  final int tsMs;
  final int? utcMs;
  final int vbatMv;
  final int socPct;
  final bool usbPresent;

  const HssfPowerSample({
    required this.bootId,
    required this.tsMs,
    required this.utcMs,
    required this.vbatMv,
    required this.socPct,
    required this.usbPresent,
  });

  DateTime get dateTime => utcMs != null && utcMs! >= 1700000000000
      ? DateTime.fromMillisecondsSinceEpoch(utcMs!, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(tsMs);
}

class HssfStepsSample {
  final int bootId;
  final int tsMs;
  final int? utcMs;
  final int steps;
  final int activityCode;
  final int durSec;

  const HssfStepsSample({
    required this.bootId,
    required this.tsMs,
    required this.utcMs,
    required this.steps,
    required this.activityCode,
    required this.durSec,
  });

  String get activityLabel => HasioHssfIds.activityLabel(activityCode);

  DateTime get dateTime => utcMs != null && utcMs! >= 1700000000000
      ? DateTime.fromMillisecondsSinceEpoch(utcMs!, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(tsMs);
}

class HssfSegmentSummary {
  final String fileName;
  final String filePath;
  final int bootId;
  final int fileSeq;
  final int byteSize;
  final String origin; // 'watch' or 'migrated_jsonl'
  final String deviceId;
  final String fwVer;
  final int tzOffsetMins;
  final int headerCrc32;
  final int dataOffset;
  final String rawHeaderText;
  final int recordCount;
  final int verifiedCheckpoints;
  final bool crcValid;
  final bool cleanlyClosed;
  final bool truncated;
  final String? closeReason;
  final DateTime? firstDateTime;
  final DateTime? lastDateTime;

  const HssfSegmentSummary({
    required this.fileName,
    required this.filePath,
    required this.bootId,
    required this.fileSeq,
    required this.byteSize,
    required this.origin,
    required this.deviceId,
    required this.fwVer,
    required this.tzOffsetMins,
    required this.headerCrc32,
    required this.dataOffset,
    required this.rawHeaderText,
    required this.recordCount,
    required this.verifiedCheckpoints,
    required this.crcValid,
    required this.cleanlyClosed,
    required this.truncated,
    this.closeReason,
    this.firstDateTime,
    this.lastDateTime,
  });
}

class HssfInspectorEntry {
  final String segmentFileName;
  final int bootId;
  final int fileSeq;
  final int recordId;
  final String recordName;
  final int byteOffset;
  final int wireLength;
  final int tsMs;
  final int? utcMs;
  final String summaryText;
  final Uint8List rawPayload;
  final HssfRecordSchema schema;

  const HssfInspectorEntry({
    required this.segmentFileName,
    required this.bootId,
    required this.fileSeq,
    required this.recordId,
    required this.recordName,
    required this.byteOffset,
    required this.wireLength,
    required this.tsMs,
    required this.utcMs,
    required this.summaryText,
    required this.rawPayload,
    required this.schema,
  });

  DateTime get dateTime => utcMs != null && utcMs! >= 1700000000000
      ? DateTime.fromMillisecondsSinceEpoch(utcMs!, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(tsMs);

  Map<String, Object> decodeFields() {
    final bd = ByteData.sublistView(rawPayload);
    final out = <String, Object>{};
    for (final f in schema.fields) {
      out[f.name] = f.decode(bd, rawPayload);
    }
    return out;
  }

  String toWireHex() {
    final sb = StringBuffer();
    sb.write(recordId.toRadixString(16).padLeft(2, '0').toUpperCase());
    for (final b in rawPayload) {
      sb.write(' ');
      sb.write(b.toRadixString(16).padLeft(2, '0').toUpperCase());
    }
    return sb.toString();
  }
}

class _ActiveSegmentRx {
  final int bootId;
  final int fileSeq;
  final int startOffset;
  final int targetSize;
  final bool stagedPart;
  final File targetFile;
  final BytesBuilder buffer = BytesBuilder(copy: false);
  int currentOffset;

  _ActiveSegmentRx({
    required this.bootId,
    required this.fileSeq,
    required this.startOffset,
    required this.targetSize,
    required this.stagedPart,
    required this.targetFile,
    required this.currentOffset,
  });
}

/// Manages byte-exact `.hssf` segment files in `<filesDir>/hssf/`, historical
/// `.jsonl` -> `.hssf` conversion, incremental BLE slice appending, and fast
/// decoded time-series & inspector views.
class HssfStore {
  static const int _maxSegmentBytes = 256 * 1024;
  static const int _maxInspectorEntries = 2500;
  static const String _indexFileName = '_index.json';

  final Directory dir;

  bool _migratedJsonlV1 = false;
  final Map<String, String> _originsByFile = {}; // fileName -> 'watch' | 'migrated_jsonl'

  final List<HssfSegmentSummary> _segments = [];
  final List<HssfEnvSample> _envSamples = [];
  final List<HssfPowerSample> _powerSamples = [];
  final List<HssfStepsSample> _stepsSamples = [];
  final List<HssfInspectorEntry> _inspectorEntries = [];
  int _totalDecodedRecords = 0;

  _ActiveSegmentRx? _activeRx;
  bool _dirtySegmentsDuringSync = false;

  HssfStore(this.dir);

  List<HssfSegmentSummary> get segments => List.unmodifiable(_segments);
  List<HssfEnvSample> get envSamples => List.unmodifiable(_envSamples);
  List<HssfPowerSample> get powerSamples => List.unmodifiable(_powerSamples);
  List<HssfStepsSample> get stepsSamples => List.unmodifiable(_stepsSamples);
  List<HssfInspectorEntry> get inspectorEntries =>
      List.unmodifiable(_inspectorEntries);

  int get totalDecodedRecords => _totalDecodedRecords;
  int get totalDiskBytes =>
      _segments.fold<int>(0, (sum, s) => sum + s.byteSize);
  bool get allCrcsValid => _segments.every((s) => s.crcValid);

  HssfEnvSample? get latestEnv =>
      _envSamples.isNotEmpty ? _envSamples.last : null;
  HssfPowerSample? get latestPower =>
      _powerSamples.isNotEmpty ? _powerSamples.last : null;
  HssfStepsSample? get latestSteps =>
      _stepsSamples.isNotEmpty ? _stepsSamples.last : null;
  HssfSegmentSummary? get latestSegment =>
      _segments.isNotEmpty ? _segments.last : null;

  static String formatSegmentFileName(int bootId, int fileSeq) {
    final b = bootId.clamp(0, 99999).toString().padLeft(5, '0');
    final s = (fileSeq % 1000).toString().padLeft(3, '0');
    return 'b${b}_$s.hssf';
  }

  static ({int bootId, int fileSeq})? parseSegmentFileName(String name) {
    final m = RegExp(r'^b(\d+)_(\d+)\.hssf$').firstMatch(name);
    if (m == null) return null;
    final b = int.tryParse(m.group(1)!);
    final s = int.tryParse(m.group(2)!);
    if (b == null || s == null) return null;
    return (bootId: b, fileSeq: s);
  }

  /// Highest watch-authoritative `(bootId, fileSeq, byteOffset)` cursor on disk.
  /// Segments created by offline `.jsonl` migration (`origin == 'migrated_jsonl'`)
  /// are intentionally excluded so the first BLE sync replaces overlapping boots
  /// with authoritative watch `.hssf` files while preserving older phone-only boots.
  ({int bootId, int fileSeq, int byteOffset}) get watchSyncCursor {
    int bestBoot = 0;
    int bestSeq = 0;
    int bestOff = 0;
    bool found = false;

    for (final seg in _segments) {
      if (seg.origin != 'watch') continue;
      if (!found ||
          seg.bootId > bestBoot ||
          (seg.bootId == bestBoot && seg.fileSeq >= bestSeq)) {
        found = true;
        bestBoot = seg.bootId;
        bestSeq = seg.fileSeq;
        bestOff = seg.byteSize;
      }
    }
    return (bootId: bestBoot, fileSeq: bestSeq, byteOffset: bestOff);
  }

  Future<void> initAndLoad() async {
    if (!dir.existsSync()) {
      dir.createSync(recursive: true);
    }
    _loadIndexSync();
    _cleanOrphanedPartFilesSync();
    reloadAllSegmentsSync();
  }

  void _loadIndexSync() {
    _originsByFile.clear();
    _migratedJsonlV1 = false;
    final f = File('${dir.path}/$_indexFileName');
    if (!f.existsSync()) return;
    try {
      final j = jsonDecode(f.readAsStringSync()) as Map<String, dynamic>;
      _migratedJsonlV1 = (j['migratedJsonlV1'] as bool?) ?? false;
      final origins = j['origins'];
      if (origins is Map) {
        origins.forEach((k, v) {
          if (k is String && v is String) {
            _originsByFile[k] = v;
          }
        });
      }
    } catch (_) {}
  }

  void _saveIndexSync() {
    final f = File('${dir.path}/$_indexFileName');
    final payload = <String, dynamic>{
      'migratedJsonlV1': _migratedJsonlV1,
      'origins': _originsByFile,
    };
    f.writeAsStringSync(jsonEncode(payload));
  }

  void _cleanOrphanedPartFilesSync() {
    try {
      for (final ent in dir.listSync()) {
        if (ent is File && ent.path.endsWith('.hssf.part')) {
          ent.deleteSync();
        }
      }
    } catch (_) {}
  }

  /// Deterministically converts historical `hasio_cached_jsonl_logs` lines into
  /// canonical per-boot `.hssf` files on disk, verifying 100% of CRCs & counts
  /// before signaling that the legacy SharedPreferences cache can be removed.
  Future<({int migratedSegments, int migratedRecords, bool verified})>
      migrateLegacyJsonlIfNeeded({
    required List<String> cachedJsonlLines,
    required String fallbackDeviceId,
    required int fallbackTzOffsetMins,
  }) async {
    if (_migratedJsonlV1 || cachedJsonlLines.isEmpty) {
      return (migratedSegments: 0, migratedRecords: 0, verified: _migratedJsonlV1);
    }

    final parsedByBoot = <int, List<Map<String, dynamic>>>{};
    int sourceSensorLines = 0;

    for (final raw in cachedJsonlLines) {
      final trimmed = raw.trim();
      if (trimmed.isEmpty || !trimmed.startsWith('{')) continue;
      try {
        final j = jsonDecode(trimmed) as Map<String, dynamic>;
        final type = (j['type'] as String?) ?? '';
        if (type == 'sync_done' || type == 'sync_start') continue;
        final boot = ((j['boot'] as num?)?.toInt() ?? 0).clamp(0, 65535);
        if (type == 'sensor') {
          sourceSensorLines++;
        }
        parsedByBoot.putIfAbsent(boot, () => []).add(j);
      } catch (_) {}
    }

    if (parsedByBoot.isEmpty) {
      _migratedJsonlV1 = true;
      _saveIndexSync();
      return (migratedSegments: 0, migratedRecords: 0, verified: true);
    }

    final cleanDeviceId = fallbackDeviceId
        .replaceAll(':', '')
        .replaceAll('-', '')
        .replaceAll(' ', '')
        .toUpperCase();
    final effectiveDevId =
        cleanDeviceId.isNotEmpty ? cleanDeviceId : 'REV13WATCH';

    final sortedBoots = parsedByBoot.keys.toList()..sort();
    final writtenFiles = <File>[];

    for (final bootId in sortedBoots) {
      // Do not overwrite if an authoritative watch segment already exists for this boot
      final existingWatchName = formatSegmentFileName(bootId, 0);
      if (_originsByFile[existingWatchName] == 'watch' &&
          File('${dir.path}/$existingWatchName').existsSync()) {
        continue;
      }

      final bootLines = parsedByBoot[bootId]!;
      bootLines.sort((a, b) {
        final sa = (a['seq'] as num?)?.toInt() ?? 0;
        final sb = (b['seq'] as num?)?.toInt() ?? 0;
        if (sa != sb) return sa.compareTo(sb);
        final ua = ((a['uptime_s'] ?? a['up_s']) as num?)?.toInt() ?? 0;
        final ub = ((b['uptime_s'] ?? b['up_s']) as num?)?.toInt() ?? 0;
        return ua.compareTo(ub);
      });

      String fwVer = 'legacy';
      int tzMin = fallbackTzOffsetMins;
      for (final j in bootLines) {
        final t = j['type'] as String?;
        if (t == 'meta' || t == 'boot') {
          final fw = j['fw'] as String?;
          if (fw != null && fw.isNotEmpty) fwVer = fw;
        }
        final tz = (j['tz_min'] as num?)?.toInt();
        if (tz != null) {
          tzMin = tz.clamp(-720, 840);
          break;
        }
      }

      int fileSeq = 0;
      HssfWriter writer = HssfWriter(
        deviceId: effectiveDevId,
        bootId: bootId,
        fileSeq: fileSeq,
        fwVer: fwVer,
        deviceDescription: HasioHssfIds.hardwareDescription,
        relTimeUnits: 'ms',
        tzOffsetMins: tzMin,
        userSchemas: HasioHssfIds.watchSchemas,
      );

      int lastTsMs = 0;
      int lastUtcMs = 0;
      bool hasTimeSync = false;
      int utcOffsetMs = 0;

      void flushClosedSegment(String reason) {
        final bytes = writer.close(
          ts: lastTsMs,
          utcTs: lastUtcMs,
          reason: reason,
        );
        final fname = formatSegmentFileName(bootId, fileSeq);
        final f = File('${dir.path}/$fname');
        f.writeAsBytesSync(bytes, flush: true);
        _originsByFile[fname] = 'migrated_jsonl';
        writtenFiles.add(f);
      }

      void rotateIfNeeded() {
        if (writer.length + 96 <= _maxSegmentBytes) return;
        flushClosedSegment('ROTATE');
        fileSeq++;
        writer = HssfWriter(
          deviceId: effectiveDevId,
          bootId: bootId,
          fileSeq: fileSeq,
          fwVer: fwVer,
          deviceDescription: HasioHssfIds.hardwareDescription,
          relTimeUnits: 'ms',
          tzOffsetMins: tzMin,
          userSchemas: HasioHssfIds.watchSchemas,
        );
        lastTsMs = 0;
        hasTimeSync = false;
        utcOffsetMs = 0;
      }

      for (final j in bootLines) {
        final type = (j['type'] as String?) ?? '';
        if (type == 'meta' || type == 'boot') continue;

        final upSec = ((j['uptime_s'] ?? j['up_s']) as num?)?.toInt() ?? 0;
        final unixSec = (j['unix_s'] as num?)?.toInt() ?? 0;
        final timeSrc = (j['time_src'] as String?) ?? 'BLE';

        int tsMs = upSec * 1000;
        if (tsMs < lastTsMs) tsMs = lastTsMs;
        lastTsMs = tsMs;

        if (type == 'time_anchor') {
          rotateIfNeeded();
          if (unixSec >= 1700000000) {
            final utcMs = unixSec * 1000;
            writer.appendTimeSync(ts: tsMs, unixUtc: utcMs, src: timeSrc);
            hasTimeSync = true;
            utcOffsetMs = utcMs - tsMs;
            lastUtcMs = utcMs;
          }
          continue;
        }

        if (type == 'sensor') {
          rotateIfNeeded();
          if (unixSec >= 1700000000) {
            final utcMs = unixSec * 1000;
            final impliedOff = utcMs - tsMs;
            if (!hasTimeSync || (impliedOff - utcOffsetMs).abs() >= 2000) {
              writer.appendTimeSync(ts: tsMs, unixUtc: utcMs, src: timeSrc);
              hasTimeSync = true;
              utcOffsetMs = impliedOff;
            }
            lastUtcMs = utcMs;
          }

          // 1. Power record (rec_18)
          final socRaw = (j['soc_pct'] ?? j['soc']) as num?;
          final vbatRaw = j['vbat_mv'] as num?;
          if (socRaw != null || vbatRaw != null) {
            final rawUsb = j['usb'];
            final usb = rawUsb is bool
                ? rawUsb
                : (rawUsb is num ? rawUsb.toInt() != 0 : false);
            final p = Uint8List(12);
            ByteData.sublistView(p)
              ..setInt64(0, tsMs, Endian.little)
              ..setUint16(
                8,
                (vbatRaw?.toInt() ?? 0).clamp(0, 65535),
                Endian.little,
              )
              ..setUint8(10, (socRaw?.toInt() ?? 0).clamp(0, 100))
              ..setUint8(11, usb ? 1 : 0);
            writer.appendPayload(HasioHssfIds.npm1300Power, p);
          }

          // 2. Steps record (rec_17)
          final stepsRaw = j['steps'] as num?;
          if (stepsRaw != null) {
            final durRaw = (j['dur_s'] as num?)?.toInt() ?? 60;
            final actStr = j['act'] as String?;
            final p = Uint8List(12);
            ByteData.sublistView(p)
              ..setInt64(0, tsMs, Endian.little)
              ..setUint16(8, stepsRaw.toInt().clamp(0, 65535), Endian.little)
              ..setUint8(10, HasioHssfIds.parseActivityCode(actStr))
              ..setUint8(11, durRaw.clamp(1, 255));
            writer.appendPayload(HasioHssfIds.bmi270Steps, p);
          }

          // 3. SHT41 record (rec_16, only when valid temp_c & rh_pct exist)
          final tempRaw = j['temp_c'] as num?;
          final rhRaw = j['rh_pct'] as num?;
          if (tempRaw != null && rhRaw != null) {
            final t100 = (tempRaw.toDouble() * 100.0).round().clamp(-4000, 12500);
            final h100 = (rhRaw.toDouble() * 100.0).round().clamp(0, 10000);
            final p = Uint8List(12);
            ByteData.sublistView(p)
              ..setInt64(0, tsMs, Endian.little)
              ..setInt16(8, t100, Endian.little)
              ..setUint16(10, h100, Endian.little);
            writer.appendPayload(HasioHssfIds.sht41, p);
          }
        }
      }

      if (writer.recordCount > 0) {
        flushClosedSegment('MIGRATE');
      }
    }

    // Strict verification pass: re-read every migrated .hssf file from disk
    int verifiedUserSamples = 0;
    int totalRecords = 0;
    bool allValid = true;

    for (final f in writtenFiles) {
      try {
        final diskBytes = f.readAsBytesSync();
        final parsed = HssfReader.parse(diskBytes, verifyCheckpoints: true);
        if (!parsed.allCrcsValid || parsed.truncated || !parsed.isCleanlyClosed) {
          allValid = false;
          break;
        }
        totalRecords += parsed.records.length;
        verifiedUserSamples += parsed.records
            .where((r) => r.id == HasioHssfIds.npm1300Power)
            .length;
      } catch (_) {
        allValid = false;
        break;
      }
    }

    if (allValid &&
        (sourceSensorLines == 0 || verifiedUserSamples >= sourceSensorLines)) {
      _migratedJsonlV1 = true;
      _saveIndexSync();
      reloadAllSegmentsSync();
      return (
        migratedSegments: writtenFiles.length,
        migratedRecords: totalRecords,
        verified: true,
      );
    }

    return (
      migratedSegments: writtenFiles.length,
      migratedRecords: totalRecords,
      verified: false,
    );
  }

  /// Prepares to receive binary chunks for `b<bootId>_<fileSeq>.hssf` at [startOffset].
  /// Returns false if [startOffset] > 0 does not match the local file length.
  bool beginSegmentSync({
    required int bootId,
    required int fileSeq,
    required int startOffset,
    required int targetSize,
  }) {
    _commitActiveRxSync(allowPartialAppend: true);

    final fname = formatSegmentFileName(bootId, fileSeq);
    final targetFile = File('${dir.path}/$fname');

    if (startOffset == 0) {
      _activeRx = _ActiveSegmentRx(
        bootId: bootId,
        fileSeq: fileSeq,
        startOffset: 0,
        targetSize: targetSize,
        stagedPart: true,
        targetFile: targetFile,
        currentOffset: 0,
      );
      return true;
    }

    if (!targetFile.existsSync() || targetFile.lengthSync() != startOffset) {
      _activeRx = null;
      return false;
    }

    _activeRx = _ActiveSegmentRx(
      bootId: bootId,
      fileSeq: fileSeq,
      startOffset: startOffset,
      targetSize: targetSize,
      stagedPart: false,
      targetFile: targetFile,
      currentOffset: startOffset,
    );
    return true;
  }

  /// Buffers a raw HSSF byte slice (`0x12` packet) for the active segment and
  /// commits to disk in a single write when the segment completes.
  bool appendSegmentChunk({
    required int bootId,
    required int fileSeq,
    required int offset,
    required Uint8List data,
  }) {
    final rx = _activeRx;
    if (rx == null ||
        rx.bootId != bootId ||
        rx.fileSeq != fileSeq ||
        rx.currentOffset != offset) {
      return false;
    }

    rx.buffer.add(Uint8List.fromList(data));
    rx.currentOffset += data.length;

    if (rx.currentOffset >= rx.targetSize) {
      _commitActiveRxSync(allowPartialAppend: false);
    }
    return true;
  }

  void _commitActiveRxSync({required bool allowPartialAppend}) {
    final rx = _activeRx;
    if (rx == null) return;

    if (!rx.stagedPart) {
      if (rx.buffer.isNotEmpty &&
          (rx.currentOffset >= rx.targetSize || allowPartialAppend)) {
        rx.targetFile.writeAsBytesSync(
          rx.buffer.takeBytes(),
          mode: FileMode.append,
          flush: true,
        );
        _originsByFile[formatSegmentFileName(rx.bootId, rx.fileSeq)] = 'watch';
        _dirtySegmentsDuringSync = true;
      }
      _activeRx = null;
      return;
    }

    if (rx.currentOffset >= rx.targetSize && rx.currentOffset >= 16) {
      try {
        final bytes = rx.buffer.takeBytes();
        HssfReader.parseHeader(bytes);

        final fname = formatSegmentFileName(rx.bootId, rx.fileSeq);
        final partFile = File('${dir.path}/$fname.part');
        partFile.writeAsBytesSync(bytes, flush: true);

        if (rx.fileSeq == 0) {
          final prefix =
              'b${rx.bootId.clamp(0, 99999).toString().padLeft(5, '0')}_';
          final staleNames = _originsByFile.entries
              .where((e) =>
                  e.key.startsWith(prefix) && e.value == 'migrated_jsonl')
              .map((e) => e.key)
              .toList();
          for (final sname in staleNames) {
            final sf = File('${dir.path}/$sname');
            if (sf.existsSync()) {
              sf.deleteSync();
            }
            _originsByFile.remove(sname);
          }
        }

        partFile.renameSync(rx.targetFile.path);
        _originsByFile[fname] = 'watch';
        _dirtySegmentsDuringSync = true;
      } catch (_) {}
    }
    _activeRx = null;
  }

  void finishSyncSession() {
    _commitActiveRxSync(allowPartialAppend: true);
    _activeRx = null;
    if (_dirtySegmentsDuringSync) {
      _dirtySegmentsDuringSync = false;
      _saveIndexSync();
      reloadAllSegmentsSync();
    }
  }

  void reloadAllSegmentsSync() {
    _segments.clear();
    _envSamples.clear();
    _powerSamples.clear();
    _stepsSamples.clear();
    _inspectorEntries.clear();
    _totalDecodedRecords = 0;

    if (!dir.existsSync()) return;

    final hssfFiles = <({int bootId, int fileSeq, String name, File file})>[];
    for (final ent in dir.listSync()) {
      if (ent is! File) continue;
      final name = ent.uri.pathSegments.isNotEmpty
          ? ent.uri.pathSegments.last
          : ent.path.split('/').last;
      final parsedName = parseSegmentFileName(name);
      if (parsedName != null) {
        hssfFiles.add((
          bootId: parsedName.bootId,
          fileSeq: parsedName.fileSeq,
          name: name,
          file: ent,
        ));
      }
    }

    hssfFiles.sort((a, b) {
      final bc = a.bootId.compareTo(b.bootId);
      return bc != 0 ? bc : a.fileSeq.compareTo(b.fileSeq);
    });

    final ringInspector = <HssfInspectorEntry>[];

    for (final item in hssfFiles) {
      try {
        final bytes = item.file.readAsBytesSync();
        if (bytes.length < HssfReader.fixedHeaderSize) continue;
        final parsed = HssfReader.parse(bytes, verifyCheckpoints: true);
        final hdr = parsed.header;
        final origin = _originsByFile[item.name] ?? 'watch';

        DateTime? firstDt;
        DateTime? lastDt;

        for (final rec in parsed.records) {
          _totalDecodedRecords++;
          final utcMs = rec.utcTs;
          if (utcMs != null && utcMs >= 1700000000000) {
            final dt =
                DateTime.fromMillisecondsSinceEpoch(utcMs, isUtc: true).toLocal();
            firstDt ??= dt;
            lastDt = dt;
          }

          String summaryText;
          if (rec.id == HasioHssfIds.sht41 && rec.payload.length >= 12) {
            final bd = rec.payloadData;
            final tC = bd.getInt16(8, Endian.little) / 100.0;
            final rh = bd.getUint16(10, Endian.little) / 100.0;
            _envSamples.add(
              HssfEnvSample(
                bootId: hdr.bootId,
                tsMs: rec.ts,
                utcMs: utcMs,
                tempC: tC,
                rhPct: rh,
              ),
            );
            summaryText =
                '${tC.toStringAsFixed(2)} °C · ${rh.toStringAsFixed(1)}% RH';
          } else if (rec.id == HasioHssfIds.npm1300Power &&
              rec.payload.length >= 12) {
            final bd = rec.payloadData;
            final vbat = bd.getUint16(8, Endian.little);
            final soc = bd.getUint8(10);
            final usb = bd.getUint8(11) != 0;
            _powerSamples.add(
              HssfPowerSample(
                bootId: hdr.bootId,
                tsMs: rec.ts,
                utcMs: utcMs,
                vbatMv: vbat,
                socPct: soc,
                usbPresent: usb,
              ),
            );
            summaryText =
                '$soc% · ${(vbat / 1000.0).toStringAsFixed(3)} V${usb ? " · USB" : ""}';
          } else if (rec.id == HasioHssfIds.bmi270Steps &&
              rec.payload.length >= 12) {
            final bd = rec.payloadData;
            final st = bd.getUint16(8, Endian.little);
            final act = bd.getUint8(10);
            final dur = bd.getUint8(11);
            _stepsSamples.add(
              HssfStepsSample(
                bootId: hdr.bootId,
                tsMs: rec.ts,
                utcMs: utcMs,
                steps: st,
                activityCode: act,
                durSec: dur,
              ),
            );
            summaryText =
                '+$st steps · ${HasioHssfIds.activityLabel(act)} (${dur}s)';
          } else if (rec.id == HssfRecordIds.timeSync &&
              rec.payload.length >= 32) {
            final f = rec.decodeFields();
            final src = f['src'] ?? 'BLE';
            summaryText = 'Clock synced ($src) · Boot #${hdr.bootId}';
          } else if (rec.id == HssfRecordIds.crcCheckpoint &&
              rec.payload.length >= 19) {
            final bd = rec.payloadData;
            final blk = bd.getUint32(11, Endian.little);
            final crc = bd.getUint32(15, Endian.little);
            summaryText =
                'CRC block $blk B · 0x${crc.toRadixString(16).padLeft(8, '0').toUpperCase()}';
          } else if (rec.id == HssfRecordIds.summary &&
              rec.payload.length >= 44) {
            final f = rec.decodeFields();
            summaryText =
                'Summary (${f['close_reason']}) · ${f['record_count']} records';
          } else {
            summaryText = '${rec.schema.name} (${rec.payload.length} B)';
          }

          ringInspector.add(
            HssfInspectorEntry(
              segmentFileName: item.name,
              bootId: hdr.bootId,
              fileSeq: hdr.fileSeq,
              recordId: rec.id,
              recordName: rec.schema.name,
              byteOffset: rec.offset,
              wireLength: 1 + rec.payload.length,
              tsMs: rec.ts,
              utcMs: utcMs,
              summaryText: summaryText,
              rawPayload: Uint8List.fromList(rec.payload),
              schema: rec.schema,
            ),
          );
          if (ringInspector.length > _maxInspectorEntries * 2) {
            ringInspector.removeRange(
              0,
              ringInspector.length - _maxInspectorEntries,
            );
          }
        }

        _segments.add(
          HssfSegmentSummary(
            fileName: item.name,
            filePath: item.file.path,
            bootId: hdr.bootId,
            fileSeq: hdr.fileSeq,
            byteSize: bytes.length,
            origin: origin,
            deviceId: hdr.deviceId,
            fwVer: hdr.fwVer,
            tzOffsetMins: hdr.tzOffsetMins,
            headerCrc32: hdr.headerCrc32,
            dataOffset: hdr.dataOffset,
            rawHeaderText: hdr.rawText,
            recordCount: parsed.records.length,
            verifiedCheckpoints: parsed.verifiedCheckpoints,
            crcValid: parsed.allCrcsValid,
            cleanlyClosed: parsed.isCleanlyClosed,
            truncated: parsed.truncated,
            closeReason: parsed.summary?.closeReason,
            firstDateTime: firstDt,
            lastDateTime: lastDt,
          ),
        );
      } catch (_) {
        // Ignore unreadable/corrupt stray file without crashing UI
      }
    }

    int cmpTime(int? ua, int ba, int ta, int? ub, int bb, int tb) {
      final va = ua != null && ua >= 1700000000000;
      final vb = ub != null && ub >= 1700000000000;
      if (va && vb && ua != ub) return ua.compareTo(ub);
      final bc = ba.compareTo(bb);
      return bc != 0 ? bc : ta.compareTo(tb);
    }

    _envSamples.sort(
      (a, b) => cmpTime(a.utcMs, a.bootId, a.tsMs, b.utcMs, b.bootId, b.tsMs),
    );
    _powerSamples.sort(
      (a, b) => cmpTime(a.utcMs, a.bootId, a.tsMs, b.utcMs, b.bootId, b.tsMs),
    );
    _stepsSamples.sort(
      (a, b) => cmpTime(a.utcMs, a.bootId, a.tsMs, b.utcMs, b.bootId, b.tsMs),
    );

    final startKeep = math.max(0, ringInspector.length - _maxInspectorEntries);
    _inspectorEntries.addAll(ringInspector.sublist(startKeep));
  }
}
