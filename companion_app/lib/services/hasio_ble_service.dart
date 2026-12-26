import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import 'package:hssf/hssf.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';
import '../models/hasio_models.dart';
import 'hssf_store.dart';

enum HasioBleHsmState {
  discIdle,
  discScanning,
  discDirectConnecting,
  discAutoConnectArmed,
  connBonding,
  connGattSetup,
  connInitialTimeSync,
  connReady;

  bool get isConnectedSuperState =>
      this == HasioBleHsmState.connBonding ||
      this == HasioBleHsmState.connGattSetup ||
      this == HasioBleHsmState.connInitialTimeSync ||
      this == HasioBleHsmState.connReady;
}

enum HasioTimeSyncState {
  idle,
  lockingPhase,
  probingCutoff,
  awaitingReport,
  committing,
}

class HasioBleService extends ChangeNotifier {
  static const String _prefKeyAutoReconnect = 'hasio_auto_reconnect';
  static const String _prefKeyForwardNotifs = 'hasio_forward_phone_notifs';
  static const String _prefKeyLastDeviceId = 'hasio_last_device_id';
  static const String _prefKeyClockErrorHistory = 'hasio_clock_error_hist_v2';
  static const String _prefKeyAutoSyncClock = 'hasio_auto_sync_clock_v1';
  static const String _prefKeyAutoMeasureMin = 'hasio_auto_measure_min_v1';
  static const String _prefKeyAutoSyncMin = 'hasio_auto_sync_min_v1';
  static const String _prefKeyEnabledNotifApps = 'hasio_enabled_notif_apps';
  static const String _prefKeySeenNotifApps = 'hasio_seen_notif_apps';
  static const String _prefKeyQuietEnabled = 'hasio_quiet_enabled';
  static const String _prefKeyQuietStartMin = 'hasio_quiet_start_min';
  static const String _prefKeyQuietEndMin = 'hasio_quiet_end_min';
  static const String _prefKeyPeriodicSyncMin = 'hasio_periodic_sync_min';
  static const String _prefKeyLastLogSyncMs = 'hasio_last_log_sync_ms_v1';
  static const String _prefKeyLastCtsSyncMs = 'hasio_last_cts_sync_ms_v1';
  static const String _prefKeyPersistedDebugLogs = 'hasio_persisted_debug_logs_v1';
  static const Duration _debugLogMaxAge = Duration(days: 7);
  static const int _debugLogMaxEntries = 4000;
  static const double batteryNominalCapacityMah = 180.0;
  static const MethodChannel _notifChannel =
      MethodChannel('com.hasio.hasio_companion/notifications');

  HasioBleHsmState _hsmState = HasioBleHsmState.discIdle;
  int _stateEpoch = 0;
  String? _boundStreamDeviceId;
  BluetoothConnectionState? _lastRawOsConnState;
  bool _autoReconnect = true;
  bool _forwardPhoneNotifs = true;
  bool _notifListenerGranted = false;
  final Set<String> _enabledNotifApps = {};
  final Set<String> _seenNotifApps = {};
  List<HasioInstalledApp> _installedNotifApps = [];
  bool _loadingNotifApps = false;
  bool _quietHoursEnabled = false;
  int _quietStartMinutes = 22 * 60; // 22:00
  int _quietEndMinutes = 7 * 60; // 07:00
  BluetoothDevice? _device;
  String? _savedDeviceId;
  DateTime? _lastCtsSync;
  DateTime? _lastClockMeasuredAt;
  double? _lastClockErrorSec;
  double? _lastClockRttMs;
  double? _lastClockUncertaintyMs;
  bool? _lastClockBoundaryHit;
  double? _lastClockConnIntervalMs;
  bool _autoSyncClock = true;
  int _autoMeasureMinutes = 15; // 5, 15, 60, 360, or 0 (never)
  int _autoSyncMinutes = 60; // 5, 15, 60, 360, or 0 (never)
  Timer? _autoMeasureTimer;
  Timer? _autoSyncTimer;
  HasioTimeSyncState _timeSyncState = HasioTimeSyncState.idle;
  int _timeSyncSessionSeq = 0;
  StreamController<Uint8List>? _tsyncNotifyCtrl;

  BluetoothCharacteristic? _hasioTelemChar;
  BluetoothCharacteristic? _hasioCmdChar;
  BluetoothCharacteristic? _hasioLogChar;
  BluetoothCharacteristic? _hasioTimeSyncChar;

  StreamSubscription<List<ScanResult>>? _scanSub;
  StreamSubscription<BluetoothAdapterState>? _adapterStateSub;
  StreamSubscription<BluetoothConnectionState>? _connSub;
  StreamSubscription<BluetoothBondState>? _bondSub;
  StreamSubscription<List<int>>? _logSub;
  StreamSubscription<List<int>>? _tsyncSub;
  BluetoothAdapterState? _lastAdapterState;

  BluetoothBondState _bondState = BluetoothBondState.none;
  HasioLiveTelemetry? _live;
  int? _curRssiDbm;
  final List<int> _rssiHistory = [];
  final List<HasioClockErrorPoint> _clockErrorHistory = [];
  HssfStore? _hssfStore;
  final List<HasioDebugLogEntry> _debugLogs = [];
  final List<HasioSentNotification> _sentNotifications = [];

  bool _syncInProgress = false;
  bool _syncSuccessHold = false;
  int _syncTargetBytes = 0;
  int _syncBytesThisRun = 0;
  int _lastSyncBytes = 0;
  int _syncChunkCounter = 0;
  DateTime? _syncStartedAt;
  double _lastSyncKbps = 0.0;
  DateTime? _lastLogSyncTime;
  Timer? _syncWatchdog;
  Timer? _syncSuccessTimer;
  Timer? _periodicSyncTimer;
  Timer? _rssiPollTimer;
  Timer? _foregroundTelemTimer;
  Timer? _autoConnectWatchdogTimer;
  DateTime? _autoConnectArmedAt;
  Timer? _debugLogSaveTimer;
  bool _initialized = false;
  bool _appForegrounded = false;
  bool _telemReadInFlight = false;
  bool _resumeKickInFlight = false;
  bool _ignoringBatteryOptimizations = true;
  HasioTune _selectedFindTune = HasioTune.maxLoud4k;
  int _lastSentArtHash = 0;
  int _artTxGeneration = 0;
  int _radarTxGeneration = 0;
  int _moonTxGeneration = 0;
  String _lastMediaWire = '';
  Future<void> Function()? onConnectedWeatherPush;
  Future<void> Function()? onWeatherSyncRequested;
  Future<void> Function()? onHssfSyncCompleted;
  DateTime? _lastConnectedAt;
  int _sessionConnectCount = 0;
  int? _negotiatedMtu;
  List<String> _discoveredServiceNames = [];
  List<HasioGattServiceInfo> _discoveredServices = [];
  int _periodicSyncMinutes = 15; // 15, 30, 60, or 0 (manual only)
  bool _ctsSyncInFlight = false;

  HasioBleHsmState get hsmState => _hsmState;
  bool get isAppForegrounded => _appForegrounded;
  bool get isConnected => _hsmState.isConnectedSuperState;
  bool get isConnecting =>
      _hsmState == HasioBleHsmState.discScanning ||
      _hsmState == HasioBleHsmState.discDirectConnecting ||
      _hsmState == HasioBleHsmState.discAutoConnectArmed;
  bool get autoReconnect => _autoReconnect;
  bool get ignoringBatteryOptimizations => _ignoringBatteryOptimizations;
  bool get forwardPhoneNotifs => _forwardPhoneNotifs;
  bool get notifListenerGranted => _notifListenerGranted;
  BluetoothBondState get bondState => _bondState;
  bool get isBonding =>
      isConnected &&
      (_hsmState == HasioBleHsmState.connBonding &&
              _bondState != BluetoothBondState.bonded ||
          _bondState == BluetoothBondState.bonding);
  bool get isEncryptedBond =>
      isConnected && _bondState == BluetoothBondState.bonded;
  String get deviceLabel =>
      _device?.remoteId.str ?? _savedDeviceId ?? HasioUuids.watchDeviceName;
  DateTime? get lastCtsSync => _lastCtsSync;
  DateTime? get lastClockMeasuredAt => _lastClockMeasuredAt;
  double? get lastClockErrorSec => _lastClockErrorSec;
  double? get lastClockRttMs => _lastClockRttMs;
  double? get lastClockUncertaintyMs => _lastClockUncertaintyMs;
  bool? get lastClockBoundaryHit => _lastClockBoundaryHit;
  double? get lastClockConnIntervalMs => _lastClockConnIntervalMs;
  bool get autoSyncClock => _autoSyncClock;
  int get autoMeasureMinutes => _autoMeasureMinutes;
  int get autoSyncMinutes => _autoSyncMinutes;
  HasioTimeSyncState get timeSyncState => _timeSyncState;
  bool get timeSyncInFlight =>
      _ctsSyncInFlight || _timeSyncState != HasioTimeSyncState.idle;
  DateTime? get lastConnectedAt => _lastConnectedAt;
  int get sessionConnectCount => _sessionConnectCount;
  int? get negotiatedMtu => _negotiatedMtu;
  List<String> get discoveredServiceNames =>
      List.unmodifiable(_discoveredServiceNames);
  List<HasioGattServiceInfo> get discoveredServices =>
      List.unmodifiable(_discoveredServices);
  int get periodicSyncMinutes => _periodicSyncMinutes;
  String? get savedMacAddress => _device?.remoteId.str ?? _savedDeviceId;
  HasioLiveTelemetry? get live => _live;
  int? get currentRssiDbm => _curRssiDbm ?? _live?.rssiDbm;

  String get rssiQualityLabel {
    final r = currentRssiDbm;
    if (!isConnected || r == null || r <= -120) return '--';
    if (r >= -60) return 'Excellent';
    if (r >= -72) return 'Good';
    if (r >= -84) return 'Fair';
    return 'Weak';
  }

  ({int min, int avg, int max})? get rssiSessionStats {
    if (_rssiHistory.isEmpty) return null;
    int lo = _rssiHistory.first;
    int hi = _rssiHistory.first;
    int sum = 0;
    for (final v in _rssiHistory) {
      if (v < lo) lo = v;
      if (v > hi) hi = v;
      sum += v;
    }
    return (min: lo, avg: (sum / _rssiHistory.length).round(), max: hi);
  }
  List<int> get rssiHistory => List.unmodifiable(_rssiHistory);
  List<HasioClockErrorPoint> get clockErrorHistory =>
      List.unmodifiable(_clockErrorHistory);
  HssfStore? get hssfStore => _hssfStore;
  List<HssfSegmentSummary> get hssfSegments =>
      _hssfStore?.segments ?? const [];
  List<HssfEnvSample> get envSamples => _hssfStore?.envSamples ?? const [];
  List<HssfPowerSample> get powerSamples =>
      _hssfStore?.powerSamples ?? const [];
  List<HssfStepsSample> get stepsSamples =>
      _hssfStore?.stepsSamples ?? const [];
  List<HssfSportsEventSample> get sportsEvents =>
      _hssfStore?.sportsEvents ?? const [];
  List<HssfSportsHrSample> get sportsHrSamples =>
      _hssfStore?.sportsHrSamples ?? const [];
  List<HssfInspectorEntry> get hssfInspectorEntries =>
      _hssfStore?.inspectorEntries ?? const [];
  int get hssfTotalRecords => _hssfStore?.totalDecodedRecords ?? 0;
  int get hssfTotalBytes => _hssfStore?.totalDiskBytes ?? 0;
  bool get hssfAllCrcsValid => _hssfStore?.allCrcsValid ?? true;
  HssfEnvSample? get latestEnvSample => _hssfStore?.latestEnv;
  HssfPowerSample? get latestPowerSample => _hssfStore?.latestPower;
  HssfStepsSample? get latestStepsSample => _hssfStore?.latestSteps;
  HssfSegmentSummary? get latestHssfSegment => _hssfStore?.latestSegment;
  List<HasioDebugLogEntry> get debugLogs => List.unmodifiable(_debugLogs);

  static const Duration _notifHistoryMaxAge = Duration(minutes: 30);

  void _pruneOldSentNotifications() {
    final cutoff = DateTime.now().subtract(_notifHistoryMaxAge);
    _sentNotifications.removeWhere((n) => n.timestamp.isBefore(cutoff));
  }

  List<HasioSentNotification> get recentSentNotifications {
    final cutoff = DateTime.now().subtract(_notifHistoryMaxAge);
    return List.unmodifiable(
      _sentNotifications.where((n) => !n.timestamp.isBefore(cutoff)),
    );
  }

  void clearSentNotifications() {
    _sentNotifications.clear();
    notifyListeners();
  }
  bool get syncInProgress => _syncInProgress;
  bool get syncSuccessHold => _syncSuccessHold;
  bool get showSyncBanner => _syncInProgress || _syncSuccessHold;
  int get syncBytesThisRun => _syncBytesThisRun;
  int get lastSyncBytes => _lastSyncBytes;
  DateTime? get lastLogSyncTime => _lastLogSyncTime;

  static String _formatBytesShort(int bytes) {
    if (bytes < 1024) return '$bytes B';
    if (bytes < 1024 * 1024) {
      return '${(bytes / 1024.0).toStringAsFixed(1)} KB';
    }
    return '${(bytes / (1024.0 * 1024.0)).toStringAsFixed(2)} MB';
  }

  double? get syncProgress {
    if (_syncSuccessHold) return 1.0;
    if (!_syncInProgress) return null;
    if (_syncTargetBytes <= 0) return null;
    return (_syncBytesThisRun / _syncTargetBytes).clamp(0.0, 1.0);
  }

  double get syncDownloadKbps {
    if (_syncSuccessHold) return _lastSyncKbps;
    if (!_syncInProgress || _syncStartedAt == null || _syncBytesThisRun <= 0) {
      return 0.0;
    }
    final elapsedMs =
        DateTime.now().difference(_syncStartedAt!).inMilliseconds.clamp(50, 3600000);
    return (_syncBytesThisRun / 1024.0) / (elapsedMs / 1000.0);
  }

  String get syncCompactLabel {
    if (_syncSuccessHold) {
      if (_lastSyncBytes <= 0) return 'HSSF up to date';
      final rateStr = _lastSyncKbps > 0.05
          ? ' · ${_lastSyncKbps.toStringAsFixed(1)} KB/s'
          : '';
      return 'Synced ${_formatBytesShort(_lastSyncBytes)}$rateStr';
    }
    final kbps = syncDownloadKbps;
    final rateSuffix = kbps > 0.05 ? ' · ${kbps.toStringAsFixed(1)} KB/s' : '';
    if (_syncTargetBytes > 0) {
      return '${_formatBytesShort(_syncBytesThisRun)}/${_formatBytesShort(_syncTargetBytes)}$rateSuffix';
    }
    return 'Syncing ${_formatBytesShort(_syncBytesThisRun)}$rateSuffix';
  }

  String get syncProgressLabel {
    if (_syncSuccessHold) {
      if (_lastSyncBytes <= 0) return 'HSSF flash logs already up to date!';
      final rateStr = _lastSyncKbps > 0.05
          ? ' (${_lastSyncKbps.toStringAsFixed(1)} KB/s)'
          : '';
      return 'Synced ${_formatBytesShort(_lastSyncBytes)} HSSF data!$rateStr';
    }
    final prog = syncProgress;
    final kbps = syncDownloadKbps;
    final rateSuffix = kbps > 0.05 ? ' · ${kbps.toStringAsFixed(1)} KB/s' : '';
    if (_syncTargetBytes > 0 && prog != null) {
      final pct = (prog * 100).round();
      return 'Syncing ${_formatBytesShort(_syncBytesThisRun)} / ${_formatBytesShort(_syncTargetBytes)} ($pct%)$rateSuffix';
    }
    return 'Syncing HSSF flash logs (${_formatBytesShort(_syncBytesThisRun)})$rateSuffix';
  }

