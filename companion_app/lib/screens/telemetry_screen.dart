import 'dart:async';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../services/hasio_ble_service.dart';
import '../services/hssf_store.dart';
import '../services/telemetry_upload_service.dart';
import '../theme/app_theme.dart';
import '../widgets/heart_rate_chart_card.dart';
import '../widgets/telemetry_series_chart_card.dart';
import 'hssf_segment_detail_screen.dart';
import 'telemetry_settings_screen.dart';

enum TelemetrySpan {
  h1('1h', Duration(hours: 1)),
  h6('6h', Duration(hours: 6)),
  h24('24h', Duration(hours: 24)),
  d7('7d', Duration(days: 7)),
  all('All', Duration(days: 3650));

  final String label;
  final Duration duration;
  const TelemetrySpan(this.label, this.duration);
}

/// Filters HSSF segment summaries to those overlapping the selected [span]
/// window, returned newest-first.
List<HssfSegmentSummary> filterHssfSegmentsBySpan(
  List<HssfSegmentSummary> segments,
  TelemetrySpan span, {
  DateTime? now,
}) {
  if (span == TelemetrySpan.all) {
    return segments.reversed.toList();
  }
  final cutoff = (now ?? DateTime.now()).subtract(span.duration);
  return segments
      .where(
        (s) =>
            (s.lastDateTime != null && s.lastDateTime!.isAfter(cutoff)) ||
            (s.firstDateTime != null && s.firstDateTime!.isAfter(cutoff)),
      )
      .toList()
      .reversed
      .toList();
}

/// Formats an HSSF segment time span without repeating the date when [first]
/// and [last] fall on the same local calendar day.
String formatHssfSegmentTimeSpan(DateTime first, DateTime last, DateTime now) {
  final sameCalendarDay =
      first.year == last.year &&
      first.month == last.month &&
      first.day == last.day;
  final isToday =
      first.year == now.year &&
      first.month == now.month &&
      first.day == now.day;

  if (sameCalendarDay) {
    if (isToday) {
      return '${DateFormat('HH:mm:ss').format(first)} → ${DateFormat('HH:mm:ss').format(last)}';
    }
    return '${DateFormat('dd MMM HH:mm').format(first)} → ${DateFormat('HH:mm').format(last)}';
  }
  return '${DateFormat('dd MMM HH:mm').format(first)} → ${DateFormat('dd MMM HH:mm').format(last)}';
}

/// Converts per-interval step delta samples into a daily cumulative series
/// resetting to 0 at each local midnight, then filters to `(cutoff, +inf)`.
///
/// Accumulates from the start of each calendar day across [allSamples] before
/// applying [cutoff], so shorter windows (e.g. `1h`, `6h`) still display true
/// daily cumulative totals rather than restarting from 0 at the window edge.
List<({DateTime time, double cumulativeSteps})> buildCumulativeDailySteps(
  List<HssfStepsSample> allSamples, {
  DateTime? cutoff,
}) {
  final valid = allSamples
      .where((s) => s.utcMs != null && s.utcMs! >= 1700000000000)
      .toList();
  if (valid.isEmpty) return const [];

  valid.sort((a, b) => a.utcMs!.compareTo(b.utcMs!));

  final out = <({DateTime time, double cumulativeSteps})>[];
  DateTime? currentDay;
  DateTime? lastTime;
  int running = 0;

  void addIfInWindow(DateTime time, int value) {
    if (cutoff == null || time.isAfter(cutoff)) {
      out.add((time: time, cumulativeSteps: value.toDouble()));
    }
  }

  for (final s in valid) {
    final dt = s.dateTime;
    final day = DateTime(dt.year, dt.month, dt.day);

    if (currentDay != null && day != currentDay) {
      // Hold previous day's total until just before local midnight, then reset
      // cleanly to 0 at 00:00:00.
      final nextMidnight =
          DateTime(currentDay.year, currentDay.month, currentDay.day + 1);
      final preMidnight = nextMidnight.subtract(const Duration(seconds: 1));
      if (lastTime != null && lastTime.isBefore(preMidnight) && running > 0) {
        addIfInWindow(preMidnight, running);
      }
      addIfInWindow(nextMidnight, 0);

      // Anchor 0 at the start of the new day if full day(s) had no samples.
      if (day.isAfter(nextMidnight)) {
        addIfInWindow(day, 0);
      }

      running = 0;
    }

    currentDay = day;
    running += s.steps;

    if (out.isNotEmpty &&
        out.last.time.millisecondsSinceEpoch == dt.millisecondsSinceEpoch) {
      out[out.length - 1] = (time: dt, cumulativeSteps: running.toDouble());
    } else {
      addIfInWindow(dt, running);
    }
    lastTime = dt;
  }

  return out;
}

