import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';
import 'package:hssf/hssf.dart';

abstract final class HasioHssfIds {
  static const int sht41 = 16;
  static const int bmi270Steps = 17;
  static const int npm1300Power = 18;
  static const int sportsSessionEvent = 19;
  static const int sportsSessionHr = 20;

  static String activityLabel(int code) => switch (code) {
        0 => 'STILL',
        1 => 'WALK',
        2 => 'RUN',
        _ => 'UNK',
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

class HssfSportsEventSample {
  final int bootId;
  final int tsMs;
  final int? utcMs;
  final int sessionId;
  final String event;

  const HssfSportsEventSample({
    required this.bootId,
    required this.tsMs,
    required this.utcMs,
    required this.sessionId,
    required this.event,
  });

  DateTime get dateTime => utcMs != null && utcMs! >= 1700000000000
      ? DateTime.fromMillisecondsSinceEpoch(utcMs!, isUtc: true).toLocal()
      : DateTime.fromMillisecondsSinceEpoch(tsMs);
}

class HssfSportsHrSample {
  final int bootId;
  final int tsMs;
  final int? utcMs;
  final int sessionId;
  final int avgBpm;
  final int minBpm;
  final int maxBpm;
  final int samples;

  const HssfSportsHrSample({
    required this.bootId,
    required this.tsMs,
    required this.utcMs,
    required this.sessionId,
    required this.avgBpm,
    required this.minBpm,
    required this.maxBpm,
    required this.samples,
  });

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

class HssfParsedHeaderSection {
  final Map<String, String> metadata;
  final List<HssfRecordSchema> schemas;
  final List<String> extraLines;

  const HssfParsedHeaderSection({
    required this.metadata,
    required this.schemas,
    required this.extraLines,
  });

  bool get isEmpty => metadata.isEmpty && schemas.isEmpty && extraLines.isEmpty;
}

/// Manages byte-exact `.hssf` segment files in `<filesDir>/hssf/`, incremental
/// BLE binary slice appending, and fast decoded time-series & inspector views.
class HssfStore {
  static const int _maxInspectorEntries = 2500;

  final Directory dir;

  final List<HssfSegmentSummary> _segments = [];
  final List<HssfEnvSample> _envSamples = [];
  final List<HssfPowerSample> _powerSamples = [];
  final List<HssfStepsSample> _stepsSamples = [];
  final List<HssfSportsEventSample> _sportsEvents = [];
  final List<HssfSportsHrSample> _sportsHrSamples = [];
  final List<HssfInspectorEntry> _inspectorEntries = [];
  int _totalDecodedRecords = 0;

  _ActiveSegmentRx? _activeRx;
  bool _dirtySegmentsDuringSync = false;

  HssfStore(this.dir);

  List<HssfSegmentSummary> get segments => List.unmodifiable(_segments);
  List<HssfEnvSample> get envSamples => List.unmodifiable(_envSamples);
  List<HssfPowerSample> get powerSamples => List.unmodifiable(_powerSamples);
  List<HssfStepsSample> get stepsSamples => List.unmodifiable(_stepsSamples);
  List<HssfSportsEventSample> get sportsEvents =>
      List.unmodifiable(_sportsEvents);
  List<HssfSportsHrSample> get sportsHrSamples =>
      List.unmodifiable(_sportsHrSamples);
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

  static String summarizeRecord(HssfRecord rec, {required int bootId}) {
    if (rec.id == HasioHssfIds.sht41 && rec.payload.length >= 12) {
      final bd = rec.payloadData;
      final tC = bd.getInt16(8, Endian.little) / 100.0;
      final rh = bd.getUint16(10, Endian.little) / 100.0;
      return '${tC.toStringAsFixed(2)} °C · ${rh.toStringAsFixed(1)}% RH';
    }
    if (rec.id == HasioHssfIds.npm1300Power && rec.payload.length >= 12) {
      final bd = rec.payloadData;
      final vbat = bd.getUint16(8, Endian.little);
      final soc = bd.getUint8(10);
      final usb = bd.getUint8(11) != 0;
      return '$soc% · ${(vbat / 1000.0).toStringAsFixed(3)} V${usb ? " · USB" : ""}';
    }
    if (rec.id == HasioHssfIds.bmi270Steps && rec.payload.length >= 12) {
      final bd = rec.payloadData;
      final st = bd.getUint16(8, Endian.little);
      final act = bd.getUint8(10);
      final dur = bd.getUint8(11);
      return '+$st steps · ${HasioHssfIds.activityLabel(act)} (${dur}s)';
    }
    if (rec.id == HasioHssfIds.sportsSessionEvent && rec.payload.length >= 20) {
      final bd = rec.payloadData;
      final sid = bd.getUint32(8, Endian.little);
      int evEnd = 20;
      while (evEnd > 12 && rec.payload[evEnd - 1] == 0) {
        evEnd--;
      }
      final evStr = String.fromCharCodes(rec.payload.sublist(12, evEnd));
      return 'Session #$sid · $evStr';
    }
    if (rec.id == HasioHssfIds.sportsSessionHr && rec.payload.length >= 16) {
      final bd = rec.payloadData;
      final sid = bd.getUint32(8, Endian.little);
      final avg = bd.getUint8(12);
      final min = bd.getUint8(13);
      final max = bd.getUint8(14);
      final smp = bd.getUint8(15);
      return '$avg bpm ($min–$max · ${smp}s) · #$sid';
    }
    if (rec.id == HssfRecordIds.timeSync && rec.payload.length >= 32) {
      final f = rec.decodeFields();
      final src = f['src'] ?? 'BLE';
      return 'Clock synced ($src) · Boot #$bootId';
    }
    if (rec.id == HssfRecordIds.crcCheckpoint && rec.payload.length >= 19) {
      final bd = rec.payloadData;
      final blk = bd.getUint32(11, Endian.little);
      final crc = bd.getUint32(15, Endian.little);
      return 'CRC block $blk B · 0x${crc.toRadixString(16).padLeft(8, '0').toUpperCase()}';
    }
    if (rec.id == HssfRecordIds.summary && rec.payload.length >= 44) {
      final f = rec.decodeFields();
      return 'Summary (${f['close_reason']}) · ${f['record_count']} records';
    }
    return '${rec.schema.name} (${rec.payload.length} B)';
  }

  /// Parses the plain ASCII flexible header text into structured metadata
  /// entries and decoded [HssfRecordSchema] definitions for rich UI display.
  static HssfParsedHeaderSection parseHeaderText(String rawHeaderText) {
    final metadata = <String, String>{};
    final schemas = <HssfRecordSchema>[];
    final extraLines = <String>[];

    for (final rawLine in rawHeaderText.split('\n')) {
      final line = rawLine.trim();
      if (line.isEmpty) continue;
      final eq = line.indexOf('=');
      if (eq <= 0) {
        extraLines.add(line);
        continue;
      }
      final key = line.substring(0, eq).trim();
      final val = line.substring(eq + 1).trim();
      if (key.startsWith('rec_')) {
        final id = int.tryParse(key.substring(4));
        if (id != null) {
          try {
            schemas.add(HssfRecordSchema.parse(id, val));
            continue;
          } catch (_) {}
        }
      }
      metadata[key] = val;
    }

    schemas.sort((a, b) => a.id.compareTo(b.id));
    return HssfParsedHeaderSection(
      metadata: Map.unmodifiable(metadata),
      schemas: List.unmodifiable(schemas),
      extraLines: List.unmodifiable(extraLines),
    );
  }

  /// Loads every decoded record from a single `.hssf` segment file on disk
  /// (unaffected by the global inspector ring-buffer cap).
  static List<HssfInspectorEntry> loadSegmentRecordsSync(
    HssfSegmentSummary segment,
  ) {
    try {
      final file = File(segment.filePath);
      if (!file.existsSync()) return const [];
      final bytes = file.readAsBytesSync();
      if (bytes.length < HssfReader.fixedHeaderSize) return const [];
      final parsed = HssfReader.parse(bytes, verifyCheckpoints: true);
      final hdr = parsed.header;
      final out = <HssfInspectorEntry>[];
      for (final rec in parsed.records) {
        out.add(
          HssfInspectorEntry(
            segmentFileName: segment.fileName,
            bootId: hdr.bootId,
            fileSeq: hdr.fileSeq,
            recordId: rec.id,
            recordName: rec.schema.name,
            byteOffset: rec.offset,
            wireLength: 1 + rec.payload.length,
            tsMs: rec.ts,
            utcMs: rec.utcTs,
            summaryText: summarizeRecord(rec, bootId: hdr.bootId),
            rawPayload: Uint8List.fromList(rec.payload),
            schema: rec.schema,
          ),
        );
      }
      return out;
    } catch (_) {
      return const [];
    }
  }

  /// Highest `(bootId, fileSeq, byteOffset)` mirrored on disk.
  ({int bootId, int fileSeq, int byteOffset}) get watchSyncCursor {
    if (_segments.isEmpty) {
      return (bootId: 0, fileSeq: 0, byteOffset: 0);
    }
    final last = _segments.last;
    return (
      bootId: last.bootId,
      fileSeq: last.fileSeq,
      byteOffset: last.byteSize,
    );
  }

  Future<void> initAndLoad() async {
    if (!dir.existsSync()) {
      dir.createSync(recursive: true);
    }
    _cleanTemporaryFilesSync();
    reloadAllSegmentsSync();
  }

  void _cleanTemporaryFilesSync() {
    try {
      for (final ent in dir.listSync()) {
        if (ent is File &&
            (ent.path.endsWith('.hssf.part') ||
                ent.path.endsWith('/_index.json'))) {
          ent.deleteSync();
        }
      }
    } catch (_) {}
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
        partFile.renameSync(rx.targetFile.path);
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
      reloadAllSegmentsSync();
    }
  }

  void reloadAllSegmentsSync() {
    _segments.clear();
    _envSamples.clear();
    _powerSamples.clear();
    _stepsSamples.clear();
    _sportsEvents.clear();
    _sportsHrSamples.clear();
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

          final summaryText = summarizeRecord(rec, bootId: hdr.bootId);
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
          } else if (rec.id == HasioHssfIds.sportsSessionEvent &&
              rec.payload.length >= 20) {
            final bd = rec.payloadData;
            final sid = bd.getUint32(8, Endian.little);
            int evEnd = 20;
            while (evEnd > 12 && rec.payload[evEnd - 1] == 0) {
              evEnd--;
            }
            final evStr = String.fromCharCodes(rec.payload.sublist(12, evEnd));
            _sportsEvents.add(
              HssfSportsEventSample(
                bootId: hdr.bootId,
                tsMs: rec.ts,
                utcMs: utcMs,
                sessionId: sid,
                event: evStr,
              ),
            );
          } else if (rec.id == HasioHssfIds.sportsSessionHr &&
              rec.payload.length >= 16) {
            final bd = rec.payloadData;
            final sid = bd.getUint32(8, Endian.little);
            final avg = bd.getUint8(12);
            final min = bd.getUint8(13);
            final max = bd.getUint8(14);
            final smp = bd.getUint8(15);
            _sportsHrSamples.add(
              HssfSportsHrSample(
                bootId: hdr.bootId,
                tsMs: rec.ts,
                utcMs: utcMs,
                sessionId: sid,
                avgBpm: avg,
                minBpm: min,
                maxBpm: max,
                samples: smp,
              ),
            );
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
    _sportsEvents.sort(
      (a, b) => cmpTime(a.utcMs, a.bootId, a.tsMs, b.utcMs, b.bootId, b.tsMs),
    );
    _sportsHrSamples.sort(
      (a, b) => cmpTime(a.utcMs, a.bootId, a.tsMs, b.utcMs, b.bootId, b.tsMs),
    );

    final startKeep = math.max(0, ringInspector.length - _maxInspectorEntries);
    _inspectorEntries.addAll(ringInspector.sublist(startKeep));
  }
}