  HasioTune get selectedFindTune => _selectedFindTune;
  List<HasioInstalledApp> get installedNotifApps =>
      List.unmodifiable(_installedNotifApps);
  bool get loadingNotifApps => _loadingNotifApps;
  Set<String> get enabledNotifApps => Set.unmodifiable(_enabledNotifApps);
  bool get quietHoursEnabled => _quietHoursEnabled;
  int get quietStartMinutes => _quietStartMinutes;
  int get quietEndMinutes => _quietEndMinutes;

  bool isAppNotifEnabled(String pkg) => _enabledNotifApps.contains(pkg);

  bool get isQuietHoursActiveNow {
    if (!_quietHoursEnabled || _quietStartMinutes == _quietEndMinutes) {
      return false;
    }
    final now = DateTime.now();
    final nowMin = now.hour * 60 + now.minute;
    if (_quietStartMinutes < _quietEndMinutes) {
      return nowMin >= _quietStartMinutes && nowMin < _quietEndMinutes;
    }
    return nowMin >= _quietStartMinutes || nowMin < _quietEndMinutes;
  }

  String formatQuietWindowSummary() {
    if (!_quietHoursEnabled) return 'Quiet off';
    String fmt(int m) =>
        '${((m ~/ 60) % 24).toString().padLeft(2, '0')}:${(m % 60).toString().padLeft(2, '0')}';
    return 'Quiet ${fmt(_quietStartMinutes)}–${fmt(_quietEndMinutes)}';
  }