/// Formats a compact elapsed duration relative to [now] (e.g. `12s ago`,
/// `4m 15s ago`, `2h 10m ago`, `3d 5h ago`).
String formatRelativeTimeAgo(DateTime now, DateTime past) {
  final sec = now.difference(past).inSeconds.clamp(0, 99999999);
  if (sec < 60) return '${sec}s ago';
  if (sec < 3600) return '${sec ~/ 60}m ${sec % 60}s ago';
  final totalMin = sec ~/ 60;
  if (totalMin < 1440) return '${totalMin ~/ 60}h ${totalMin % 60}m ago';
  final totalHr = totalMin ~/ 60;
  return '${totalHr ~/ 24}d ${totalHr % 24}h ago';
}

enum HssfSegmentDisplayState { active, sealed, unsealed, crcError }

({HssfSegmentDisplayState state, String badge, String detailLabel})
    classifyHssfSegmentState(HssfSegmentSummary s, {required bool isNewest}) {
  if (!s.crcValid) {
    return (
      state: HssfSegmentDisplayState.crcError,
      badge: 'CRC ERR',
      detailLabel: 'CRC check failed',
    );
  }
  final reason = s.closeReason;
  final isCheckpoint = reason == 'CHKPT';
  final isHiddenReason =
      reason == null || reason.isEmpty || reason == 'MIGRATE' || isCheckpoint;
  final isTerminalClose = s.cleanlyClosed && !isCheckpoint;

  if (isNewest && !isTerminalClose) {
    return (
      state: HssfSegmentDisplayState.active,
      badge: 'ACTIVE',
      detailLabel: s.cleanlyClosed && isCheckpoint
          ? 'Active (checkpointed)'
          : 'Open / Active',
    );
  }
  if (s.cleanlyClosed) {
    return (
      state: HssfSegmentDisplayState.sealed,
      badge: isHiddenReason ? 'SEALED' : 'SEALED ($reason)',
      detailLabel: isHiddenReason ? 'Sealed' : 'Sealed ($reason)',
    );
  }
  return (
    state: HssfSegmentDisplayState.unsealed,
    badge: 'UNSEALED',
    detailLabel: s.truncated ? 'Truncated tail' : 'Unsealed (no EOF summary)',
  );
}

class _LiveLastSyncedText extends StatefulWidget {
  final DateTime lastSync;

  const _LiveLastSyncedText({required this.lastSync});

  @override
  State<_LiveLastSyncedText> createState() => _LiveLastSyncedTextState();
}

class _LiveLastSyncedTextState extends State<_LiveLastSyncedText> {
  Timer? _ticker;

