import 'package:flutter/material.dart';
import 'screens/dashboard_screen.dart';
import 'screens/debug_log_screen.dart';
import 'screens/telemetry_screen.dart';
import 'services/hasio_ble_service.dart';
import 'services/hasio_moon_service.dart';
import 'services/hasio_weather_service.dart';
import 'services/telemetry_upload_service.dart';
import 'theme/app_theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  final bleService = HasioBleService();
  final weatherService = HasioWeatherService(onLog: bleService.logExternal);
  final moonService = HasioMoonService(
    onLog: bleService.logExternal,
    getLatitude: () => weatherService.forecast?.lat,
  );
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

  Future<void> pushLatestMoon({bool force = false}) async {
    if (!bleService.isConnected) return;
    final packed = moonService.packed1bpp;
    if (packed == null) return;
    if (!force && !moonService.needsWatchPush) return;
    final pushed = await bleService.pushMoonToWatch(packed);
    if (pushed) {
      await moonService.markWatchPushed();
    }
  }

  weatherService.onDataUpdated = () async {
    if (bleService.isConnected) {
      await pushLatestWeather();
    }
  };

  weatherService.onScheduledSlot = () async {
    if (moonService.isDueForDailyRefresh) {
      await moonService.refreshIfDue();
    } else if (bleService.isConnected && moonService.needsWatchPush) {
      await pushLatestMoon();
    }
  };

  moonService.onMoonUpdated = () async {
    if (bleService.isConnected) {
      await pushLatestMoon(force: true);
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

    if (moonService.isDueForDailyRefresh) {
      await moonService.refreshIfDue();
    } else if (moonService.needsWatchPush) {
      await pushLatestMoon();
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
  moonService.init();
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

class _HasioCompanionAppState extends State<HasioCompanionApp>
    with WidgetsBindingObserver {
  int _tabIndex = 0;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    final initial = WidgetsBinding.instance.lifecycleState;
    widget.ble.setAppForegrounded(initial == AppLifecycleState.resumed);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    widget.ble.setAppForegrounded(state == AppLifecycleState.resumed);
  }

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
          final (statusText, statusColor) = switch (widget.ble.hsmState) {
            HasioBleHsmState.connBonding ||
            HasioBleHsmState.connGattSetup ||
            HasioBleHsmState.connInitialTimeSync ||
            HasioBleHsmState.connReady => (
              'Connected',
              WatchTheme.statusGreen,
            ),
            HasioBleHsmState.discIdle => (
              'Disconnected',
              WatchTheme.alertRed,
            ),
            HasioBleHsmState.discScanning ||
            HasioBleHsmState.discDirectConnecting ||
            HasioBleHsmState.discAutoConnectArmed => (
              'Connecting',
              WatchTheme.accentAmber,
            ),
          };

          return Scaffold(
            appBar: AppBar(
              title: Row(
                children: [
                  const Text('Hasio'),
                  const SizedBox(width: 12),
                  Expanded(
                    child: Align(
                      alignment: Alignment.centerRight,
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          if (widget.ble.showSyncBanner) ...[
                            if (widget.ble.syncSuccessHold)
                              const Icon(
                                Icons.check,
                                size: 14,
                                color: WatchTheme.statusGreen,
                              )
                            else
                              SizedBox(
                                width: 11,
                                height: 11,
                                child: CircularProgressIndicator(
                                  value: widget.ble.syncProgress,
                                  strokeWidth: 1.8,
                                  color: WatchTheme.plotBlue,
                                  backgroundColor: WatchTheme.border,
                                ),
                              ),
                            const SizedBox(width: 6),
                            Flexible(
                              child: Text(
                                widget.ble.syncCompactLabel,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: WatchTheme.monoMicro(
                                  fontSize: 12.5,
                                  fontWeight: FontWeight.w600,
                                  color: widget.ble.syncSuccessHold
                                      ? WatchTheme.statusGreen
                                      : WatchTheme.plotBlue,
                                ),
                              ),
                            ),
                          ] else ...[
                            Container(
                              width: 7,
                              height: 7,
                              decoration: BoxDecoration(
                                color: statusColor,
                                shape: BoxShape.circle,
                              ),
                            ),
                            const SizedBox(width: 6),
                            Flexible(
                              child: Text(
                                statusText,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: WatchTheme.monoMicro(
                                  fontSize: 12.5,
                                  fontWeight: FontWeight.w600,
                                  color: WatchTheme.textMuted,
                                ),
                              ),
                            ),
                          ],
                        ],
                      ),
                    ),
                  ),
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
            bottomNavigationBar: DecoratedBox(
              decoration: const BoxDecoration(
                border: Border(
                  top: BorderSide(color: WatchTheme.borderSubtle),
                ),
              ),
              child: NavigationBar(
                selectedIndex: _tabIndex,
                onDestinationSelected: (idx) =>
                    setState(() => _tabIndex = idx),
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
            ),
          );
        },
      ),
    );
  }
}
