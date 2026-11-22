import 'package:flutter/material.dart';
import 'package:lucide_icons_flutter/lucide_icons.dart';
import 'screens/dashboard_screen.dart';
import 'screens/debug_log_screen.dart';
import 'screens/telemetry_screen.dart';
import 'services/hasio_ble_service.dart';
import 'theme/app_theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  final bleService = HasioBleService();
  bleService.init();
  runApp(HasioCompanionApp(ble: bleService));
}

class HasioCompanionApp extends StatefulWidget {
  final HasioBleService ble;

  const HasioCompanionApp({super.key, required this.ble});

  @override
  State<HasioCompanionApp> createState() => _HasioCompanionAppState();
}

class _HasioCompanionAppState extends State<HasioCompanionApp> {
  int _tabIndex = 0;

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Hasio SW-rev13 Utility',
      debugShowCheckedModeBanner: false,
      themeMode: ThemeMode.light,
      theme: WatchTheme.light(),
      home: AnimatedBuilder(
        animation: widget.ble,
        builder: (context, _) {
          final isConn = widget.ble.isConnected;
          final dotColor = switch (widget.ble.stage) {
            HasioConnectionStage.connected => WatchTheme.plotBlue,
            HasioConnectionStage.disconnected => WatchTheme.alertRed,
            _ => WatchTheme.accentAmber,
          };

          return Scaffold(
            appBar: AppBar(
              title: Row(
                children: [
                  Container(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 8,
                      vertical: 4,
                    ),
                    decoration: BoxDecoration(
                      color: WatchTheme.textPrimary,
                      borderRadius: BorderRadius.circular(4),
                    ),
                    child: Text(
                      'HASIO',
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w700,
                        color: Colors.white,
                        letterSpacing: 1.2,
                      ),
                    ),
                  ),
                  const SizedBox(width: 10),
                  Text(
                    'SW-REV13',
                    style: WatchTheme.monoValue(
                      fontSize: 17,
                      fontWeight: FontWeight.w700,
                      letterSpacing: 0.5,
                    ),
                  ),
                  const SizedBox(width: 10),
                  HardwareStatusDot(color: dotColor),
                  const SizedBox(width: 6),
                  Expanded(
                    child: Text(
                      isConn ? 'CONNECTED' : 'STANDBY',
                      overflow: TextOverflow.ellipsis,
                      style: WatchTheme.monoMicro(
                        fontSize: 13.5,
                        color: isConn
                            ? WatchTheme.plotBlue
                            : WatchTheme.textMuted,
                        letterSpacing: 0.6,
                      ),
                    ),
                  ),
                ],
              ),
              actions: [
                if (widget.ble.live == null && !isConn)
                  Padding(
                    padding: const EdgeInsets.only(right: 12),
                    child: HardwareSegmentButton(
                      label: 'DEMO',
                      icon: LucideIcons.cpu,
                      onTap: widget.ble.loadDemoSampleData,
                    ),
                  ),
                if (isConn)
                  Padding(
                    padding: const EdgeInsets.only(right: 12),
                    child: HardwareSegmentButton(
                      label: 'SYNC CTS',
                      icon: LucideIcons.clock,
                      onTap: widget.ble.syncTimeNow,
                    ),
                  ),
              ],
            ),
            body: IndexedStack(
              index: _tabIndex,
              children: [
                DashboardScreen(ble: widget.ble),
                TelemetryScreen(ble: widget.ble),
                DebugLogScreen(ble: widget.ble),
              ],
            ),
            bottomNavigationBar: _HardwareTabBar(
              selectedIndex: _tabIndex,
              onSelect: (idx) => setState(() => _tabIndex = idx),
            ),
          );
        },
      ),
    );
  }
}

class _HardwareTabBar extends StatelessWidget {
  final int selectedIndex;
  final ValueChanged<int> onSelect;

  const _HardwareTabBar({
    required this.selectedIndex,
    required this.onSelect,
  });

  static const _tabs = [
    ('WATCH', LucideIcons.watch),
    ('TELEMETRY', LucideIcons.activity),
    ('CONSOLE', LucideIcons.terminal),
  ];

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: const BoxDecoration(
        color: WatchTheme.surface,
        border: Border(
          top: BorderSide(color: WatchTheme.border, width: 1),
        ),
      ),
      child: SafeArea(
        top: false,
        child: SizedBox(
          height: 58,
          child: Row(
            children: List.generate(_tabs.length, (i) {
              final sel = i == selectedIndex;
              final (label, icon) = _tabs[i];
              final fg = sel ? WatchTheme.plotBlue : WatchTheme.textMuted;

              return Expanded(
                child: GestureDetector(
                  behavior: HitTestBehavior.opaque,
                  onTap: () => onSelect(i),
                  child: Container(
                    decoration: BoxDecoration(
                      color: sel ? WatchTheme.bg : WatchTheme.surface,
                      border: Border(
                        top: BorderSide(
                          color:
                              sel ? WatchTheme.plotBlue : Colors.transparent,
                          width: 3,
                        ),
                        right: i < _tabs.length - 1
                            ? const BorderSide(
                                color: WatchTheme.border,
                                width: 1,
                              )
                            : BorderSide.none,
                      ),
                    ),
                    child: Row(
                      mainAxisAlignment: MainAxisAlignment.center,
                      children: [
                        Icon(
                          icon,
                          size: 18,
                          color: fg,
                        ),
                        const SizedBox(width: 8),
                        Text(
                          label,
                          style: WatchTheme.monoMicro(
                            fontSize: 14,
                            fontWeight: FontWeight.w700,
                            color: fg,
                            letterSpacing: 0.7,
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              );
            }),
          ),
        ),
      ),
    );
  }
}
