import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:hssf/hssf.dart';
import 'package:intl/intl.dart';
import '../services/hasio_ble_service.dart';
import '../services/hssf_store.dart';
import '../services/telemetry_upload_service.dart';
import '../theme/app_theme.dart';
import 'telemetry_screen.dart';

/// Filters [records] by optional [recordIdFilter] and sorts them by timestamp
/// in [ascending] (oldest first) or descending (newest first) order.
List<HssfInspectorEntry> filterAndSortHssfSegmentRecords(
  List<HssfInspectorEntry> records, {
  int? recordIdFilter,
  required bool ascending,
}) {
  final filtered = recordIdFilter == null
      ? List<HssfInspectorEntry>.from(records)
      : records.where((e) => e.recordId == recordIdFilter).toList();

  int cmp(HssfInspectorEntry a, HssfInspectorEntry b) {
    final aValidUtc = a.utcMs != null && a.utcMs! >= 1700000000000;
    final bValidUtc = b.utcMs != null && b.utcMs! >= 1700000000000;
    int res;
    if (aValidUtc && bValidUtc && a.utcMs != b.utcMs) {
      res = a.utcMs!.compareTo(b.utcMs!);
    } else if (a.tsMs != b.tsMs) {
      res = a.tsMs.compareTo(b.tsMs);
    } else {
      res = a.byteOffset.compareTo(b.byteOffset);
    }
    return ascending ? res : -res;
  }

  filtered.sort(cmp);
  return filtered;
}

/// Human-friendly display label for a standard HSSF flexible header metadata key.
String formatHssfMetadataKey(String key) {
  return switch (key) {
    'device_id' => 'Device ID',
    'device_description' => 'Device',
    'fw_ver' => 'Firmware',
    'boot_id' => 'Boot ID',
    'file_seq' => 'File Seq',
    'rel_time_units' => 'Time Units',
    'tz_offset_mins' => 'Timezone Offset',
    _ => key
        .split('_')
        .where((p) => p.isNotEmpty)
        .map((p) => '${p[0].toUpperCase()}${p.substring(1)}')
        .join(' '),
  };
}

/// Formats known HSSF header metadata values cleanly for UI display.
String formatHssfMetadataValue(String key, String value) {
  if (key == 'tz_offset_mins') {
    final mins = int.tryParse(value);
    if (mins != null) {
      final sign = mins >= 0 ? '+' : '-';
      final absMins = mins.abs();
      final h = (absMins ~/ 60).toString().padLeft(2, '0');
      final m = (absMins % 60).toString().padLeft(2, '0');
      return 'UTC$sign$h:$m';
    }
  }
  return value;
}

