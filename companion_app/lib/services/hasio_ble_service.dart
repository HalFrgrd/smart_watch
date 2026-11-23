import 'dart:async';
import 'dart:convert';
import 'dart:math' as math;
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';
import '../models/hasio_models.dart';

enum HasioConnectionStage {
  disconnected,
  scanning,
  connecting,
  connected,
  autoReconnecting,
}

class HasioBleService extends ChangeNotifier {
  static const String _prefKeyAutoReconnect = 'hasio_auto_reconnect';
  static const String _prefKeyForwardNotifs = 'hasio_forward_phone_notifs';
  static const String _prefKeyLastDeviceId = 'hasio_last_device_id';
  static const String _prefKeyCachedLogs = 'hasio_cached_jsonl_logs';
  static const String _prefKeySmpL3BondMigrated = 'hasio_smp_l3_bond_v1';
  static const String _prefKeyEnabledNotifApps = 'hasio_enabled_notif_apps';
  static const String _prefKeySeenNotifApps = 'hasio_seen_notif_apps';
  static const String _prefKeyQuietEnabled = 'hasio_quiet_enabled';
  static const String _prefKeyQuietStartMin = 'hasio_quiet_start_min';
  static const String _prefKeyQuietEndMin = 'hasio_quiet_end_min';
  static const double batteryNominalCapacityMah = 180.0;
  static const MethodChannel _notifChannel =
      MethodChannel('com.hasio.hasio_companion/notifications');

  HasioConnectionStage _stage = HasioConnectionStage.disconnected;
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

  BluetoothCharacteristic? _ctsTimeChar;
  BluetoothCharacteristic? _ctsLtiChar;
  BluetoothCharacteristic? _hasioTelemChar;
  BluetoothCharacteristic? _hasioCmdChar;
  BluetoothCharacteristic? _hasioLogChar;

  StreamSubscription<List<ScanResult>>? _scanSub;
  StreamSubscription<BluetoothConnectionState>? _connSub;
  StreamSubscription<BluetoothBondState>? _bondSub;
  StreamSubscription<List<int>>? _telemSub;
  StreamSubscription<List<int>>? _logSub;

  BluetoothBondState _bondState = BluetoothBondState.none;
  HasioLiveTelemetry? _live;
  int? _curRssiDbm;
  final List<int> _rssiHistory = [];
  final List<HasioLogRecord> _logRecords = [];
  final Set<String> _logDedupKeys = {};
  final List<HasioDebugLogEntry> _debugLogs = [];

  bool _syncInProgress = false;
  bool _syncSuccessHold = false;
  int _syncReceivedThisRun = 0;
  int _syncStreamedThisRun = 0;
  int _syncBytesThisRun = 0;
  DateTime? _syncStartedAt;
  double _lastSyncKbps = 0.0;
  int _lastSyncStreamedCount = 0;
  int _syncMinSeq = 0;
  int _syncTargetNextSeq = 0;
  int _syncCurrentSeq = 0;
  int _lastSyncCount = 0;
  DateTime? _lastLogSyncTime;
  Timer? _syncWatchdog;
  Timer? _syncSuccessTimer;
  Timer? _periodicSyncTimer;
  Timer? _rssiPollTimer;
  HasioTune _selectedFindTune = HasioTune.maxLoud4k;
  int _lastSentArtHash = 0;
  int _artTxGeneration = 0;
  int _radarTxGeneration = 0;
  String _lastMediaWire = '';
  Future<void> Function()? onConnectedWeatherPush;
  Future<void> Function()? onWeatherSyncRequested;
  bool _wasConnected = false;
  bool _gattSetupCompletedThisConn = false;
  DateTime? _lastConnectedAt;
  bool _connectInFlight = false;
  bool _gattSetupInFlight = false;
  bool _ctsSyncInFlight = false;
  int _connectAttemptGen = 0;