  @override
  void initState() {
    super.initState();
    _ticker = Timer.periodic(const Duration(seconds: 1), (_) {
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _ticker?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Text(
      'Last synced: ${formatRelativeTimeAgo(DateTime.now(), widget.lastSync)}',
    );
  }
}

class TelemetryScreen extends StatefulWidget {
  final HasioBleService ble;
  final TelemetryUploadService upload;

  const TelemetryScreen({
    super.key,
    required this.ble,
    required this.upload,
  });

  @override
  State<TelemetryScreen> createState() => _TelemetryScreenState();
}

class _TelemetryScreenState extends State<TelemetryScreen> {
  TelemetrySpan _span = TelemetrySpan.h6;
  int _subTab = 0; // 0 = Charts, 1 = HSSF Browser
  SportsSessionKey? _selectedHrSession;
  final ScrollController _hssfScrollCtrl = ScrollController();

  TelemetrySpan _spanContaining(DateTime target) {
    final now = DateTime.now();
    for (final span in TelemetrySpan.values) {
      if (span == TelemetrySpan.all ||
          target.isAfter(now.subtract(span.duration))) {
        return span;
      }
    }
    return TelemetrySpan.all;
  }

  @override
  void dispose() {
    _hssfScrollCtrl.dispose();
    super.dispose();
  }

  static String _formatBytes(int bytes) {
    if (bytes < 1024) return '$bytes B';
    if (bytes < 1024 * 1024) {
      return '${(bytes / 1024.0).toStringAsFixed(1)} KB';
    }
    return '${(bytes / (1024.0 * 1024.0)).toStringAsFixed(2)} MB';
  }

  void _openTelemetrySettings(BuildContext context) {
    Navigator.of(context).push(
      MaterialPageRoute<void>(
        builder: (_) => TelemetrySettingsScreen(
          ble: widget.ble,
          upload: widget.upload,
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final cutoff = DateTime.now().subtract(_span.duration);
    bool inWindow(int? utcMs, DateTime dt) {
      if (utcMs == null || utcMs < 1700000000000) return false;
      return _span == TelemetrySpan.all || dt.isAfter(cutoff);
    }

    final pwrPts = widget.ble.powerSamples
        .where((p) => inWindow(p.utcMs, p.dateTime))
        .toList();
    final envPts = widget.ble.envSamples
        .where((e) => inWindow(e.utcMs, e.dateTime))
        .toList();
    final stepPts = widget.ble.stepsSamples
        .where((s) => inWindow(s.utcMs, s.dateTime))
        .toList();
    final hrCutoff = _span == TelemetrySpan.all ? null : cutoff;
    final hrSessionsAll = buildHrWorkoutSessions(
      widget.ble.sportsHrSamples,
      widget.ble.sportsEvents,
    );
    final hasHrInWindow = hrCutoff == null
        ? hrSessionsAll.isNotEmpty
        : hrSessionsAll.any(
            (s) => s.samples.any((pt) => pt.dateTime.isAfter(hrCutoff)),
          );
    final cumStepPts = buildCumulativeDailySteps(
      widget.ble.stepsSamples,
      cutoff: hrCutoff,
    );

    final drain = widget.ble.computeDischargeStats(_span.duration);

    return Column(
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
          child: _buildSyncCard(context),
        ),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 0, 16, 8),
          child: _buildFilterControls(context),
        ),
        Expanded(
          child: _subTab == 0
              ? _buildChartsList(
                  context,
                  pwrPts,
                  envPts,
                  cumStepPts,
                  stepPts.length,
                  drain,
                  hrCutoff,
                  hasHrInWindow,
                )
              : _buildHssfBrowser(context),
        ),
      ],
    );
  }

  Widget _buildSyncCard(BuildContext context) {
    final syncing = widget.ble.syncInProgress;
    final lastTime = widget.ble.lastLogSyncTime;
    final segs = widget.ble.hssfSegments;
    final segCount = segs.length;
    final totBytes = widget.ble.hssfTotalBytes;
    final crcOk = widget.ble.hssfAllCrcsValid;
    final upload = widget.upload;
    final uploadStats = upload.summarizeSegments(segs);

    final Widget watchSyncLine = syncing
        ? Text(widget.ble.syncProgressLabel)
        : (lastTime != null
            ? _LiveLastSyncedText(lastSync: lastTime)
            : const Text('Last synced: Never'));

    Widget? uploadStatusLine;
    if (upload.uploading) {
      uploadStatusLine = Text(
        upload.uploadProgressLabel.isNotEmpty
            ? upload.uploadProgressLabel
            : 'Uploading telemetry...',
        maxLines: 1,
        overflow: TextOverflow.ellipsis,
        style: const TextStyle(fontSize: 12.5, color: WatchTheme.plotBlue),
      );
    } else if (upload.isConfigured) {
      final validCount = segs.where((s) => s.crcValid && s.byteSize > 0).length;
      if (upload.lastError != null) {
        uploadStatusLine = const Text(
          'Remote upload error · tap settings',
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
          style: TextStyle(fontSize: 12.5, color: WatchTheme.alertRed),
        );
      } else if (uploadStats.pendingCount == 0 && validCount > 0) {
        uploadStatusLine = Text(
          'Remote: all $validCount uploaded',
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
          style: const TextStyle(fontSize: 12.5, color: WatchTheme.statusGreen),
        );
      } else if (validCount > 0) {
        uploadStatusLine = Text(
          'Remote: ${uploadStats.syncedCount}/$validCount uploaded · ${_formatBytes(uploadStats.pendingBytes)} pending',
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
          style: const TextStyle(fontSize: 12.5, color: WatchTheme.textMuted),
        );
      }
    }

    return SettingsGroupCard(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          ListTile(
            contentPadding: const EdgeInsets.fromLTRB(16, 2, 8, 2),
            leading: CircleAvatar(
              backgroundColor: crcOk
                  ? const Color(0xFFD3E3FD)
                  : const Color(0xFFFCE8E6),
              foregroundColor:
                  crcOk ? WatchTheme.plotBlue : WatchTheme.alertRed,
              child: Icon(
                crcOk ? Icons.verified_outlined : Icons.warning_amber_rounded,
              ),
            ),
            title: Text(
              '$segCount HSSF ${segCount == 1 ? 'segment' : 'segments'} · ${_formatBytes(totBytes)}',
            ),
            subtitle: uploadStatusLine == null
                ? watchSyncLine
                : Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      watchSyncLine,
                      const SizedBox(height: 1),
                      uploadStatusLine,
                    ],
                  ),
            trailing: IconButton(
              tooltip: 'Telemetry settings',
              icon: const Icon(Icons.settings_outlined),
              onPressed: () => _openTelemetrySettings(context),
            ),
          ),
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 0, 16, 12),
            child: Row(
              children: [
                Expanded(
                  child: SegmentedButton<int>(
                    showSelectedIcon: false,
                    style: const ButtonStyle(
                      tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                    ),
                    segments: const [
                      ButtonSegment(
                        value: 0,
                        icon: Icon(Icons.show_chart, size: 18),
                        label: Text('Charts'),
                      ),
                      ButtonSegment(
                        value: 1,
                        icon: Icon(Icons.memory, size: 18),
                        label: Text('HSSF'),
                      ),
                    ],
                    selected: {_subTab},
                    onSelectionChanged: (s) =>
                        setState(() => _subTab = s.first),
                  ),
                ),
                const SizedBox(width: 8),
                FilledButton.tonalIcon(
                  onPressed: syncing
                      ? null
                      : () => widget.ble.syncLogsIncremental(),
                  icon: syncing
                      ? const SizedBox(
                          width: 15,
                          height: 15,
                          child: CircularProgressIndicator(
                            strokeWidth: 2,
                            color: WatchTheme.plotBlue,
                          ),
                        )
                      : const Icon(Icons.refresh, size: 18),
                  label: Text(syncing ? 'Syncing' : 'Sync'),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildFilterControls(BuildContext context) {
    return Align(
      alignment: Alignment.centerLeft,
      child: SingleChildScrollView(
        scrollDirection: Axis.horizontal,
        child: Row(
          children: [
            for (int i = 0; i < TelemetrySpan.values.length; i++) ...[
              if (i > 0) const SizedBox(width: 6),
              ChoiceChip(
                label: Text(TelemetrySpan.values[i].label),
                selected: _span == TelemetrySpan.values[i],
                showCheckmark: false,
                onSelected: (_) =>
                    setState(() => _span = TelemetrySpan.values[i]),
              ),
            ],
          ],
        ),
      ),
    );
  }

  Widget _buildChartsList(
    BuildContext context,
    List<HssfPowerSample> pwrPts,
    List<HssfEnvSample> envPts,
    List<({DateTime time, double cumulativeSteps})> cumStepPts,
    int stepSampleCount,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) drain,
    DateTime? hrCutoff,
    bool hasHrInWindow,
  ) {
    if (pwrPts.isEmpty &&
        envPts.isEmpty &&
        cumStepPts.isEmpty &&
        !hasHrInWindow) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(
                Icons.analytics_outlined,
                size: 36,
                color: WatchTheme.textMuted,
              ),
              const SizedBox(height: 12),
              Text(
                'No HSSF telemetry in ${_span.label} window',
                style: WatchTheme.label(fontSize: 15),
              ),
              const SizedBox(height: 16),
              if (widget.ble.isConnected)
                FilledButton.icon(
                  onPressed: () =>
                      widget.ble.syncLogsIncremental(fullResync: true),
                  icon: const Icon(Icons.download, size: 18),
                  label: const Text('Sync All from Watch'),
                ),
            ],
          ),
        ),
      );
    }

    final drainLabel = drain.avgCurrentUa > 0
        ? 'Avg ${drain.avgCurrentUa.toStringAsFixed(0)} µA'
        : 'No slope';

    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
      children: [
        TelemetrySeriesChartCard<HssfPowerSample>(
          title: 'Battery SoC (%) • $drainLabel',
          items: pwrPts,
          timeSelector: (r) => r.dateTime,
          valueSelector: (r) => r.socPct.toDouble(),
          unit: '%',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        TelemetrySeriesChartCard<HssfPowerSample>(
          title: 'Battery Voltage (mV)',
          items: pwrPts,
          timeSelector: (r) => r.dateTime,
          valueSelector: (r) => r.vbatMv.toDouble(),
          unit: 'mV',
          decimals: 0,
        ),
        const SizedBox(height: 12),
        TelemetrySeriesChartCard<HssfEnvSample>(
          title: 'Temperature (°C)',
          items: envPts,
          timeSelector: (r) => r.dateTime,
          valueSelector: (r) => r.tempC,
          unit: '°C',
          decimals: 2,
        ),
        const SizedBox(height: 12),
        TelemetrySeriesChartCard<HssfEnvSample>(
          title: 'Relative Humidity (%RH)',
          items: envPts,
          timeSelector: (r) => r.dateTime,
          valueSelector: (r) => r.rhPct,
          unit: '%',
          decimals: 1,
        ),
        const SizedBox(height: 12),
        TelemetrySeriesChartCard<({DateTime time, double cumulativeSteps})>(
          title: 'Daily Steps',
          items: cumStepPts,
          timeSelector: (r) => r.time,
          valueSelector: (r) => r.cumulativeSteps,
          unit: '',
          decimals: 0,
          sampleCount: stepSampleCount,
          clampMinZero: true,
        ),
        const SizedBox(height: 12),
        HeartRateChartCard(
          allHrSamples: widget.ble.sportsHrSamples,
          allSportsEvents: widget.ble.sportsEvents,
          cutoff: hrCutoff,
          spanLabel: _span.label,
          selectedSession: _selectedHrSession,
          onSelectSession: (key) => setState(() => _selectedHrSession = key),
          onViewLatestSession: (session) => setState(() {
            _span = _spanContaining(session.startTime);
            _selectedHrSession = session.key;
          }),
        ),
      ],
    );
  }

  // ===========================================================================
  // HSSF Segment Browser
  // ===========================================================================

  Widget _buildHssfBrowser(BuildContext context) {
    return _buildSegmentsList(context);
  }

  Widget _buildSegmentsList(BuildContext context) {
    final allSegs = widget.ble.hssfSegments;
    if (allSegs.isEmpty) {
      return Center(
        child: Text(
          'No mirrored .hssf files yet',
          style: WatchTheme.label(fontSize: 15),
        ),
      );
    }

    final now = DateTime.now();
    final segs = filterHssfSegmentsBySpan(allSegs, _span, now: now);
    if (segs.isEmpty) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(
                Icons.inventory_2_outlined,
                size: 36,
                color: WatchTheme.textMuted,
              ),
              const SizedBox(height: 12),
              Text(
                'No HSSF segments in ${_span.label} window',
                style: WatchTheme.label(fontSize: 15),
              ),
              const SizedBox(height: 14),
              FilledButton.tonal(
                onPressed: () => setState(() => _span = TelemetrySpan.all),
                child: const Text('Show All'),
              ),
            ],
          ),
        ),
      );
    }

    final newestFileName = allSegs.last.fileName;
    const double cardRadius = 14;

    return Scrollbar(
      controller: _hssfScrollCtrl,
      thumbVisibility: true,
      interactive: true,
      thickness: 6,
      radius: const Radius.circular(3),
      child: ListView.builder(
        controller: _hssfScrollCtrl,
        padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
        itemCount: segs.length,
        itemBuilder: (context, idx) {
          final s = segs[idx];
          final isFirst = idx == 0;
          final isLast = idx == segs.length - 1;
          final isNewest = s.fileName == newestFileName;
          final segStatus = classifyHssfSegmentState(s, isNewest: isNewest);
          final statusColor = switch (segStatus.state) {
            HssfSegmentDisplayState.crcError => WatchTheme.alertRed,
            HssfSegmentDisplayState.sealed => WatchTheme.statusGreen,
            HssfSegmentDisplayState.active => WatchTheme.plotBlue,
            HssfSegmentDisplayState.unsealed => WatchTheme.accentAmber,
          };
          final stateBadge = segStatus.badge;
          final spanStr = (s.firstDateTime != null && s.lastDateTime != null)
              ? formatHssfSegmentTimeSpan(s.firstDateTime!, s.lastDateTime!, now)
              : 'Boot #${s.bootId}';
          final up = widget.upload.progressForSegment(s);
          final showUploadProgress = widget.upload.isConfigured ||
              up.uploadedBytes > 0 ||
              up.state == HssfUploadSyncState.collision;
          final (upColor, upText) = switch (up.state) {
            HssfUploadSyncState.synced => (
                WatchTheme.statusGreen,
                'Synced',
              ),
            HssfUploadSyncState.partial => (
                WatchTheme.plotBlue,
                'Synced ${up.percent}%',
              ),
            HssfUploadSyncState.collision => (
                WatchTheme.accentAmber,
                'Collision',
              ),
            HssfUploadSyncState.notUploaded => (
                WatchTheme.textDim,
                'Local only',
              ),
          };

          final radius = BorderRadius.vertical(
            top: isFirst ? const Radius.circular(cardRadius) : Radius.zero,
            bottom: isLast ? const Radius.circular(cardRadius) : Radius.zero,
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
                onTap: () => Navigator.of(context).push(
                  MaterialPageRoute<void>(
                    builder: (_) => HssfSegmentDetailScreen(
                      segment: s,
                      ble: widget.ble,
                      upload: widget.upload,
                      isNewest: isNewest,
                    ),
                  ),
                ),
                child: Column(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Padding(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 14,
                        vertical: 11,
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Row(
                            children: [
                              Expanded(
                                child: Text(
                                  s.fileName,
                                  maxLines: 1,
                                  overflow: TextOverflow.ellipsis,
                                  style: WatchTheme.monoValue(
                                    fontSize: 14,
                                    color: WatchTheme.textPrimary,
                                  ),
                                ),
                              ),
                              const SizedBox(width: 8),
                              Text(
                                stateBadge,
                                style: TextStyle(
                                  fontSize: 11,
                                  fontWeight: FontWeight.w700,
                                  letterSpacing: 0.3,
                                  color: statusColor,
                                ),
                              ),
                            ],
                          ),
                          const SizedBox(height: 3),
                          Text(
                            '${_formatBytes(s.byteSize)} · ${s.recordCount} recs · fw ${s.fwVer}',
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: WatchTheme.monoMicro(
                              fontSize: 12.5,
                              color: WatchTheme.textMuted,
                            ),
                          ),
                          const SizedBox(height: 2),
                          Row(
                            children: [
                              Expanded(
                                child: Text(
                                  spanStr,
                                  maxLines: 1,
                                  overflow: TextOverflow.ellipsis,
                                  style: WatchTheme.monoMicro(
                                    fontSize: 12,
                                    color: WatchTheme.textDim,
                                  ),
                                ),
                              ),
                              if (showUploadProgress) ...[
                                const SizedBox(width: 8),
                                Text(
                                  upText,
                                  style: WatchTheme.monoMicro(
                                    fontSize: 11.5,
                                    color: upColor,
                                  ),
                                ),
                              ],
                            ],
                          ),
                          if (showUploadProgress &&
                              up.state == HssfUploadSyncState.partial) ...[
                            const SizedBox(height: 5),
                            ClipRRect(
                              borderRadius: BorderRadius.circular(2),
                              child: LinearProgressIndicator(
                                value: up.fraction,
                                minHeight: 2.5,
                                backgroundColor: WatchTheme.surfaceSubtle,
                                color: WatchTheme.plotBlue,
                              ),
                            ),
                          ],
                        ],
                      ),
                    ),
                    if (!isLast)
                      const Divider(height: 1, indent: 14, endIndent: 14),
                  ],
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}