/// Formats an [HssfInspectorEntry]'s decoded payload fields into clean
/// human-readable rows (preserving raw scaled integers as muted context).
List<({String label, String value, String? raw})> formatDecodedRecordFields(
  HssfInspectorEntry e,
) {
  final fields = e.decodeFields();
  final rows = <({String label, String value, String? raw})>[];

  String fmtUptimeMs(int ms) {
    final clamped = ms < 0 ? 0 : ms;
    final totalSec = clamped ~/ 1000;
    final remMs = clamped % 1000;
    final msStr = remMs.toString().padLeft(3, '0');
    if (totalSec < 60) return '$totalSec.${msStr}s';
    if (totalSec < 3600) {
      return '${totalSec ~/ 60}m ${totalSec % 60}.${msStr}s';
    }
    final h = totalSec ~/ 3600;
    final m = (totalSec % 3600) ~/ 60;
    final s = totalSec % 60;
    if (h < 24) return '${h}h ${m}m $s.${msStr}s';
    final d = h ~/ 24;
    return '${d}d ${h % 24}h ${m}m ${s}s';
  }

  String fmtHex32(Object? v) {
    if (v is int) {
      return '0x${(v & 0xFFFFFFFF).toRadixString(16).padLeft(8, '0').toUpperCase()}';
    }
    return '$v';
  }

  final tsVal = fields['ts'];
  if (tsVal is int) {
    rows.add((
      label: 'Uptime',
      value: fmtUptimeMs(tsVal),
      raw: '$tsVal ms',
    ));
  }

  if (e.recordId == HasioHssfIds.sht41 &&
      fields['temp_c_x100'] is int &&
      fields['rh_pct_x100'] is int) {
    final rawT = fields['temp_c_x100'] as int;
    final rawRh = fields['rh_pct_x100'] as int;
    rows.add((
      label: 'Temperature',
      value: '${(rawT / 100.0).toStringAsFixed(2)} °C',
      raw: '$rawT',
    ));
    rows.add((
      label: 'Humidity',
      value: '${(rawRh / 100.0).toStringAsFixed(2)}% RH',
      raw: '$rawRh',
    ));
    return rows;
  }

  if (e.recordId == HasioHssfIds.npm1300Power &&
      fields['vbat_mv'] is int &&
      fields['soc_pct'] is int) {
    final vbat = fields['vbat_mv'] as int;
    final soc = fields['soc_pct'] as int;
    final usb = fields['usb_present'];
    final usbOn = usb == true || (usb is int && usb != 0);
    rows.add((
      label: 'Battery Voltage',
      value: '${(vbat / 1000.0).toStringAsFixed(3)} V',
      raw: '$vbat mV',
    ));
    rows.add((label: 'State of Charge', value: '$soc%', raw: null));
    rows.add((
      label: 'Power Source',
      value: usbOn ? 'USB' : 'Battery',
      raw: null,
    ));
    return rows;
  }

  if (e.recordId == HasioHssfIds.bmi270Steps &&
      fields['steps'] is int &&
      fields['activity'] is int &&
      fields['dur_s'] is int) {
    final steps = fields['steps'] as int;
    final act = fields['activity'] as int;
    final dur = fields['dur_s'] as int;
    rows.add((label: 'Steps', value: '+$steps', raw: null));
    rows.add((
      label: 'Activity',
      value: HasioHssfIds.activityLabel(act),
      raw: 'code $act',
    ));
    rows.add((label: 'Interval', value: '${dur}s', raw: null));
    return rows;
  }

  if (e.recordId == HasioHssfIds.sportsSessionEvent &&
      fields['session_id'] is int) {
    rows.add((label: 'Session', value: '#${fields['session_id']}', raw: null));
    if (fields.containsKey('event')) {
      rows.add((label: 'Event', value: '${fields['event']}', raw: null));
    }
    return rows;
  }

  if (e.recordId == HasioHssfIds.sportsSessionHr &&
      fields['session_id'] is int &&
      fields['avg_bpm'] is int) {
    rows.add((label: 'Session', value: '#${fields['session_id']}', raw: null));
    rows.add((
      label: 'Average HR',
      value: '${fields['avg_bpm']} bpm',
      raw: null,
    ));
    if (fields['min_bpm'] is int && fields['max_bpm'] is int) {
      rows.add((
        label: 'Range',
        value: '${fields['min_bpm']}–${fields['max_bpm']} bpm',
        raw: null,
      ));
    }
    if (fields['samples'] is int) {
      rows.add((label: 'Samples', value: '${fields['samples']}', raw: null));
    }
    return rows;
  }

  for (final entry in fields.entries) {
    if (entry.key == 'ts' && tsVal is int) continue;
    final k = entry.key;
    final v = entry.value;
    if (k == 'crc32') {
      rows.add((label: 'CRC32', value: fmtHex32(v), raw: null));
    } else if (k == 'unix_utc' && v is int && v >= 1700000000000) {
      final dt = DateTime.fromMillisecondsSinceEpoch(v, isUtc: true).toLocal();
      rows.add((
        label: 'UTC Sync',
        value: DateFormat('yyyy-MM-dd HH:mm:ss').format(dt),
        raw: '$v',
      ));
    } else if (k == 'first_utc_ts' && v is int && v >= 1700000000000) {
      final dt = DateTime.fromMillisecondsSinceEpoch(v, isUtc: true).toLocal();
      rows.add((
        label: 'First Record',
        value: DateFormat('yyyy-MM-dd HH:mm:ss').format(dt),
        raw: '$v',
      ));
    } else if (k == 'utc_ts' && v is int && v >= 1700000000000) {
      final dt = DateTime.fromMillisecondsSinceEpoch(v, isUtc: true).toLocal();
      rows.add((
        label: 'Closed At',
        value: DateFormat('yyyy-MM-dd HH:mm:ss').format(dt),
        raw: '$v',
      ));
    } else {
      rows.add((
        label: formatHssfMetadataKey(k),
        value: '$v',
        raw: null,
      ));
    }
  }

  return rows;
}

