import 'package:flutter/material.dart';
import 'screens/dashboard_screen.dart';
import 'screens/debug_log_screen.dart';
import 'screens/telemetry_screen.dart';
import 'services/hasio_ble_service.dart';
import 'services/hasio_weather_service.dart';
import 'theme/app_theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  final bleService = HasioBleService();
  final weatherService = HasioWeatherService(onLog: bleService.logExternal);

  Future<void> pushLatestWeather() async {
    if (!bleService.isConnected) return;
    await bleService.pushWeatherToWatch(
      wireMeta: weatherService.buildWatchWireMeta(),
      radarPacked4bpp: weatherService.radarPacked4bpp,
    );
  }

  weatherService.onDataUpdated = () {
    if (bleService.isConnected) {
      pushLatestWeather();
    }
  };

  bleService.onConnectedWeatherPush = () async {
    final f = weatherService.forecast;
    final r = weatherService.radarFetchedAt;
    final stale = f == null ||
        DateTime.now().difference(f.fetchedAt).inMinutes >= 15 ||
        (weatherService.hasRainbowAiKey &&
            (r == null || DateTime.now().difference(r).inMinutes >= 10));
    if (stale &&
        weatherService.locationWhenInUse &&
        (weatherService.hasPirateWeatherKey || weatherService.hasRainbowAiKey)) {
      await weatherService.refreshAll(forceFreshLocation: false);
    } else {
      await pushLatestWeather();
    }
  };

  bleService.onWeatherSyncRequested = () async {
    if (weatherService.locationWhenInUse &&
        (weatherService.hasPirateWeatherKey || weatherService.hasRainbowAiKey)) {
      await weatherService.refreshAll(forceFreshLocation: false);
    } else {
      await pushLatestWeather();
    }
  };

  bleService.init();
  weatherService.init();
  runApp(HasioCompanionApp(ble: bleService, weather: weatherService));
}

class HasioCompanionApp extends StatefulWidget {
  final HasioBleService ble;
  final HasioWeatherService weather;

  const HasioCompanionApp({
    super.key,
    required this.ble,
    required this.weather,
  });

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
        animation: Listenable.merge([widget.ble, widget.weather]),
        builder: (context, _) {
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
            ),
            body: Column(
              children: [
                if (widget.ble.showSyncBanner)
                  Material(
                    color: widget.ble.syncSuccessHold
                        ? const Color(0xFFE6F4EA)
                        : const Color(0xFFD3E3FD),
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Padding(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 16,
                            vertical: 8,
                          ),
                          child: Row(
                            children: [
                              if (widget.ble.syncSuccessHold)
                                const Icon(
                                  Icons.check_circle_outline,
                                  size: 16,
                                  color: WatchTheme.statusGreen,
                                )
                              else
                                const SizedBox(
                                  width: 14,
                                  height: 14,
                                  child: CircularProgressIndicator(
                                    strokeWidth: 2,
                                    color: WatchTheme.plotBlue,
                                  ),
                                ),
                              const SizedBox(width: 10),
                              Expanded(
                                child: Text(
                                  widget.ble.syncProgressLabel,
                                  style: TextStyle(
                                    fontSize: 13,
                                    fontWeight: FontWeight.w600,
                                    color: widget.ble.syncSuccessHold
                                        ? WatchTheme.statusGreen
                                        : WatchTheme.textPrimary,
                                  ),
                                ),
                              ),
                            ],
                          ),
                        ),
                        LinearProgressIndicator(
                          value: widget.ble.syncProgress,
                          minHeight: 3,
                          backgroundColor: widget.ble.syncSuccessHold
                              ? const Color(0xFFA8DAB5)
                              : const Color(0xFFB3CEFB),
                          valueColor: AlwaysStoppedAnimation<Color>(
                            widget.ble.syncSuccessHold
                                ? WatchTheme.statusGreen
                                : WatchTheme.plotBlue,
                          ),
                        ),
                      ],
                    ),
                  ),
                Expanded(
                  child: IndexedStack(
                    index: _tabIndex,
                    children: [
                      DashboardScreen(ble: widget.ble, weather: widget.weather),
                      TelemetryScreen(ble: widget.ble),
                      DebugLogScreen(ble: widget.ble),
                    ],
                  ),
                ),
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
