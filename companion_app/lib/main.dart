import 'package:flutter/material.dart';
import 'screens/dashboard_screen.dart';
import 'screens/debug_log_screen.dart';
import 'screens/telemetry_screen.dart';
import 'services/hasio_ble_service.dart';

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
      title: 'Hasio Companion',
      debugShowCheckedModeBanner: false,
      themeMode: ThemeMode.dark,
      darkTheme: ThemeData(
        brightness: Brightness.dark,
        useMaterial3: true,
        colorSchemeSeed: const Color(0xFFEAB308),
        scaffoldBackgroundColor: const Color(0xFF0F172A),
        cardTheme: CardThemeData(
          color: const Color(0xFF1E293B),
          elevation: 0,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(14),
            side: BorderSide(color: Colors.white.withValues(alpha: 0.08)),
          ),
        ),
      ),
      home: AnimatedBuilder(
        animation: widget.ble,
        builder: (context, _) {
          return Scaffold(
            appBar: AppBar(
              backgroundColor: const Color(0xFF0F172A),
              title: Row(
                children: [
                  Container(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 8,
                      vertical: 3,
                    ),
                    decoration: BoxDecoration(
                      color: const Color(0xFFEAB308),
                      borderRadius: BorderRadius.circular(6),
                    ),
                    child: const Text(
                      'HASIO',
                      style: TextStyle(
                        color: Colors.black,
                        fontWeight: FontWeight.w900,
                        fontSize: 13,
                        letterSpacing: 1.2,
                      ),
                    ),
                  ),
                  const SizedBox(width: 10),
                  const Text(
                    'SW-rev13 Companion',
                    style: TextStyle(fontWeight: FontWeight.bold, fontSize: 17),
                  ),
                ],
              ),
              actions: [
                if (widget.ble.isConnected)
                  IconButton(
                    tooltip: 'Sync Watch Clock Now',
                    onPressed: widget.ble.syncTimeNow,
                    icon: const Icon(Icons.schedule),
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
                  icon: Icon(Icons.query_stats),
                  selectedIcon: Icon(Icons.query_stats),
                  label: 'Telemetry',
                ),
                NavigationDestination(
                  icon: Icon(Icons.terminal_outlined),
                  selectedIcon: Icon(Icons.terminal),
                  label: 'Debug Log',
                ),
              ],
            ),
          );
        },
      ),
    );
  }
}