class HssfSegmentDetailScreen extends StatefulWidget {
  final HssfSegmentSummary segment;
  final HasioBleService? ble;
  final TelemetryUploadService? upload;
  final bool isNewest;

  /// Optional preloaded records (primarily for testing or in-memory inspection).
  final List<HssfInspectorEntry>? initialRecords;

  const HssfSegmentDetailScreen({
    super.key,
    required this.segment,
    this.ble,
    this.upload,
    required this.isNewest,
    this.initialRecords,
  });

  @override
  State<HssfSegmentDetailScreen> createState() =>
      _HssfSegmentDetailScreenState();
}

class _HssfSegmentDetailScreenState extends State<HssfSegmentDetailScreen> {
  static const double _cardRadius = 14;

  final ScrollController _scrollCtrl = ScrollController();

  late HssfSegmentSummary _segment;
  late List<HssfInspectorEntry> _allRecords;
  int? _selectedRecordId; // null = All
  bool _sortAscending = false; // false = Newest first (descending)
  bool _headerExpanded = false;

  @override
  void initState() {
    super.initState();
    _segment = widget.segment;
    _allRecords = _loadRecords(_segment);
    widget.ble?.addListener(_onServiceUpdated);
    widget.upload?.addListener(_onServiceUpdated);
  }

  @override
  void dispose() {
    widget.ble?.removeListener(_onServiceUpdated);
    widget.upload?.removeListener(_onServiceUpdated);
    _scrollCtrl.dispose();
    super.dispose();
  }

  void _onServiceUpdated() {
    if (!mounted) return;
    final ble = widget.ble;
    if (ble != null) {
      HssfSegmentSummary? updated;
      for (final s in ble.hssfSegments) {
        if (s.fileName == _segment.fileName) {
          updated = s;
          break;
        }
      }
      if (updated != null &&
          (updated.byteSize != _segment.byteSize ||
              updated.recordCount != _segment.recordCount ||
              updated.cleanlyClosed != _segment.cleanlyClosed)) {
        _segment = updated;
        _allRecords = _loadRecords(_segment);
      }
    }
    setState(() {});
  }

  List<HssfInspectorEntry> _loadRecords(HssfSegmentSummary seg) {
    if (widget.initialRecords != null) {
      return List<HssfInspectorEntry>.from(widget.initialRecords!);
    }
    final fromDisk = HssfStore.loadSegmentRecordsSync(seg);
    if (fromDisk.isNotEmpty) {
      return fromDisk;
    }
    final ble = widget.ble;
    if (ble != null) {
      return ble.hssfInspectorEntries
          .where((e) => e.segmentFileName == seg.fileName)
          .toList();
    }
    return const [];
  }

  static String _formatBytes(int bytes) {
    if (bytes < 1024) return '$bytes B';
    if (bytes < 1024 * 1024) {
      return '${(bytes / 1024.0).toStringAsFixed(1)} KB';
    }
    return '${(bytes / (1024.0 * 1024.0)).toStringAsFixed(2)} MB';
  }

  static String _formatInt(int value) => NumberFormat.decimalPattern().format(value);

  static int _typeSortOrder(int id) {
    return switch (id) {
      HasioHssfIds.sportsSessionEvent => 0,
      HasioHssfIds.sportsSessionHr => 1,
      HasioHssfIds.sht41 => 2,
      HasioHssfIds.bmi270Steps => 3,
      HasioHssfIds.npm1300Power => 4,
      HssfRecordIds.timeSync => 5,
      HssfRecordIds.summary => 6,
      HssfRecordIds.crcCheckpoint => 7,
      _ => 100 + id,
    };
  }

  static String _formatUptime(int totalSeconds) {
    final s = totalSeconds.clamp(0, 99999999);
    if (s < 60) return '${s}s';
    if (s < 3600) return '${s ~/ 60}m ${s % 60}s';
    final h = s ~/ 3600;
    final m = (s % 3600) ~/ 60;
    final remS = s % 60;
    if (h < 24) return '${h}h ${m}m ${remS}s';
    final d = h ~/ 24;
    return '${d}d ${h % 24}h ${m}m';
  }

  static String _formatShortTimestamp(DateTime dt, DateTime now) {
    final sameDay =
        dt.year == now.year && dt.month == now.month && dt.day == now.day;
    return sameDay
        ? DateFormat('HH:mm:ss').format(dt)
        : DateFormat('dd MMM HH:mm').format(dt);
  }

