import 'package:flutter/material.dart';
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
      title: 'Hasio',
      debugShowCheckedModeBanner: false,
      themeMode: ThemeMode.light,
      theme: WatchTheme.light(),
      home: AnimatedBuilder(
        animation: widget.ble,
        builder: (context, _) {
          final isConn = widget.ble.isConnected;
          final (statusText, statusColor, statusBg) = switch (widget.ble.stage) {
            HasioConnectionStage.connected => (
              'Connected',
              WatchTheme.statusGreen,
              const Color(0xFFE6F4EA),
            ),
            HasioConnectionStage.disconnected => (
              'Disconnected',
              WatchTheme.alertRed,
              const Color(0xFFFCE8E6),
            ),
            _ => (
              'Connecting',
              WatchTheme.accentAmber,
              const Color(0xFFFEF7E0),
            ),
          };

          return Scaffold(
            appBar: AppBar(
              title: Row(
                children: [
                  const Text('Hasio'),
                  const SizedBox(width: 12),
                  Container(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 4,
                    ),
                    decoration: BoxDecoration(
                      color: statusBg,
                      borderRadius: BorderRadius.circular(999),
                    ),
                    child: Row(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Container(
                          width: 8,
                          height: 8,
                          decoration: BoxDecoration(
                            color: statusColor,
                            shape: BoxShape.circle,
                          ),
                        ),
                        const SizedBox(width: 6),
                        Text(
                          statusText,
                          style: TextStyle(
                            fontSize: 12.5,
                            fontWeight: FontWeight.w600,
                            color: statusColor,
                          ),
                        ),
                      ],
                    ),
                  ),
                ],
              ),
              actions: [
                if (widget.ble.live == null && !isConn)
                  Padding(
                    padding: const EdgeInsets.only(right: 12),
                    child: FilledButton.tonalIcon(
                      onPressed: widget.ble.loadDemoSampleData,
                      icon: const Icon(Icons.memory, size: 18),
                      label: const Text('Demo'),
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
            bottomNavigationBar: NavigationBar(
              selectedIndex: _tabIndex,
              onDestinationSelected: (idx) => setState(() => _tabIndex = idx),
              destinations: const [
                NavigationDestination(
                  icon: Icon(Icons.watch_outlined),
                  selectedIcon: Icon(Icons.watch),
                  label: 'Watch',
                ),
                NavigationDestination(
                  icon: Icon(Icons.insights_outlined),
                  selectedIcon: Icon(Icons.insights),
                  label: 'Telemetry',
                ),
                NavigationDestination(
                  icon: Icon(Icons.terminal_outlined),
                  selectedIcon: Icon(Icons.terminal),
                  label: 'Console',
                ),
              ],
            ),
          );
        },
      ),
    );
  }
}
