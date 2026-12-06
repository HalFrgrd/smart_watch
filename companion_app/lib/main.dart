import 'package:flutter/material.dart';
import 'screens/dashboard_screen.dart';
import 'screens/debug_log_screen.dart';
import 'screens/telemetry_screen.dart';
import 'services/hasio_ble_service.dart';
import 'services/hasio_weather_service.dart';
import 'services/telemetry_upload_service.dart';
import 'theme/app_theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  final bleService = HasioBleService();
  final weatherService = HasioWeatherService(onLog: bleService.logExternal);
  final telemetryUploadService = TelemetryUploadService(
    onLog: bleService.logExternal,
  );

  Future<void> pushLatestWeather() async {
    if (!bleService.isConnected) return;
    final pushed = await bleService.pushWeatherToWatch(
      wireMeta: weatherService.buildWatchWireMeta(),
      radarPacked4bpp: weatherService.radarPacked4bpp,
    );
    if (pushed) {
      await weatherService.markWatchPushed();
    }
  }

  weatherService.onDataUpdated = () async {
    if (bleService.isConnected) {
      await pushLatestWeather();
    }
  };

  bleService.onConnectedWeatherPush = () async {
    if (weatherService.isDueForScheduledRefresh &&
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

  bleService.onHssfSyncCompleted = () async {
    await telemetryUploadService.maybeAutoUpload(bleService.hssfSegments);
  };

  bleService.init();
  weatherService.init();
  telemetryUploadService.init();
  runApp(
    HasioCompanionApp(
      ble: bleService,
      weather: weatherService,
      telemetryUpload: telemetryUploadService,
    ),
  );
}

class HasioCompanionApp extends StatefulWidget {
  final HasioBleService ble;
  final HasioWeatherService weather;
  final TelemetryUploadService telemetryUpload;

  const HasioCompanionApp({
    super.key,
    required this.ble,
    required this.weather,
    required this.telemetryUpload,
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
        animation: Listenable.merge([
          widget.ble,
          widget.weather,
          widget.telemetryUpload,
        ]),
        builder: (context, _) {
          final (statusText, statusColor, statusBg) = switch (widget.ble.hsmState) {
            HasioBleHsmState.connBonding ||
            HasioBleHsmState.connGattSetup ||
            HasioBleHsmState.connInitialTimeSync ||
            HasioBleHsmState.connReady => (
              'Connected',
              WatchTheme.statusGreen,
              const Color(0xFFE6F4EA),
            ),
            HasioBleHsmState.discIdle => (
              'Disconnected',
              WatchTheme.alertRed,
              const Color(0xFFFCE8E6),
            ),
            HasioBleHsmState.discScanning ||
            HasioBleHsmState.discDirectConnecting ||
            HasioBleHsmState.discAutoConnectArmed => (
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
                  const SizedBox(width: 10),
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
                            fontSize: 13,
                            fontWeight: FontWeight.w600,
                            color: statusColor,
                          ),
                        ),
                      ],
                    ),
                  ),
                  if (widget.ble.showSyncBanner) ...[
                    const SizedBox(width: 8),
                    Flexible(
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                          horizontal: 10,
                          vertical: 4,
                        ),
                        decoration: BoxDecoration(
                          color: widget.ble.syncSuccessHold
                              ? const Color(0xFFE6F4EA)
                              : const Color(0xFFD3E3FD),
                          borderRadius: BorderRadius.circular(999),
                        ),
                        child: Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            if (widget.ble.syncSuccessHold)
                              const Icon(
                                Icons.check_circle_outline,
                                size: 14,
                                color: WatchTheme.statusGreen,
                              )
                            else
                              SizedBox(
                                width: 12,
                                height: 12,
                                child: CircularProgressIndicator(
                                  value: widget.ble.syncProgress,
                                  strokeWidth: 2,
                                  color: WatchTheme.plotBlue,
                                  backgroundColor: const Color(0xFFA8C7FA),
                                ),
                              ),
                            const SizedBox(width: 6),
                            Flexible(
                              child: Text(
                                widget.ble.syncCompactLabel,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                  fontSize: 12.5,
                                  fontWeight: FontWeight.w600,
                                  fontFeatures: WatchTheme.tabular,
                                  color: widget.ble.syncSuccessHold
                                      ? WatchTheme.statusGreen
                                      : WatchTheme.plotBlue,
                                ),
                              ),
                            ),
                          ],
                        ),
                      ),
                    ),
                  ],
                ],
              ),
            ),
            body: IndexedStack(
              index: _tabIndex,
              children: [
                DashboardScreen(ble: widget.ble, weather: widget.weather),
                TelemetryScreen(
                  ble: widget.ble,
                  upload: widget.telemetryUpload,
                ),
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