  List<({int id, String name, int count})> _availableRecordTypes() {
    final counts = <int, int>{};
    final names = <int, String>{};
    for (final r in _allRecords) {
      counts[r.recordId] = (counts[r.recordId] ?? 0) + 1;
      names[r.recordId] = r.recordName;
    }
    final list = counts.entries
        .map((e) => (id: e.key, name: names[e.key]!, count: e.value))
        .toList();
    list.sort((a, b) => _typeSortOrder(a.id).compareTo(_typeSortOrder(b.id)));
    return list;
  }

  Widget _buildSurface({required Widget child}) {
    return Container(
      decoration: BoxDecoration(
        color: WatchTheme.surface,
        borderRadius: BorderRadius.circular(_cardRadius),
        border: Border.all(color: WatchTheme.borderSubtle),
      ),
      clipBehavior: Clip.antiAlias,
      child: child,
    );
  }

  Widget _buildDetailRow(
    String label,
    String value, {
    String? subValue,
    bool showDivider = false,
  }) {
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 8),
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              SizedBox(
                width: 118,
                child: Text(
                  label,
                  style: const TextStyle(
                    fontSize: 13,
                    color: WatchTheme.textMuted,
                  ),
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.end,
                  children: [
                    Text(
                      value,
                      textAlign: TextAlign.right,
                      style: WatchTheme.monoValue(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w600,
                        color: WatchTheme.textPrimary,
                      ),
                    ),
                    if (subValue != null) ...[
                      const SizedBox(height: 1),
                      Text(
                        subValue,
                        textAlign: TextAlign.right,
                        style: WatchTheme.monoMicro(
                          fontSize: 11.5,
                          color: WatchTheme.textDim,
                        ),
                      ),
                    ],
                  ],
                ),
              ),
            ],
          ),
        ),
        if (showDivider)
          const Divider(height: 1, indent: 14, endIndent: 14),
      ],
    );
  }

  Widget _buildFileInfoCard(BuildContext context, DateTime now) {
    final s = _segment;
    final segStatus = classifyHssfSegmentState(s, isNewest: widget.isNewest);
    final statusColor = switch (segStatus.state) {
      HssfSegmentDisplayState.crcError => WatchTheme.alertRed,
      HssfSegmentDisplayState.sealed => WatchTheme.statusGreen,
      HssfSegmentDisplayState.active => WatchTheme.plotBlue,
      HssfSegmentDisplayState.unsealed => WatchTheme.accentAmber,
    };

    final upload = widget.upload;
    final up = upload?.progressForSegment(s);
    String? uploadVal;
    String? uploadSub;
    if (upload != null && up != null) {
      uploadVal = switch (up.state) {
        HssfUploadSyncState.synced =>
          '${_formatBytes(up.syncedBytesClamped)} / ${_formatBytes(up.totalBytes)} (100%)',
        HssfUploadSyncState.partial =>
          '${_formatBytes(up.syncedBytesClamped)} / ${_formatBytes(up.totalBytes)} (${up.percent}%)',
        HssfUploadSyncState.collision => 'Collision',
        HssfUploadSyncState.notUploaded => 'Not uploaded (0%)',
      };
      uploadSub = up.updatedAt != null
          ? '${up.serverStatus.isNotEmpty ? "${up.serverStatus} · " : ""}${DateFormat('dd MMM HH:mm').format(up.updatedAt!)}'
          : (upload.isConfigured
              ? 'Pending next upload'
              : 'Remote server not set');
    }

    final spanStr = (s.firstDateTime != null && s.lastDateTime != null)
        ? formatHssfSegmentTimeSpan(s.firstDateTime!, s.lastDateTime!, now)
        : null;

    final recCount = _allRecords.isNotEmpty ? _allRecords.length : s.recordCount;

    final rows = <({String label, String value, String? subValue})>[
      (label: 'Boot', value: '#${s.bootId}', subValue: null),
      (label: 'Seq', value: '${s.fileSeq}', subValue: null),
      (
        label: 'Segment Size',
        value: '${_formatBytes(s.byteSize)} (${s.byteSize} B)',
        subValue: null,
      ),
      (label: 'Records', value: '$recCount', subValue: null),
      if (spanStr != null) (label: 'Time Span', value: spanStr, subValue: null),
      if (uploadVal != null)
        (label: 'Remote Upload', value: uploadVal, subValue: uploadSub),
    ];

    return _buildSurface(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(14, 10, 14, 10),
            child: Row(
              children: [
                const Text(
                  'File Info',
                  style: TextStyle(
                    fontSize: 13.5,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textPrimary,
                  ),
                ),
                const Spacer(),
                Text(
                  segStatus.badge,
                  style: TextStyle(
                    fontSize: 11.5,
                    fontWeight: FontWeight.w700,
                    letterSpacing: 0.3,
                    color: statusColor,
                  ),
                ),
              ],
            ),
          ),
          const Divider(height: 1),
          for (int i = 0; i < rows.length; i++)
            _buildDetailRow(
              rows[i].label,
              rows[i].value,
              subValue: rows[i].subValue,
              showDivider: i < rows.length - 1,
            ),
        ],
      ),
    );
  }

  Widget _buildFormattedHeaderCard(BuildContext context) {
    final parsed = HssfStore.parseHeaderText(_segment.rawHeaderText);
    if (parsed.isEmpty) {
      return const SizedBox.shrink();
    }

    final displayMetadata = parsed.metadata.entries
        .where((e) => e.key != 'boot_id' && e.key != 'file_seq')
        .toList();

    return _buildSurface(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          InkWell(
            onTap: () => setState(() => _headerExpanded = !_headerExpanded),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(14, 11, 12, 11),
              child: Row(
                children: [
                  const Text(
                    'HSSF Header',
                    style: TextStyle(
                      fontSize: 13.5,
                      fontWeight: FontWeight.w600,
                      color: WatchTheme.textPrimary,
                    ),
                  ),
                  const Spacer(),
                  if (parsed.schemas.isNotEmpty) ...[
                    Text(
                      '${parsed.schemas.length} schemas',
                      style: WatchTheme.monoMicro(
                        fontSize: 12,
                        color: WatchTheme.textDim,
                      ),
                    ),
                    const SizedBox(width: 4),
                  ],
                  Icon(
                    _headerExpanded
                        ? Icons.keyboard_arrow_up
                        : Icons.keyboard_arrow_down,
                    size: 20,
                    color: WatchTheme.textMuted,
                  ),
                ],
              ),
            ),
          ),
          if (_headerExpanded) ...[
            const Divider(height: 1),
            for (int i = 0; i < displayMetadata.length; i++)
              _buildDetailRow(
                formatHssfMetadataKey(displayMetadata[i].key),
                formatHssfMetadataValue(
                  displayMetadata[i].key,
                  displayMetadata[i].value,
                ),
                showDivider:
                    i < displayMetadata.length - 1 || parsed.schemas.isNotEmpty,
              ),
            if (parsed.schemas.isNotEmpty) ...[
              const Padding(
                padding: EdgeInsets.fromLTRB(14, 10, 14, 4),
                child: Text(
                  'RECORD SCHEMAS',
                  style: TextStyle(
                    fontSize: 11,
                    fontWeight: FontWeight.w700,
                    letterSpacing: 0.6,
                    color: WatchTheme.textDim,
                  ),
                ),
              ),
              for (int i = 0; i < parsed.schemas.length; i++)
                _buildSchemaRow(
                  parsed.schemas[i],
                  showDivider: i < parsed.schemas.length - 1,
                ),
            ],
            if (parsed.extraLines.isNotEmpty) ...[
              const Divider(height: 1),
              Padding(
                padding: const EdgeInsets.fromLTRB(14, 8, 14, 10),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    for (final line in parsed.extraLines)
                      Padding(
                        padding: const EdgeInsets.symmetric(vertical: 2),
                        child: Text(
                          line,
                          style: WatchTheme.monoMicro(
                            fontSize: 12,
                            color: WatchTheme.textMuted,
                            monospace: true,
                          ),
                        ),
                      ),
                  ],
                ),
              ),
            ],
          ],
        ],
      ),
    );
  }

  Widget _buildSchemaRow(
    HssfRecordSchema schema, {
    required bool showDivider,
  }) {
    final fieldsLine = schema.fields
        .map((f) => '${f.name}:${f.typeSpec}')
        .join('  ');

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 8),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  SizedBox(
                    width: 28,
                    child: Text(
                      '${schema.id}',
                      style: WatchTheme.monoMicro(
                        fontSize: 12.5,
                        fontWeight: FontWeight.w600,
                        color: WatchTheme.textDim,
                        monospace: true,
                      ),
                    ),
                  ),
                  Expanded(
                    child: Text(
                      schema.name,
                      overflow: TextOverflow.ellipsis,
                      style: const TextStyle(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w600,
                        color: WatchTheme.textPrimary,
                      ),
                    ),
                  ),
                  Text(
                    '${schema.payloadLength} B',
                    style: WatchTheme.monoMicro(
                      fontSize: 12,
                      color: WatchTheme.textDim,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 3),
              Padding(
                padding: const EdgeInsets.only(left: 28),
                child: Text(
                  fieldsLine,
                  style: WatchTheme.monoMicro(
                    fontSize: 11.5,
                    color: WatchTheme.textMuted,
                    monospace: true,
                  ),
                ),
              ),
            ],
          ),
        ),
        if (showDivider) const Divider(height: 1, indent: 14, endIndent: 14),
      ],
    );
  }

  Widget _buildRecordRow(
    BuildContext context,
    HssfInspectorEntry e,
    DateTime now, {
    required bool isFirst,
    required bool isLast,
  }) {
    final shortTs = e.utcMs != null && e.utcMs! >= 1700000000000
        ? _formatShortTimestamp(e.dateTime, now)
        : _formatUptime(e.tsMs ~/ 1000);

    final radius = BorderRadius.vertical(
      top: isFirst ? const Radius.circular(_cardRadius) : Radius.zero,
      bottom: isLast ? const Radius.circular(_cardRadius) : Radius.zero,
    );

    return DecoratedBox(
      decoration: BoxDecoration(
        color: WatchTheme.surface,
        borderRadius: radius,
        border: Border(
          top: isFirst
              ? const BorderSide(color: WatchTheme.borderSubtle)
              : BorderSide.none,
          bottom: isLast
              ? const BorderSide(color: WatchTheme.borderSubtle)
              : BorderSide.none,
          left: const BorderSide(color: WatchTheme.borderSubtle),
          right: const BorderSide(color: WatchTheme.borderSubtle),
        ),
      ),
      child: Material(
        color: Colors.transparent,
        borderRadius: radius,
        clipBehavior: Clip.antiAlias,
        child: InkWell(
          onTap: () => _showRecordDetailSheet(context, e),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Padding(
                padding: const EdgeInsets.symmetric(
                  horizontal: 14,
                  vertical: 9,
                ),
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.center,
                  children: [
                    SizedBox(
                      width: 28,
                      child: Text(
                        '${e.recordId}',
                        style: WatchTheme.monoMicro(
                          fontSize: 12,
                          fontWeight: FontWeight.w600,
                          color: WatchTheme.textDim,
                          monospace: true,
                        ),
                      ),
                    ),
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            e.recordName,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(
                              fontSize: 13.5,
                              fontWeight: FontWeight.w600,
                              color: WatchTheme.textPrimary,
                            ),
                          ),
                          const SizedBox(height: 1),
                          Text(
                            e.summaryText,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: WatchTheme.monoMicro(
                              fontSize: 12.5,
                              color: WatchTheme.textMuted,
                            ),
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(width: 10),
                    Text(
                      shortTs,
                      style: WatchTheme.monoMicro(
                        fontSize: 12,
                        color: WatchTheme.textDim,
                      ),
                    ),
                  ],
                ),
              ),
              if (!isLast) const Divider(height: 1, indent: 14, endIndent: 14),
            ],
          ),
        ),
      ),
    );
  }

  Future<void> _showRecordDetailSheet(
    BuildContext context,
    HssfInspectorEntry e,
  ) async {
    final formattedFields = formatDecodedRecordFields(e);
    final wireHex = e.toWireHex();
    final utcStr = e.utcMs != null && e.utcMs! >= 1700000000000
        ? DateFormat('yyyy-MM-dd HH:mm:ss.SSS').format(e.dateTime)
        : 'Unset (relative only)';

    await showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      useSafeArea: true,
      showDragHandle: true,
      backgroundColor: WatchTheme.surface,
      shape: const RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(top: Radius.circular(20)),
      ),
      builder: (ctx) => DraggableScrollableSheet(
        expand: false,
        initialChildSize: 0.56,
        minChildSize: 0.35,
        maxChildSize: 0.9,
        builder: (ctx, sheetScrollCtrl) => ListView(
          controller: sheetScrollCtrl,
          padding: EdgeInsets.fromLTRB(
            20,
            0,
            20,
            20 + MediaQuery.paddingOf(ctx).bottom,
          ),
          children: [
            Text(
              e.recordName,
              style: const TextStyle(
                fontSize: 18,
                fontWeight: FontWeight.w600,
                color: WatchTheme.textPrimary,
              ),
            ),
            const SizedBox(height: 2),
            Text(
              'rec_${e.recordId} · offset ${_formatInt(e.byteOffset)} B · ${e.wireLength} B wire',
              style: WatchTheme.monoMicro(
                fontSize: 12.5,
                color: WatchTheme.textDim,
              ),
            ),
            const SizedBox(height: 14),
            Container(
              decoration: BoxDecoration(
                color: WatchTheme.bg,
                borderRadius: BorderRadius.circular(12),
                border: Border.all(color: WatchTheme.borderSubtle),
              ),
              child: Column(
                children: [
                  _buildDetailRow(
                    'Local Time',
                    utcStr,
                    showDivider: formattedFields.isNotEmpty,
                  ),
                  for (int i = 0; i < formattedFields.length; i++)
                    _buildDetailRow(
                      formattedFields[i].label,
                      formattedFields[i].value,
                      subValue: formattedFields[i].raw,
                      showDivider: i < formattedFields.length - 1,
                    ),
                ],
              ),
            ),
            const SizedBox(height: 16),
            Row(
              children: [
                const Text(
                  'WIRE BYTES (HEX)',
                  style: TextStyle(
                    fontSize: 11,
                    fontWeight: FontWeight.w700,
                    letterSpacing: 0.6,
                    color: WatchTheme.textDim,
                  ),
                ),
                const Spacer(),
                TextButton.icon(
                  style: TextButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(horizontal: 8),
                  ),
                  onPressed: () {
                    Clipboard.setData(ClipboardData(text: wireHex));
                    ScaffoldMessenger.of(context).showSnackBar(
                      const SnackBar(
                        content: Text('Copied HSSF record hex bytes'),
                        duration: Duration(seconds: 2),
                      ),
                    );
                  },
                  icon: const Icon(Icons.copy_outlined, size: 15),
                  label: const Text('Copy'),
                ),
              ],
            ),
            const SizedBox(height: 4),
            Container(
              width: double.infinity,
              padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
              decoration: BoxDecoration(
                color: WatchTheme.bg,
                borderRadius: BorderRadius.circular(10),
                border: Border.all(color: WatchTheme.borderSubtle),
              ),
              child: SelectableText(
                wireHex,
                style: WatchTheme.monoMicro(
                  fontSize: 12,
                  color: WatchTheme.textPrimary,
                  monospace: true,
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final now = DateTime.now();
    final types = _availableRecordTypes();
    if (_selectedRecordId != null &&
        !types.any((t) => t.id == _selectedRecordId)) {
      _selectedRecordId = null;
    }
    final displayed = filterAndSortHssfSegmentRecords(
      _allRecords,
      recordIdFilter: _selectedRecordId,
      ascending: _sortAscending,
    );
    final bottomInset = MediaQuery.paddingOf(context).bottom;

    return Scaffold(
      appBar: AppBar(
        title: Text(
          _segment.fileName,
          style: WatchTheme.monoValue(
            fontSize: 19,
            fontWeight: FontWeight.w600,
          ),
        ),
        actions: [
          if (_segment.rawHeaderText.trim().isNotEmpty)
            IconButton(
              tooltip: 'Copy raw header',
              icon: const Icon(Icons.copy_outlined),
              onPressed: () {
                Clipboard.setData(ClipboardData(text: _segment.rawHeaderText));
                ScaffoldMessenger.of(context).showSnackBar(
                  SnackBar(
                    content: Text('Copied ${_segment.fileName} header'),
                    duration: const Duration(seconds: 2),
                  ),
                );
              },
            ),
        ],
      ),
      body: Scrollbar(
        controller: _scrollCtrl,
        thumbVisibility: true,
        interactive: true,
        thickness: 6,
        radius: const Radius.circular(3),
        child: CustomScrollView(
          controller: _scrollCtrl,
          slivers: [
            SliverPadding(
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 10),
              sliver: SliverToBoxAdapter(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    _buildFileInfoCard(context, now),
                    const SizedBox(height: 10),
                    _buildFormattedHeaderCard(context),
                  ],
                ),
              ),
            ),
            SliverPersistentHeader(
              pinned: true,
              delegate: _RecordsFilterHeaderDelegate(
                shownCount: displayed.length,
                totalCount: _allRecords.length,
                selectedRecordId: _selectedRecordId,
                sortAscending: _sortAscending,
                types: types,
                onToggleSort: () =>
                    setState(() => _sortAscending = !_sortAscending),
                onSelectType: (id) => setState(() => _selectedRecordId = id),
              ),
            ),
            if (displayed.isEmpty)
              SliverPadding(
                padding: EdgeInsets.fromLTRB(16, 24, 16, 28 + bottomInset),
                sliver: SliverToBoxAdapter(
                  child: Center(
                    child: Text(
                      'No matching records in this file',
                      style: WatchTheme.label(fontSize: 14.5),
                    ),
                  ),
                ),
              )
            else
              SliverPadding(
                padding: EdgeInsets.fromLTRB(16, 8, 16, 24 + bottomInset),
                sliver: SliverList.builder(
                  itemCount: displayed.length,
                  itemBuilder: (context, idx) => _buildRecordRow(
                    context,
                    displayed[idx],
                    now,
                    isFirst: idx == 0,
                    isLast: idx == displayed.length - 1,
                  ),
                ),
              ),
          ],
        ),
      ),
    );
  }
}