  Future<void> init() async {
    final prefs = await SharedPreferences.getInstance();
    _autoReconnect = prefs.getBool(_prefKeyAutoReconnect) ?? true;
    _forwardPhoneNotifs = prefs.getBool(_prefKeyForwardNotifs) ?? true;
    _savedDeviceId = prefs.getString(_prefKeyLastDeviceId);
    _quietHoursEnabled = prefs.getBool(_prefKeyQuietEnabled) ?? false;
    _quietStartMinutes = (prefs.getInt(_prefKeyQuietStartMin) ?? (22 * 60)) % 1440;
    _quietEndMinutes = (prefs.getInt(_prefKeyQuietEndMin) ?? (7 * 60)) % 1440;
    _periodicSyncMinutes = prefs.getInt(_prefKeyPeriodicSyncMin) ?? 15;
    _autoSyncClock = prefs.getBool(_prefKeyAutoSyncClock) ?? true;
    _autoMeasureMinutes = prefs.getInt(_prefKeyAutoMeasureMin) ?? 15;
    _autoSyncMinutes =
        prefs.getInt(_prefKeyAutoSyncMin) ?? (_autoSyncClock ? 60 : 0);
    _seenNotifApps
      ..clear()
      ..addAll(prefs.getStringList(_prefKeySeenNotifApps) ?? const []);
    _enabledNotifApps.clear();
    if (prefs.containsKey(_prefKeyEnabledNotifApps)) {
      _enabledNotifApps.addAll(prefs.getStringList(_prefKeyEnabledNotifApps) ?? const []);
    } else {
      // Newly installed apps are disabled by default; allow Hasio Companion OS Test initially
      _enabledNotifApps.add('com.hasio.hasio_companion');
    }

    _notifChannel.setMethodCallHandler(_onNativeNotifCall);
    await refreshNotifListenerStatus();
    await refreshBatteryOptimizationStatus();

    String? hssfDirPath;
    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        hssfDirPath = await _notifChannel.invokeMethod<String>('getHssfLogDir');
      } catch (_) {}
    }
    final storeDir = hssfDirPath != null && hssfDirPath.isNotEmpty
        ? Directory(hssfDirPath)
        : Directory('${Directory.systemTemp.path}/hasio_hssf_store');
    final store = HssfStore(storeDir);
    await store.initAndLoad();
    _hssfStore = store;

    final savedSyncMs = prefs.getInt(_prefKeyLastLogSyncMs);
    if (savedSyncMs != null && savedSyncMs > 0) {
      _lastLogSyncTime = DateTime.fromMillisecondsSinceEpoch(savedSyncMs);
    } else if (store.segments.isNotEmpty) {
      DateTime? newestMtime;
      for (final seg in store.segments) {
        try {
          final m = File(seg.filePath).lastModifiedSync();
          if (newestMtime == null || m.isAfter(newestMtime)) {
            newestMtime = m;
          }
        } catch (_) {}
      }
      _lastLogSyncTime = newestMtime;
    }

    _clockErrorHistory.clear();
    final rawClockHist = prefs.getString(_prefKeyClockErrorHistory);
    if (rawClockHist != null && rawClockHist.isNotEmpty) {
      try {
        final decoded = jsonDecode(rawClockHist);
        final cutoff = DateTime.now().subtract(const Duration(hours: 24));
        if (decoded is List) {
          for (final item in decoded) {
            if (item is List && item.length >= 2 && item[0] is num && item[1] is num) {
              final ts = DateTime.fromMillisecondsSinceEpoch((item[0] as num).toInt());
              if (ts.isAfter(cutoff)) {
                final errUs = (item[1] as num).toDouble();
                final rttUs = (item.length >= 3 && item[2] is num)
                    ? (item[2] as num).toDouble()
                    : null;
                final bHit = (item.length >= 4 && item[3] is num)
                    ? ((item[3] as num).toInt() != 0)
                    : null;
                final comm = (item.length >= 5 && item[4] is num)
                    ? ((item[4] as num).toInt() != 0)
                    : null;
                final uncUs = (item.length >= 6 && item[5] is num)
                    ? (item[5] as num).toDouble()
                    : null;
                final pt = HasioClockErrorPoint(
                  timestamp: ts,
                  errorSec: errUs / 1000000.0,
                  rttMs: rttUs != null ? (rttUs / 1000.0) : null,
                  uncertaintyMs: uncUs != null ? (uncUs / 1000.0) : null,
                  boundaryHit: bHit,
                  committed: comm,
                );
                if (bHit != false && (pt.rttMs == null || pt.rttMs! <= 35.0)) {
                  _clockErrorHistory.add(pt);
                }
              }
            }
          }
        }
      } catch (_) {}
    }

    if (_clockErrorHistory.isNotEmpty) {
      final lastPt = _clockErrorHistory.last;
      _lastClockMeasuredAt = lastPt.timestamp;
      _lastClockErrorSec = lastPt.errorSec;
      _lastClockRttMs = lastPt.rttMs;
      _lastClockUncertaintyMs = lastPt.uncertaintyMs;
      _lastClockBoundaryHit = lastPt.boundaryHit;
    }

    final savedCtsMs = prefs.getInt(_prefKeyLastCtsSyncMs);
    if (savedCtsMs != null && savedCtsMs > 0) {
      _lastCtsSync = DateTime.fromMillisecondsSinceEpoch(savedCtsMs);
    } else {
      for (int i = _clockErrorHistory.length - 1; i >= 0; i--) {
        if (_clockErrorHistory[i].committed == true) {
          _lastCtsSync = _clockErrorHistory[i].timestamp;
          break;
        }
      }
      if (_lastCtsSync == null) {
        final entries = store.inspectorEntries;
        for (int i = entries.length - 1; i >= 0; i--) {
          final e = entries[i];
          if (e.recordId == HssfRecordIds.timeSync &&
              e.utcMs != null &&
              e.utcMs! >= 1700000000000) {
            final src = '${e.decodeFields()['src'] ?? ''}';
            if (src == 'BLE') {
              _lastCtsSync = DateTime.fromMillisecondsSinceEpoch(
                e.utcMs!,
                isUtc: true,
              ).toLocal();
              break;
            }
          }
        }
      }
    }

    _loadPersistedDebugLogs(prefs);

    _log(
      'BLE',
      '--- App Session Started (savedDeviceId=${_savedDeviceId ?? "none"}, '
      'autoReconnect=$_autoReconnect, hssfSegments=${hssfSegments.length}, '
      'hssfRecords=$hssfTotalRecords, loadedConsoleLogs=${_debugLogs.length}) ---',
      flushImmediate: true,
    );

    await _adapterStateSub?.cancel();
    _adapterStateSub = FlutterBluePlus.adapterState.listen(_onAdapterStateChanged);
    _initialized = true;

    unawaited(_syncBackgroundService());

    if (_autoReconnect) {
      unawaited(startScanOrAutoConnect());
    } else {
      unawaited(_attachIfAlreadyConnectedInOs());
    }
  }

  void _onAdapterStateChanged(BluetoothAdapterState state) {
    final prev = _lastAdapterState;
    _lastAdapterState = state;
    if (prev == state) return;

    if (state == BluetoothAdapterState.off ||
        state == BluetoothAdapterState.turningOff) {
      _log('BLE', 'Bluetooth adapter state -> ${state.name}; clearing active link');
      if (_hsmState != HasioBleHsmState.discIdle) {
        _transitionTo(
          HasioBleHsmState.discIdle,
          reason: 'Bluetooth adapter ${state.name}',
        );
      }
      return;
    }

    if (state == BluetoothAdapterState.on &&
        (prev == BluetoothAdapterState.off ||
            prev == BluetoothAdapterState.turningOff ||
            prev == BluetoothAdapterState.turningOn)) {
      _log('BLE', 'Bluetooth adapter turned ON; resuming watch connection...');
      if (_autoReconnect && !isConnected) {
        Future<void>.delayed(const Duration(milliseconds: 600), () async {
          if (_lastAdapterState == BluetoothAdapterState.on &&
              _autoReconnect &&
              !isConnected) {
            await startScanOrAutoConnect();
          }
        });
      }
    }
  }

  /// If Android OS already holds an open ACL connection to the watch (e.g. across
  /// an app restart or APK reinstall), attach to it even when autoReconnect is off
  /// so the phone app and watch `BLE: CONN` state never disagree.
  Future<void> _attachIfAlreadyConnectedInOs() async {
    if (!await _ensurePermissions()) return;
    if (isConnected || isConnecting) return;
    try {
      final sysDevs = await FlutterBluePlus.systemDevices([
        Guid(HasioUuids.hasioService),
        Guid(HasioUuids.basService),
      ]).timeout(
        const Duration(seconds: 3),
        onTimeout: () => <BluetoothDevice>[],
      );
      final sysSummary = sysDevs.isEmpty
          ? 'none'
          : sysDevs.map((d) => '${d.remoteId.str}("${d.platformName}")').join(', ');
      _log('BLE', 'Startup OS connection check (autoReconnect=false): systemDevices=[$sysSummary]');
      for (final d in sysDevs) {
        if (HasioUuids.matchesWatchName(d.platformName) ||
            (_savedDeviceId != null && d.remoteId.str == _savedDeviceId)) {
          await _enterDirectConnecting(
            d,
            reason: 'watch already connected at Android OS layer',
          );
          return;
        }
      }
    } catch (e) {
      _log('ERR', 'Startup OS connection check failed: $e');
    }
  }

  Future<dynamic> _onNativeNotifCall(MethodCall call) async {
    if (call.method == 'onSystemNotification') {
      final map = call.arguments as Map<dynamic, dynamic>?;
      if (map == null) return null;
      final urgent = (map['urgent'] as bool?) ?? false;
      final source = (map['source'] as String?) ?? 'NOTIFICATION';
      final title = (map['title'] as String?) ?? 'ALERT';
      final body = (map['body'] as String?) ?? '';
      final pkg = (map['pkg'] as String?) ?? '';
      if (pkg.isNotEmpty && _seenNotifApps.add(pkg)) {
        unawaited(_persistSeenNotifApps());
      }
      if (pkg.isNotEmpty && !_enabledNotifApps.contains(pkg)) {
        _log('CMD', 'Muted notification from disabled app [$source] ($pkg)');
        return null;
      }
      // PRIVACY INVARIANT (FOR FUTURE AGENTS):
      // Treat all phone notification contents (titles, senders, message bodies) as sensitive user data.
      // Never pass plaintext notification titles or bodies into _log() (which persists to disk for 7 days
      // and prints to logcat).
      _log(
        'CMD',
        'Intercepted phone notification [$source] '
        '(pkg=${pkg.isEmpty ? "unknown" : pkg}, titleLen=${title.length}, bodyLen=${body.length})',
      );
      if (_forwardPhoneNotifs && isConnected) {
        await sendNotification(
          urgent: urgent,
          source: source,
          title: title,
          body: body,
          packageName: pkg.isNotEmpty ? pkg : null,
        );
      }
    } else if (call.method == 'onSystemCallEnded') {
      if (_forwardPhoneNotifs && isConnected) {
        await dismissWatchNotification();
      }
    } else if (call.method == 'onMediaStateChanged') {
      final map = call.arguments as Map<dynamic, dynamic>?;
      if (map != null && isConnected) {
        await _handleNativeMediaState(map);
      }
    }
    return null;
  }

  Future<void> _handleNativeMediaState(Map<dynamic, dynamic> map) async {
    if (_hasioCmdChar == null) return;
    final hasMedia = (map['hasMedia'] as bool?) ?? false;
    final forceArt = (map['forceArt'] as bool?) ?? false;

    if (!hasMedia) {
      if (_lastMediaWire != 'MEDIA_CLEAR' || forceArt) {
        _lastMediaWire = 'MEDIA_CLEAR';
        _lastSentArtHash = 0;
        try {
          await _hasioCmdChar!.write(
            utf8.encode('MEDIA_CLEAR'),
            withoutResponse: true,
          );
          _log('MEDIA', 'Cleared watch media screen (no active media session)');
        } catch (e) {
          _log('ERR', 'MEDIA_CLEAR write failed: $e');
        }
      }
      return;
    }

    final playing = (map['playing'] as bool?) ?? false;
    final volPct = (map['volPct'] as int?) ?? 50;
    final posSec = (map['posSec'] as int?) ?? 0;
    final durSec = (map['durSec'] as int?) ?? 0;
    final app = ((map['app'] as String?) ?? 'Media').replaceAll('|', '/').trim();
    final title = ((map['title'] as String?) ?? '')
        .replaceAll('|', '/')
        .replaceAll('\n', ' ')
        .trim();
    final artist = ((map['artist'] as String?) ?? '')
        .replaceAll('|', '/')
        .replaceAll('\n', ' ')
        .trim();
    final artBytes = map['artBytes'] as Uint8List?;

    var wire =
        'MEDIA:${playing ? 1 : 0}:$volPct:$posSec:$durSec:$app|$title|$artist';
    if (wire.length > 240) {
      wire = wire.substring(0, 240);
    }

    if (wire != _lastMediaWire || forceArt) {
      _lastMediaWire = wire;
      try {
        await _hasioCmdChar!.write(utf8.encode(wire), withoutResponse: true);
        _log('MEDIA', 'Synced media -> [$app] "$title" — $artist (${playing ? "PLAY" : "PAUSE"}, vol $volPct%)');
      } catch (e) {
        _log('ERR', 'Media metadata write failed: $e');
      }
    }

    if (artBytes != null && artBytes.length == 72 * 36) {
      int hash = 0x811C9DC5;
      for (final b in artBytes) {
        hash ^= b;
        hash = (hash * 0x01000193) & 0x7FFFFFFF;
      }
      if (forceArt || hash != _lastSentArtHash) {
        _lastSentArtHash = hash;
        unawaited(_streamAlbumArt72x72(artBytes));
      }
    } else if (_lastSentArtHash != -1 || forceArt) {
      _lastSentArtHash = -1;
      try {
        await _hasioCmdChar!.write(
          utf8.encode('ART_CLEAR'),
          withoutResponse: true,
        );
      } catch (_) {}
    }
  }

  Future<void> _streamAlbumArt72x72(Uint8List artBytes) async {
    final char = _hasioCmdChar;
    if (char == null) return;
    final gen = ++_artTxGeneration;
    const int rowBytes = 36;
    const int rowsPerChunk = 6; // 6 * 36 = 216B + 4B header = 220B <= 243B ATT payload

    try {
      for (int startRow = 0; startRow < 72; startRow += rowsPerChunk) {
        while (timeSyncInFlight && isConnected) {
          await Future<void>.delayed(const Duration(milliseconds: 40));
        }
        if (gen != _artTxGeneration || !isConnected || _hasioCmdChar == null) {
          return;
        }
        final countRows = math.min(rowsPerChunk, 72 - startRow);
        final sliceLen = countRows * rowBytes;
        final srcOff = startRow * rowBytes;

        final pkt = Uint8List(4 + sliceLen);
        pkt[0] = 0x41; // 'A'
        pkt[1] = 0x52; // 'R'
        pkt[2] = 0x54; // 'T'
        pkt[3] = startRow;
        pkt.setRange(4, 4 + sliceLen, artBytes, srcOff);

        await char.write(pkt, withoutResponse: true);
      }
      _log('MEDIA', 'Streamed 72x72 8-colour dithered album art (2,592 B in 12 BLE chunks)');
    } catch (e) {
      _log('ERR', 'Album art BLE stream interrupted: $e');
    }
  }

  Future<void> requestNativeMediaSync() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    try {
      await _notifChannel.invokeMethod('requestMediaSync');
    } catch (_) {}
  }

  Future<void> refreshNotifListenerStatus() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    try {
      final ok = await _notifChannel.invokeMethod<bool>('isListenerEnabled');
      _notifListenerGranted = ok ?? false;
      notifyListeners();
    } catch (_) {}
  }

  Future<void> openNotifListenerSettings() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    try {
      await _notifChannel.invokeMethod('openListenerSettings');
    } catch (e) {
      _log('ERR', 'Could not open Notification Listener settings: $e');
    }
  }

  Future<void> setForwardPhoneNotifs(bool value) async {
    _forwardPhoneNotifs = value;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setBool(_prefKeyForwardNotifs, value);
    notifyListeners();
  }

  Future<void> postAndroidSystemTestNotification({bool urgent = false}) async {
    if (defaultTargetPlatform == TargetPlatform.android) {
      await Permission.notification.request();
      await refreshNotifListenerStatus();
      try {
        await _notifChannel.invokeMethod('postSystemTestNotification', {
          'urgent': urgent,
          'title': urgent ? 'Incoming Call: Alice Smith' : 'System Alert Test',
          'body': urgent
              ? 'Mobile +44 7700 900077 (Intercepted from Android OS status bar)'
              : 'Real Android OS status-bar notification forwarded automatically to Hasio Rev13 Alpha.',
        });
        _log('CMD', 'Posted real Android OS notification into system shade');
      } catch (e) {
        _log('ERR', 'postSystemTestNotification failed: $e');
      }
    }
  }

  void setSelectedFindTune(HasioTune tune) {
    _selectedFindTune = tune;
    notifyListeners();
  }

  Future<void> refreshBatteryOptimizationStatus() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    try {
      final ok = await _notifChannel.invokeMethod<bool>(
        'isIgnoringBatteryOptimizations',
      );
      final next = ok ?? true;
      if (_ignoringBatteryOptimizations != next) {
        _ignoringBatteryOptimizations = next;
        notifyListeners();
      }
    } catch (_) {}
  }

  Future<void> requestIgnoreBatteryOptimizations() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    try {
      await _notifChannel.invokeMethod('requestIgnoreBatteryOptimizations');
    } catch (e) {
      _log('ERR', 'Could not open battery optimization settings: $e');
    }
  }

  Future<void> _syncBackgroundService() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    final keepAlive = _autoReconnect || isConnected;
    final statusText = switch (_hsmState) {
      HasioBleHsmState.connReady => 'Connected',
      HasioBleHsmState.connBonding ||
      HasioBleHsmState.connGattSetup ||
      HasioBleHsmState.connInitialTimeSync => 'Connecting to watch...',
      HasioBleHsmState.discScanning ||
      HasioBleHsmState.discDirectConnecting ||
      HasioBleHsmState.discAutoConnectArmed => 'Reconnecting to watch...',
      HasioBleHsmState.discIdle => 'Disconnected',
    };
    try {
      await _notifChannel.invokeMethod('syncBackgroundService', {
        'keepAlive': keepAlive,
        'title': 'Hasio Watch',
        'text': statusText,
      });
    } catch (_) {}
  }

  Future<void> setAutoReconnect(bool value) async {
    _autoReconnect = value;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setBool(_prefKeyAutoReconnect, value);
    _log('BLE', 'Auto-Reconnect set to ${value ? "ENABLED" : "DISABLED"}');
    notifyListeners();
    unawaited(_syncBackgroundService());

    if (value && _hsmState == HasioBleHsmState.discIdle) {
      await startScanOrAutoConnect();
    } else if (!value && _hsmState == HasioBleHsmState.discAutoConnectArmed) {
      await cancelConnection();
    }
  }

  Future<bool> _ensurePermissions() async {
    if (defaultTargetPlatform == TargetPlatform.android) {
      final scanGranted = await Permission.bluetoothScan.isGranted;
      final connGranted = await Permission.bluetoothConnect.isGranted;
      if (scanGranted && connGranted) {
        unawaited(_syncBackgroundService());
        return true;
      }
      try {
        final statuses = await [
          Permission.bluetoothScan,
          Permission.bluetoothConnect,
        ].request().timeout(const Duration(seconds: 8));
        final ok = statuses.values.every((s) => s.isGranted || s.isLimited);
        if (!ok) {
          _log('ERR', 'Bluetooth scan/connect permissions denied on Android.');
        } else {
          unawaited(_syncBackgroundService());
        }
        return ok;
      } catch (e) {
        _log('BLE', 'Permission request deferred (app not in foreground): $e');
        return await Permission.bluetoothScan.isGranted &&
            await Permission.bluetoothConnect.isGranted;
      }
    }
    return true;
  }

  static String _formatDisconnectReason(DisconnectReason? r) {
    if (r == null) return 'none';
    return 'platform=${r.platform}, code=${r.code}, desc="${r.description}"';
  }

  // ===========================================================================
  // Phone BLE Hierarchical State Machine (HSM)
  // ===========================================================================

  int _transitionTo(HasioBleHsmState next, {required String reason}) {
    final prev = _hsmState;
    final epoch = ++_stateEpoch;
    if (prev.isConnectedSuperState && !next.isConnectedSuperState) {
      _exitConnectedSuperState();
    }
    if (prev == HasioBleHsmState.discAutoConnectArmed &&
        next != HasioBleHsmState.discAutoConnectArmed) {
      _autoConnectWatchdogTimer?.cancel();
      _autoConnectWatchdogTimer = null;
      _autoConnectArmedAt = null;
    }
    _hsmState = next;
    _log(
      'BLE',
      'HSM: ${prev.name} -> ${next.name} ($reason) [epoch=$epoch, bond=${_bondState.name}]',
    );
    notifyListeners();
    unawaited(_syncBackgroundService());
    return epoch;
  }

  void _exitConnectedSuperState() {
    _periodicSyncTimer?.cancel();
    _periodicSyncTimer = null;
    _autoMeasureTimer?.cancel();
    _autoMeasureTimer = null;
    _autoSyncTimer?.cancel();
    _autoSyncTimer = null;
    _rssiPollTimer?.cancel();
    _rssiPollTimer = null;
    _foregroundTelemTimer?.cancel();
    _foregroundTelemTimer = null;
    _telemReadInFlight = false;
    _curRssiDbm = null;
    _timeSyncState = HasioTimeSyncState.idle;
    _ctsSyncInFlight = false;
    _hasioTelemChar = null;
    _hasioCmdChar = null;
    _hasioLogChar = null;
    _hasioTimeSyncChar = null;
    unawaited(_logSub?.cancel() ?? Future<void>.value());
    _logSub = null;
    unawaited(_tsyncSub?.cancel() ?? Future<void>.value());
    _tsyncSub = null;
  }

  Future<void> _saveTargetDevice(BluetoothDevice device) async {
    _device = device;
    final id = device.remoteId.str;
    if (_savedDeviceId != id) {
      _savedDeviceId = id;
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_prefKeyLastDeviceId, id);
    }
    await _bindDeviceStreams(device);
  }

  Future<void> _bindDeviceStreams(BluetoothDevice device) async {
    final id = device.remoteId.str;
    if (_boundStreamDeviceId == id && _connSub != null) {
      return;
    }
    _boundStreamDeviceId = id;
    _lastRawOsConnState = null;

    if (defaultTargetPlatform == TargetPlatform.android) {
      await _bondSub?.cancel();
      _bondSub = device.bondState.listen((bs) {
        final prev = _bondState;
        _bondState = bs;
        if (prev != bs) {
          _log(
            'BLE',
            'OS bondState transition for $id: ${prev.name} -> ${bs.name} '
            '(hsm=${_hsmState.name}, epoch=$_stateEpoch)',
          );
        }
        notifyListeners();
      });
    }

    await _connSub?.cancel();
    _connSub = device.connectionState.listen((state) {
      if (state == BluetoothConnectionState.connected) {
        final wasOsConn = _lastRawOsConnState == BluetoothConnectionState.connected;
        _lastRawOsConnState = BluetoothConnectionState.connected;
        if (!wasOsConn || !_hsmState.isConnectedSuperState) {
          _onEvOsConnected(device);
        }
      } else if (state == BluetoothConnectionState.disconnected) {
        final wasOsConn = _lastRawOsConnState == BluetoothConnectionState.connected;
        _lastRawOsConnState = BluetoothConnectionState.disconnected;
        if (_hsmState.isConnectedSuperState ||
            (wasOsConn && _hsmState == HasioBleHsmState.discDirectConnecting)) {
          _onEvOsDisconnected(device);
        }
      }
    });
  }

  Future<void> startScanOrAutoConnect() async {
    if (!await _ensurePermissions()) return;
    if (isConnected ||
        _hsmState == HasioBleHsmState.discScanning ||
        _hsmState == HasioBleHsmState.discDirectConnecting) {
      _log(
        'BLE',
        'startScanOrAutoConnect ignored (already in hsm=${_hsmState.name})',
      );
      return;
    }

    final checkEpoch = _stateEpoch;

    try {
      final sysDevs = await FlutterBluePlus.systemDevices([
        Guid(HasioUuids.hasioService),
        Guid(HasioUuids.basService),
      ]).timeout(
        const Duration(seconds: 3),
        onTimeout: () => <BluetoothDevice>[],
      );
      if (checkEpoch != _stateEpoch) return;
      final bondedDevs = defaultTargetPlatform == TargetPlatform.android
          ? await FlutterBluePlus.bondedDevices.timeout(
              const Duration(seconds: 3),
              onTimeout: () => <BluetoothDevice>[],
            )
          : <BluetoothDevice>[];
      if (checkEpoch != _stateEpoch) return;

      final sysIds = sysDevs.map((d) => d.remoteId.str).toSet();
      final bondedIds = bondedDevs.map((d) => d.remoteId.str).toSet();
      final sysSummary = sysDevs.isEmpty
          ? 'none'
          : sysDevs.map((d) => '${d.remoteId.str}("${d.platformName}")').join(', ');
      final bondedSummary = bondedDevs.isEmpty
          ? 'none'
          : bondedDevs.map((d) => '${d.remoteId.str}("${d.platformName}")').join(', ');
      final savedInBonded =
          _savedDeviceId != null && bondedIds.contains(_savedDeviceId);
      final savedInSys =
          _savedDeviceId != null && sysIds.contains(_savedDeviceId);

      _log(
        'BLE',
        'startScanOrAutoConnect: savedId=${_savedDeviceId ?? "none"} '
        '(inOsConnected=$savedInSys, inOsBonded=$savedInBonded), '
        'autoReconnect=$_autoReconnect, systemDevices=[$sysSummary], bondedDevices=[$bondedSummary]',
      );

      for (final d in [...sysDevs, ...bondedDevs]) {
        if (HasioUuids.matchesWatchName(d.platformName) ||
            (_savedDeviceId != null && d.remoteId.str == _savedDeviceId)) {
          final id = d.remoteId.str;
          final inSys = sysIds.contains(id);
          final inBonded = bondedIds.contains(id);
          if (inSys) {
            await _enterDirectConnecting(
              d,
              reason: 'watch already connected in Android OS ($id)',
            );
          } else if (_autoReconnect && inBonded) {
            await _enterAutoConnectArmed(
              d,
              reason: 'found bonded watch in OS ($id)',
            );
          } else {
            await _enterDirectConnecting(
              d,
              reason: 'direct connect to known watch ($id, inBonded=$inBonded)',
            );
          }
          return;
        }
      }
    } catch (e) {
      _log('BLE', 'System/bonded device check note: $e');
    }

    if (checkEpoch != _stateEpoch) return;
    await _enterScanning(
      reason: 'watch not in OS connected/bonded list (savedId=${_savedDeviceId ?? "none"})',
    );
  }

  Future<void> _enterScanning({required String reason}) async {
    final epoch = _transitionTo(HasioBleHsmState.discScanning, reason: reason);

    var found = false;
    await _scanSub?.cancel();
    _scanSub = FlutterBluePlus.onScanResults.listen((results) async {
      if (found || epoch != _stateEpoch) return;
      for (final r in results) {
        final advName = r.advertisementData.advName;
        final platformName = r.device.platformName;
        if (HasioUuids.matchesWatchName(advName) ||
            HasioUuids.matchesWatchName(platformName) ||
            (_savedDeviceId != null && r.device.remoteId.str == _savedDeviceId)) {
          found = true;
          await _scanSub?.cancel();
          _scanSub = null;
          if (epoch != _stateEpoch) return;
          try {
            await FlutterBluePlus.stopScan();
          } catch (_) {}
          if (epoch != _stateEpoch) return;
          await _enterDirectConnecting(
            r.device,
            reason:
                'discovered via BLE scan (id=${r.device.remoteId.str}, RSSI=${r.rssi} dBm)',
          );
          break;
        }
      }
    });

    try {
      await FlutterBluePlus.startScan(timeout: const Duration(seconds: 15));
      await FlutterBluePlus.isScanning.where((s) => !s).first;
      if (!found &&
          epoch == _stateEpoch &&
          _hsmState == HasioBleHsmState.discScanning) {
        await _scanSub?.cancel();
        _scanSub = null;
        if (_autoReconnect && _device != null) {
          await _enterAutoConnectArmed(
            _device!,
            reason: '15s scan timed out; falling back to OS autoConnect',
          );
        } else {
          _transitionTo(
            HasioBleHsmState.discIdle,
            reason: '15s scan timed out without finding ${HasioUuids.watchDeviceName}',
          );
        }
      }
    } catch (e) {
      if (epoch == _stateEpoch && _hsmState == HasioBleHsmState.discScanning) {
        _log('ERR', 'BLE scan error: $e');
        _transitionTo(HasioBleHsmState.discIdle, reason: 'BLE scan error');
      }
    }
  }

  Future<void> _enterDirectConnecting(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(
      HasioBleHsmState.discDirectConnecting,
      reason: reason,
    );
    await _saveTargetDevice(device);
    if (epoch != _stateEpoch) return;

    try {
      _log(
        'BLE',
        'Calling device.connect(autoConnect: false) for ${device.remoteId.str} [epoch=$epoch]...',
      );
      await device.connect(
        autoConnect: false,
        mtu: null,
        timeout: const Duration(seconds: 15),
      );
    } catch (e) {
      if (epoch != _stateEpoch) return;
      _log(
        'ERR',
        'Direct connect exception for ${device.remoteId.str} '
        '(reason=[${_formatDisconnectReason(device.disconnectReason)}]): $e',
      );
      if (_autoReconnect) {
        await _enterAutoConnectArmed(
          device,
          reason: 'direct connect failed; arming background autoConnect',
        );
      } else {
        _transitionTo(
          HasioBleHsmState.discIdle,
          reason: 'direct connect failed',
        );
      }
    }
  }

  Future<void> _enterAutoConnectArmed(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(
      HasioBleHsmState.discAutoConnectArmed,
      reason: reason,
    );
    await _saveTargetDevice(device);
    if (epoch != _stateEpoch) return;

    if (device.isConnected) {
      _onEvOsConnected(device);
      return;
    }

    _autoConnectArmedAt = DateTime.now();
    _armAutoConnectWatchdog(device, epoch);

    // Crucial fix for FlutterBluePlusPlugin.java: if autoConnect is already enabled for
    // this device, Android's BluetoothGatt instance is already open in mAutoConnected.
    // Calling connect(autoConnect: true) again would allocate & leak a duplicate BluetoothGatt.
    if (device.isAutoConnectEnabled) {
      _log(
        'BLE',
        'Android OS autoConnect BluetoothGatt already armed for ${device.remoteId.str} '
        '(reusing existing GATT client) [epoch=$epoch]',
      );
      return;
    }

    try {
      _log(
        'BLE',
        'Arming Android OS device.connect(autoConnect: true) for ${device.remoteId.str} [epoch=$epoch]...',
      );
      await device.connect(autoConnect: true, mtu: null);
    } catch (e) {
      if (epoch != _stateEpoch) return;
      _log('ERR', 'autoConnect arm failed for ${device.remoteId.str}: $e');
      // If Android hit code=257 (FAILURE_REGISTERING_CLIENT), close any stale GATT handle and retry once
      try {
        await device.disconnect();
      } catch (_) {}
      if (epoch != _stateEpoch) return;
      Future<void>.delayed(const Duration(seconds: 3), () async {
        if (epoch != _stateEpoch || !_autoReconnect) return;
        await _enterAutoConnectArmed(
          device,
          reason: 'retry after autoConnect arm error',
        );
      });
    }
  }

  void _armAutoConnectWatchdog(BluetoothDevice device, int epoch) {
    _autoConnectWatchdogTimer?.cancel();
    _autoConnectWatchdogTimer = Timer.periodic(const Duration(minutes: 5), (_) async {
      if (epoch != _stateEpoch ||
          _hsmState != HasioBleHsmState.discAutoConnectArmed ||
          !_autoReconnect) {
        _autoConnectWatchdogTimer?.cancel();
        _autoConnectWatchdogTimer = null;
        return;
      }
      if (_lastAdapterState == BluetoothAdapterState.off) return;

      // 1. Check if Android OS already reconnected silently without delivering callback.
      try {
        final sysDevs = await FlutterBluePlus.systemDevices([
          Guid(HasioUuids.hasioService),
          Guid(HasioUuids.basService),
        ]).timeout(
          const Duration(seconds: 3),
          onTimeout: () => <BluetoothDevice>[],
        );
        if (epoch != _stateEpoch) return;
        for (final d in sysDevs) {
          if (d.remoteId.str == device.remoteId.str ||
              HasioUuids.matchesWatchName(d.platformName)) {
            await _enterDirectConnecting(
              d,
              reason: 'watchdog: watch already connected in Android OS',
            );
            return;
          }
        }
      } catch (_) {}

      if (epoch != _stateEpoch) return;

      // 2. If Android dropped or wedged the background autoConnect handle, cleanly re-arm it.
      final armedAge = _autoConnectArmedAt != null
          ? DateTime.now().difference(_autoConnectArmedAt!)
          : Duration.zero;
      if (!device.isAutoConnectEnabled || armedAge >= const Duration(minutes: 10)) {
        _log(
          'BLE',
          'Watchdog refreshing OS autoConnect handle for ${device.remoteId.str} '
          '(isAutoConnect=${device.isAutoConnectEnabled}, age=${armedAge.inMinutes}m)',
        );
        try {
          await device.disconnect();
        } catch (_) {}
        await Future<void>.delayed(const Duration(milliseconds: 300));
        if (epoch != _stateEpoch || !_autoReconnect) return;
        await _enterAutoConnectArmed(
          device,
          reason: 'watchdog refreshed OS autoConnect handle',
        );
      }
    });
  }

  void _onEvOsConnected(BluetoothDevice device) {
    _lastConnectedAt = DateTime.now();
    _sessionConnectCount++;
    unawaited(_scanSub?.cancel() ?? Future<void>.value());
    _scanSub = null;
    unawaited(
      _enterConnBonding(
        device,
        reason:
            'EV_OS_CONNECTED to ${device.remoteId.str} (sessionConn=#$_sessionConnectCount, autoConnect=${device.isAutoConnectEnabled})',
      ),
    );
  }

  void _onEvOsDisconnected(BluetoothDevice device) {
    final connMs = _lastConnectedAt != null
        ? DateTime.now().difference(_lastConnectedAt!).inMilliseconds
        : 0;
    final reasonStr = _formatDisconnectReason(device.disconnectReason);
    _log(
      'BLE',
      'EV_OS_DISCONNECTED from ${device.remoteId.str}: prevState=${_hsmState.name}, '
      'connDuration=${connMs}ms, bondState=${_bondState.name}, '
      'autoReconnect=$_autoReconnect, isAutoConnectEnabled=${device.isAutoConnectEnabled}, '
      'reason=[$reasonStr]',
    );

    if (_autoReconnect) {
      unawaited(
        _enterAutoConnectArmed(
          device,
          reason: 'EV_OS_DISCONNECTED ($reasonStr)',
        ),
      );
    } else {
      _transitionTo(
        HasioBleHsmState.discIdle,
        reason: 'EV_OS_DISCONNECTED ($reasonStr)',
      );
    }
  }

  Future<void> _enterConnBonding(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(HasioBleHsmState.connBonding, reason: reason);

    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        var bs = await device.bondState.first;
        if (epoch != _stateEpoch) return;
        _bondState = bs;
        notifyListeners();

        if (bs == BluetoothBondState.none) {
          // Brief pause in case the watch's SMP Security Request already initiated bonding
          await Future<void>.delayed(const Duration(milliseconds: 300));
          if (epoch != _stateEpoch) return;
          bs = await device.bondState.first;
          if (epoch != _stateEpoch) return;
          _bondState = bs;
          notifyListeners();
        }

        if (bs == BluetoothBondState.none) {
          _log(
            'BLE',
            'ACTION[createBond]: Link unbonded (bondState=none) for ${device.remoteId.str}; '
            'requesting 6-digit PIN pairing via device.createBond(timeout: 60)...',
          );
          await device.createBond(timeout: 60);
          if (epoch != _stateEpoch) return;
          bs = await device.bondState.first;
          if (epoch != _stateEpoch) return;
        } else if (bs == BluetoothBondState.bonding) {
          _log(
            'BLE',
            'Waiting for ongoing 6-digit PIN entry on phone (bondState=bonding)...',
          );
          bs = await device.bondState
              .firstWhere((s) => s != BluetoothBondState.bonding)
              .timeout(const Duration(seconds: 60));
          if (epoch != _stateEpoch) return;
        }

        _bondState = bs;
        notifyListeners();
        if (bs != BluetoothBondState.bonded) {
          _log(
            'ERR',
            'BLE pairing did not complete in connBonding (bondState=${bs.name}); disconnecting...',
          );
          await disconnect();
          return;
        }
      } catch (e) {
        if (epoch != _stateEpoch || !device.isConnected) return;
        _log('ERR', 'BLE pairing error in connBonding: $e');
        return;
      }
    }

    if (epoch != _stateEpoch) return;
    await _enterConnGattSetup(
      device,
      reason: 'bond verified (AES-128-CCM authenticated)',
    );
  }

  Future<void> _enterConnGattSetup(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(HasioBleHsmState.connGattSetup, reason: reason);
    final setupSw = Stopwatch()..start();

    try {
      if (defaultTargetPlatform == TargetPlatform.android) {
        try {
          final mtu = await device.requestMtu(247);
          if (epoch != _stateEpoch) return;
          _negotiatedMtu = mtu;
          _log('BLE', 'Negotiated ATT MTU: $mtu bytes (+${setupSw.elapsedMilliseconds}ms)');
        } catch (e) {
          if (epoch != _stateEpoch) return;
          _log('BLE', 'MTU request note (+${setupSw.elapsedMilliseconds}ms): $e');
        }
      }

      final services = await device.discoverServices();
      if (epoch != _stateEpoch) return;
      _log('BLE', 'Discovered ${services.length} GATT services (+${setupSw.elapsedMilliseconds}ms)');
      _discoveredServices = services.map(_buildGattServiceInfo).toList();
      _discoveredServiceNames =
          _discoveredServices.map((s) => s.name).toList();

      _hasioTelemChar = null;
      _hasioCmdChar = null;
      _hasioLogChar = null;
      _hasioTimeSyncChar = null;

      for (final svc in services) {
        final suuid = svc.uuid.str.toLowerCase();
        if (suuid == HasioUuids.hasioService) {
          for (final c in svc.characteristics) {
            final cuuid = c.uuid.str.toLowerCase();
            if (cuuid == HasioUuids.hasioTelemetryChar) {
              _hasioTelemChar = c;
            } else if (cuuid == HasioUuids.hasioCommandChar) {
              _hasioCmdChar = c;
            } else if (cuuid == HasioUuids.hasioLogStreamChar) {
              _hasioLogChar = c;
            } else if (cuuid == HasioUuids.hasioTimeSyncChar) {
              _hasioTimeSyncChar = c;
            }
          }
        }
      }

      if (_hasioTelemChar != null) {
        final initBytes = await _hasioTelemChar!.read();
        if (epoch != _stateEpoch) return;
        _onTelemetryBytes(initBytes);
      }

      if (_hasioTimeSyncChar != null) {
        await _tsyncSub?.cancel();
        _tsyncSub = _hasioTimeSyncChar!.onValueReceived.listen((bytes) {
          if (bytes.isNotEmpty) {
            _tsyncNotifyCtrl?.add(Uint8List.fromList(bytes));
          }
        });
        await _hasioTimeSyncChar!.setNotifyValue(true);
        if (epoch != _stateEpoch) return;
      }

      if (_hasioLogChar != null) {
        await _logSub?.cancel();
        _logSub = _hasioLogChar!.onValueReceived.listen(_onLogStreamBytes);
        await _hasioLogChar!.setNotifyValue(true);
        if (epoch != _stateEpoch) return;
      }

      _log(
        'BLE',
        'Read Hasio Telemetry (4F02); subscribed to TimeSync (4F05) and LogStream (+${setupSw.elapsedMilliseconds}ms)',
      );
      await _enterConnInitialTimeSync(
        device,
        reason: 'GATT services & CCCDs ready (+${setupSw.elapsedMilliseconds}ms)',
      );
    } catch (e) {
      if (epoch != _stateEpoch || !device.isConnected) return;
      _log(
        'ERR',
        'GATT setup error in connGattSetup after ${setupSw.elapsedMilliseconds}ms '
        '(bondState=${_bondState.name}): $e',
      );
    }
  }

  Future<void> _enterConnInitialTimeSync(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(
      HasioBleHsmState.connInitialTimeSync,
      reason: reason,
    );

    if (_hasioTimeSyncChar != null) {
      final syncDue = isIntervalDue(_lastCtsSync, _autoSyncMinutes);
      final measureDue = isIntervalDue(
        _lastClockMeasuredAt ?? _lastCtsSync,
        _autoMeasureMinutes,
      );
      if (syncDue) {
        await runPrecisionTimeSync(commit: true);
      } else if (measureDue) {
        await runPrecisionTimeSync(commit: false);
      } else if (_autoSyncMinutes > 0 || _autoMeasureMinutes > 0) {
        _log(
          'CTS',
          'Skipping initial precision time sync on reconnect (within configured schedule)',
        );
      }
    }
    if (epoch != _stateEpoch) return;

    await _enterConnReady(
      device,
      reason: 'initial quiet-window time sync complete',
    );
  }

  Future<void> _enterConnReady(
    BluetoothDevice device, {
    required String reason,
  }) async {
    final epoch = _transitionTo(HasioBleHsmState.connReady, reason: reason);

    await syncQuietHoursToWatch();
    if (epoch != _stateEpoch) return;

    if (_hasioLogChar != null) {
      if (isIntervalDue(_lastLogSyncTime, _periodicSyncMinutes)) {
        await syncLogsIncremental();
        if (epoch != _stateEpoch) return;
      } else if (_periodicSyncMinutes > 0) {
        final rem = remainingUntilDue(_lastLogSyncTime, _periodicSyncMinutes);
        _log(
          'SYNC',
          'Skipping auto HSSF sync on reconnect (next due in ${rem.inMinutes}m ${rem.inSeconds % 60}s)',
        );
      } else {
        _log(
          'SYNC',
          'Skipping auto HSSF sync on reconnect (periodic sync set to manual only)',
        );
      }
    }

    _lastMediaWire = '';
    _lastSentArtHash = 0;
    await requestNativeMediaSync();
    if (epoch != _stateEpoch) return;

    if (onConnectedWeatherPush != null) {
      unawaited(onConnectedWeatherPush!());
    }

    _syncForegroundTimers(readSnapshotNow: false);
    _reschedulePeriodicSyncTimer();
    _rescheduleClockTimers();
  }

  /// Updates foreground visibility from [WidgetsBindingObserver] so 1 Hz RSSI
  /// polling and periodic on-demand 4F02 telemetry reads only run while the
  /// companion app is open.
  void setAppForegrounded(bool foregrounded) {
    if (_appForegrounded == foregrounded) return;
    _appForegrounded = foregrounded;
    _syncForegroundTimers(readSnapshotNow: foregrounded);
    if (foregrounded) {
      unawaited(refreshBatteryOptimizationStatus());
      if (_initialized &&
          _autoReconnect &&
          _lastAdapterState != BluetoothAdapterState.off) {
        if (_hsmState == HasioBleHsmState.discIdle) {
          unawaited(startScanOrAutoConnect());
        } else if (_hsmState == HasioBleHsmState.discAutoConnectArmed) {
          unawaited(_kickActiveReconnectOnResume());
        }
      }
    }
  }

  /// When the user opens the app while parked in passive `discAutoConnectArmed`,
  /// check OS connected devices and run a short active scan so the watch reconnects
  /// immediately rather than waiting on low-duty-cycle background `autoConnect`.
  Future<void> _kickActiveReconnectOnResume() async {
    if (_resumeKickInFlight ||
        _hsmState != HasioBleHsmState.discAutoConnectArmed ||
        !_autoReconnect) {
      return;
    }
    _resumeKickInFlight = true;
    final epoch = _stateEpoch;
    try {
      final sysDevs = await FlutterBluePlus.systemDevices([
        Guid(HasioUuids.hasioService),
        Guid(HasioUuids.basService),
      ]).timeout(
        const Duration(seconds: 2),
        onTimeout: () => <BluetoothDevice>[],
      );
      if (epoch != _stateEpoch) return;
      for (final d in sysDevs) {
        if (HasioUuids.matchesWatchName(d.platformName) ||
            (_savedDeviceId != null && d.remoteId.str == _savedDeviceId)) {
          await _enterDirectConnecting(
            d,
            reason: 'app resumed: watch already connected in OS',
          );
          return;
        }
      }

      final target = _device;
      if (target == null || !await _ensurePermissions()) return;
      if (epoch != _stateEpoch) return;

      BluetoothDevice? seenDev;
      final sub = FlutterBluePlus.onScanResults.listen((results) {
        if (seenDev != null || epoch != _stateEpoch) return;
        for (final r in results) {
          if (r.device.remoteId.str == target.remoteId.str ||
              HasioUuids.matchesWatchName(r.advertisementData.advName) ||
              HasioUuids.matchesWatchName(r.device.platformName)) {
            seenDev = r.device;
            unawaited(FlutterBluePlus.stopScan());
            break;
          }
        }
      });
      try {
        await FlutterBluePlus.startScan(timeout: const Duration(seconds: 6));
        await FlutterBluePlus.isScanning.where((s) => !s).first;
      } finally {
        await sub.cancel();
      }
      if (seenDev != null &&
          epoch == _stateEpoch &&
          _hsmState == HasioBleHsmState.discAutoConnectArmed) {
        try {
          await target.disconnect();
        } catch (_) {}
        await Future<void>.delayed(const Duration(milliseconds: 200));
        if (epoch != _stateEpoch) return;
        await _enterDirectConnecting(
          seenDev!,
          reason: 'app resumed: watch advertising nearby; direct connect',
        );
      }
    } catch (_) {
    } finally {
      _resumeKickInFlight = false;
    }
  }

  void _syncForegroundTimers({required bool readSnapshotNow}) {
    _rssiPollTimer?.cancel();
    _rssiPollTimer = null;
    _foregroundTelemTimer?.cancel();
    _foregroundTelemTimer = null;

    if (!_appForegrounded || _hsmState != HasioBleHsmState.connReady) return;

    _rssiPollTimer = Timer.periodic(const Duration(seconds: 1), (_) async {
      if (!_appForegrounded || !isConnected || _device == null || timeSyncInFlight) {
        return;
      }
      try {
        final rssi = await _device!.readRssi();
        if (rssi > -120 && rssi <= 20) {
          _curRssiDbm = rssi;
          _rssiHistory.add(rssi);
          if (_rssiHistory.length > 64) {
            _rssiHistory.removeAt(0);
          }
          notifyListeners();
        }
      } catch (_) {}
    });

    _foregroundTelemTimer = Timer.periodic(const Duration(seconds: 60), (_) {
      if (!_appForegrounded || !isConnected || timeSyncInFlight) return;
      unawaited(readTelemetrySnapshot());
    });

    if (readSnapshotNow) {
      unawaited(readTelemetrySnapshot());
    }
  }

  Future<void> cancelConnection() async {
    _transitionTo(
      HasioBleHsmState.discIdle,
      reason: 'user cancelled connection / auto-reconnect',
    );

    await _scanSub?.cancel();
    _scanSub = null;
    try {
      await FlutterBluePlus.stopScan();
    } catch (_) {}

    try {
      await _device?.disconnect();
    } catch (_) {}
  }

  Future<void> disconnect() async {
    _transitionTo(
      HasioBleHsmState.discIdle,
      reason: 'user/app invoked disconnect()',
    );
    await _scanSub?.cancel();
    _scanSub = null;
    try {
      await FlutterBluePlus.stopScan();
    } catch (_) {}
    try {
      await _device?.disconnect();
    } catch (e) {
      _log('ERR', 'disconnect() exception: $e');
    }
  }

  void _onTelemetryBytes(List<int> bytes) {
    if (bytes.isEmpty) return;
    try {
      final str = utf8.decode(bytes, allowMalformed: true).trim();
      final j = jsonDecode(str) as Map<String, dynamic>;
      _live = HasioLiveTelemetry.fromJson(j);
      if (_live!.rssiDbm > -120 && _rssiHistory.isEmpty) {
        _curRssiDbm = _live!.rssiDbm;
        _rssiHistory.add(_live!.rssiDbm);
      }
      notifyListeners();
    } catch (e) {
      _log('ERR', 'Telemetry JSON parse error: $e');
    }
  }

  Future<void> _persistClockErrorHistory() async {
    final prefs = await SharedPreferences.getInstance();
    final encoded = _clockErrorHistory
        .map((p) => [
              p.timestamp.millisecondsSinceEpoch,
              (p.errorSec * 1000000.0).round(),
              p.rttMs != null ? (p.rttMs! * 1000.0).round() : null,
              (p.boundaryHit == true) ? 1 : 0,
              (p.committed == true) ? 1 : 0,
              p.uncertaintyMs != null ? (p.uncertaintyMs! * 1000.0).round() : null,
            ])
        .toList();
    await prefs.setString(_prefKeyClockErrorHistory, jsonEncode(encoded));
  }

  void _completeSyncRun({int? wireBytesSent}) {
    _syncWatchdog?.cancel();
    _hssfStore?.finishSyncSession();
    if (_syncStartedAt != null && _syncBytesThisRun > 0) {
      final elapsedMs =
          DateTime.now().difference(_syncStartedAt!).inMilliseconds.clamp(50, 3600000);
      _lastSyncKbps = (_syncBytesThisRun / 1024.0) / (elapsedMs / 1000.0);
    } else {
      _lastSyncKbps = 0.0;
    }
    _syncInProgress = false;
    _lastSyncBytes = wireBytesSent != null
        ? math.max(wireBytesSent, _syncBytesThisRun)
        : _syncBytesThisRun;
    _lastLogSyncTime = DateTime.now();
    unawaited(
      SharedPreferences.getInstance().then(
        (p) => p.setInt(
          _prefKeyLastLogSyncMs,
          _lastLogSyncTime!.millisecondsSinceEpoch,
        ),
      ),
    );
    _reschedulePeriodicSyncTimer();
    _syncSuccessHold = true;
    _syncSuccessTimer?.cancel();
    _syncSuccessTimer = Timer(const Duration(seconds: 2), () {
      _syncSuccessHold = false;
      notifyListeners();
    });
    notifyListeners();
    if (onHssfSyncCompleted != null) {
      unawaited(onHssfSyncCompleted!());
    }
  }

  void _armSyncWatchdog() {
    _syncWatchdog?.cancel();
    _syncWatchdog = Timer(const Duration(seconds: 4), () {
      if (_syncInProgress) {
        _log(
          'SYNC',
          'HSSF stream idle -> sync complete (+${_formatBytesShort(_syncBytesThisRun)}, '
          '${hssfSegments.length} segments / $hssfTotalRecords records)',
        );
        _completeSyncRun();
      }
    });
  }

  void _onLogStreamBytes(List<int> bytes) {
    if (bytes.isEmpty) return;
    final opcode = bytes[0];

    // Binary HSSF segment sync protocol (`0x10..0x13`)
    if (opcode < 0x20) {
      final u8 = bytes is Uint8List ? bytes : Uint8List.fromList(bytes);
      final bd = ByteData.sublistView(u8);

      if (opcode == 0x10 && u8.length >= 13) {
        // HSSF_WIRE_SYNC_START
        _armSyncWatchdog();
        final segCount = bd.getUint16(1, Endian.little);
        final totalBytes = bd.getUint32(5, Endian.little);
        final wBoot = bd.getUint16(9, Endian.little);
        final wSeq = bd.getUint16(11, Endian.little);
        _syncTargetBytes = totalBytes;
        _syncBytesThisRun = 0;
        _syncChunkCounter = 0;
        _log(
          'SYNC',
          'Watch HSSF sync start: $segCount segments (${_formatBytesShort(totalBytes)}) '
          '[active=b${wBoot.toString().padLeft(5, "0")}_${wSeq.toString().padLeft(3, "0")}]',
        );
        notifyListeners();
        return;
      }

      if (opcode == 0x11 && u8.length >= 13) {
        // HSSF_WIRE_SEG_HDR
        _armSyncWatchdog();
        final bootId = bd.getUint16(1, Endian.little);
        final fileSeq = bd.getUint16(3, Endian.little);
        final startOff = bd.getUint32(5, Endian.little);
        final targetSz = bd.getUint32(9, Endian.little);
        final ok = _hssfStore?.beginSegmentSync(
              bootId: bootId,
              fileSeq: fileSeq,
              startOffset: startOff,
              targetSize: targetSz,
            ) ??
            false;
        if (!ok && isConnected) {
          _log(
            'SYNC',
            'Local offset mismatch on ${HssfStore.formatSegmentFileName(bootId, fileSeq)} '
            '(watch start=$startOff); requesting full segment from 0...',
          );
          unawaited(sendHasioCommand('HSSF_SYNC:$bootId:$fileSeq:0'));
        }
        return;
      }

      if (opcode == 0x12 && u8.length >= 10) {
        // HSSF_WIRE_SEG_CHUNK
        _armSyncWatchdog();
        final bootId = bd.getUint16(1, Endian.little);
        final fileSeq = bd.getUint16(3, Endian.little);
        final offset = bd.getUint32(5, Endian.little);
        final slice = Uint8List.sublistView(u8, 9);
        final ok = _hssfStore?.appendSegmentChunk(
              bootId: bootId,
              fileSeq: fileSeq,
              offset: offset,
              data: slice,
            ) ??
            false;
        if (!ok) {
          _log(
            'ERR',
            'BLE chunk gap on ${HssfStore.formatSegmentFileName(bootId, fileSeq)}@$offset; '
            'restarting incremental sync...',
          );
          _hssfStore?.finishSyncSession();
          unawaited(syncLogsIncremental());
          return;
        }
        _syncBytesThisRun += slice.length;
        _syncChunkCounter++;
        if (_syncTargetBytes <= 4096 || _syncChunkCounter % 6 == 0) {
          notifyListeners();
        }
        return;
      }

      if (opcode == 0x13 && u8.length >= 9) {
        // HSSF_WIRE_SYNC_DONE
        final sentBytes = bd.getUint32(1, Endian.little);
        _completeSyncRun(wireBytesSent: sentBytes);
        _log(
          'SYNC',
          'HSSF sync finished (+${_formatBytesShort(_lastSyncBytes)} at '
          '${_lastSyncKbps.toStringAsFixed(1)} KB/s -> '
          '${hssfSegments.length} segments, $hssfTotalRecords records)',
        );
        return;
      }
      return;
    }

    final line = utf8.decode(bytes, allowMalformed: true).trim();
    if (line.isEmpty) return;

    if (line.contains('"type":"weather_cmd"')) {
      _log('TELEM', 'Watch requested fresh weather & rain radar sync');
      if (onWeatherSyncRequested != null) {
        unawaited(onWeatherSyncRequested!());
      }
      return;
    }

    if (line.contains('"type":"media_cmd"')) {
      try {
        final j = jsonDecode(line) as Map<String, dynamic>;
        final cmd = (j['cmd'] as String?) ?? 'SYNC';
        _log('MEDIA', 'Watch media button command: $cmd');
        if (defaultTargetPlatform == TargetPlatform.android) {
          unawaited(
            _notifChannel.invokeMethod('handleWatchMediaCommand', {'cmd': cmd}),
          );
        }
      } catch (e) {
        _log('ERR', 'Media command parse error: $e');
      }
      return;
    }
  }

  Future<Map<String, dynamic>?> exportHssfArchiveToDownloads() async {
    if (defaultTargetPlatform != TargetPlatform.android) return null;
    final res = await _notifChannel.invokeMapMethod<String, dynamic>(
      'exportHssfToDownloads',
    );
    if (res != null) {
      _log(
        'SYNC',
        'Exported ${res["fileCount"]} .hssf segments to Downloads/${res["fileName"]}',
      );
    }
    return res;
  }

  static String _formatScheduleMinutes(int min) {
    if (min <= 0) return 'Never';
    if (min < 60) return 'every $min min';
    if (min == 60) return 'hourly';
    return 'every ${min ~/ 60} hours';
  }

  /// Returns true when a scheduled periodic task with [intervalMinutes] should
  /// run immediately given its [lastRun] timestamp.
  static bool isIntervalDue(
    DateTime? lastRun,
    int intervalMinutes, {
    DateTime? now,
  }) {
    if (intervalMinutes <= 0) return false;
    if (lastRun == null) return true;
    final elapsed = (now ?? DateTime.now()).difference(lastRun);
    if (elapsed.isNegative) return true;
    return elapsed >= Duration(minutes: intervalMinutes);
  }

  /// Computes the delay until the next run of a periodic task with
  /// [intervalMinutes], aligned to [lastRun] if still within the interval.
  static Duration remainingUntilDue(
    DateTime? lastRun,
    int intervalMinutes, {
    DateTime? now,
  }) {
    final period = Duration(minutes: intervalMinutes);
    if (lastRun == null) return period;
    final elapsed = (now ?? DateTime.now()).difference(lastRun);
    if (elapsed.isNegative || elapsed >= period) return period;
    final rem = period - elapsed;
    return rem < const Duration(seconds: 1) ? const Duration(seconds: 1) : rem;
  }

  void _rescheduleClockTimers() {
    _autoMeasureTimer?.cancel();
    _autoMeasureTimer = null;
    _autoSyncTimer?.cancel();
    _autoSyncTimer = null;
    if (!isConnected) return;

    if (_autoMeasureMinutes > 0) {
      final delay = remainingUntilDue(
        _lastClockMeasuredAt ?? _lastCtsSync,
        _autoMeasureMinutes,
      );
      _autoMeasureTimer = Timer(delay, () async {
        if (!isConnected || _autoMeasureMinutes <= 0) return;
        if (!timeSyncInFlight) {
          _log(
            'CTS',
            'Running scheduled auto-measure (${_formatScheduleMinutes(_autoMeasureMinutes)})...',
          );
          await runPrecisionTimeSync(commit: false);
        }
        _rescheduleClockTimers();
      });
    }

    if (_autoSyncMinutes > 0) {
      final delay = remainingUntilDue(_lastCtsSync, _autoSyncMinutes);
      _autoSyncTimer = Timer(delay, () async {
        if (!isConnected || _autoSyncMinutes <= 0) return;
        if (!timeSyncInFlight) {
          _log(
            'CTS',
            'Running scheduled auto-sync (${_formatScheduleMinutes(_autoSyncMinutes)})...',
          );
          await runPrecisionTimeSync(commit: true);
        }
        _rescheduleClockTimers();
      });
    }
  }

  Future<void> setAutoMeasureMinutes(int minutes) async {
    _autoMeasureMinutes = minutes;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setInt(_prefKeyAutoMeasureMin, minutes);
    _rescheduleClockTimers();
    _log('CTS', 'Auto-Measure set to ${_formatScheduleMinutes(minutes)}');
    notifyListeners();
  }

  Future<void> setAutoSyncMinutes(int minutes) async {
    _autoSyncMinutes = minutes;
    _autoSyncClock = minutes > 0;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setInt(_prefKeyAutoSyncMin, minutes);
    await prefs.setBool(_prefKeyAutoSyncClock, _autoSyncClock);
    _rescheduleClockTimers();
    _log('CTS', 'Auto-Sync set to ${_formatScheduleMinutes(minutes)}');
    notifyListeners();
  }

  Future<void> setAutoSyncClock(bool value) async {
    await setAutoSyncMinutes(value ? 60 : 0);
  }

  Future<void> measureClockOffsetOnly() async {
    await runPrecisionTimeSync(commit: false);
  }

  Future<void> syncTimeNow() async {
    await runPrecisionTimeSync(commit: true);
  }

  /// Runs the 4-step Hasio Precision Time Sync (4F05) state machine inside a BLE quiet window:
  ///   1. `lockingPhase`: Sends `REQ_LOCK (0x01)` to wake watch (`latency=14`) and collects
  ///      3 watch `BEACON (0x81)` notifications spaced by `1 x CI` to learn exact `CI` & phase.
  ///   2. `probingCutoff`: Sleeps until just before the predicted next connection-event cutoff
  ///      and sends 8 `PROBE (0x02)` `WriteNR` packets straddling the cutoff.
  ///   3. `awaitingReport`: Receives watch pre-event `REPORT (0x82)` queued ~3.5 ms before
  ///      the next CI, computes symmetric 4-timestamp NTP offset & RTT, and retries up to 2x
  ///      if `!boundaryHit` or `RTT > 25 ms`.
  ///   4. `committing`: Records the precision pre-sync measurement to the Clock Error chart,
  ///      and if [commit] is true (or watch clock is unset on boot), sends latency-immune
  ///      relative `COMMIT(delta_us, tz_min)` (`0x03`).
  Future<void> runPrecisionTimeSync({required bool commit}) async {
    if (_ctsSyncInFlight || !isConnected || _hasioTimeSyncChar == null) return;
    _ctsSyncInFlight = true;
    _timeSyncState = HasioTimeSyncState.lockingPhase;
    notifyListeners();

    final char = _hasioTimeSyncChar!;
    // Monotonic microsecond clock anchored to wall-clock UTC at session start
    final sw = Stopwatch()..start();
    final baseUtcUs = DateTime.now().microsecondsSinceEpoch;
    int nowUtcUs() => baseUtcUs + sw.elapsedMicroseconds;

    try {
      ({
        int sessionId,
        int bestSeq,
        bool boundaryHit,
        bool clockUnset,
        int deltaUs,
        int rttUs,
        int uncertaintyUs,
        int ciUs,
      })? bestSample;

      for (int attempt = 0; attempt < 3; attempt++) {
        if (!isConnected || _hasioTimeSyncChar == null) break;
        final sessionId = ((++_timeSyncSessionSeq) & 0xFE) | 0x01;
        await _tsyncNotifyCtrl?.close();
        final ctrl = StreamController<Uint8List>.broadcast();
        _tsyncNotifyCtrl = ctrl;

        // --- State 1: Locking Phase (REQ_LOCK -> 3 BEACONs) ---
        _timeSyncState = HasioTimeSyncState.lockingPhase;
        notifyListeners();

        final beacons = <({int seq, int flags, int ciUs, int rxUtcUs})>[];
        final beaconCompleter = Completer<void>();
        final beaconSub = ctrl.stream.listen((pkt) {
          if (pkt.length >= 8 &&
              pkt[0] == 0x81 &&
              pkt[1] == sessionId &&
              beacons.length < 3) {
            final rxUs = nowUtcUs();
            final bd = ByteData.sublistView(pkt);
            final seq = pkt[2];
            final flags = pkt[3];
            final ciUs = bd.getUint32(4, Endian.little);
            beacons.add((seq: seq, flags: flags, ciUs: ciUs, rxUtcUs: rxUs));
            if (beacons.length >= 3 && !beaconCompleter.isCompleted) {
              beaconCompleter.complete();
            }
          }
        });

        await char.write(
          Uint8List.fromList([0x01, sessionId, 3]),
          withoutResponse: true,
        );

        try {
          // 2400 ms covers worst-case idle wake at CI=100 ms with peripheral latency=14 (15*100 + 3*100 = 1800 ms)
          await beaconCompleter.future.timeout(const Duration(milliseconds: 2400));
        } catch (_) {}
        await beaconSub.cancel();

        if (beacons.isEmpty) {
          _log('CTS', 'Time sync attempt ${attempt + 1}: no phase beacons received');
          continue;
        }

        final lastBeacon = beacons.last;
        final ciUs = lastBeacon.ciUs.clamp(7500, 200000);
        _lastClockConnIntervalMs = ciUs / 1000.0;

        // --- State 2: Cutoff-Straddling Probe Burst (8 x WriteNR over fixed ~30 ms window) ---
        _timeSyncState = HasioTimeSyncState.probingCutoff;
        notifyListeners();

        // Keep probe spacing tight (~4.2 ms -> ~29.4 ms window across 8 probes) regardless of
        // whether CI is 30 ms, 60 ms, or 100 ms, centered on the HCI-compensated phase cutoff.
        // On retries, bracket the predicted cutoff earlier (-8 ms) then later (+8 ms).
        const int probeCount = 8;
        const int targetSpacingUs = 4200;
        const int burstSpanUs = (probeCount - 1) * targetSpacingUs; // 29,400 us
        const int hciPipelineUs = 16000;
        final retryShiftUs = switch (attempt) {
          1 => -8000,
          2 => 8000,
          _ => 0,
        };
        final leadUs = (burstSpanUs ~/ 2) + retryShiftUs;
        var nextCutoffUs = lastBeacon.rxUtcUs + ciUs - hciPipelineUs;
        while ((nextCutoffUs - leadUs) <= (nowUtcUs() + 1500)) {
          nextCutoffUs += ciUs;
        }
        final waitBeforeBurstUs = (nextCutoffUs - leadUs) - nowUtcUs();
        if (waitBeforeBurstUs > 500) {
          await Future<void>.delayed(Duration(microseconds: waitBeforeBurstUs));
        }

        final reportCompleter = Completer<Uint8List>();
        int? reportRxUtcUs;
        final reportSub = ctrl.stream.listen((pkt) {
          if (pkt.length >= 24 && pkt[0] == 0x82 && pkt[1] == sessionId) {
            reportRxUtcUs ??= nowUtcUs();
            if (!reportCompleter.isCompleted) {
              reportCompleter.complete(pkt);
            }
          }
        });

        final probeSentTxUs = List<int>.filled(probeCount, 0);
        for (int seq = 0; seq < probeCount; seq++) {
          if (reportCompleter.isCompleted) break;
          final probeStartUs = nowUtcUs();
          probeSentTxUs[seq] = probeStartUs;
          final pkt = Uint8List(11);
          final bd = ByteData.sublistView(pkt);
          pkt[0] = 0x02;
          pkt[1] = sessionId;
          pkt[2] = seq;
          bd.setInt64(3, probeStartUs, Endian.little);
          await char.write(pkt, withoutResponse: true);

          final elapsedWriteUs = nowUtcUs() - probeStartUs;
          final remStepUs = targetSpacingUs - elapsedWriteUs;
          if (seq < (probeCount - 1) &&
              remStepUs > 400 &&
              !reportCompleter.isCompleted) {
            await Future<void>.delayed(Duration(microseconds: remStepUs));
          }
        }

        // --- State 3: Awaiting Watch Pre-Event REPORT (0x82) ---
        _timeSyncState = HasioTimeSyncState.awaitingReport;
        notifyListeners();

        Uint8List? reportPkt;
        try {
          reportPkt = await reportCompleter.future.timeout(
            Duration(milliseconds: ((ciUs * 4) ~/ 1000).clamp(650, 1200)),
          );
        } catch (_) {}
        await reportSub.cancel();

        if (reportPkt == null || reportRxUtcUs == null) {
          _log('CTS', 'Time sync attempt ${attempt + 1}: timed out waiting for REPORT');
          continue;
        }

        final rbd = ByteData.sublistView(reportPkt);
        final bestSeq = reportPkt[2];
        final flags = reportPkt[3];
        final boundaryHit = (flags & 0x01) != 0;
        final clockUnset = (flags & 0x02) != 0;
        final phoneT1Us = rbd.getInt64(4, Endian.little);
        final watchT2UtcUs = rbd.getInt64(12, Endian.little);
        final holdUs = rbd.getUint32(20, Endian.little);
        final phoneT4Us = reportRxUtcUs!;

        final rawRttUs = (phoneT4Us - phoneT1Us) - holdUs;
        final rttUs = rawRttUs.clamp(500, 1000000);
        // When boundaryHit is true, the winning probe crossed the cutoff with bounded
        // downlink delay (~6..12 ms). Using min(rttUs/2, 12000) equals exact symmetric
        // NTP whenever RTT <= 24 ms, while preventing any asymmetric uplink delay from
        // biasing the offset by -RTT/2.
        final estDownlinkUs = boundaryHit
            ? (rttUs ~/ 2).clamp(3500, 12000)
            : (rttUs ~/ 2);
        final deltaUs = (phoneT1Us + estDownlinkUs) - watchT2UtcUs;

        // Compute physical 1-sigma uncertainty (us) combining:
        //  1. Probe cutoff step half-width: (t1[bestSeq+1] - t1[bestSeq]) / 2
        //  2. Downlink/RTT path asymmetry bound around baseline 16 ms HCI floor
        int stepGapUs = targetSpacingUs;
        if (boundaryHit &&
            bestSeq + 1 < probeCount &&
            probeSentTxUs[bestSeq + 1] > probeSentTxUs[bestSeq] &&
            probeSentTxUs[bestSeq] > 0) {
          stepGapUs = (probeSentTxUs[bestSeq + 1] - probeSentTxUs[bestSeq])
              .clamp(1000, 25000);
        }
        final int uncertaintyUs;
        if (boundaryHit) {
          final halfStepUs = stepGapUs / 2.0;
          final asymUs = ((rttUs - 16000).abs() / 4.0).clamp(800.0, 6000.0);
          uncertaintyUs =
              math.sqrt(halfStepUs * halfStepUs + asymUs * asymUs).round();
        } else {
          uncertaintyUs = (ciUs ~/ 2).clamp(5000, 100000);
        }

        final sample = (
          sessionId: sessionId,
          bestSeq: bestSeq,
          boundaryHit: boundaryHit,
          clockUnset: clockUnset,
          deltaUs: deltaUs,
          rttUs: rttUs,
          uncertaintyUs: uncertaintyUs,
          ciUs: ciUs,
        );

        if (bestSample == null ||
            (sample.boundaryHit && !bestSample.boundaryHit) ||
            (sample.boundaryHit == bestSample.boundaryHit &&
                sample.rttUs < bestSample.rttUs)) {
          bestSample = sample;
        }

        _log(
          'CTS',
          'Attempt ${attempt + 1}: probe #$bestSeq (${boundaryHit ? "boundary lock" : "no gap"}) · '
          'offset=${(-deltaUs / 1000.0).toStringAsFixed(2)} ± ${(uncertaintyUs / 1000.0).toStringAsFixed(2)} ms · '
          'RTT=${(rttUs / 1000.0).toStringAsFixed(2)} ms · '
          'CI=${(ciUs / 1000.0).toStringAsFixed(2)} ms',
        );

        if (boundaryHit && rttUs <= 25000) {
          break;
        }
      }

      if (bestSample == null) {
        _log('ERR', 'Precision time sync failed: no valid REPORT received');
        return;
      }

      final measuredAt = DateTime.now();
      final errorSec = -bestSample.deltaUs / 1000000.0;
      final rttMs = bestSample.rttUs / 1000.0;
      final uncertaintyMs = bestSample.uncertaintyUs / 1000.0;
      final isCleanSample = bestSample.boundaryHit && rttMs <= 32.0;
      final shouldCommit =
          (commit && isCleanSample) || bestSample.clockUnset;

      _lastClockMeasuredAt = measuredAt;
      _lastClockErrorSec = errorSec;
      _lastClockRttMs = rttMs;
      _lastClockUncertaintyMs = uncertaintyMs;
      _lastClockBoundaryHit = bestSample.boundaryHit;
      _lastClockConnIntervalMs = bestSample.ciUs / 1000.0;

      if (isCleanSample &&
          errorSec.abs() <= 86400.0 &&
          !bestSample.clockUnset) {
        final cutoff = measuredAt.subtract(const Duration(hours: 24));
        _clockErrorHistory.removeWhere((p) => p.timestamp.isBefore(cutoff));
        _clockErrorHistory.add(
          HasioClockErrorPoint(
            timestamp: measuredAt,
            errorSec: errorSec,
            rttMs: rttMs,
            uncertaintyMs: uncertaintyMs,
            boundaryHit: bestSample.boundaryHit,
            committed: shouldCommit,
          ),
        );
        if (_clockErrorHistory.length > 1500) {
          _clockErrorHistory.removeRange(0, _clockErrorHistory.length - 1500);
        }
        unawaited(_persistClockErrorHistory());
      } else if (!isCleanSample) {
        _log(
          'CTS',
          'Rejected noisy sample from chart/commit (boundary=${bestSample.boundaryHit}, RTT=${rttMs.toStringAsFixed(1)} ms)',
        );
      }

      // --- State 4: Optional Latency-Immune Relative COMMIT (0x03) ---
      if (shouldCommit) {
        _timeSyncState = HasioTimeSyncState.committing;
        notifyListeners();

        final offsetMin = DateTime.now().timeZoneOffset.inMinutes.clamp(-720, 840);
        final commitPkt = Uint8List(12);
        final cbd = ByteData.sublistView(commitPkt);
        commitPkt[0] = 0x03;
        commitPkt[1] = bestSample.sessionId;
        cbd.setInt16(2, offsetMin, Endian.little);
        cbd.setInt64(4, bestSample.deltaUs, Endian.little);

        final ackCompleter = Completer<void>();
        final ctrl = _tsyncNotifyCtrl;
        final ackSub = ctrl?.stream.listen((pkt) {
          if (pkt.length >= 11 && pkt[0] == 0x83 && pkt[1] == bestSample!.sessionId) {
            if (!ackCompleter.isCompleted) {
              ackCompleter.complete();
            }
          }
        });

        await char.write(commitPkt, withoutResponse: true);
        try {
          await ackCompleter.future.timeout(const Duration(milliseconds: 450));
        } catch (_) {}
        await ackSub?.cancel();

        _lastCtsSync = DateTime.now();
        unawaited(
          SharedPreferences.getInstance().then(
            (p) => p.setInt(
              _prefKeyLastCtsSyncMs,
              _lastCtsSync!.millisecondsSinceEpoch,
            ),
          ),
        );
        _lastClockErrorSec = 0.0;
        _log(
          'CTS',
          'Committed clock step ${(bestSample.deltaUs / 1000.0).toStringAsFixed(2)} ms '
          '(RTT ${rttMs.toStringAsFixed(2)} ms, TZ UTC${offsetMin >= 0 ? "+" : ""}${offsetMin ~/ 60}h)',
        );
      } else {
        _log(
          'CTS',
          'Measured watch clock offset: ${(errorSec * 1000.0).toStringAsFixed(2)} ms '
          '(RTT ${rttMs.toStringAsFixed(2)} ms, watch clock untouched)',
        );
      }
      _rescheduleClockTimers();
      notifyListeners();
    } catch (e) {
      _log('ERR', 'Precision time sync error: $e');
    } finally {
      _timeSyncState = HasioTimeSyncState.idle;
      _ctsSyncInFlight = false;
      await _tsyncNotifyCtrl?.close();
      _tsyncNotifyCtrl = null;
      notifyListeners();
    }
    if (commit && _appForegrounded && _hsmState == HasioBleHsmState.connReady) {
      unawaited(readTelemetrySnapshot());
    }
  }

  // PRIVACY INVARIANT (FOR FUTURE AGENTS):
  // Never log raw NOTIF:... wire payloads containing user notification titles or message bodies.
  static String _redactSensitiveCommandForLog(String cmd) {
    if (cmd.startsWith('NOTIF:')) {
      final firstPipe = cmd.indexOf('|');
      final header = firstPipe > 0 ? cmd.substring(0, firstPipe) : 'NOTIF';
      return '$header|<redacted ${cmd.length} B>';
    }
    return cmd;
  }

  Future<void> sendHasioCommand(String cmd) async {
    final safeCmd = _redactSensitiveCommandForLog(cmd);
    if (_hasioCmdChar == null) {
      _log('ERR', 'Cannot send "$safeCmd": Hasio Command characteristic not ready');
      return;
    }
    try {
      final bytes = utf8.encode(cmd);
      await _hasioCmdChar!.write(bytes, withoutResponse: false);
      _log('CMD', 'Sent Hasio command: $safeCmd');
    } catch (e) {
      _log('ERR', 'Command "$safeCmd" failed: $e');
    }
  }

  Future<void> triggerFindMyWatch() async {
    await sendHasioCommand('FIND:${_selectedFindTune.id}');
    await readTelemetrySnapshot();
  }

  Future<void> stopFindMyWatch() async {
    await sendHasioCommand('STOP');
    await readTelemetrySnapshot();
  }

  Future<void> triggerBacklight5s() async {
    await sendHasioCommand('LIGHT');
  }

  Future<void> _persistEnabledNotifApps() async {
    final prefs = await SharedPreferences.getInstance();
    await prefs.setStringList(
      _prefKeyEnabledNotifApps,
      _enabledNotifApps.toList()..sort(),
    );
  }

  Future<void> _persistSeenNotifApps() async {
    final prefs = await SharedPreferences.getInstance();
    await prefs.setStringList(
      _prefKeySeenNotifApps,
      _seenNotifApps.toList()..sort(),
    );
  }

  Future<void> loadNotifiableApps({bool forceRefresh = false}) async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    if (_loadingNotifApps) return;
    if (!forceRefresh && _installedNotifApps.isNotEmpty) return;

    _loadingNotifApps = true;
    notifyListeners();
    try {
      final rawList = await _notifChannel.invokeMethod<List<dynamic>>(
        'getNotifiableApps',
        {'extraPackages': _seenNotifApps.toList()},
      );
      if (rawList != null) {
        final parsed = <HasioInstalledApp>[];
        for (final item in rawList) {
          if (item is Map) {
            final pkg = (item['pkg'] as String?) ?? '';
            final name = (item['name'] as String?) ?? pkg;
            final icon = item['icon'] as Uint8List?;
            final isSys = (item['isSystem'] as bool?) ?? false;
            if (pkg.isNotEmpty) {
              parsed.add(
                HasioInstalledApp(
                  packageName: pkg,
                  name: name,
                  iconBytes: icon,
                  isSystem: isSys,
                ),
              );
            }
          }
        }
        _installedNotifApps = parsed;
      }
    } catch (e) {
      _log('ERR', 'Failed to load installed apps: $e');
    } finally {
      _loadingNotifApps = false;
      notifyListeners();
    }
  }

  Future<void> setAppNotifEnabled(String pkg, bool enabled) async {
    if (enabled) {
      _enabledNotifApps.add(pkg);
    } else {
      _enabledNotifApps.remove(pkg);
    }
    notifyListeners();
    await _persistEnabledNotifApps();
  }

  Future<void> muteAllNotifApps() async {
    _enabledNotifApps.clear();
    notifyListeners();
    await _persistEnabledNotifApps();
    _log('CMD', 'Muted notifications for all apps');
  }

  Future<void> enableAllNotifApps() async {
    for (final app in _installedNotifApps) {
      _enabledNotifApps.add(app.packageName);
    }
    notifyListeners();
    await _persistEnabledNotifApps();
    _log('CMD', 'Enabled notifications for ${_enabledNotifApps.length} installed apps');
  }

  Future<void> setQuietHours({
    bool? enabled,
    int? startMinutes,
    int? endMinutes,
  }) async {
    if (enabled != null) _quietHoursEnabled = enabled;
    if (startMinutes != null) _quietStartMinutes = startMinutes % 1440;
    if (endMinutes != null) _quietEndMinutes = endMinutes % 1440;
    notifyListeners();

    final prefs = await SharedPreferences.getInstance();
    await prefs.setBool(_prefKeyQuietEnabled, _quietHoursEnabled);
    await prefs.setInt(_prefKeyQuietStartMin, _quietStartMinutes);
    await prefs.setInt(_prefKeyQuietEndMin, _quietEndMinutes);
    await syncQuietHoursToWatch();
  }

  Future<void> syncQuietHoursToWatch() async {
    if (!isConnected || _hasioCmdChar == null) return;
    final en = _quietHoursEnabled ? 1 : 0;
    await sendHasioCommand('QUIET:$en:$_quietStartMinutes:$_quietEndMinutes');
  }

  static String _encodeWatchText(String input, {required bool keepNewlines}) {
    final sb = StringBuffer();
    final runes = input.replaceAll('\r\n', '\n').replaceAll('\r', '\n').runes;

    for (final r in runes) {
      // Skip variation selectors, ZWJ, and emoji skin-tone modifiers
      if (r == 0xFE0E ||
          r == 0xFE0F ||
          r == 0x200D ||
          (r >= 0x1F3FB && r <= 0x1F3FF)) {
        continue;
      }
      if (r == 0x0A) {
        sb.write(keepNewlines ? '\n' : ' ');
        continue;
      }
      if (r == 0x7C) {
        sb.write('/'); // '|' is the NOTIF field delimiter
        continue;
      }
      if (r >= 32 && r <= 126) {
        sb.writeCharCode(r);
        continue;
      }

      // 1-byte watch inline color icons (matches notif_popup.c ICON_* codes)
      switch (r) {
        case 0x1F7E9: // 🟩 Green square
          sb.writeCharCode(0x10);
          continue;
        case 0x1F7E8: // 🟨 Yellow square
          sb.writeCharCode(0x11);
          continue;
        case 0x2B1C: // ⬜ White large square
        case 0x25FB: // ◻
        case 0x25FD: // ◽
        case 0x25AB: // ▫
          sb.writeCharCode(0x12);
          continue;
        case 0x2B1B: // ⬛ Black large square
        case 0x25FC: // ◼
        case 0x25FE: // ◾
        case 0x25AA: // ▪
        case 0x1F7EB: // 🟫 Brown square
          sb.writeCharCode(0x13);
          continue;
        case 0x1F7E5: // 🟥 Red square
          sb.writeCharCode(0x14);
          continue;
        case 0x1F7E6: // 🟦 Blue square
          sb.writeCharCode(0x15);
          continue;
        case 0x1F7EA: // 🟪 Purple square
          sb.writeCharCode(0x16);
          continue;
        case 0x1F7E7: // 🟧 Orange square
          sb.writeCharCode(0x17);
          continue;
        case 0x1F7E2: // 🟢 Green circle
          sb.writeCharCode(0x18);
          continue;
        case 0x1F7E1: // 🟡 Yellow circle
        case 0x1F7E0: // 🟠 Orange circle
          sb.writeCharCode(0x19);
          continue;
        case 0x1F534: // 🔴 Red circle
          sb.writeCharCode(0x1A);
          continue;
        case 0x1F535: // 🔵 Blue circle
        case 0x1F7E3: // 🟣 Purple circle
          sb.writeCharCode(0x1B);
          continue;
        case 0x2764: // ❤
        case 0x2665: // ♥
        case 0x1F496: // 💖
        case 0x1F497: // 💗
        case 0x1F493: // 💓
        case 0x1F495: // 💕
        case 0x1F49E: // 💞
        case 0x1F498: // 💘
        case 0x1F49D: // 💝
        case 0x1F9E1: // 🧡
        case 0x1F49B: // 💛
        case 0x1F49A: // 💚
        case 0x1F499: // 💙
        case 0x1F49C: // 💜
        case 0x1F60D: // 😍
        case 0x1F970: // 🥰
        case 0x1F618: // 😘
          sb.writeCharCode(0x1C);
          continue;
        case 0x1F600: // 😀
        case 0x1F603: // 😃
        case 0x1F604: // 😄
        case 0x1F601: // 😁
        case 0x1F606: // 😆
        case 0x1F605: // 😅
        case 0x1F602: // 😂
        case 0x1F923: // 🤣
        case 0x1F60A: // 😊
        case 0x1F607: // 😇
        case 0x1F642: // 🙂
        case 0x1F643: // 🙃
        case 0x1F609: // 😉
        case 0x1F60C: // 😌
        case 0x263A: // ☺
        case 0x1F60B: // 😋
        case 0x1F61B: // 😛
        case 0x1F61C: // 😜
        case 0x1F61D: // 😝
        case 0x1F917: // 🤗
          sb.writeCharCode(0x1D);
          continue;
        case 0x1F44D: // 👍
        case 0x1F44F: // 👏
        case 0x1F44C: // 👌
        case 0x1F64C: // 🙌
          sb.writeCharCode(0x1E);
          continue;
        case 0x1F525: // 🔥
        case 0x1F4A5: // 💥
        case 0x26A1: // ⚡
          sb.writeCharCode(0x1F);
          continue;
        case 0x2B50: // ⭐
        case 0x1F31F: // 🌟
        case 0x2728: // ✨
        case 0x1F4AB: // 💫
          sb.writeCharCode(0x0B);
          continue;
        case 0x2705: // ✅
        case 0x2714: // ✔
        case 0x2611: // ☑
          sb.writeCharCode(0x0E);
          continue;
        case 0x274C: // ❌
        case 0x2716: // ✖
        case 0x274E: // ❎
        case 0x1F6AB: // 🚫
          sb.writeCharCode(0x0F);
          continue;
      }

      // Readable fallbacks for other common emojis & accents/punctuation
      const fallbacks = <int, String>{
        0x1F622: ":'(", 0x1F62D: ":'(", 0x1F625: ":(", 0x1F614: ":(",
        0x2639: ":(", 0x1F641: ":(", 0x1F62E: ':O', 0x1F62F: ':O',
        0x1F632: ':O', 0x1F631: ':O', 0x1F92F: ':O', 0x1F60E: 'B)',
        0x1F914: '[?]', 0x1F389: '[!]', 0x1F973: '[!]', 0x1F64F: '[ty]',
        0x1F44B: '[hi]', 0x1F440: '[o_o]', 0x1F44E: '[-1]',
        0x2018: "'", 0x2019: "'", 0x201C: '"', 0x201D: '"',
        0x2013: '-', 0x2014: '-', 0x2026: '...', 0x00A0: ' ',
        0x00A3: 'GBP', 0x20AC: 'EUR', 0x00B0: ' deg',
        0x00E0: 'a', 0x00E1: 'a', 0x00E2: 'a', 0x00E3: 'a', 0x00E4: 'a', 0x00E5: 'a',
        0x00C0: 'A', 0x00C1: 'A', 0x00C2: 'A', 0x00C3: 'A', 0x00C4: 'A', 0x00C5: 'A',
        0x00E8: 'e', 0x00E9: 'e', 0x00EA: 'e', 0x00EB: 'e',
        0x00C8: 'E', 0x00C9: 'E', 0x00CA: 'E', 0x00CB: 'E',
        0x00EC: 'i', 0x00ED: 'i', 0x00EE: 'i', 0x00EF: 'i',
        0x00CC: 'I', 0x00CD: 'I', 0x00CE: 'I', 0x00CF: 'I',
        0x00F2: 'o', 0x00F3: 'o', 0x00F4: 'o', 0x00F5: 'o', 0x00F6: 'o', 0x00F8: 'o',
        0x00D2: 'O', 0x00D3: 'O', 0x00D4: 'O', 0x00D5: 'O', 0x00D6: 'O', 0x00D8: 'O',
        0x00F9: 'u', 0x00FA: 'u', 0x00FB: 'u', 0x00FC: 'u',
        0x00D9: 'U', 0x00DA: 'U', 0x00DB: 'U', 0x00DC: 'U',
        0x00F1: 'n', 0x00D1: 'N', 0x00E7: 'c', 0x00C7: 'C',
        0x00FD: 'y', 0x00FF: 'y', 0x00DD: 'Y',
      };
      final fb = fallbacks[r];
      if (fb != null) {
        sb.write(fb);
      }
    }

    return sb.toString().trim();
  }

  Future<void> resendNotification(HasioSentNotification item) async {
    await sendNotification(
      urgent: item.urgent,
      source: item.source,
      title: item.title,
      body: item.body,
      packageName: item.packageName,
      recordHistory: false,
    );
  }

  Future<void> sendNotification({
    required bool urgent,
    required String source,
    required String title,
    required String body,
    bool? silent,
    String? packageName,
    bool recordHistory = true,
  }) async {
    final cleanSrc = _encodeWatchText(source, keepNewlines: false);
    final cleanTitle = _encodeWatchText(title, keepNewlines: false);
    final cleanBody = _encodeWatchText(body, keepNewlines: true);
    final isSilent = silent ?? isQuietHoursActiveNow;
    final flags = (urgent ? 1 : 0) | (isSilent ? 2 : 0);
    var wire = 'NOTIF:$flags:$cleanSrc|$cleanTitle|$cleanBody';
    if (wire.length > 240) {
      wire = wire.substring(0, 240);
    }
    await sendHasioCommand(wire);
    if (recordHistory) {
      _pruneOldSentNotifications();
      _sentNotifications.insert(
        0,
        HasioSentNotification(
          timestamp: DateTime.now(),
          urgent: urgent,
          silent: isSilent,
          source: source,
          title: title,
          body: body,
          packageName: packageName,
        ),
      );
      notifyListeners();
    }
  }

  Future<void> dismissWatchNotification() async {
    await sendHasioCommand('NOTIF_CLEAR');
  }

  static String _formatGattUuid(String raw) {
    final lower = raw.toLowerCase();
    if (lower.length == 4) {
      return '0x${lower.toUpperCase()}';
    }
    if (lower.startsWith('0000') &&
        lower.endsWith('-0000-1000-8000-00805f9b34fb') &&
        lower.length == 36) {
      return '0x${lower.substring(4, 8).toUpperCase()}';
    }
    return lower.toUpperCase();
  }

  static String _resolveGattServiceName(String rawUuid) {
    final u = rawUuid.toLowerCase();
    if (u == HasioUuids.hasioService) return 'Hasio Companion Service';
    final short = _formatGattUuid(u);
    return switch (short) {
      '0x1800' => 'Generic Access',
      '0x1801' => 'Generic Attribute',
      '0x1805' => 'Current Time Service',
      '0x180F' => 'Battery Service',
      '0x180A' => 'Device Information',
      '0x1802' => 'Immediate Alert',
      _ => 'Unknown Service',
    };
  }

  static String _resolveGattCharName(String rawUuid) {
    final u = rawUuid.toLowerCase();
    if (u == HasioUuids.hasioTelemetryChar) return 'Live Telemetry';
    if (u == HasioUuids.hasioCommandChar) return 'Hasio Command';
    if (u == HasioUuids.hasioLogStreamChar) return 'Log Sync Stream';
    if (u == HasioUuids.hasioTimeSyncChar) return 'Precision Time Sync';
    final short = _formatGattUuid(u);
    return switch (short) {
      '0x2A00' => 'Device Name',
      '0x2A01' => 'Appearance',
      '0x2A04' => 'Peripheral Preferred Connection Parameters',
      '0x2A05' => 'Service Changed',
      '0x2A0F' => 'Local Time Information',
      '0x2A19' => 'Battery Level',
      '0x2A2B' => 'Current Time',
      '0x2B29' => 'Client Supported Features',
      '0x2B2A' => 'Database Hash',
      '0x2B3A' => 'Server Supported Features',
      _ => 'Unknown Characteristic',
    };
  }

  static HasioGattServiceInfo _buildGattServiceInfo(BluetoothService svc) {
    final rawUuid = svc.uuid.str;
    final chars = svc.characteristics.map((c) {
      final p = c.properties;
      final props = <String>[];
      if (p.broadcast) props.add('BROADCAST');
      if (p.read) props.add('READ');
      if (p.writeWithoutResponse) props.add('WRITE NO RESPONSE');
      if (p.write) props.add('WRITE');
      if (p.notify) props.add('NOTIFY');
      if (p.indicate) props.add('INDICATE');
      if (p.authenticatedSignedWrites) props.add('SIGNED WRITE');
      return HasioGattCharInfo(
        name: _resolveGattCharName(c.uuid.str),
        uuidDisplay: _formatGattUuid(c.uuid.str),
        propertiesLabel: props.isEmpty ? 'NONE' : props.join(', '),
      );
    }).toList();

    return HasioGattServiceInfo(
      name: _resolveGattServiceName(rawUuid),
      uuidDisplay: _formatGattUuid(rawUuid),
      isPrimary: svc.isPrimary,
      characteristics: chars,
    );
  }

  void _reschedulePeriodicSyncTimer() {
    _periodicSyncTimer?.cancel();
    _periodicSyncTimer = null;
    if (!isConnected || _periodicSyncMinutes <= 0) return;

    final delay = remainingUntilDue(_lastLogSyncTime, _periodicSyncMinutes);
    _periodicSyncTimer = Timer(delay, () async {
      if (!isConnected || _periodicSyncMinutes <= 0) return;
      _log(
        'SYNC',
        'Running scheduled $_periodicSyncMinutes-minute periodic flash log & weather sync...',
      );
      if (!_syncInProgress) {
        await syncLogsIncremental();
      }
      if (onConnectedWeatherPush != null) {
        unawaited(onConnectedWeatherPush!());
      }
      _reschedulePeriodicSyncTimer();
    });
  }

  Future<void> setPeriodicSyncMinutes(int minutes) async {
    _periodicSyncMinutes = minutes;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setInt(_prefKeyPeriodicSyncMin, minutes);
    _reschedulePeriodicSyncTimer();
    _log(
      'SYNC',
      minutes > 0
          ? 'Periodic auto-sync set to every $minutes minutes'
          : 'Periodic auto-sync set to manual only',
    );
    notifyListeners();
  }

  Future<void> forgetSavedWatch() async {
    final dev = _device;
    _log('BLE', 'ACTION[removeBond]: User triggered forgetSavedWatch()...');
    if (isConnected && _hasioCmdChar != null) {
      try {
        await sendHasioCommand('UNPAIR');
      } catch (_) {}
    }
    await disconnect();
    await _connSub?.cancel();
    _connSub = null;
    await _bondSub?.cancel();
    _bondSub = null;
    _boundStreamDeviceId = null;
    _lastRawOsConnState = null;
    if (dev != null && defaultTargetPlatform == TargetPlatform.android) {
      try {
        await dev.removeBond();
        _log('BLE', 'ACTION[removeBond] completed (forgetSavedWatch).');
      } catch (e) {
        _log('ERR', 'ACTION[removeBond] exception (forgetSavedWatch): $e');
      }
    }
    _device = null;
    _savedDeviceId = null;
    _bondState = BluetoothBondState.none;
    _negotiatedMtu = null;
    _discoveredServiceNames = [];
    _discoveredServices = [];
    _rssiHistory.clear();
    final prefs = await SharedPreferences.getInstance();
    await prefs.remove(_prefKeyLastDeviceId);
    notifyListeners();
  }

  /// Reads a fresh JSON telemetry snapshot directly from 4F02 (on-demand GATT READ).
  Future<void> readTelemetrySnapshot() async {
    final char = _hasioTelemChar;
    if (!isConnected || char == null || timeSyncInFlight || _telemReadInFlight) {
      return;
    }
    _telemReadInFlight = true;
    try {
      final bytes = await char.read();
      _onTelemetryBytes(bytes);
    } catch (e) {
      _log('ERR', 'Telemetry 4F02 read failed: $e');
    } finally {
      _telemReadInFlight = false;
    }
  }

  /// Pushes compact `WEATHER:...` metadata and/or 176x176 4bpp `RAD` chunks to watch.
  /// Returns true if at least metadata or radar was written over BLE.
  Future<bool> pushWeatherToWatch({
    String? wireMeta,
    Uint8List? radarPacked4bpp,
  }) async {
    final char = _hasioCmdChar;
    if (!isConnected || char == null) return false;
    bool sentAnything = false;

    if (wireMeta != null && wireMeta.isNotEmpty) {
      while (timeSyncInFlight && isConnected) {
        await Future<void>.delayed(const Duration(milliseconds: 40));
      }
      var payloadBytes = utf8.encode(wireMeta);
      if (payloadBytes.length > 240) {
        payloadBytes = payloadBytes.sublist(0, 240);
      }
      try {
        await char.write(payloadBytes, withoutResponse: false);
        sentAnything = true;
        _log('TELEM', 'Synced weather forecast metadata to watch (${payloadBytes.length} B)');
      } catch (e) {
        _log('ERR', 'Weather metadata BLE write failed: $e');
        return false;
      }
    }

    const int radarH = 176;
    const int rowBytes = 88; // 176 px @ 4 bpp
    const int rowsPerChunk = 2; // 2 * 88 = 176 B + 4 B header = 180 B <= 243 B ATT payload
    if (radarPacked4bpp != null && radarPacked4bpp.length == radarH * rowBytes) {
      final gen = ++_radarTxGeneration;
      final sw = Stopwatch()..start();
      int chunks = 0;
      try {
        for (int startRow = 0; startRow < radarH; startRow += rowsPerChunk) {
          while (timeSyncInFlight && isConnected) {
            await Future<void>.delayed(const Duration(milliseconds: 40));
          }
          if (gen != _radarTxGeneration || !isConnected || _hasioCmdChar == null) {
            return sentAnything;
          }
          final countRows = math.min(rowsPerChunk, radarH - startRow);
          final sliceLen = countRows * rowBytes;
          final srcOff = startRow * rowBytes;

          final pkt = Uint8List(4 + sliceLen);
          pkt[0] = 0x52; // 'R'
          pkt[1] = 0x41; // 'A'
          pkt[2] = 0x44; // 'D'
          pkt[3] = startRow;
          pkt.setRange(4, 4 + sliceLen, radarPacked4bpp, srcOff);

          // Checkpoint with ATT Write-With-Response every 4th chunk and ALWAYS on the
          // final chunk so BLE flow control prevents dropped rows on low-power battery gear.
          final isLastChunk = (startRow + countRows) >= radarH;
          final requireAck = isLastChunk || ((chunks + 1) % 4 == 0);
          try {
            await char.write(pkt, withoutResponse: !requireAck);
          } catch (_) {
            await Future<void>.delayed(const Duration(milliseconds: 40));
            await char.write(pkt, withoutResponse: false);
          }
          chunks++;
        }
        sentAnything = true;
        _log(
          'TELEM',
          'Streamed 176x176 dark rain radar (15,488 B in $chunks BLE chunks, ${sw.elapsedMilliseconds} ms) to watch',
        );
      } catch (e) {
        _log('ERR', 'Rain radar BLE stream interrupted at chunk $chunks: $e');
      }
    }
    return sentAnything;
  }

  /// Streams a 144x144 1-bpp dithered moon bitmap (`2,592 B`) to the watch using
  /// `MON` binary chunks on the Hasio Command characteristic (`4F03`).
  Future<bool> pushMoonToWatch(Uint8List packed1bpp) async {
    final char = _hasioCmdChar;
    const int moonH = 144;
    const int rowBytes = 18; // 144 px @ 1 bpp
    const int rowsPerChunk = 12; // 12 * 18 = 216 B + 4 B header = 220 B <= 243 B ATT payload
    if (!isConnected || char == null || packed1bpp.length != moonH * rowBytes) {
      return false;
    }

    final gen = ++_moonTxGeneration;
    final sw = Stopwatch()..start();
    int chunks = 0;
    try {
      for (int startRow = 0; startRow < moonH; startRow += rowsPerChunk) {
        while (timeSyncInFlight && isConnected) {
          await Future<void>.delayed(const Duration(milliseconds: 40));
        }
        if (gen != _moonTxGeneration || !isConnected || _hasioCmdChar == null) {
          return false;
        }
        final countRows = math.min(rowsPerChunk, moonH - startRow);
        final sliceLen = countRows * rowBytes;
        final srcOff = startRow * rowBytes;

        final pkt = Uint8List(4 + sliceLen);
        pkt[0] = 0x4D; // 'M'
        pkt[1] = 0x4F; // 'O'
        pkt[2] = 0x4E; // 'N'
        pkt[3] = startRow;
        pkt.setRange(4, 4 + sliceLen, packed1bpp, srcOff);

        final isLastChunk = (startRow + countRows) >= moonH;
        final requireAck = isLastChunk || ((chunks + 1) % 4 == 0);
        try {
          await char.write(pkt, withoutResponse: !requireAck);
        } catch (_) {
          await Future<void>.delayed(const Duration(milliseconds: 40));
          await char.write(pkt, withoutResponse: false);
        }
        chunks++;
      }
      _log(
        'TELEM',
        'Streamed 144x144 1-bpp moon image (${packed1bpp.length} B in $chunks BLE chunks, '
            '${sw.elapsedMilliseconds} ms) to watch',
      );
      return true;
    } catch (e) {
      _log('ERR', 'Moon bitmap BLE stream interrupted at chunk $chunks: $e');
      return false;
    }
  }

  Future<void> rePairWithPin() async {
    final dev = _device;
    if (dev == null) return;
    _log(
      'BLE',
      'ACTION[removeBond]: User triggered rePairWithPin() for ${dev.remoteId.str} '
      '(clearing watch & phone bonds)...',
    );
    if (isConnected && _hasioCmdChar != null) {
      try {
        await sendHasioCommand('UNPAIR');
      } catch (_) {}
    }
    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        await dev.removeBond();
        _log('BLE', 'ACTION[removeBond] completed (rePairWithPin).');
      } catch (e) {
        _log('ERR', 'ACTION[removeBond] exception (rePairWithPin): $e');
      }
      _bondState = BluetoothBondState.none;
      notifyListeners();
      await Future<void>.delayed(const Duration(milliseconds: 500));
      if (!isConnected && !isConnecting) {
        await startScanOrAutoConnect();
      } else if (isConnected) {
        await _enterConnBonding(
          dev,
          reason: 'user triggered rePairWithPin()',
        );
      }
    }
  }

  Future<void> syncLogsIncremental({bool fullResync = false}) async {
    final cursor = fullResync
        ? (bootId: 0, fileSeq: 0, byteOffset: 0)
        : (_hssfStore?.watchSyncCursor ??
            (bootId: 0, fileSeq: 0, byteOffset: 0));
    _syncSuccessTimer?.cancel();
    _syncSuccessHold = false;
    _syncInProgress = true;
    _syncTargetBytes = 0;
    _syncBytesThisRun = 0;
    _syncChunkCounter = 0;
    _syncStartedAt = DateTime.now();
    _lastSyncKbps = 0.0;
    _armSyncWatchdog();
    notifyListeners();
    _log(
      'SYNC',
      'Requesting HSSF sync from cursor b${cursor.bootId.toString().padLeft(5, "0")}_'
      '${cursor.fileSeq.toString().padLeft(3, "0")}@${cursor.byteOffset}...',
    );
    await sendHasioCommand(
      'HSSF_SYNC:${cursor.bootId}:${cursor.fileSeq}:${cursor.byteOffset}',
    );
  }

  /// Computes average discharge current (µA) & power (mW) over [window] from HSSF power records.
  ({double avgCurrentUa, double avgPowerMw, double hoursCovered})
      computeDischargeStats(Duration window) {
    final cutoff = DateTime.now().subtract(window);
    final pts = powerSamples
        .where((r) =>
            !r.usbPresent &&
            r.utcMs != null &&
            r.utcMs! >= 1700000000000 &&
            r.dateTime.isAfter(cutoff))
        .toList();

    if (pts.length < 2) {
      return (avgCurrentUa: 0.0, avgPowerMw: 0.0, hoursCovered: 0.0);
    }

    final first = pts.first;
    final last = pts.last;
    final dtHours =
        last.dateTime.difference(first.dateTime).inSeconds / 3600.0;
    if (dtHours <= 0.05) {
      return (avgCurrentUa: 0.0, avgPowerMw: 0.0, hoursCovered: dtHours);
    }

    final dSoc = (first.socPct - last.socPct).toDouble();
    if (dSoc <= 0) {
      return (avgCurrentUa: 0.0, avgPowerMw: 0.0, hoursCovered: dtHours);
    }

    final mahUsed = (dSoc / 100.0) * batteryNominalCapacityMah;
    final avgMa = mahUsed / dtHours;
    final avgUa = avgMa * 1000.0;
    final avgV = ((first.vbatMv + last.vbatMv) / 2.0) / 1000.0;
    final avgMw = avgMa * avgV;
    return (avgCurrentUa: avgUa, avgPowerMw: avgMw, hoursCovered: dtHours);
  }

  static String _scrubLegacySensitiveLogMessage(String msg) {
    if (msg.startsWith('Intercepted phone notification [') && msg.contains('": ')) {
      final endBracket = msg.indexOf(']');
      final src = endBracket > 0 ? msg.substring(0, endBracket + 1) : 'Intercepted phone notification';
      return '$src (<redacted sensitive notification>)';
    }
    final notifIdx = msg.indexOf('NOTIF:');
    if (notifIdx >= 0 && msg.contains('|')) {
      final prefix = msg.substring(0, notifIdx);
      final rest = msg.substring(notifIdx);
      return '$prefix${_redactSensitiveCommandForLog(rest)}';
    }
    return msg;
  }

  void _loadPersistedDebugLogs(SharedPreferences prefs) {
    _debugLogs.clear();
    final raw = prefs.getString(_prefKeyPersistedDebugLogs);
    if (raw == null || raw.isEmpty) return;
    try {
      final decoded = jsonDecode(raw);
      if (decoded is! List) return;
      final cutoff = DateTime.now().subtract(_debugLogMaxAge);
      for (final item in decoded) {
        if (item is List &&
            item.length >= 3 &&
            item[0] is num &&
            item[1] is String &&
            item[2] is String) {
          final ts = DateTime.fromMillisecondsSinceEpoch((item[0] as num).toInt());
          if (ts.isAfter(cutoff)) {
            _debugLogs.add(
              HasioDebugLogEntry(
                timestamp: ts,
                category: item[1] as String,
                message: _scrubLegacySensitiveLogMessage(item[2] as String),
              ),
            );
            if (_debugLogs.length >= _debugLogMaxEntries) break;
          }
        }
      }
    } catch (_) {}
  }

  Future<void> _persistDebugLogsToPrefs() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      final cutoff = DateTime.now().subtract(_debugLogMaxAge);
      final encoded = <List<dynamic>>[];
      for (final e in _debugLogs) {
        if (e.timestamp.isAfter(cutoff)) {
          encoded.add([
            e.timestamp.millisecondsSinceEpoch,
            e.category,
            e.message,
          ]);
          if (encoded.length >= _debugLogMaxEntries) break;
        }
      }
      await prefs.setString(_prefKeyPersistedDebugLogs, jsonEncode(encoded));
    } catch (_) {}
  }

  void clearDebugLogs() {
    _debugLogSaveTimer?.cancel();
    _debugLogSaveTimer = null;
    _debugLogs.clear();
    unawaited(() async {
      final prefs = await SharedPreferences.getInstance();
      await prefs.remove(_prefKeyPersistedDebugLogs);
    }());
    notifyListeners();
  }

  void logExternal(String category, String message) {
    _log(category, message);
    notifyListeners();
  }

  void _log(String category, String message, {bool flushImmediate = false}) {
    final now = DateTime.now();
    _debugLogs.insert(
      0,
      HasioDebugLogEntry(
        timestamp: now,
        category: category,
        message: message,
      ),
    );
    if (_debugLogs.length > _debugLogMaxEntries) {
      _debugLogs.removeRange(_debugLogMaxEntries, _debugLogs.length);
    }
    final cutoff = now.subtract(_debugLogMaxAge);
    while (_debugLogs.isNotEmpty && _debugLogs.last.timestamp.isBefore(cutoff)) {
      _debugLogs.removeLast();
    }
    debugPrint('[$category] $message');

    if (flushImmediate || category == 'BLE' || category == 'ERR') {
      _debugLogSaveTimer?.cancel();
      _debugLogSaveTimer = null;
      unawaited(_persistDebugLogsToPrefs());
    } else {
      _debugLogSaveTimer?.cancel();
      _debugLogSaveTimer = Timer(const Duration(milliseconds: 500), () {
        unawaited(_persistDebugLogsToPrefs());
      });
    }
  }
}
