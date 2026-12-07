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
  final ScrollController _scrollCtrl = ScrollController();

  late HssfSegmentSummary _segment;
  late List<HssfInspectorEntry> _allRecords;
  int? _selectedRecordId; // null = All
  bool _sortAscending = false; // false = Newest first (descending)
  bool _headerExpanded = true;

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

  static Color _recordColor(int id) {
    return switch (id) {
      HasioHssfIds.sportsSessionEvent => WatchTheme.alertRed,
      HasioHssfIds.sportsSessionHr => WatchTheme.alertRed,
      HasioHssfIds.sht41 => WatchTheme.plotBlue,
      HasioHssfIds.bmi270Steps => WatchTheme.statusGreen,
      HasioHssfIds.npm1300Power => const Color(0xFF7B1FA2),
      HssfRecordIds.timeSync => WatchTheme.accentAmber,
      HssfRecordIds.summary => WatchTheme.statusGreen,
      HssfRecordIds.crcCheckpoint => WatchTheme.textMuted,
      _ => WatchTheme.plotBlue,
    };
  }

  static IconData _recordIcon(int id) {
    return switch (id) {
      HasioHssfIds.sportsSessionEvent => Icons.directions_run,
      HasioHssfIds.sportsSessionHr => Icons.favorite_outline,
      HasioHssfIds.sht41 => Icons.thermostat_outlined,
      HasioHssfIds.bmi270Steps => Icons.directions_walk,
      HasioHssfIds.npm1300Power => Icons.battery_charging_full,
      HssfRecordIds.timeSync => Icons.schedule_outlined,
      HssfRecordIds.summary => Icons.verified_outlined,
      HssfRecordIds.crcCheckpoint => Icons.shield_outlined,
      _ => Icons.memory,
    };
  }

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

  Widget _buildDetailRow(String label, String value, {String? subValue}) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 5),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(
            width: 124,
            child: Text(
              label,
              style: const TextStyle(
                fontSize: 13,
                color: WatchTheme.textMuted,
              ),
            ),
          ),
          const SizedBox(width: 8),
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
                    style: const TextStyle(
                      fontSize: 12,
                      color: WatchTheme.textMuted,
                    ),
                  ),
                ],
              ],
            ),
          ),
        ],
      ),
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

    return SettingsGroupCard(
      padding: const EdgeInsets.fromLTRB(16, 12, 16, 12),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              const Text(
                'File Info',
                style: TextStyle(
                  fontSize: 14,
                  fontWeight: FontWeight.w600,
                  color: WatchTheme.textPrimary,
                ),
              ),
              const Spacer(),
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
                decoration: BoxDecoration(
                  color: statusColor.withValues(alpha: 0.12),
                  borderRadius: BorderRadius.circular(999),
                ),
                child: Text(
                  segStatus.badge,
                  style: TextStyle(
                    fontSize: 11,
                    fontWeight: FontWeight.w700,
                    color: statusColor,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          const Divider(),
          const SizedBox(height: 4),
          _buildDetailRow('Boot', '#${s.bootId}'),
          _buildDetailRow('Seq', '${s.fileSeq}'),
          _buildDetailRow(
            'Segment Size',
            '${_formatBytes(s.byteSize)} (${s.byteSize} B)',
          ),
          _buildDetailRow('Records', '$recCount'),
          if (spanStr != null) _buildDetailRow('Time Span', spanStr),
          if (uploadVal != null)
            _buildDetailRow('Remote Upload', uploadVal, subValue: uploadSub),
        ],
      ),
    );
  }

  Widget _buildFormattedHeaderCard(BuildContext context) {
    final parsed = HssfStore.parseHeaderText(_segment.rawHeaderText);
    if (parsed.isEmpty) {
      return const SizedBox.shrink();
    }

    // Boot and Seq are already shown on their own lines in File Info above.
    final displayMetadata = parsed.metadata.entries
        .where((e) => e.key != 'boot_id' && e.key != 'file_seq')
        .toList();

    return SettingsGroupCard(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          InkWell(
            onTap: () => setState(() => _headerExpanded = !_headerExpanded),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(16, 12, 12, 12),
              child: Row(
                children: [
                  const Text(
                    'HSSF Header',
                    style: TextStyle(
                      fontSize: 14,
                      fontWeight: FontWeight.w600,
                      color: WatchTheme.textPrimary,
                    ),
                  ),
                  const SizedBox(width: 8),
                  if (parsed.schemas.isNotEmpty)
                    Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 7,
                        vertical: 2,
                      ),
                      decoration: BoxDecoration(
                        color: WatchTheme.surfaceSubtle,
                        borderRadius: BorderRadius.circular(999),
                      ),
                      child: Text(
                        '${parsed.schemas.length} schemas',
                        style: const TextStyle(
                          fontSize: 11,
                          fontWeight: FontWeight.w600,
                          color: WatchTheme.textMuted,
                        ),
                      ),
                    ),
                  const Spacer(),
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
            const Divider(),
            Padding(
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  for (final entry in displayMetadata)
                    _buildDetailRow(
                      formatHssfMetadataKey(entry.key),
                      formatHssfMetadataValue(entry.key, entry.value),
                    ),
                  if (parsed.schemas.isNotEmpty) ...[
                    if (displayMetadata.isNotEmpty) const SizedBox(height: 10),
                    const Text(
                      'Record Schemas',
                      style: TextStyle(
                        fontSize: 12.5,
                        fontWeight: FontWeight.w600,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                    const SizedBox(height: 8),
                    for (int i = 0; i < parsed.schemas.length; i++) ...[
                      if (i > 0) const SizedBox(height: 8),
                      _buildSchemaTile(parsed.schemas[i]),
                    ],
                  ],
                  if (parsed.extraLines.isNotEmpty) ...[
                    const SizedBox(height: 10),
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
                ],
              ),
            ),
          ],
        ],
      ),
    );
  }

  Widget _buildSchemaTile(HssfRecordSchema schema) {
    final col = _recordColor(schema.id);
    return Container(
      width: double.infinity,
      padding: const EdgeInsets.fromLTRB(10, 8, 10, 8),
      decoration: BoxDecoration(
        color: WatchTheme.bg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: WatchTheme.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 7, vertical: 2),
                decoration: BoxDecoration(
                  color: col.withValues(alpha: 0.12),
                  borderRadius: BorderRadius.circular(6),
                ),
                child: Text(
                  'rec_${schema.id}',
                  style: WatchTheme.monoMicro(
                    fontSize: 11.5,
                    fontWeight: FontWeight.w700,
                    color: col,
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  schema.name,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ),
              Text(
                '${schema.payloadLength} B',
                style: WatchTheme.monoMicro(
                  fontSize: 11.5,
                  color: WatchTheme.textDim,
                ),
              ),
            ],
          ),
          const SizedBox(height: 6),
          Wrap(
            spacing: 5,
            runSpacing: 5,
            children: [
              for (final f in schema.fields)
                Container(
                  padding: const EdgeInsets.symmetric(
                    horizontal: 7,
                    vertical: 3,
                  ),
                  decoration: BoxDecoration(
                    color: WatchTheme.surface,
                    borderRadius: BorderRadius.circular(6),
                    border: Border.all(color: WatchTheme.borderSubtle),
                  ),
                  child: Text.rich(
                    TextSpan(
                      children: [
                        TextSpan(
                          text: f.name,
                          style: WatchTheme.monoMicro(
                            fontSize: 11.5,
                            fontWeight: FontWeight.w600,
                            color: WatchTheme.textPrimary,
                          ),
                        ),
                        TextSpan(
                          text: ' : ${f.typeSpec}',
                          style: WatchTheme.monoMicro(
                            fontSize: 11,
                            color: WatchTheme.textDim,
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildRecordsHeader(
    BuildContext context, {
    required int shownCount,
    required int totalCount,
    required List<({int id, String name, int count})> types,
  }) {
    final countText = _selectedRecordId == null
        ? 'Records ($totalCount)'
        : 'Records ($shownCount / $totalCount)';

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Text(
              countText,
              style: const TextStyle(
                fontSize: 14,
                fontWeight: FontWeight.w600,
                color: WatchTheme.textMuted,
                letterSpacing: 0.1,
              ),
            ),
            const Spacer(),
            ActionChip(
              avatar: Icon(
                _sortAscending ? Icons.arrow_upward : Icons.arrow_downward,
                size: 16,
                color: WatchTheme.plotBlue,
              ),
              label: Text(
                _sortAscending ? 'Oldest first' : 'Newest first',
                style: const TextStyle(
                  fontSize: 12.5,
                  fontWeight: FontWeight.w600,
                  color: WatchTheme.textPrimary,
                ),
              ),
              visualDensity: VisualDensity.compact,
              onPressed: () =>
                  setState(() => _sortAscending = !_sortAscending),
            ),
          ],
        ),
        if (types.isNotEmpty) ...[
          const SizedBox(height: 6),
          SingleChildScrollView(
            scrollDirection: Axis.horizontal,
            child: Row(
              children: [
                ChoiceChip(
                  label: Text('All ($totalCount)'),
                  selected: _selectedRecordId == null,
                  showCheckmark: false,
                  onSelected: (_) => setState(() => _selectedRecordId = null),
                ),
                for (final t in types) ...[
                  const SizedBox(width: 6),
                  ChoiceChip(
                    label: Text('${t.name} (${t.count})'),
                    selected: _selectedRecordId == t.id,
                    showCheckmark: false,
                    onSelected: (_) => setState(
                      () => _selectedRecordId =
                          _selectedRecordId == t.id ? null : t.id,
                    ),
                  ),
                ],
              ],
            ),
          ),
        ],
      ],
    );
  }

  Widget _buildRecordTile(
    BuildContext context,
    HssfInspectorEntry e,
    DateTime now,
  ) {
    final col = _recordColor(e.recordId);
    final shortTs = e.utcMs != null && e.utcMs! >= 1700000000000
        ? _formatShortTimestamp(e.dateTime, now)
        : _formatUptime(e.tsMs ~/ 1000);

    return SettingsGroupCard(
      child: InkWell(
        onTap: () => _showRecordDetailDialog(context, e),
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 11),
          child: Row(
            children: [
              CircleAvatar(
                radius: 16,
                backgroundColor: col.withValues(alpha: 0.12),
                foregroundColor: col,
                child: Icon(_recordIcon(e.recordId), size: 17),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Row(
                      children: [
                        Text(
                          'rec_${e.recordId}',
                          style: WatchTheme.monoValue(
                            fontSize: 13.5,
                            color: WatchTheme.textPrimary,
                          ),
                        ),
                        const SizedBox(width: 8),
                        Flexible(
                          child: Text(
                            e.recordName,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              fontSize: 13.5,
                              fontWeight: FontWeight.w600,
                              color: col,
                            ),
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 2),
                    Text(
                      e.summaryText,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.monoMicro(
                        fontSize: 13,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              Text(
                shortTs,
                style: WatchTheme.monoMicro(
                  fontSize: 13,
                  color: WatchTheme.textMuted,
                ),
              ),
              const SizedBox(width: 2),
              const Icon(
                Icons.chevron_right,
                size: 18,
                color: WatchTheme.textDim,
              ),
            ],
          ),
        ),
      ),
    );
  }

  Future<void> _showRecordDetailDialog(
    BuildContext context,
    HssfInspectorEntry e,
  ) async {
    final col = _recordColor(e.recordId);
    final fields = e.decodeFields();
    final wireHex = e.toWireHex();
    final utcStr = e.utcMs != null && e.utcMs! >= 1700000000000
        ? DateFormat('yyyy-MM-dd HH:mm:ss.SSS').format(e.dateTime)
        : 'Unset (relative only)';

    await showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Row(
          children: [
            CircleAvatar(
              radius: 16,
              backgroundColor: col.withValues(alpha: 0.12),
              foregroundColor: col,
              child: Icon(_recordIcon(e.recordId), size: 18),
            ),
            const SizedBox(width: 10),
            Expanded(
              child: Text(
                'rec_${e.recordId} (${e.recordName})',
                style: const TextStyle(
                  fontSize: 17.5,
                  fontWeight: FontWeight.w600,
                ),
              ),
            ),
          ],
        ),
        content: SizedBox(
          width: double.maxFinite,
          child: SingleChildScrollView(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              mainAxisSize: MainAxisSize.min,
              children: [
                _buildDetailRow(
                  'Segment',
                  e.segmentFileName,
                  subValue: 'offset ${e.byteOffset} B (${e.wireLength} B wire)',
                ),
                _buildDetailRow('Local Time', utcStr),
                const Divider(height: 18),
                for (final entry in fields.entries)
                  _buildDetailRow(entry.key, '${entry.value}'),
                const SizedBox(height: 12),
                Text(
                  'Schema: rec_${e.recordId}=${e.schema.rawSpec}',
                  style: WatchTheme.monoMicro(
                    fontSize: 11.5,
                    color: WatchTheme.textMuted,
                    monospace: true,
                  ),
                ),
                const SizedBox(height: 8),
                const Text(
                  'Raw Binary Wire Bytes (Hex)',
                  style: TextStyle(
                    fontSize: 12.5,
                    fontWeight: FontWeight.w600,
                    color: WatchTheme.textMuted,
                  ),
                ),
                const SizedBox(height: 6),
                Container(
                  width: double.infinity,
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: WatchTheme.surfaceSubtle,
                    borderRadius: BorderRadius.circular(10),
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
        ),
        actions: [
          TextButton.icon(
            onPressed: () {
              Clipboard.setData(ClipboardData(text: wireHex));
              Navigator.of(ctx).pop();
              ScaffoldMessenger.of(context).showSnackBar(
                const SnackBar(
                  content: Text('Copied HSSF record hex bytes'),
                  duration: Duration(seconds: 2),
                ),
              );
            },
            icon: const Icon(Icons.copy_outlined, size: 18),
            label: const Text('Copy Hex'),
          ),
          FilledButton.tonal(
            onPressed: () => Navigator.of(ctx).pop(),
            child: const Text('Close'),
          ),
        ],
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
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
              sliver: SliverToBoxAdapter(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    _buildFileInfoCard(context, now),
                    const SizedBox(height: 12),
                    _buildFormattedHeaderCard(context),
                    const SizedBox(height: 16),
                    _buildRecordsHeader(
                      context,
                      shownCount: displayed.length,
                      totalCount: _allRecords.length,
                      types: types,
                    ),
                    const SizedBox(height: 8),
                  ],
                ),
              ),
            ),
            if (displayed.isEmpty)
              SliverPadding(
                padding: const EdgeInsets.fromLTRB(16, 20, 16, 32),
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
                padding: const EdgeInsets.fromLTRB(16, 0, 16, 28),
                sliver: SliverList.separated(
                  itemCount: displayed.length,
                  separatorBuilder: (_, __) => const SizedBox(height: 6),
                  itemBuilder: (context, idx) =>
                      _buildRecordTile(context, displayed[idx], now),
                ),
              ),
          ],
        ),
      ),
    );
  }
}