  HasioConnectionStage get stage => _stage;
  bool get isConnected => _stage == HasioConnectionStage.connected;
  bool get isConnecting =>
      _stage == HasioConnectionStage.scanning ||
      _stage == HasioConnectionStage.connecting ||
      _stage == HasioConnectionStage.autoReconnecting;
  bool get autoReconnect => _autoReconnect;
  bool get forwardPhoneNotifs => _forwardPhoneNotifs;
  bool get notifListenerGranted => _notifListenerGranted;
  BluetoothBondState get bondState => _bondState;
  bool get isBonding => isConnected && _bondState == BluetoothBondState.bonding;
  bool get isEncryptedBond => isConnected && _bondState == BluetoothBondState.bonded;
  String get deviceLabel =>
      _device?.remoteId.str ?? _savedDeviceId ?? HasioUuids.watchDeviceName;
  DateTime? get lastCtsSync => _lastCtsSync;
  HasioLiveTelemetry? get live => _live;
  int? get currentRssiDbm => _curRssiDbm ?? _live?.rssiDbm;
  List<int> get rssiHistory => List.unmodifiable(_rssiHistory);
  List<HasioLogRecord> get logRecords => List.unmodifiable(_logRecords);
  List<HasioDebugLogEntry> get debugLogs => List.unmodifiable(_debugLogs);
  bool get syncInProgress => _syncInProgress;
  bool get syncSuccessHold => _syncSuccessHold;
  bool get showSyncBanner => _syncInProgress || _syncSuccessHold;
  int get syncReceivedThisRun => _syncReceivedThisRun;
  int get syncStreamedThisRun => _syncStreamedThisRun;
  int get lastSyncCount => _lastSyncCount;
  DateTime? get lastLogSyncTime => _lastLogSyncTime;
  int get syncExpectedTotal =>
      (_syncTargetNextSeq > _syncMinSeq) ? (_syncTargetNextSeq - _syncMinSeq) : 0;
  double? get syncProgress {
    if (_syncSuccessHold) return 1.0;
    if (!_syncInProgress) return null;
    final total = syncExpectedTotal;
    if (total <= 0) return null;
    final byCount = _syncStreamedThisRun / total;
    final bySeq = (_syncCurrentSeq >= _syncMinSeq)
        ? ((_syncCurrentSeq - _syncMinSeq + 1) / total)
        : 0.0;
    return math.max(byCount, bySeq).clamp(0.0, 1.0);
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

  String get syncProgressLabel {
    if (_syncSuccessHold) {
      final rateStr = (_lastSyncStreamedCount > 0 && _lastSyncKbps > 0.05)
          ? ' (${_lastSyncKbps.toStringAsFixed(1)} KB/s)'
          : '';
      return 'Synced $_lastSyncStreamedCount / $_lastSyncStreamedCount records successfully!$rateStr';
    }
    final total = syncExpectedTotal;
    final prog = syncProgress;
    final kbps = syncDownloadKbps;
    final rateSuffix = kbps > 0.05 ? ' · ${kbps.toStringAsFixed(1)} KB/s' : '';
    if (total > 0 && prog != null) {
      final pct = (prog * 100).round();
      final done = math.max(
        _syncStreamedThisRun,
        (_syncCurrentSeq >= _syncMinSeq) ? (_syncCurrentSeq - _syncMinSeq + 1) : 0,
      ).clamp(0, total);
      return 'Syncing $done / $total records ($pct%)$rateSuffix';
    }
    return 'Syncing flash logs ($_syncStreamedThisRun records)$rateSuffix';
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

    final cachedLines = prefs.getStringList(_prefKeyCachedLogs) ?? [];
    for (final line in cachedLines) {
      _ingestLogLine(line, persist: false);
    }
    _sortLogRecords();

    // One-time migration: remove any old unauthenticated pre-L3 Android bond so 6-digit PIN pairing runs cleanly
    if (defaultTargetPlatform == TargetPlatform.android &&
        !(prefs.getBool(_prefKeySmpL3BondMigrated) ?? false)) {
      await prefs.setBool(_prefKeySmpL3BondMigrated, true);
      if (_savedDeviceId != null && _savedDeviceId!.isNotEmpty) {
        try {
          final dev = BluetoothDevice.fromId(_savedDeviceId!);
          _log('BLE', 'Clearing pre-L3 Android bond for $_savedDeviceId to enforce 6-digit PIN pairing...');
          await dev.removeBond();
        } catch (_) {}
      }
    }

    _log('BLE', 'Hasio Companion initialized (${_logRecords.length} cached log records).');

    if (_autoReconnect) {
      unawaited(startScanOrAutoConnect());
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
      _log('CMD', 'Intercepted phone notification [$source] "$title": $body');
      if (_forwardPhoneNotifs && isConnected) {
        await sendNotification(
          urgent: urgent,
          source: source,
          title: title,
          body: body,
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
      _log('MEDIA', 'Streamed 72x72 8-color dithered album art (2,592 B in 12 BLE chunks)');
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

  Future<void> setAutoReconnect(bool value) async {
    _autoReconnect = value;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setBool(_prefKeyAutoReconnect, value);
    _log('BLE', 'Auto-Reconnect set to ${value ? "ENABLED" : "DISABLED"}');
    notifyListeners();

    if (value && !isConnected && !isConnecting) {
      await startScanOrAutoConnect();
    } else if (!value && _stage == HasioConnectionStage.autoReconnecting) {
      await cancelConnection();
    }
  }

  Future<bool> _ensurePermissions() async {
    if (defaultTargetPlatform == TargetPlatform.android) {
      final statuses = await [
        Permission.bluetoothScan,
        Permission.bluetoothConnect,
      ].request();
      final ok = statuses.values.every((s) => s.isGranted || s.isLimited);
      if (!ok) {
        _log('ERR', 'Bluetooth scan/connect permissions denied on Android.');
      }
      return ok;
    }
    return true;
  }

  Future<void> startScanOrAutoConnect() async {
    if (!await _ensurePermissions()) return;
    if (_connectInFlight || isConnected || isConnecting) return;

    final gen = ++_connectAttemptGen;

    // 1. Check already-connected OS system devices & bonded devices first
    // (handles the case where Android OS or nRF Connect already has the link open)
    try {
      final sysDevs = await FlutterBluePlus.systemDevices([Guid(HasioUuids.ctsService)]);
      if (gen != _connectAttemptGen) return;
      final bondedDevs = defaultTargetPlatform == TargetPlatform.android
          ? await FlutterBluePlus.bondedDevices
          : <BluetoothDevice>[];
      if (gen != _connectAttemptGen) return;
      for (final d in [...sysDevs, ...bondedDevs]) {
        if (d.platformName == HasioUuids.watchDeviceName ||
            d.platformName == HasioUuids.legacyWatchDeviceName ||
            (_savedDeviceId != null && d.remoteId.str == _savedDeviceId)) {
          _log('BLE', 'Found ${HasioUuids.watchDeviceName} in OS connected/bonded devices (${d.remoteId.str})');
          await _connectToDevice(d, useAutoConnect: _autoReconnect, attemptGen: gen);
          return;
        }
      }
    } catch (e) {
      _log('BLE', 'System/bonded device check note: $e');
    }

    if (gen != _connectAttemptGen) return;

    _stage = HasioConnectionStage.scanning;
    notifyListeners();
    _log('BLE', 'Scanning for ${HasioUuids.watchDeviceName}...');

    var found = false;
    await _scanSub?.cancel();
    _scanSub = FlutterBluePlus.onScanResults.listen((results) async {
      if (found || gen != _connectAttemptGen) return;
      for (final r in results) {
        final advName = r.advertisementData.advName;
        final platformName = r.device.platformName;
        if (advName == HasioUuids.watchDeviceName ||
            platformName == HasioUuids.watchDeviceName ||
            advName == HasioUuids.legacyWatchDeviceName ||
            platformName == HasioUuids.legacyWatchDeviceName ||
            (_savedDeviceId != null && r.device.remoteId.str == _savedDeviceId)) {
          found = true;
          await _scanSub?.cancel();
          _scanSub = null;
          if (gen != _connectAttemptGen) return;
          _log('BLE',
              'Discovered ${HasioUuids.watchDeviceName} (${r.device.remoteId.str}, RSSI ${r.rssi} dBm)');
          await FlutterBluePlus.stopScan();
          if (gen != _connectAttemptGen) return;
          await _connectToDevice(r.device, useAutoConnect: false, attemptGen: gen);
          break;
        }
      }
    });

    try {
      await FlutterBluePlus.startScan(timeout: const Duration(seconds: 15));
      await FlutterBluePlus.isScanning.where((s) => !s).first;
      if (!found &&
          gen == _connectAttemptGen &&
          _stage == HasioConnectionStage.scanning) {
        await _scanSub?.cancel();
        _scanSub = null;
        _stage = HasioConnectionStage.disconnected;
        _log('BLE', 'Scan timed out without finding ${HasioUuids.watchDeviceName}.');
        notifyListeners();
      }
    } catch (e) {
      if (gen == _connectAttemptGen) {
        _log('ERR', 'BLE scan error: $e');
        if (_stage == HasioConnectionStage.scanning) {
          _stage = HasioConnectionStage.disconnected;
          notifyListeners();
        }
      }
    }
  }

  Future<void> _connectToDevice(
    BluetoothDevice device, {
    required bool useAutoConnect,
    int? attemptGen,
  }) async {
    if (_connectInFlight) return;
    final gen = attemptGen ?? ++_connectAttemptGen;
    _connectInFlight = true;
    _device = device;
    _savedDeviceId = device.remoteId.str;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setString(_prefKeyLastDeviceId, _savedDeviceId!);

    if (gen != _connectAttemptGen) {
      _connectInFlight = false;
      return;
    }

    _stage = useAutoConnect
        ? HasioConnectionStage.autoReconnecting
        : HasioConnectionStage.connecting;
    notifyListeners();

    await _connSub?.cancel();
    _connSub = device.connectionState.listen((state) async {
      if (gen != _connectAttemptGen) return;
      if (state == BluetoothConnectionState.connected) {
        if (_wasConnected) return;
        _wasConnected = true;
        _gattSetupCompletedThisConn = false;
        _lastConnectedAt = DateTime.now();
        _stage = HasioConnectionStage.connected;
        _log('BLE', 'Connected to ${device.remoteId.str} (autoConnect=$useAutoConnect)');
        notifyListeners();
        await _onConnectedSetup(device);
      } else if (state == BluetoothConnectionState.disconnected) {
        // Ignore the initial BehaviorSubject 'disconnected' replay before we have ever connected
        if (!_wasConnected) return;
        _wasConnected = false;

        final connMs = _lastConnectedAt != null
            ? DateTime.now().difference(_lastConnectedAt!).inMilliseconds
            : 999999;
        final droppedDuringAuth = !_gattSetupCompletedThisConn && connMs < 1500;

        _periodicSyncTimer?.cancel();
        _periodicSyncTimer = null;
        _rssiPollTimer?.cancel();
        _rssiPollTimer = null;
        _curRssiDbm = null;
        await _telemSub?.cancel();
        _telemSub = null;
        await _logSub?.cancel();
        _logSub = null;
        _ctsTimeChar = null;
        _ctsLtiChar = null;
        _hasioTelemChar = null;
        _hasioCmdChar = null;
        _hasioLogChar = null;

        if (droppedDuringAuth && defaultTargetPlatform == TargetPlatform.android) {
          _log('BLE', 'Link dropped during encryption handshake (${connMs}ms); clearing stale phone bond...');
          try {
            await device.removeBond();
          } catch (_) {}
          if (_autoReconnect) {
            Future<void>.delayed(const Duration(milliseconds: 400), () {
              if (_autoReconnect && !isConnected && !isConnecting) {
                unawaited(startScanOrAutoConnect());
              }
            });
            return;
          }
        }

        if (_autoReconnect) {
          _stage = HasioConnectionStage.autoReconnecting;
          _log('BLE',
              'Link dropped; waiting for ${device.remoteId.str} to return in range (autoConnect active)...');
          notifyListeners();
          // Queue a single background autoConnect request after a brief settle delay
          Future<void>.delayed(const Duration(milliseconds: 350), () async {
            if (gen == _connectAttemptGen &&
                _autoReconnect &&
                !_wasConnected &&
                !_connectInFlight) {
              _connectInFlight = true;
              try {
                await device.connect(autoConnect: true, mtu: null);
              } catch (_) {
              } finally {
                _connectInFlight = false;
              }
            }
          });
        } else {
          _stage = HasioConnectionStage.disconnected;
          _log('BLE', 'Disconnected from ${device.remoteId.str}');
          notifyListeners();
        }
      }
    });

    try {
      await device.connect(
        autoConnect: useAutoConnect,
        mtu: useAutoConnect ? null : 247,
      );
    } catch (e) {
      if (gen == _connectAttemptGen) {
        _log('ERR', 'connect() exception: $e');
        if (!useAutoConnect && !_wasConnected) {
          _stage = HasioConnectionStage.disconnected;
          notifyListeners();
        }
      }
    } finally {
      _connectInFlight = false;
    }
  }

  Future<void> cancelConnection() async {
    _connectAttemptGen++;
    _wasConnected = false;
    _connectInFlight = false;
    _stage = HasioConnectionStage.disconnected;
    notifyListeners();

    await _scanSub?.cancel();
    _scanSub = null;
    try {
      await FlutterBluePlus.stopScan();
    } catch (_) {}

    await _connSub?.cancel();
    _connSub = null;
    try {
      await _device?.disconnect();
    } catch (_) {}

    _log('BLE', 'Connection attempt cancelled.');
  }

  Future<void> disconnect() async {
    _connectAttemptGen++;
    await setAutoReconnect(false);
    _wasConnected = false;
    _connectInFlight = false;
    _periodicSyncTimer?.cancel();
    _periodicSyncTimer = null;
    _rssiPollTimer?.cancel();
    _rssiPollTimer = null;
    _curRssiDbm = null;
    await _scanSub?.cancel();
    _scanSub = null;
    try {
      await FlutterBluePlus.stopScan();
    } catch (_) {}
    await _connSub?.cancel();
    _connSub = null;
    try {
      await _device?.disconnect();
    } catch (e) {
      _log('ERR', 'disconnect() exception: $e');
    }
    _stage = HasioConnectionStage.disconnected;
    notifyListeners();
  }

  Future<bool> _ensureBondedAndEncrypted(BluetoothDevice device) async {
    if (defaultTargetPlatform != TargetPlatform.android) return true;
    try {
      var bs = await device.bondState.first;
      _bondState = bs;
      notifyListeners();

      if (bs == BluetoothBondState.none) {
        // Brief pause in case the watch's SMP Security Request already started bonding
        await Future<void>.delayed(const Duration(milliseconds: 350));
        bs = await device.bondState.first;
        _bondState = bs;
        notifyListeners();
      }

      if (bs == BluetoothBondState.none) {
        _log('BLE', 'Link unbonded; requesting 6-digit PIN pairing (createBond)...');
        await device.createBond(timeout: 60);
        bs = await device.bondState.first;
      } else if (bs == BluetoothBondState.bonding) {
        _log('BLE', 'Waiting for 6-digit PIN entry on phone...');
        bs = await device.bondState
            .firstWhere((s) => s != BluetoothBondState.bonding)
            .timeout(const Duration(seconds: 60));
      }

      _bondState = bs;
      notifyListeners();
      if (bs == BluetoothBondState.bonded) {
        _log('BLE', 'Link bonded and encrypted (AES-128-CCM authenticated).');
        return true;
      }
      _log('ERR', 'BLE pairing did not complete (bondState=$bs).');
      return false;
    } catch (e) {
      _log('ERR', 'BLE pairing error: $e');
      return false;
    }
  }

  Future<void> _onConnectedSetup(BluetoothDevice device) async {
    if (_gattSetupInFlight) return;
    _gattSetupInFlight = true;
    try {
      if (defaultTargetPlatform == TargetPlatform.android) {
        await _bondSub?.cancel();
        _bondSub = device.bondState.listen((bs) {
          _bondState = bs;
          notifyListeners();
        });
        try {
          final mtu = await device.requestMtu(247);
          _log('BLE', 'Negotiated ATT MTU: $mtu bytes');
        } catch (e) {
          _log('BLE', 'MTU request note: $e');
        }
      }

      final services = await device.discoverServices();
      _log('BLE', 'Discovered ${services.length} GATT services');

      _ctsTimeChar = null;
      _ctsLtiChar = null;
      _hasioTelemChar = null;
      _hasioCmdChar = null;
      _hasioLogChar = null;

      for (final svc in services) {
        final suuid = svc.uuid.str.toLowerCase();
        if (suuid.contains(HasioUuids.ctsService)) {
          for (final c in svc.characteristics) {
            final cuuid = c.uuid.str.toLowerCase();
            if (cuuid.contains(HasioUuids.ctsCurrentTimeChar)) {
              _ctsTimeChar = c;
            } else if (cuuid.contains(HasioUuids.ctsLocalTimeInfoChar)) {
              _ctsLtiChar = c;
            }
          }
        } else if (suuid == HasioUuids.hasioService) {
          _log('BLE', 'Found Hasio Companion GATT Service ($suuid)');
          for (final c in svc.characteristics) {
            final cuuid = c.uuid.str.toLowerCase();
            if (cuuid == HasioUuids.hasioTelemetryChar) {
              _hasioTelemChar = c;
            } else if (cuuid == HasioUuids.hasioCommandChar) {
              _hasioCmdChar = c;
            } else if (cuuid == HasioUuids.hasioLogStreamChar) {
              _hasioLogChar = c;
            }
          }
        }
      }

      // 0. Ensure 6-digit PIN pairing & AES-128 link encryption before authenticated GATT I/O
      await _ensureBondedAndEncrypted(device);

      // 1. Subscribe to Live Telemetry notifications + read initial snapshot
      // (If the phone had a stale pre-L3 bond that the watch just rejected, retry after re-bonding)
      if (_hasioTelemChar != null) {
        await _telemSub?.cancel();
        _telemSub = _hasioTelemChar!.onValueReceived.listen(_onTelemetryBytes);
        try {
          await _hasioTelemChar!.setNotifyValue(true);
        } catch (e) {
          _log('BLE', 'Refreshing bond for authenticated L3 encryption ($e)...');
          if (defaultTargetPlatform == TargetPlatform.android) {
            final bs = await device.bondState.first;
            if (bs == BluetoothBondState.bonded) {
              try {
                await device.removeBond();
              } catch (_) {}
            }
            await _ensureBondedAndEncrypted(device);
            await _hasioTelemChar!.setNotifyValue(true);
          }
        }
        final initBytes = await _hasioTelemChar!.read();
        _onTelemetryBytes(initBytes);
        _log('BLE', 'Subscribed to Hasio Live Telemetry notifications');
      }

      // 2. Sync Current Time & Local Timezone + Quiet Hours to watch now that link is encrypted
      await syncTimeNow();
      await syncQuietHoursToWatch();

      // 3. Subscribe to Log Sync Stream notifications and trigger incremental sync
      if (_hasioLogChar != null) {
        await _logSub?.cancel();
        _logSub = _hasioLogChar!.onValueReceived.listen(_onLogStreamBytes);
        await _hasioLogChar!.setNotifyValue(true);
        _log('BLE', 'Subscribed to Hasio Log Sync Stream notifications');
        final sensorCount =
            _logRecords.where((r) => r.type == 'sensor').length;
        await syncLogsIncremental(fullResync: sensorCount < 5);
      }
      // 4. Push current phone media session & dithered album art + weather/radar
      _lastMediaWire = '';
      _lastSentArtHash = 0;
      await requestNativeMediaSync();
      if (onConnectedWeatherPush != null) {
        unawaited(onConnectedWeatherPush!());
      }

      // 5. Local 1 Hz phone-side RSSI polling (HCI_Read_RSSI on phone controller, zero watch wakeups)
      _rssiPollTimer?.cancel();
      _rssiPollTimer = Timer.periodic(const Duration(seconds: 1), (_) async {
        if (!isConnected || _device == null) return;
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

      // 6. Periodic 15-minute auto-sync (CTS clock + incremental flash logs) while connected
      _periodicSyncTimer?.cancel();
      _periodicSyncTimer = Timer.periodic(const Duration(minutes: 15), (_) async {
        if (!isConnected) return;
        _log('SYNC', 'Running scheduled 15-minute periodic time & flash log sync...');
        await syncTimeNow();
        if (!_syncInProgress) {
          await syncLogsIncremental();
        }
        if (onConnectedWeatherPush != null) {
          unawaited(onConnectedWeatherPush!());
        }
      });
      _gattSetupCompletedThisConn = true;
    } catch (e) {
      _log('ERR', 'GATT setup error: $e');
    } finally {
      _gattSetupInFlight = false;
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

  void _sortLogRecords() {
    _logRecords.sort((a, b) {
      if (a.unixSec > 1700000000 &&
          b.unixSec > 1700000000 &&
          a.unixSec != b.unixSec) {
        return a.unixSec.compareTo(b.unixSec);
      }
      final seqCmp = a.seq.compareTo(b.seq);
      if (seqCmp != 0) return seqCmp;
      return a.bootId.compareTo(b.bootId);
    });
  }

  void _completeSyncRun({int? wireSentCount}) {
    _syncWatchdog?.cancel();
    if (_syncStartedAt != null && _syncBytesThisRun > 0) {
      final elapsedMs =
          DateTime.now().difference(_syncStartedAt!).inMilliseconds.clamp(50, 3600000);
      _lastSyncKbps = (_syncBytesThisRun / 1024.0) / (elapsedMs / 1000.0);
    } else {
      _lastSyncKbps = 0.0;
    }
    _syncInProgress = false;
    _lastSyncCount = _syncReceivedThisRun;
    _lastSyncStreamedCount = wireSentCount != null
        ? math.max(wireSentCount, _syncStreamedThisRun)
        : _syncStreamedThisRun;
    _lastLogSyncTime = DateTime.now();
    _syncSuccessHold = true;
    _syncSuccessTimer?.cancel();
    _syncSuccessTimer = Timer(const Duration(seconds: 2), () {
      _syncSuccessHold = false;
      notifyListeners();
    });
    _sortLogRecords();
    unawaited(_persistLogsToPrefs());
    notifyListeners();
  }

  void _armSyncWatchdog() {
    _syncWatchdog?.cancel();
    _syncWatchdog = Timer(const Duration(seconds: 4), () {
      if (_syncInProgress) {
        _log('SYNC',
            'Log stream idle -> sync complete (+$_syncReceivedThisRun new, ${_logRecords.length} total cached)');
        _completeSyncRun();
      }
    });
  }

  void _onLogStreamBytes(List<int> bytes) {
    if (bytes.isEmpty) return;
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
          unawaited(_notifChannel.invokeMethod('handleWatchMediaCommand', {'cmd': cmd}));
        }
      } catch (e) {
        _log('ERR', 'Media command parse error: $e');
      }
      return;
    }

    if (line.contains('"type":"sync_start"')) {
      _armSyncWatchdog();
      try {
        final j = jsonDecode(line) as Map<String, dynamic>;
        _syncMinSeq = (j['min_seq'] as num?)?.toInt() ?? _syncMinSeq;
        _syncTargetNextSeq = (j['next_seq'] as num?)?.toInt() ?? _syncTargetNextSeq;
        notifyListeners();
      } catch (_) {}
      return;
    }

    if (line.contains('"type":"sync_done"')) {
      int? sentCount;
      try {
        final j = jsonDecode(line) as Map<String, dynamic>;
        sentCount = (j['sent'] as num?)?.toInt();
      } catch (_) {}
      _log('SYNC', 'Log sync finished ($line, total cached=${_logRecords.length})');
      _completeSyncRun(wireSentCount: sentCount);
      return;
    }

    _armSyncWatchdog();
    _syncBytesThisRun += bytes.length;
    final rec = HasioLogRecord.tryParse(line);
    if (rec != null) {
      if (_syncStreamedThisRun == 0 && rec.seq > _syncMinSeq) {
        _syncMinSeq = rec.seq;
      }
      _syncStreamedThisRun++;
      if (rec.seq > _syncCurrentSeq) {
        _syncCurrentSeq = rec.seq;
      }
    }
    if (_ingestLogLine(line, persist: false)) {
      _syncReceivedThisRun++;
    }
    if (syncExpectedTotal <= 120 || _syncStreamedThisRun % 2 == 0) {
      notifyListeners();
    }
  }

  bool _ingestLogLine(String line, {required bool persist}) {
    final rec = HasioLogRecord.tryParse(line);
    if (rec == null) return false;
    final key = '${rec.bootId}:${rec.seq}:${rec.type}:${rec.uptimeSec}';
    if (_logDedupKeys.contains(key)) return false;
    _logDedupKeys.add(key);
    _logRecords.add(rec);
    if (persist) {
      unawaited(_persistLogsToPrefs());
    }
    return true;
  }

  Future<void> _persistLogsToPrefs() async {
    final prefs = await SharedPreferences.getInstance();
    final lines = _logRecords.map((r) => r.rawJson).toList();
    await prefs.setStringList(_prefKeyCachedLogs, lines);
  }

  Future<void> syncTimeNow() async {
    if (_ctsSyncInFlight) return;
    _ctsSyncInFlight = true;
    try {
      // 1. Write 0x2A0F Local Time Info (tz in 15-min increments, dst=0)
      if (_ctsLtiChar != null) {
        final offsetMin = DateTime.now().timeZoneOffset.inMinutes;
        final tz15 = (offsetMin ~/ 15).clamp(-48, 56);
        final tzByte = tz15 < 0 ? (256 + tz15) : tz15;
        await _ctsLtiChar!.write([tzByte, 0]);
        _log('CTS', 'Wrote Local Time Info (0x2A0F): UTC${offsetMin >= 0 ? "+" : ""}${offsetMin ~/ 60}h');
      }

      // 2. Sample fresh DateTime.now() immediately before writing 0x2A2B Current Time
      if (_ctsTimeChar != null) {
        final now = DateTime.now();
        final year = now.year;
        final wday = now.weekday; // 1=Mon..7=Sun
        final fract256 = ((now.millisecond * 256) ~/ 1000).clamp(0, 255);
        final payload = <int>[
          year & 0xFF,
          (year >> 8) & 0xFF,
          now.month,
          now.day,
          now.hour,
          now.minute,
          now.second,
          wday,
          fract256,
          0x01, // Manual/External time update reason
        ];
        await _ctsTimeChar!.write(payload);
        _lastCtsSync = DateTime.now();
        _log('CTS',
            'Synced watch clock (0x2A2B) -> ${now.toIso8601String()}');
        notifyListeners();
        await requestTelemetrySnapshot();
      }
    } catch (e) {
      _log('ERR', 'CTS time sync error: $e');
    } finally {
      _ctsSyncInFlight = false;
    }
  }

  Future<void> sendHasioCommand(String cmd) async {
    if (_hasioCmdChar == null) {
      _log('ERR', 'Cannot send "$cmd": Hasio Command characteristic not ready');
      return;
    }
    try {
      final bytes = utf8.encode(cmd);
      await _hasioCmdChar!.write(bytes, withoutResponse: false);
      _log('CMD', 'Sent Hasio command: $cmd');
    } catch (e) {
      _log('ERR', 'Command "$cmd" failed: $e');
    }
  }

  Future<void> triggerFindMyWatch() async {
    await sendHasioCommand('FIND:${_selectedFindTune.id}');
  }

  Future<void> stopFindMyWatch() async {
    await sendHasioCommand('STOP');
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

  Future<void> sendNotification({
    required bool urgent,
    required String source,
    required String title,
    required String body,
    bool? silent,
  }) async {
    final cleanSrc = source.replaceAll('|', '/').trim();
    final cleanTitle = title.replaceAll('|', '/').trim();
    final cleanBody = body.replaceAll('|', '/').replaceAll('\n', ' ').trim();
    final isSilent = silent ?? isQuietHoursActiveNow;
    final flags = (urgent ? 1 : 0) | (isSilent ? 2 : 0);
    var wire = 'NOTIF:$flags:$cleanSrc|$cleanTitle|$cleanBody';
    if (wire.length > 240) {
      wire = wire.substring(0, 240);
    }
    await sendHasioCommand(wire);
  }

  Future<void> dismissWatchNotification() async {
    await sendHasioCommand('NOTIF_CLEAR');
  }

  Future<void> requestTelemetrySnapshot() async {
    await sendHasioCommand('SNAP');
  }

  /// Pushes compact `WEATHER:...` metadata and/or 176x152 4bpp `RAD` chunks to watch.
  Future<void> pushWeatherToWatch({
    String? wireMeta,
    Uint8List? radarPacked4bpp,
  }) async {
    final char = _hasioCmdChar;
    if (!isConnected || char == null) return;

    if (wireMeta != null && wireMeta.isNotEmpty) {
      var trimmed = wireMeta;
      if (trimmed.length > 240) {
        trimmed = trimmed.substring(0, 240);
      }
      try {
        await char.write(utf8.encode(trimmed), withoutResponse: false);
        _log('TELEM', 'Synced weather forecast metadata to watch');
      } catch (e) {
        _log('ERR', 'Weather metadata BLE write failed: $e');
        return;
      }
    }

    const int radarH = 176;
    const int rowBytes = 88; // 176 px @ 4 bpp
    const int rowsPerChunk = 2; // 2 * 88 = 176 B + 4 B header = 180 B <= 243 B ATT payload
    if (radarPacked4bpp != null && radarPacked4bpp.length == radarH * rowBytes) {
      final gen = ++_radarTxGeneration;
      int chunks = 0;
      try {
        for (int startRow = 0; startRow < radarH; startRow += rowsPerChunk) {
          if (gen != _radarTxGeneration || !isConnected || _hasioCmdChar == null) {
            return;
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

          await char.write(pkt, withoutResponse: true);
          chunks++;
          if (chunks % 4 == 0) {
            await Future<void>.delayed(const Duration(milliseconds: 8));
          }
        }
        _log('TELEM', 'Streamed 176x176 dark rain radar (15,488 B in $chunks BLE chunks) to watch');
      } catch (e) {
        _log('ERR', 'Rain radar BLE stream interrupted: $e');
      }
    }
  }

  Future<void> rePairWithPin() async {
    final dev = _device;
    if (dev == null) return;
    _log('BLE', 'Requesting fresh 6-digit PIN pairing (clearing watch & phone bonds)...');
    if (isConnected && _hasioCmdChar != null) {
      try {
        await sendHasioCommand('UNPAIR');
      } catch (_) {}
    }
    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        await dev.removeBond();
      } catch (_) {}
      _bondState = BluetoothBondState.none;
      notifyListeners();
      await Future<void>.delayed(const Duration(milliseconds: 500));
      if (!isConnected && !isConnecting) {
        await startScanOrAutoConnect();
      } else if (isConnected) {
        await _ensureBondedAndEncrypted(dev);
      }
    }
  }

  Future<void> syncLogsIncremental({bool fullResync = false}) async {
    int minSeq = 0;
    final hasSensorRecords = _logRecords.any((r) => r.type == 'sensor');
    if (!fullResync && hasSensorRecords) {
      for (final r in _logRecords) {
        if (r.seq >= minSeq) {
          minSeq = r.seq + 1;
        }
      }
    }
    _syncSuccessTimer?.cancel();
    _syncSuccessHold = false;
    _syncInProgress = true;
    _syncReceivedThisRun = 0;
    _syncStreamedThisRun = 0;
    _syncBytesThisRun = 0;
    _syncStartedAt = DateTime.now();
    _lastSyncKbps = 0.0;
    _syncMinSeq = minSeq;
    _syncCurrentSeq = minSeq;
    _syncTargetNextSeq = _live?.nextSeq ?? 0;
    _armSyncWatchdog();
    notifyListeners();
    _log('SYNC', 'Requesting flash log sync from seq >= $minSeq...');
    await sendHasioCommand('SYNC:$minSeq');
  }

  /// Computes average discharge current (µA) & power (mW) over [window] from synced logs.
  ({double avgCurrentUa, double avgPowerMw, double hoursCovered})
      computeDischargeStats(Duration window) {
    final cutoff = DateTime.now().subtract(window);
    final pts = _logRecords
        .where((r) =>
            r.type == 'sensor' &&
            r.socPct != null &&
            r.vbatMv != null &&
            (r.usbPresent == false) &&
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

    final dSoc = (first.socPct! - last.socPct!).toDouble();
    if (dSoc <= 0) {
      return (avgCurrentUa: 0.0, avgPowerMw: 0.0, hoursCovered: dtHours);
    }

    final mahUsed = (dSoc / 100.0) * batteryNominalCapacityMah;
    final avgMa = mahUsed / dtHours;
    final avgUa = avgMa * 1000.0;
    final avgV = ((first.vbatMv! + last.vbatMv!) / 2.0) / 1000.0;
    final avgMw = avgMa * avgV;
    return (avgCurrentUa: avgUa, avgPowerMw: avgMw, hoursCovered: dtHours);
  }

  void clearDebugLogs() {
    _debugLogs.clear();
    notifyListeners();
  }

  void logExternal(String category, String message) {
    _log(category, message);
    notifyListeners();
  }

  void _log(String category, String message) {
    _debugLogs.insert(
      0,
      HasioDebugLogEntry(
        timestamp: DateTime.now(),
        category: category,
        message: message,
      ),
    );
    if (_debugLogs.length > 500) {
      _debugLogs.removeLast();
    }
    debugPrint('[$category] $message');
  }
}
