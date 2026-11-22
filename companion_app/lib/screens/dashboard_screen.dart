import 'dart:async';
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'package:lucide_icons_flutter/lucide_icons.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class DashboardScreen extends StatefulWidget {
  final HasioBleService ble;

  const DashboardScreen({super.key, required this.ble});

  @override
  State<DashboardScreen> createState() => _DashboardScreenState();
}

class _DashboardScreenState extends State<DashboardScreen> {
  Timer? _clockTicker;
  bool _customUrgent = false;
  final TextEditingController _srcCtrl =
      TextEditingController(text: 'MESSAGES');
  final TextEditingController _titleCtrl =
      TextEditingController(text: 'ALICE SMITH');
  final TextEditingController _bodyCtrl = TextEditingController(
    text:
        'Meeting moved to 15:30 in the hardware lab. Bring the rev13 watch so we can verify notifications and compass cal.',
  );

  HasioBleService get ble => widget.ble;

  @override
  void initState() {
    super.initState();
    _clockTicker = Timer.periodic(const Duration(seconds: 1), (_) {
      if (!ble.notifListenerGranted) {
        ble.refreshNotifListenerStatus();
      }
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _clockTicker?.cancel();
    _srcCtrl.dispose();
    _titleCtrl.dispose();
    _bodyCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final live = ble.live;
    final discharge24h = ble.computeDischargeStats(const Duration(hours: 24));

    return ListView(
      padding: const EdgeInsets.all(14),
      children: [
        _buildConnectionTile(context, live),
        const SizedBox(height: 12),
        _buildClockCtsSyncTile(context, live),
        const SizedBox(height: 12),
        _buildTestNotificationTile(context),
        const SizedBox(height: 12),
        _buildBatteryPowerTile(context, live, discharge24h),
        const SizedBox(height: 12),
        _buildLiveSensorsTile(context, live),
        const SizedBox(height: 12),
        _buildTransducerTile(context, live),
      ],
    );
  }

  Widget _buildConnectionTile(BuildContext context, HasioLiveTelemetry? live) {
    final (stageLabel, dotColor) = switch (ble.stage) {
      HasioConnectionStage.connected => ('CONNECTED', WatchTheme.statusGreen),
      HasioConnectionStage.autoReconnecting => (
        'AUTO-RECONNECTING',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.scanning => ('SCANNING...', WatchTheme.accentAmber),
      HasioConnectionStage.connecting => (
        'CONNECTING...',
        WatchTheme.accentAmber,
      ),
      HasioConnectionStage.disconnected => (
        'DISCONNECTED',
        WatchTheme.alertRed,
      ),
    };

    final rssiVal = (live != null && live.rssiDbm > -120)
        ? '${live.rssiDbm} dBm'
        : '-- dBm';

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              HardwareStatusDot(color: dotColor, size: 10),
              const SizedBox(width: 10),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      'HASIO SW-REV13',
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.sans(
                        fontSize: 17.5,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    const SizedBox(height: 2),
                    Text(
                      stageLabel,
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w700,
                        color: dotColor,
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              HardwareSegmentButton(
                label: ble.isConnected ? 'DISCONNECT' : 'CONNECT',
                icon: ble.isConnected
                    ? LucideIcons.bluetoothOff
                    : LucideIcons.radio,
                selected: !ble.isConnected,
                onTap: ble.isConnected
                    ? ble.disconnect
                    : ble.startScanOrAutoConnect,
              ),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 14),
            child: Divider(height: 1),
          ),
          Row(
            children: [
              Expanded(
                flex: 5,
                child: _buildSubMetric('MAC ADDRESS', ble.deviceLabel),
              ),
              Expanded(
                flex: 3,
                child: _buildSubMetric('RSSI', rssiVal),
              ),
              Expanded(
                flex: 3,
                child: _buildSubMetric(
                  'INTERVAL',
                  live != null && live.connIntervalMs > 0
                      ? '${live.connIntervalMs} ms'
                      : '-- ms',
                ),
              ),
            ],
          ),
          if (ble.rssiHistory.length >= 2) ...[
            const SizedBox(height: 14),
            _buildInlineRssiChart(context),
          ],
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 12),
            child: Divider(height: 1),
          ),
          GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: () => ble.setAutoReconnect(!ble.autoReconnect),
            child: Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Expanded(
                  child: Text(
                    'AUTO-RECONNECT IN BACKGROUND',
                    style: WatchTheme.label(
                      fontSize: 13.5,
                      color: WatchTheme.textPrimary,
                    ),
                  ),
                ),
                _buildToggleBox(ble.autoReconnect),
              ],
            ),
          ),
        ],
      ),
    );
  }

  /// Dedicated Watch Clock & CTS Time Sync Tile directly below the connection card.
  Widget _buildClockCtsSyncTile(
    BuildContext context,
    HasioLiveTelemetry? live,
  ) {
    final now = DateTime.now();
    final hasEpoch = live != null && live.watchUtcEpochMs > 0;
    final watchDt = hasEpoch ? live.watchLocalTimeAt(now) : null;
    final watchTimeStr = watchDt != null
        ? DateFormat('HH:mm:ss').format(watchDt)
        : '--:--:--';

    String errStr = '--';
    Color errColor = WatchTheme.textPrimary;
    if (hasEpoch) {
      final errSec = live.clockErrorSec;
      final sign = errSec >= 0 ? '+' : '';
      if (errSec.abs() < 10.0) {
        errStr = '$sign${errSec.toStringAsFixed(2)} s';
      } else {
        errStr = '$sign${errSec.toStringAsFixed(0)} s';
      }
      if (errSec.abs() > 2.0) {
        errColor = WatchTheme.alertRed;
      }
    }

    String sinceSyncStr = 'Not synced';
    if (ble.lastCtsSync != null) {
      final diff = now.difference(ble.lastCtsSync!);
      if (diff.inSeconds < 60) {
        sinceSyncStr = '${diff.inSeconds}s ago';
      } else if (diff.inMinutes < 60) {
        sinceSyncStr = '${diff.inMinutes}m ${diff.inSeconds % 60}s ago';
      } else {
        sinceSyncStr =
            '${diff.inHours}h ${diff.inMinutes % 60}m ago';
      }
    }

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  'TIME SYNC',
                  overflow: TextOverflow.ellipsis,
                  style: WatchTheme.label(fontSize: 14),
                ),
              ),
              const SizedBox(width: 8),
              HardwareSegmentButton(
                label: 'SYNC CTS',
                icon: LucideIcons.clock,
                selected: true,
                onTap: ble.syncTimeNow,
              ),
            ],
          ),
          const SizedBox(height: 14),
          Row(
            children: [
              Expanded(
                child: _buildSubMetric('WATCH TIME', watchTimeStr),
              ),
              Expanded(
                child: _buildSubMetric(
                  'CLOCK ERROR',
                  errStr,
                  valueColor: errColor,
                ),
              ),
              Expanded(
                child: _buildSubMetric('LAST CTS SYNC', sinceSyncStr),
              ),
            ],
          ),
        ],
      ),
    );
  }

  /// Ephemeral Watch Notification Test & Composer Tile.
  Widget _buildTestNotificationTile(BuildContext context) {
    final listenerOk = ble.notifListenerGranted;

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  'NOTIFICATIONS',
                  overflow: TextOverflow.ellipsis,
                  style: WatchTheme.label(fontSize: 14),
                ),
              ),
              const SizedBox(width: 8),
              HardwareSegmentButton(
                label: 'DISMISS',
                icon: LucideIcons.x,
                onTap: ble.dismissWatchNotification,
              ),
            ],
          ),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 9),
            decoration: BoxDecoration(
              color: WatchTheme.bg,
              borderRadius: BorderRadius.circular(5),
              border: Border.all(color: WatchTheme.border, width: 1),
            ),
            child: Row(
              children: [
                HardwareStatusDot(
                  color: listenerOk
                      ? WatchTheme.statusGreen
                      : WatchTheme.alertRed,
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Text(
                    listenerOk
                        ? 'PHONE OS BRIDGE ACTIVE'
                        : 'PHONE OS ACCESS OFF',
                    overflow: TextOverflow.ellipsis,
                    style: WatchTheme.monoMicro(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: listenerOk
                          ? WatchTheme.statusGreen
                          : WatchTheme.alertRed,
                    ),
                  ),
                ),
                if (!listenerOk)
                  HardwareSegmentButton(
                    label: 'ENABLE',
                    padding: const EdgeInsets.symmetric(
                      horizontal: 8,
                      vertical: 5,
                    ),
                    onTap: ble.openNotifListenerSettings,
                  )
                else
                  HardwareSegmentButton(
                    label: 'OS TEST',
                    icon: LucideIcons.bell,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 9,
                      vertical: 6,
                    ),
                    onTap: () => ble.postAndroidSystemTestNotification(
                      urgent: _customUrgent,
                    ),
                  ),
              ],
            ),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(
                child: HardwareSegmentButton(
                  label: 'CALL',
                  icon: LucideIcons.phoneCall,
                  selected: true,
                  padding: const EdgeInsets.symmetric(
                    horizontal: 8,
                    vertical: 9,
                  ),
                  onTap: () => ble.sendNotification(
                    urgent: true,
                    source: 'PHONE CALL',
                    title: 'ALICE SMITH',
                    body:
                        'Incoming mobile call (+44 7700 900077). Press SW4 bottom-right on watch to dismiss.',
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: HardwareSegmentButton(
                  label: 'SHORT',
                  icon: LucideIcons.messageSquare,
                  padding: const EdgeInsets.symmetric(
                    horizontal: 8,
                    vertical: 9,
                  ),
                  onTap: () => ble.sendNotification(
                    urgent: false,
                    source: 'MESSAGES',
                    title: 'BOB JONES',
                    body: 'On my way! See you outside in 5 minutes.',
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: HardwareSegmentButton(
                  label: 'LONG',
                  icon: LucideIcons.alignLeft,
                  padding: const EdgeInsets.symmetric(
                    horizontal: 8,
                    vertical: 9,
                  ),
                  onTap: () => ble.sendNotification(
                    urgent: false,
                    source: 'SIGNAL',
                    title: 'HARDWARE TEAM',
                    body:
                        'Rev13 field test checklist: 1. Verify BMM150 8-byte AUX burst compass heading. 2. Check LED2 time popup circle at (159, 114). 3. Scroll this long message using left/right buttons and dismiss with bottom-right.',
                  ),
                ),
              ),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 12),
            child: Divider(height: 1),
          ),
          Row(
            children: [
              Expanded(
                flex: 4,
                child: _buildTextField('SOURCE', _srcCtrl),
              ),
              const SizedBox(width: 8),
              Expanded(
                flex: 6,
                child: _buildTextField('TITLE / SENDER', _titleCtrl),
              ),
            ],
          ),
          const SizedBox(height: 10),
          _buildTextField('MESSAGE BODY (SCROLLABLE ON WATCH)', _bodyCtrl,
              maxLines: 2),
          const SizedBox(height: 12),
          Row(
            children: [
              GestureDetector(
                behavior: HitTestBehavior.opaque,
                onTap: () => setState(() => _customUrgent = !_customUrgent),
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    _buildToggleBox(_customUrgent,
                        activeColor: WatchTheme.alertRed),
                    const SizedBox(width: 8),
                    Text(
                      'URGENT (BUZZ)',
                      style: WatchTheme.label(
                        fontSize: 13,
                        color: _customUrgent
                            ? WatchTheme.alertRed
                            : WatchTheme.textPrimary,
                      ),
                    ),
                  ],
                ),
              ),
              const Spacer(),
              FilledButton.icon(
                style: FilledButton.styleFrom(
                  backgroundColor:
                      _customUrgent ? WatchTheme.alertRed : WatchTheme.plotBlue,
                ),
                onPressed: () => ble.sendNotification(
                  urgent: _customUrgent,
                  source: _srcCtrl.text,
                  title: _titleCtrl.text,
                  body: _bodyCtrl.text,
                ),
                icon: const Icon(LucideIcons.send, size: 16),
                label: const Text('SEND TO WATCH'),
              ),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildTextField(
    String label,
    TextEditingController ctrl, {
    int maxLines = 1,
  }) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(label, style: WatchTheme.label(fontSize: 12)),
        const SizedBox(height: 4),
        TextField(
          controller: ctrl,
          maxLines: maxLines,
          style: WatchTheme.monoMicro(
            fontSize: 14,
            color: WatchTheme.textPrimary,
          ),
          decoration: InputDecoration(
            isDense: true,
            filled: true,
            fillColor: WatchTheme.bg,
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 10,
              vertical: 9,
            ),
            enabledBorder: OutlineInputBorder(
              borderRadius: BorderRadius.circular(5),
              borderSide: const BorderSide(color: WatchTheme.border, width: 1),
            ),
            focusedBorder: OutlineInputBorder(
              borderRadius: BorderRadius.circular(5),
              borderSide:
                  const BorderSide(color: WatchTheme.plotBlue, width: 1.5),
            ),
          ),
        ),
      ],
    );
  }

  Widget _buildToggleBox(
    bool active, {
    Color activeColor = WatchTheme.plotBlue,
  }) {
    return Container(
      width: 40,
      height: 22,
      padding: const EdgeInsets.all(2),
      decoration: BoxDecoration(
        color: active ? activeColor : WatchTheme.surfaceSubtle,
        borderRadius: BorderRadius.circular(4),
        border: Border.all(
          color: active ? activeColor : WatchTheme.border,
          width: 1,
        ),
      ),
      alignment: active ? Alignment.centerRight : Alignment.centerLeft,
      child: Container(
        width: 16,
        height: 16,
        decoration: BoxDecoration(
          color: Colors.white,
          borderRadius: BorderRadius.circular(2.5),
        ),
      ),
    );
  }

  Widget _buildBatteryPowerTile(
    BuildContext context,
    HasioLiveTelemetry? live,
    ({double avgCurrentUa, double avgPowerMw, double hoursCovered}) discharge24h,
  ) {
    final soc = live?.socPct ?? 0.0;
    final lowBatt = live != null && soc < 15.0;
    final barColor = lowBatt ? WatchTheme.alertRed : WatchTheme.plotBlue;

    final vbat = live != null ? '${live.vbatV.toStringAsFixed(3)} V' : '-- V';
    final ibat = live != null
        ? '${live.ibatMa >= 0 ? "+" : ""}${live.ibatMa.toStringAsFixed(2)} mA'
        : '-- mA';
    final pwr =
        live != null ? '${live.powerMw.toStringAsFixed(2)} mW' : '-- mW';
    final avgDrain = discharge24h.avgCurrentUa > 0
        ? '${discharge24h.avgCurrentUa.toStringAsFixed(0)} µA'
        : '-- µA';

    final runtimeStr = live == null
        ? 'No live telemetry'
        : 'SoH ${live.sohPct.toStringAsFixed(1)}%  •  '
            '${live.tteMin > 0 ? "TTE ${(live.tteMin / 60.0).toStringAsFixed(1)} h" : (live.usbPresent ? "USB Docked" : "Standby")}';

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  'BATTERY & POWER',
                  overflow: TextOverflow.ellipsis,
                  style: WatchTheme.label(fontSize: 14),
                ),
              ),
              const SizedBox(width: 8),
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
                decoration: BoxDecoration(
                  color: WatchTheme.surfaceSubtle,
                  borderRadius: BorderRadius.circular(4),
                  border: Border.all(color: WatchTheme.border, width: 1),
                ),
                child: Text(
                  live?.chgStateLabel ?? 'NO DATA',
                  style: WatchTheme.monoMicro(
                    fontSize: 13,
                    fontWeight: FontWeight.w700,
                    color: WatchTheme.textPrimary,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Text(
                live != null ? '${soc.toStringAsFixed(1)}%' : '--.-%',
                style: WatchTheme.monoHero(
                  fontSize: 44,
                  color: lowBatt
                      ? WatchTheme.alertRed
                      : WatchTheme.textPrimary,
                ),
              ),
              const SizedBox(width: 16),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Container(
                      height: 12,
                      decoration: BoxDecoration(
                        color: WatchTheme.surfaceSubtle,
                        borderRadius: BorderRadius.circular(3),
                        border: Border.all(color: WatchTheme.border, width: 1),
                      ),
                      child: FractionallySizedBox(
                        alignment: Alignment.centerLeft,
                        widthFactor:
                            live != null ? (soc / 100.0).clamp(0.0, 1.0) : 0.0,
                        child: Container(
                          decoration: BoxDecoration(
                            color: barColor,
                            borderRadius: BorderRadius.circular(2),
                          ),
                        ),
                      ),
                    ),
                    const SizedBox(height: 6),
                    Text(
                      runtimeStr,
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        color: WatchTheme.textMuted,
                      ),
                    ),
                  ],
                ),
              ),
            ],
          ),
          const Padding(
            padding: EdgeInsets.symmetric(vertical: 14),
            child: Divider(height: 1),
          ),
          Row(
            children: [
              Expanded(child: _buildSubMetric('VOLTAGE', vbat)),
              Expanded(child: _buildSubMetric('CURRENT', ibat)),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('INST POWER', pwr)),
              Expanded(child: _buildSubMetric('24H AVG DRAIN', avgDrain)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildLiveSensorsTile(
    BuildContext context,
    HasioLiveTelemetry? live,
  ) {
    final temp =
        live != null ? '${live.tempC.toStringAsFixed(2)} °C' : '-- °C';
    final rh =
        live != null ? '${live.rhPct.toStringAsFixed(1)} %RH' : '-- %RH';
    final steps =
        live != null ? NumberFormat.decimalPattern().format(live.steps) : '--';
    final bootSeq =
        live != null ? '#${live.bootId} / ${live.nextSeq}' : '--';

    return FlatTile(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            'WATCH SENSORS & FLASH STORAGE',
            style: WatchTheme.label(fontSize: 14),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('TEMP (SHT41)', temp)),
              Expanded(child: _buildSubMetric('HUMIDITY', rh)),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(child: _buildSubMetric('STEPS TODAY', steps)),
              Expanded(child: _buildSubMetric('BOOT / SEQ', bootSeq)),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildTransducerTile(BuildContext context, HasioLiveTelemetry? live) {
    final isRinging = live?.findingWatch ?? false;

    return FlatTile(
      backgroundColor:
          isRinging ? const Color(0xFFFFF1F1) : WatchTheme.surface,
      borderColor: isRinging ? WatchTheme.alertRed : WatchTheme.border,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(
                isRinging ? LucideIcons.bellRing : LucideIcons.volume2,
                size: 18,
                color: isRinging
                    ? WatchTheme.alertRed
                    : WatchTheme.textMuted,
              ),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  'FIND MY WATCH',
                  style: WatchTheme.label(
                    fontSize: 14,
                    color: isRinging
                        ? WatchTheme.alertRed
                        : WatchTheme.textMuted,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 2),
            decoration: BoxDecoration(
              color: WatchTheme.bg,
              borderRadius: BorderRadius.circular(5),
              border: Border.all(color: WatchTheme.border, width: 1),
            ),
            child: DropdownButtonHideUnderline(
              child: DropdownButton<HasioTune>(
                value: ble.selectedFindTune,
                isExpanded: true,
                dropdownColor: WatchTheme.surface,
                icon: const Icon(
                  LucideIcons.chevronDown,
                  size: 18,
                  color: WatchTheme.textMuted,
                ),
                style: WatchTheme.monoMicro(
                  fontSize: 14.5,
                  fontWeight: FontWeight.w700,
                  color: WatchTheme.textPrimary,
                ),
                items: HasioTune.values
                    .map(
                      (t) => DropdownMenuItem(
                        value: t,
                        child: Text(t.label),
                      ),
                    )
                    .toList(),
                onChanged: (t) {
                  if (t != null) ble.setSelectedFindTune(t);
                },
              ),
            ),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(
                child: FilledButton.icon(
                  style: FilledButton.styleFrom(
                    backgroundColor: isRinging
                        ? WatchTheme.alertRed
                        : WatchTheme.plotBlue,
                    foregroundColor: Colors.white,
                  ),
                  onPressed: isRinging
                      ? ble.stopFindMyWatch
                      : ble.triggerFindMyWatch,
                  icon: Icon(
                    isRinging ? LucideIcons.square : LucideIcons.volume2,
                    size: 18,
                  ),
                  label: Text(
                    isRinging ? 'STOP WATCH ALARM' : 'RING WATCH',
                  ),
                ),
              ),
              const SizedBox(width: 10),
              OutlinedButton.icon(
                onPressed: ble.triggerBacklight5s,
                icon: const Icon(
                  LucideIcons.sun,
                  size: 18,
                  color: WatchTheme.textPrimary,
                ),
                label: const Text('5S LED'),
              ),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildInlineRssiChart(BuildContext context) {
    final pts = ble.rssiHistory;
    final xMax = (pts.length - 1).toDouble().clamp(1.0, 1000.0);
    final xInterval = (xMax / 4.0).clamp(1.0, 250.0);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          'BLE SIGNAL STRENGTH (dBm)',
          style: WatchTheme.label(fontSize: 13),
        ),
        const SizedBox(height: 8),
        SizedBox(
          height: 156,
          child: Padding(
            padding: const EdgeInsets.only(right: 12, top: 4, bottom: 4),
            child: LineChart(
              LineChartData(
                minX: 0,
                maxX: xMax,
                minY: -100,
                maxY: -35,
                gridData: FlGridData(
                  show: true,
                  drawHorizontalLine: true,
                  drawVerticalLine: true,
                  horizontalInterval: 15,
                  verticalInterval: xInterval,
                  getDrawingHorizontalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                  getDrawingVerticalLine: (_) => const FlLine(
                    color: WatchTheme.gridLine,
                    strokeWidth: 1,
                  ),
                ),
                titlesData: FlTitlesData(
                  topTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  rightTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  leftTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 42,
                      interval: 15,
                      getTitlesWidget: (val, meta) {
                        if (val < -95 || val > -40) {
                          return const SizedBox.shrink();
                        }
                        return Text(
                          '${val.toInt()}',
                          style: WatchTheme.monoMicro(fontSize: 12),
                        );
                      },
                    ),
                  ),
                  bottomTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 28,
                      interval: xInterval,
                      getTitlesWidget: (val, meta) {
                        final samplesAgo = (pts.length - 1 - val.round());
                        return Padding(
                          padding: const EdgeInsets.only(top: 6),
                          child: Text(
                            samplesAgo <= 0 ? 'NOW' : '-$samplesAgo',
                            style: WatchTheme.monoMicro(fontSize: 11.5),
                          ),
                        );
                      },
                    ),
                  ),
                ),
                borderData: FlBorderData(
                  show: true,
                  border: Border.all(color: WatchTheme.border, width: 1),
                ),
                lineBarsData: [
                  LineChartBarData(
                    spots: [
                      for (int i = 0; i < pts.length; i++)
                        FlSpot(i.toDouble(), pts[i].toDouble()),
                    ],
                    isCurved: false,
                    color: WatchTheme.plotBlue,
                    barWidth: 2.2,
                    dotData: const FlDotData(show: false),
                    belowBarData: BarAreaData(show: false),
                  ),
                ],
              ),
            ),
          ),
        ),
      ],
    );
  }

  Widget _buildSubMetric(
    String label,
    String value, {
    Color valueColor = WatchTheme.textPrimary,
  }) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          label,
          style: WatchTheme.label(fontSize: 13),
        ),
        const SizedBox(height: 4),
        Text(
          value,
          overflow: TextOverflow.ellipsis,
          style: WatchTheme.monoValue(
            fontSize: 19,
            fontWeight: FontWeight.w700,
            color: valueColor,
          ),
        ),
      ],
    );
  }
}