class _RecordsFilterHeaderDelegate extends SliverPersistentHeaderDelegate {
  final int shownCount;
  final int totalCount;
  final int? selectedRecordId;
  final bool sortAscending;
  final List<({int id, String name, int count})> types;
  final VoidCallback onToggleSort;
  final ValueChanged<int?> onSelectType;

  _RecordsFilterHeaderDelegate({
    required this.shownCount,
    required this.totalCount,
    required this.selectedRecordId,
    required this.sortAscending,
    required this.types,
    required this.onToggleSort,
    required this.onSelectType,
  });

  double get _height => types.isEmpty ? 46.0 : 94.0;

  @override
  double get minExtent => _height;

  @override
  double get maxExtent => _height;

  @override
  Widget build(
    BuildContext context,
    double shrinkOffset,
    bool overlapsContent,
  ) {
    final countText = selectedRecordId == null
        ? 'Records ($totalCount)'
        : 'Records ($shownCount / $totalCount)';

    return Material(
      color: WatchTheme.bg,
      child: Container(
        decoration: BoxDecoration(
          border: Border(
            bottom: BorderSide(
              color: overlapsContent
                  ? WatchTheme.border
                  : Colors.transparent,
            ),
          ),
        ),
        padding: const EdgeInsets.fromLTRB(16, 6, 16, 6),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            SizedBox(
              height: 32,
              child: Row(
                children: [
                  Text(
                    countText,
                    style: const TextStyle(
                      fontSize: 13.5,
                      fontWeight: FontWeight.w600,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                  const Spacer(),
                  InkWell(
                    borderRadius: BorderRadius.circular(8),
                    onTap: onToggleSort,
                    child: Padding(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 8,
                        vertical: 4,
                      ),
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            sortAscending
                                ? Icons.arrow_upward
                                : Icons.arrow_downward,
                            size: 15,
                            color: WatchTheme.plotBlue,
                          ),
                          const SizedBox(width: 4),
                          Text(
                            sortAscending ? 'Oldest first' : 'Newest first',
                            style: const TextStyle(
                              fontSize: 12.5,
                              fontWeight: FontWeight.w600,
                              color: WatchTheme.plotBlue,
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
                ],
              ),
            ),
            if (types.isNotEmpty) ...[
              const SizedBox(height: 6),
              SizedBox(
                height: 40,
                child: ListView(
                  scrollDirection: Axis.horizontal,
                  children: [
                    ChoiceChip(
                      label: Text('All ($totalCount)'),
                      selected: selectedRecordId == null,
                      showCheckmark: false,
                      onSelected: (_) => onSelectType(null),
                    ),
                    for (final t in types) ...[
                      const SizedBox(width: 8),
                      ChoiceChip(
                        label: Text('${t.name} (${t.count})'),
                        selected: selectedRecordId == t.id,
                        showCheckmark: false,
                        onSelected: (_) => onSelectType(
                          selectedRecordId == t.id ? null : t.id,
                        ),
                      ),
                    ],
                  ],
                ),
              ),
            ],
          ],
        ),
      ),
    );
  }

  @override
  bool shouldRebuild(covariant _RecordsFilterHeaderDelegate oldDelegate) => true;
}
