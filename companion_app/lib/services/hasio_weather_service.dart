import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';

class HasioWeatherForecast {
  final double tempC;
  final double feelsLikeC;
  final double highC;
  final double lowC;
  final int precipProbPct;
  final double precipIntensityMmH;
  final double windKmh;
  final double high60mC;
  final double low60mC;
  final int precipProb60mPct;
  final double wind60mKmh;
  final int humidityPct;
  final String currentCondition;
  final String daySummary;
  final String minutelySummary;
  final String icon;
  final double lat;
  final double lon;
  final String placeName;
  final DateTime fetchedAt;

  const HasioWeatherForecast({
    required this.tempC,
    required this.feelsLikeC,
    required this.highC,
    required this.lowC,
    required this.precipProbPct,
    required this.precipIntensityMmH,
    required this.windKmh,
    double? high60mC,
    double? low60mC,
    int? precipProb60mPct,
    double? wind60mKmh,
    required this.humidityPct,
    required this.currentCondition,
    required this.daySummary,
    this.minutelySummary = '',
    required this.icon,
    required this.lat,
    required this.lon,
    required this.placeName,
    required this.fetchedAt,
  })  : high60mC = high60mC ?? highC,
        low60mC = low60mC ?? lowC,
        precipProb60mPct = precipProb60mPct ?? precipProbPct,
        wind60mKmh = wind60mKmh ?? windKmh;

  Map<String, dynamic> toJson() => {
        'tempC': tempC,
        'feelsLikeC': feelsLikeC,
        'highC': highC,
        'lowC': lowC,
        'precipProbPct': precipProbPct,
        'precipIntensityMmH': precipIntensityMmH,
        'windKmh': windKmh,
        'high60mC': high60mC,
        'low60mC': low60mC,
        'precipProb60mPct': precipProb60mPct,
        'wind60mKmh': wind60mKmh,
        'humidityPct': humidityPct,
        'currentCondition': currentCondition,
        'daySummary': daySummary,
        'minutelySummary': minutelySummary,
        'icon': icon,
        'lat': lat,
        'lon': lon,
        'placeName': placeName,
        'fetchedAtMs': fetchedAt.millisecondsSinceEpoch,
      };

  factory HasioWeatherForecast.fromJson(Map<String, dynamic> j) {
    final highC = (j['highC'] as num?)?.toDouble() ?? 0.0;
    final lowC = (j['lowC'] as num?)?.toDouble() ?? 0.0;
    final precipProbPct = (j['precipProbPct'] as num?)?.toInt() ?? 0;
    final windKmh = (j['windKmh'] as num?)?.toDouble() ?? 0.0;
    return HasioWeatherForecast(
      tempC: (j['tempC'] as num?)?.toDouble() ?? 0.0,
      feelsLikeC: (j['feelsLikeC'] as num?)?.toDouble() ?? 0.0,
      highC: highC,
      lowC: lowC,
      precipProbPct: precipProbPct,
      precipIntensityMmH: (j['precipIntensityMmH'] as num?)?.toDouble() ?? 0.0,
      windKmh: windKmh,
      high60mC: (j['high60mC'] as num?)?.toDouble() ?? highC,
      low60mC: (j['low60mC'] as num?)?.toDouble() ?? lowC,
      precipProb60mPct: (j['precipProb60mPct'] as num?)?.toInt() ?? precipProbPct,
      wind60mKmh: (j['wind60mKmh'] as num?)?.toDouble() ?? windKmh,
      humidityPct: (j['humidityPct'] as num?)?.toInt() ?? 0,
      currentCondition: (j['currentCondition'] as String?) ?? '',
      daySummary: (j['daySummary'] as String?) ?? '',
      minutelySummary: (j['minutelySummary'] as String?) ?? '',
      icon: (j['icon'] as String?) ?? '',
      lat: (j['lat'] as num?)?.toDouble() ?? 0.0,
      lon: (j['lon'] as num?)?.toDouble() ?? 0.0,
      placeName: (j['placeName'] as String?) ?? '',
      fetchedAt: DateTime.fromMillisecondsSinceEpoch(
        (j['fetchedAtMs'] as num?)?.toInt() ?? 0,
      ),
    );
  }
}

class HasioRadarHistoryEntry {
  final DateTime fetchedAt;
  final int snapshotTs;
  final int rainNowPixels;
  final int rainFcstPixels;
  final Uint8List previewPng;

  const HasioRadarHistoryEntry({
    required this.fetchedAt,
    required this.snapshotTs,
    required this.rainNowPixels,
    required this.rainFcstPixels,
    required this.previewPng,
  });

  bool get hasRain => (rainNowPixels + rainFcstPixels) > 0;

  Map<String, dynamic> toJson() => {
        'fetchedAtMs': fetchedAt.millisecondsSinceEpoch,
        'snapshotTs': snapshotTs,
        'rainNowPixels': rainNowPixels,
        'rainFcstPixels': rainFcstPixels,
        'previewPngB64': base64Encode(previewPng),
      };

  static HasioRadarHistoryEntry? fromJson(Map<String, dynamic> j) {
    final tsMs = (j['fetchedAtMs'] as num?)?.toInt() ?? 0;
    final b64 = (j['previewPngB64'] as String?) ?? '';
    if (tsMs <= 0 || b64.isEmpty) return null;
    try {
      return HasioRadarHistoryEntry(
        fetchedAt: DateTime.fromMillisecondsSinceEpoch(tsMs),
        snapshotTs: (j['snapshotTs'] as num?)?.toInt() ?? 0,
        rainNowPixels: (j['rainNowPixels'] as num?)?.toInt() ?? 0,
        rainFcstPixels: (j['rainFcstPixels'] as num?)?.toInt() ?? 0,
        previewPng: base64Decode(b64),
      );
    } catch (_) {
      return null;
    }
  }
}

class HasioWeatherService extends ChangeNotifier {
  static const MethodChannel _channel =
      MethodChannel('com.hasio.hasio_companion/weather');
  static const String _keyPirateWeather = 'pirate_weather_api_key';
  static const String _keyRainbowAi = 'rainbow_ai_api_key';
  static const String _prefCachedForecast = 'hasio_cached_weather_forecast';
  static const String _prefCachedRadarPreview = 'hasio_cached_radar_preview_v5_b64';
  static const String _prefCachedRadarPacked = 'hasio_cached_radar_packed_v5_b64';
  static const String _prefCachedRadarMeta = 'hasio_cached_radar_meta_v5';
  static const String _prefRadarHistory = 'hasio_radar_history_24h_v2';
  static const String _prefLastScheduledSlot = 'hasio_weather_last_sched_slot';
  static const String _prefLastWatchPushMs = 'hasio_weather_last_watch_push_ms';

  /// Local hours each day when Hasio automatically fetches & pushes weather to the watch (every 2 hours).
  static const List<int> scheduledHours = [0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22];
  static const Duration radarHistoryWindow = Duration(hours: 24);
  static const int maxRadarHistoryFrames = 60;
  static const Duration mapTileCacheTtl = Duration(days: 30);
  static const int maxCachedMapTiles = 64;

  static const int radarWidth = 176;
  static const int radarHeight = 176;
  static const int radarPinX = (radarWidth * 2 + 1) ~/ 3; // 117 px (1/3 in from East edge)
  static const int radarPinY = radarHeight ~/ 2; // 88 px (vertically centered)
  static const int radarZoom = 7; // ~135 km x 135 km (shows ~90 km West, ~45 km East)

  final void Function(String category, String message)? onLog;
  Future<void> Function()? onDataUpdated;

  String _pirateWeatherKey = '';
  String _rainbowAiKey = '';
  HasioWeatherForecast? _forecast;
  Map<String, dynamic>? _lastPirateRawSanitized;

  Uint8List? _radarPacked4bpp;
  Uint8List? _radarPreviewPng;
  DateTime? _radarFetchedAt;
  final List<HasioRadarHistoryEntry> _radarHistory = [];
  DateTime? _lastWatchPushAt;
  String _lastScheduledSlot = '';
  Timer? _scheduleTimer;
  int _radarSnapshotTs = 0;
  int _radarNowOffsetSec = 0;
  int _radarForecastOffsetSec = 1800;
  int _rainNowPixels = 0;
  int _rainFcstPixels = 0;

  bool _refreshing = false;
  String? _lastError;
  bool _locationWhenInUse = false;
  bool _locationAlways = false;

  // In-memory + persistent disk cache of OpenStreetMap basemap PNGs keyed by "osm/z/x/y"
  final Map<String, Uint8List> _mapTileCache = {};
  Directory? _tileCacheDir;

  HasioWeatherService({this.onLog});

  bool get hasPirateWeatherKey => _pirateWeatherKey.isNotEmpty;
  bool get hasRainbowAiKey => _rainbowAiKey.isNotEmpty;
  String get maskedPirateWeatherKey => _maskApiKey(_pirateWeatherKey);
  String get maskedRainbowAiKey => _maskApiKey(_rainbowAiKey);

  HasioWeatherForecast? get forecast => _forecast;
  Uint8List? get radarPacked4bpp => _radarPacked4bpp;
  Uint8List? get radarPreviewPng => _radarPreviewPng;
  DateTime? get radarFetchedAt => _radarFetchedAt;
  List<HasioRadarHistoryEntry> get radarHistory => List.unmodifiable(_radarHistory);
  DateTime? get lastWatchPushAt => _lastWatchPushAt;
  DateTime get nextScheduledPush => nextScheduledTime();
  int get rainNowPixels => _rainNowPixels;
  int get rainFcstPixels => _rainFcstPixels;
  bool get refreshing => _refreshing;
  String? get lastError => _lastError;
  bool get locationWhenInUse => _locationWhenInUse;
  bool get locationAlways => _locationAlways;

  /// Computes the next local-time 2-hour slot (00:00..22:00) strictly after [from] + 2s.
  static DateTime nextScheduledTime([DateTime? from]) {
    final now = from ?? DateTime.now();
    final guard = now.add(const Duration(seconds: 2));
    for (final h in scheduledHours) {
      final cand = DateTime(now.year, now.month, now.day, h);
      if (cand.isAfter(guard)) return cand;
    }
    final tomorrow = now.add(const Duration(days: 1));
    return DateTime(tomorrow.year, tomorrow.month, tomorrow.day, scheduledHours.first);
  }

  /// Computes the most recent 06:00, 12:00, or 18:00 local-time slot <= [from].
  static DateTime mostRecentScheduledBoundary([DateTime? from]) {
    final now = from ?? DateTime.now();
    for (int i = scheduledHours.length - 1; i >= 0; i--) {
      final cand = DateTime(now.year, now.month, now.day, scheduledHours[i]);
      if (!cand.isAfter(now)) return cand;
    }
    final yesterday = now.subtract(const Duration(days: 1));
    return DateTime(yesterday.year, yesterday.month, yesterday.day, scheduledHours.last);
  }

  static String slotKeyFor(DateTime dt) {
    final y = dt.year.toString().padLeft(4, '0');
    final m = dt.month.toString().padLeft(2, '0');
    final d = dt.day.toString().padLeft(2, '0');
    final h = dt.hour.toString().padLeft(2, '0');
    return '$y-$m-$d-$h';
  }

  /// True if weather or radar is missing or predates the most recent 06:00 / 12:00 / 18:00 slot.
  bool get isDueForScheduledRefresh {
    final boundary = mostRecentScheduledBoundary();
    final needForecast = hasPirateWeatherKey &&
        (_forecast == null || _forecast!.fetchedAt.isBefore(boundary));
    final needRadar = hasRainbowAiKey &&
        (_radarPacked4bpp == null ||
            _radarFetchedAt == null ||
            _radarFetchedAt!.isBefore(boundary));
    return needForecast || needRadar;
  }

  Future<void> markWatchPushed() async {
    _lastWatchPushAt = DateTime.now();
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setInt(_prefLastWatchPushMs, _lastWatchPushAt!.millisecondsSinceEpoch);
    } catch (_) {}
    notifyListeners();
  }

  String get locationPermissionLabel {
    if (_locationAlways) return 'Always allowed';
    if (_locationWhenInUse) return 'While using app';
    return 'Not granted';
  }

  /// Displays first 2 characters of the key followed by hyphens (never reveals full key).
  static String _maskApiKey(String key) {
    final trimmed = key.trim();
    if (trimmed.isEmpty) return 'Not set';
    if (trimmed.length <= 2) return '$trimmed------';
    final hiddenLen = math.min(math.max(trimmed.length - 2, 6), 14);
    return '${trimmed.substring(0, 2)}${'-' * hiddenLen}';
  }

  void _log(String msg, {bool isErr = false}) {
    final safe = _redactSecrets(msg);
    onLog?.call(isErr ? 'ERR' : 'TELEM', '[WEATHER] $safe');
    debugPrint('[WEATHER] $safe');
  }

  String _redactSecrets(String text) {
    var out = text;
    if (_pirateWeatherKey.length >= 4) {
      out = out.replaceAll(_pirateWeatherKey, maskedPirateWeatherKey);
    }
    if (_rainbowAiKey.length >= 4) {
      out = out.replaceAll(_rainbowAiKey, maskedRainbowAiKey);
    }
    return out;
  }

  Future<void> init() async {
    _channel.setMethodCallHandler(_onNativeWeatherCall);
    await refreshLocationPermissionStatus();

    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        _pirateWeatherKey =
            (await _channel.invokeMethod<String>('secureGet', {'key': _keyPirateWeather}))
                    ?.trim() ??
                '';
        _rainbowAiKey =
            (await _channel.invokeMethod<String>('secureGet', {'key': _keyRainbowAi}))
                    ?.trim() ??
                '';
      } catch (e) {
        _log('Keystore read note: $e', isErr: true);
      }
      try {
        final cachePath = await _channel.invokeMethod<String>('getTileCacheDir');
        if (cachePath != null && cachePath.isNotEmpty) {
          _tileCacheDir = Directory(cachePath);
        }
      } catch (e) {
        _log('Tile cache dir note: $e', isErr: true);
      }
    }

    try {
      final prefs = await SharedPreferences.getInstance();
      final cachedJson = prefs.getString(_prefCachedForecast);
      if (cachedJson != null && cachedJson.isNotEmpty) {
        _forecast = HasioWeatherForecast.fromJson(
          jsonDecode(cachedJson) as Map<String, dynamic>,
        );
      }
      final prevB64 = prefs.getString(_prefCachedRadarPreview);
      final packB64 = prefs.getString(_prefCachedRadarPacked);
      final metaStr = prefs.getString(_prefCachedRadarMeta);
      if (prevB64 != null && prevB64.isNotEmpty) {
        _radarPreviewPng = base64Decode(prevB64);
      }
      if (packB64 != null && packB64.isNotEmpty) {
        _radarPacked4bpp = base64Decode(packB64);
      }
      if (metaStr != null && metaStr.isNotEmpty) {
        final m = jsonDecode(metaStr) as Map<String, dynamic>;
        final tsMs = (m['fetchedAtMs'] as num?)?.toInt() ?? 0;
        if (tsMs > 0) {
          _radarFetchedAt = DateTime.fromMillisecondsSinceEpoch(tsMs);
        }
        _rainNowPixels = (m['rainNowPixels'] as num?)?.toInt() ?? 0;
        _rainFcstPixels = (m['rainFcstPixels'] as num?)?.toInt() ?? 0;
        _radarSnapshotTs = (m['snapshotTs'] as num?)?.toInt() ?? 0;
      }
      _lastScheduledSlot = prefs.getString(_prefLastScheduledSlot) ?? '';
      final pushMs = prefs.getInt(_prefLastWatchPushMs) ?? 0;
      if (pushMs > 0) {
        _lastWatchPushAt = DateTime.fromMillisecondsSinceEpoch(pushMs);
      }

      _radarHistory.clear();
      final histJson = prefs.getString(_prefRadarHistory);
      if (histJson != null && histJson.isNotEmpty) {
        final rawList = jsonDecode(histJson) as List<dynamic>;
        for (final item in rawList) {
          if (item is Map<String, dynamic>) {
            final entry = HasioRadarHistoryEntry.fromJson(item);
            if (entry != null) _radarHistory.add(entry);
          }
        }
      }
      _pruneRadarHistory();
      if (_radarHistory.isEmpty &&
          _radarPreviewPng != null &&
          _radarFetchedAt != null &&
          DateTime.now().difference(_radarFetchedAt!) <= radarHistoryWindow) {
        _radarHistory.add(
          HasioRadarHistoryEntry(
            fetchedAt: _radarFetchedAt!,
            snapshotTs: _radarSnapshotTs,
            rainNowPixels: _rainNowPixels,
            rainFcstPixels: _rainFcstPixels,
            previewPng: _radarPreviewPng!,
          ),
        );
      }
    } catch (_) {}

    await _armDailySchedule();
    notifyListeners();

    // Auto-populate if keys + location are ready and data is missing or past the latest 2-hour slot
    if (_locationWhenInUse && isDueForScheduledRefresh) {
      unawaited(refreshAll(forceFreshLocation: false));
    }
  }

  void _pruneRadarHistory() {
    final cutoff = DateTime.now().subtract(radarHistoryWindow);
    _radarHistory.removeWhere((e) => e.fetchedAt.isBefore(cutoff));
    _radarHistory.sort((a, b) => a.fetchedAt.compareTo(b.fetchedAt));
    if (_radarHistory.length > maxRadarHistoryFrames) {
      _radarHistory.removeRange(0, _radarHistory.length - maxRadarHistoryFrames);
    }
  }

  void _recordRadarHistoryFrame(HasioRadarHistoryEntry entry) {
    _pruneRadarHistory();
    if (_radarHistory.isNotEmpty) {
      final last = _radarHistory.last;
      final sameSnapRecent = last.snapshotTs == entry.snapshotTs &&
          entry.fetchedAt.difference(last.fetchedAt).inSeconds.abs() < 60;
      if (sameSnapRecent) {
        _radarHistory[_radarHistory.length - 1] = entry;
      } else {
        _radarHistory.add(entry);
      }
    } else {
      _radarHistory.add(entry);
    }
    _pruneRadarHistory();
  }

  Future<dynamic> _onNativeWeatherCall(MethodCall call) async {
    if (call.method == 'onScheduledWeatherTrigger') {
      final args = call.arguments as Map<dynamic, dynamic>?;
      final slotKey = (args?['slotKey'] as String?) ??
          slotKeyFor(mostRecentScheduledBoundary());
      unawaited(_handleScheduledSlot(slotKey, source: 'AlarmManager'));
    }
    return null;
  }

  Future<void> _armDailySchedule() async {
    _armDartScheduleTimer();
    if (defaultTargetPlatform == TargetPlatform.android) {
      try {
        final res = await _channel.invokeMapMethod<String, dynamic>(
          'scheduleDailyWeatherAlarms',
        );
        final slot = res?['slotKey'] as String? ?? slotKeyFor(nextScheduledTime());
        final exact = res?['exact'] as bool? ?? false;
        _log('2-hour auto-send armed (00:00..22:00) -> next $slot (exact=$exact)');
      } catch (e) {
        _log('AlarmManager schedule note: $e', isErr: true);
      }
    }
  }

  void _armDartScheduleTimer() {
    _scheduleTimer?.cancel();
    final next = nextScheduledTime();
    final delay = next.difference(DateTime.now());
    final wait = delay.isNegative ? const Duration(seconds: 2) : delay;
    _scheduleTimer = Timer(wait, () {
      final slotKey = slotKeyFor(next);
      unawaited(_handleScheduledSlot(slotKey, source: 'Timer'));
    });
  }

  Future<void> _handleScheduledSlot(String slotKey, {required String source}) async {
    bool startedRefresh = false;
    try {
      // Deduplicate between Android AlarmManager and the foreground Dart timer
      if (_lastScheduledSlot == slotKey) {
        return;
      }
      _lastScheduledSlot = slotKey;
      try {
        final prefs = await SharedPreferences.getInstance();
        await prefs.setString(_prefLastScheduledSlot, slotKey);
      } catch (_) {}

      await refreshLocationPermissionStatus();
      if (!_locationWhenInUse || (!hasPirateWeatherKey && !hasRainbowAiKey)) {
        _log('Skipped scheduled $slotKey ($source): location or API keys not configured');
        return;
      }

      _log('Scheduled daily auto-send ($slotKey via $source): refreshing weather & radar...');
      startedRefresh = true;
      await refreshAll(forceFreshLocation: false);
    } finally {
      _armDartScheduleTimer();
      notifyListeners();
      if (defaultTargetPlatform == TargetPlatform.android && (startedRefresh || !_refreshing)) {
        try {
          await _channel.invokeMethod('releaseScheduledWakeLock');
        } catch (_) {}
      }
    }
  }

  @override
  void dispose() {
    _scheduleTimer?.cancel();
    super.dispose();
  }

  Future<void> setPirateWeatherKey(String rawKey) async {
    final trimmed = rawKey.trim();
    _pirateWeatherKey = trimmed;
    if (defaultTargetPlatform == TargetPlatform.android) {
      if (trimmed.isEmpty) {
        await _channel.invokeMethod('secureDelete', {'key': _keyPirateWeather});
      } else {
        await _channel.invokeMethod('secureSet', {
          'key': _keyPirateWeather,
          'value': trimmed,
        });
      }
    }
    _log('PirateWeather API key updated ($maskedPirateWeatherKey) in Android Keystore.');
    notifyListeners();
  }

  Future<void> setRainbowAiKey(String rawKey) async {
    final trimmed = rawKey.trim();
    _rainbowAiKey = trimmed;
    if (defaultTargetPlatform == TargetPlatform.android) {
      if (trimmed.isEmpty) {
        await _channel.invokeMethod('secureDelete', {'key': _keyRainbowAi});
      } else {
        await _channel.invokeMethod('secureSet', {
          'key': _keyRainbowAi,
          'value': trimmed,
        });
      }
    }
    _log('Rainbow.ai API key updated ($maskedRainbowAiKey) in Android Keystore.');
    notifyListeners();
  }

  Future<void> refreshLocationPermissionStatus() async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    final whenInUse = await Permission.locationWhenInUse.status;
    final always = await Permission.locationAlways.status;
    final newAlways = always.isGranted;
    final newWhen = whenInUse.isGranted || newAlways;
    if (newAlways != _locationAlways || newWhen != _locationWhenInUse) {
      _locationAlways = newAlways;
      _locationWhenInUse = newWhen;
      notifyListeners();
    }
  }

  /// Requests foreground location first, then upgrades to Always-on background location.
  Future<bool> requestAlwaysLocationPermission() async {
    if (defaultTargetPlatform != TargetPlatform.android) return false;
    var whenStatus = await Permission.locationWhenInUse.status;
    if (!whenStatus.isGranted) {
      whenStatus = await Permission.locationWhenInUse.request();
    }
    if (whenStatus.isGranted) {
      final alwaysStatus = await Permission.locationAlways.status;
      if (!alwaysStatus.isGranted) {
        await Permission.locationAlways.request();
      }
    } else if (whenStatus.isPermanentlyDenied) {
      await openAppSettings();
    }
    await refreshLocationPermissionStatus();
    return _locationWhenInUse;
  }

  Future<void> refreshAll({bool forceFreshLocation = false}) async {
    if (_refreshing) return;
    _refreshing = true;
    _lastError = null;
    notifyListeners();

    try {
      await refreshLocationPermissionStatus();
      if (!_locationWhenInUse) {
        final granted = await requestAlwaysLocationPermission();
        if (!granted) {
          _lastError = 'Location permission required';
          return;
        }
      }

      if (!hasPirateWeatherKey && !hasRainbowAiKey) {
        _lastError = 'Paste PirateWeather and/or Rainbow.ai API keys first';
        return;
      }

      final locMap = await _channel.invokeMapMethod<String, dynamic>(
        'getCurrentLocation',
        {'forceFresh': forceFreshLocation},
      );
      if (locMap == null) {
        _lastError = 'Could not read GPS location';
        return;
      }
      final lat = (locMap['lat'] as num).toDouble();
      final lon = (locMap['lon'] as num).toDouble();
      final place = (locMap['place'] as String?)?.trim() ?? '';
      _log('GPS fix: ${lat.toStringAsFixed(4)}, ${lon.toStringAsFixed(4)}'
          '${place.isNotEmpty ? " ($place)" : ""}');

      final errors = <String>[];

      if (hasPirateWeatherKey) {
        try {
          await _fetchPirateWeather(lat, lon, place);
        } catch (e) {
          final msg = 'PirateWeather: ${_redactSecrets(e.toString())}';
          errors.add(msg);
          _log(msg, isErr: true);
        }
      }

      if (hasRainbowAiKey) {
        try {
          await _fetchAndComposeRadar(lat, lon);
        } catch (e) {
          final msg = 'Rainbow.ai: ${_redactSecrets(e.toString())}';
          errors.add(msg);
          _log(msg, isErr: true);
        }
      }

      if (errors.isNotEmpty) {
        _lastError = errors.join('\n');
      }

      // Emit sanitized sample data strictly to logcat (never contains API keys)
      _dumpSanitizedSampleToLogcat();
      if ((_forecast != null || _radarPacked4bpp != null) && onDataUpdated != null) {
        await onDataUpdated!();
      }
    } catch (e) {
      _lastError = _redactSecrets(e.toString());
      _log('Weather refresh failed: $_lastError', isErr: true);
    } finally {
      _refreshing = false;
      notifyListeners();
    }
  }

  /// Fetches bytes from [uri]. When [allowNoContent] is true, HTTP 204 returns null (empty tile).
  Future<Uint8List?> _httpGetBytes(
    Uri uri, {
    Duration timeout = const Duration(seconds: 12),
    bool allowNoContent = false,
  }) async {
    final client = HttpClient();
    client.connectionTimeout = timeout;
    try {
      final req = await client.getUrl(uri).timeout(timeout);
      req.headers.set(
        HttpHeaders.userAgentHeader,
        'HasioSmartWatch/1.0 (personal smartwatch companion)',
      );
      final resp = await req.close().timeout(timeout);
      if (allowNoContent && resp.statusCode == 204) {
        await resp.drain<void>();
        return null;
      }
      final bytes = await consolidateHttpClientResponseBytes(resp).timeout(timeout);
      if (resp.statusCode != 200) {
        throw HttpException(
          'HTTP ${resp.statusCode} from ${uri.host}${_redactSecrets(uri.path)}',
        );
      }
      return bytes.isEmpty && allowNoContent ? null : bytes;
    } finally {
      client.close(force: true);
    }
  }

  Future<void> _fetchPirateWeather(double lat, double lon, String place) async {
    final uri = Uri.https(
      'api.pirateweather.net',
      '/forecast/$_pirateWeatherKey/${lat.toStringAsFixed(4)},${lon.toStringAsFixed(4)}',
      {
        'units': 'si',
        'exclude': 'flags',
      },
    );
    final bytes = await _httpGetBytes(uri);
    if (bytes == null) {
      throw const HttpException('Empty response from PirateWeather');
    }
    final j = jsonDecode(utf8.decode(bytes)) as Map<String, dynamic>;

    final cur = (j['currently'] as Map<String, dynamic>?) ?? const {};
    final minutely = (j['minutely'] as Map<String, dynamic>?) ?? const {};
    final hourly = (j['hourly'] as Map<String, dynamic>?) ?? const {};
    final daily = (j['daily'] as Map<String, dynamic>?) ?? const {};
    final dailyData = (daily['data'] as List<dynamic>?) ?? const [];
    final today = dailyData.isNotEmpty
        ? (dailyData.first as Map<String, dynamic>)
        : const <String, dynamic>{};

    final tempC = (cur['temperature'] as num?)?.toDouble() ?? 0.0;
    final feelsC = (cur['apparentTemperature'] as num?)?.toDouble() ?? tempC;
    final curProb = (cur['precipProbability'] as num?)?.toDouble() ?? 0.0;
    final curWindMs = (cur['windSpeed'] as num?)?.toDouble() ?? 0.0;
    final precipMmH = (cur['precipIntensity'] as num?)?.toDouble() ?? 0.0;
    final humPct = (((cur['humidity'] as num?)?.toDouble() ?? 0.0) * 100.0)
        .round()
        .clamp(0, 100);

    // Rolling next-24h stats from hourly.data[0..23] (PirateWeather units=si: m/s -> km/h)
    final hourlyData = (hourly['data'] as List<dynamic>?) ?? const [];
    double high24C = tempC;
    double low24C = tempC;
    double prob24 = curProb;
    double wind24Ms = curWindMs;
    if (hourlyData.isNotEmpty) {
      final n24 = math.min(24, hourlyData.length);
      for (int i = 0; i < n24; i++) {
        final h = hourlyData[i] as Map<String, dynamic>;
        final t = (h['temperature'] as num?)?.toDouble();
        if (t != null) {
          if (t > high24C) high24C = t;
          if (t < low24C) low24C = t;
        }
        final p = (h['precipProbability'] as num?)?.toDouble() ?? 0.0;
        if (p > prob24) prob24 = p;
        final w = (h['windSpeed'] as num?)?.toDouble() ?? 0.0;
        if (w > wind24Ms) wind24Ms = w;
      }
    } else {
      high24C = (today['temperatureHigh'] as num?)?.toDouble() ?? tempC;
      low24C = (today['temperatureLow'] as num?)?.toDouble() ?? tempC;
    }

    // Next-60-min stats from minutely.data[0..59] + hourly.data[0..1]
    final minutelyData = (minutely['data'] as List<dynamic>?) ?? const [];
    double prob60 = curProb;
    if (minutelyData.isNotEmpty) {
      final n60 = math.min(60, minutelyData.length);
      for (int i = 0; i < n60; i++) {
        final m = minutelyData[i] as Map<String, dynamic>;
        final p = (m['precipProbability'] as num?)?.toDouble() ?? 0.0;
        if (p > prob60) prob60 = p;
      }
    } else if (hourlyData.isNotEmpty) {
      final h0 = hourlyData.first as Map<String, dynamic>;
      final p0 = (h0['precipProbability'] as num?)?.toDouble() ?? 0.0;
      if (p0 > prob60) prob60 = p0;
    }

    double high60C = tempC;
    double low60C = tempC;
    double wind60Ms = curWindMs;
    for (int i = 0; i < math.min(2, hourlyData.length); i++) {
      final h = hourlyData[i] as Map<String, dynamic>;
      final t = (h['temperature'] as num?)?.toDouble();
      if (t != null) {
        if (t > high60C) high60C = t;
        if (t < low60C) low60C = t;
      }
      if (i == 0) {
        final w = (h['windSpeed'] as num?)?.toDouble() ?? 0.0;
        if (w > wind60Ms) wind60Ms = w;
      }
    }

    final precipProbPct = (prob24 * 100.0).round().clamp(0, 100);
    final precipProb60mPct = (prob60 * 100.0).round().clamp(0, 100);
    final windKmh = wind24Ms * 3.6;
    final wind60mKmh = wind60Ms * 3.6;

    final curSummary = ((cur['summary'] as String?) ?? '').trim();
    final minutelySummary = ((minutely['summary'] as String?) ?? '').trim();
    final hourlySummary = ((hourly['summary'] as String?) ?? '').trim();
    final todaySummary = ((today['summary'] as String?) ?? '').trim();
    final daySummary = hourlySummary.isNotEmpty
        ? hourlySummary
        : (todaySummary.isNotEmpty ? todaySummary : curSummary);
    final icon = ((cur['icon'] as String?) ?? '').trim();

    _forecast = HasioWeatherForecast(
      tempC: tempC,
      feelsLikeC: feelsC,
      highC: high24C,
      lowC: low24C,
      precipProbPct: precipProbPct,
      precipIntensityMmH: precipMmH,
      windKmh: windKmh,
      high60mC: high60C,
      low60mC: low60C,
      precipProb60mPct: precipProb60mPct,
      wind60mKmh: wind60mKmh,
      humidityPct: humPct,
      currentCondition: curSummary,
      daySummary: daySummary,
      minutelySummary: minutelySummary.isNotEmpty ? minutelySummary : curSummary,
      icon: icon,
      lat: lat,
      lon: lon,
      placeName: place,
      fetchedAt: DateTime.now(),
    );

    _lastPirateRawSanitized = {
      'latitude': double.parse(lat.toStringAsFixed(3)),
      'longitude': double.parse(lon.toStringAsFixed(3)),
      'timezone': j['timezone'],
      'currently': cur,
      'minutely_summary': (j['minutely'] as Map<String, dynamic>?)?['summary'],
      'hourly_summary': hourlySummary,
      'daily_today_summary': todaySummary,
    };

    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_prefCachedForecast, jsonEncode(_forecast!.toJson()));
    } catch (_) {}

    _log('PirateWeather OK: ${tempC.toStringAsFixed(1)}°C, rain $precipProbPct%, "$daySummary"');
  }

  /// Converts (lat, lon) to global Web Mercator pixel coordinates at [zoom] (256 px/tile).
  static ({double px, double py}) _latLonToMercatorPx(
    double lat,
    double lon,
    int zoom,
  ) {
    final n = (1 << zoom).toDouble();
    final latRad = lat.clamp(-85.0511, 85.0511) * math.pi / 180.0;
    final xTile = (lon + 180.0) / 360.0 * n;
    final yTile =
        (1.0 - math.log(math.tan(latRad) + 1.0 / math.cos(latRad)) / math.pi) /
            2.0 *
            n;
    return (px: xTile * 256.0, py: yTile * 256.0);
  }

  Future<int> _resolveRainbowSnapshotTs() async {
    try {
      final snapUri = Uri.https(
        'api.rainbow.ai',
        '/tiles/v1/snapshot',
        {'token': _rainbowAiKey},
      );
      final snapBytes = await _httpGetBytes(snapUri);
      if (snapBytes != null) {
        final snapJson = jsonDecode(utf8.decode(snapBytes)) as Map<String, dynamic>;
        final ts = (snapJson['snapshot'] as num?)?.toInt();
        if (ts != null && ts > 0) return ts;
      }
    } catch (e) {
      _log('Rainbow.ai /snapshot fallback (${_redactSecrets(e.toString())})');
    }
    // Same fallback calculation as rain_radar/server/main.py: 8 min behind UTC, floored to 10 min
    final utc = DateTime.now().toUtc().subtract(const Duration(minutes: 8));
    final floored = DateTime.utc(
      utc.year,
      utc.month,
      utc.day,
      utc.hour,
      (utc.minute ~/ 10) * 10,
    );
    return floored.millisecondsSinceEpoch ~/ 1000;
  }

  File? _tileCacheFileFor(String mapKey) {
    final dir = _tileCacheDir;
    if (dir == null) return null;
    final safeName = mapKey.replaceAll('/', '_');
    return File('${dir.path}/$safeName.png');
  }

  Future<Uint8List?> _readCachedMapTile(String mapKey) async {
    final mem = _mapTileCache[mapKey];
    if (mem != null && mem.isNotEmpty) return mem;
    final file = _tileCacheFileFor(mapKey);
    if (file == null) return null;
    try {
      if (!await file.exists()) return null;
      final stat = await file.stat();
      if (DateTime.now().difference(stat.modified) > mapTileCacheTtl) {
        unawaited(file.delete().catchError((_) => file));
        return null;
      }
      final bytes = await file.readAsBytes();
      if (bytes.isEmpty) return null;
      _mapTileCache[mapKey] = bytes;
      return bytes;
    } catch (_) {
      return null;
    }
  }

  Future<void> _writeCachedMapTile(String mapKey, Uint8List bytes) async {
    _mapTileCache[mapKey] = bytes;
    final dir = _tileCacheDir;
    final file = _tileCacheFileFor(mapKey);
    if (dir == null || file == null) return;
    try {
      if (!await dir.exists()) {
        await dir.create(recursive: true);
      }
      await file.writeAsBytes(bytes, flush: true);
      await _pruneDiskTileCache(dir);
    } catch (_) {}
  }

  Future<void> _pruneDiskTileCache(Directory dir) async {
    try {
      final entries = <({File file, DateTime modified})>[];
      final now = DateTime.now();
      await for (final ent in dir.list()) {
        if (ent is! File) continue;
        final st = await ent.stat();
        if (now.difference(st.modified) > mapTileCacheTtl) {
          await ent.delete();
        } else {
          entries.add((file: ent, modified: st.modified));
        }
      }
      if (entries.length > maxCachedMapTiles) {
        entries.sort((a, b) => a.modified.compareTo(b.modified));
        final toDelete = entries.length - maxCachedMapTiles;
        for (int i = 0; i < toDelete; i++) {
          await entries[i].file.delete();
        }
      }
    } catch (_) {}
  }

  Future<void> _fetchAndComposeRadar(double lat, double lon) async {
    final snapTs = await _resolveRainbowSnapshotTs();
    final nowUtcSec = DateTime.now().toUtc().millisecondsSinceEpoch ~/ 1000;
    final nowOffsetSec = (snapTs + 600 < nowUtcSec) ? 600 : 0;
    const fcstOffsetSec = 1800;

    final center = _latLonToMercatorPx(lat, lon, radarZoom);
    final originPxX = center.px.round() - radarPinX;
    final originPxY = center.py.round() - radarPinY;

    final tx0 = (originPxX / 256.0).floor();
    final tx1 = ((originPxX + radarWidth - 1) / 256.0).floor();
    final ty0 = (originPxY / 256.0).floor();
    final ty1 = ((originPxY + radarHeight - 1) / 256.0).floor();
    const maxTile = (1 << radarZoom) - 1;

    final coords = <(int tx, int wrappedTx, int ty)>[];
    for (int tx = tx0; tx <= tx1; tx++) {
      final wrappedTx = ((tx % (1 << radarZoom)) + (1 << radarZoom)) % (1 << radarZoom);
      for (int ty = ty0; ty <= ty1; ty++) {
        if (ty < 0 || ty > maxTile) continue;
        coords.add((tx, wrappedTx, ty));
      }
    }

    final mapTiles = <Map<String, dynamic>>[];
    final nowTiles = <Map<String, dynamic>>[];
    final fcstTiles = <Map<String, dynamic>>[];
    int mapCacheHits = 0;

    await Future.wait(coords.map((c) async {
      final (tx, wrappedTx, ty) = c;

      // 1. OpenStreetMap lossless PNG basemap (memory + 30-day persistent disk cache)
      final mapKey = 'osm/$radarZoom/$wrappedTx/$ty';
      Uint8List? mapBytes = await _readCachedMapTile(mapKey);
      if (mapBytes != null) {
        mapCacheHits++;
      } else {
        final mapUri = Uri.https(
          'tile.openstreetmap.org',
          '/$radarZoom/$wrappedTx/$ty.png',
        );
        try {
          mapBytes = await _httpGetBytes(mapUri);
          if (mapBytes != null) {
            await _writeCachedMapTile(mapKey, mapBytes);
          }
        } catch (e) {
          _log('Basemap $mapKey warning: $e');
        }
      }
      if (mapBytes != null) {
        mapTiles.add({'tx': tx, 'ty': ty, 'bytes': mapBytes});
      }

      // 2. Rainbow.ai Now precip tile (204 = dry/empty tile)
      final nowUri = Uri.https(
        'api.rainbow.ai',
        '/tiles/v1/precip/$snapTs/$nowOffsetSec/$radarZoom/$wrappedTx/$ty',
        {'token': _rainbowAiKey, 'color': 'dbz_u8'},
      );
      final nowBytes = await _httpGetBytes(nowUri, allowNoContent: true);
      if (nowBytes != null) {
        nowTiles.add({'tx': tx, 'ty': ty, 'bytes': nowBytes});
      }

      // 3. Rainbow.ai +30m forecast precip tile (204 = dry/empty tile)
      final fcstUri = Uri.https(
        'api.rainbow.ai',
        '/tiles/v1/precip/$snapTs/$fcstOffsetSec/$radarZoom/$wrappedTx/$ty',
        {'token': _rainbowAiKey, 'color': 'dbz_u8'},
      );
      final fcstBytes = await _httpGetBytes(fcstUri, allowNoContent: true);
      if (fcstBytes != null) {
        fcstTiles.add({'tx': tx, 'ty': ty, 'bytes': fcstBytes});
      }
    }));

    final composed = await _channel.invokeMapMethod<String, dynamic>(
      'composeRadarFrame',
      {
        'width': radarWidth,
        'height': radarHeight,
        'originPxX': originPxX,
        'originPxY': originPxY,
        'centerX': radarPinX,
        'centerY': radarPinY,
        'mapTiles': mapTiles,
        'nowTiles': nowTiles,
        'fcstTiles': fcstTiles,
      },
    );

    if (composed == null) {
      throw StateError('Native radar compositor returned null');
    }

    _radarPacked4bpp = composed['packed4bpp'] as Uint8List?;
    _radarPreviewPng = composed['previewPng'] as Uint8List?;
    _rainNowPixels = (composed['rainNowPixels'] as num?)?.toInt() ?? 0;
    _rainFcstPixels = (composed['rainFcstPixels'] as num?)?.toInt() ?? 0;
    _radarSnapshotTs = snapTs;
    _radarNowOffsetSec = nowOffsetSec;
    _radarForecastOffsetSec = fcstOffsetSec;
    _radarFetchedAt = DateTime.now();

    if (_radarPreviewPng != null && _radarFetchedAt != null) {
      _recordRadarHistoryFrame(
        HasioRadarHistoryEntry(
          fetchedAt: _radarFetchedAt!,
          snapshotTs: _radarSnapshotTs,
          rainNowPixels: _rainNowPixels,
          rainFcstPixels: _rainFcstPixels,
          previewPng: _radarPreviewPng!,
        ),
      );
    }

    try {
      final prefs = await SharedPreferences.getInstance();
      if (_radarPreviewPng != null) {
        await prefs.setString(_prefCachedRadarPreview, base64Encode(_radarPreviewPng!));
      }
      if (_radarPacked4bpp != null) {
        await prefs.setString(_prefCachedRadarPacked, base64Encode(_radarPacked4bpp!));
      }
      await prefs.setString(
        _prefCachedRadarMeta,
        jsonEncode({
          'fetchedAtMs': _radarFetchedAt!.millisecondsSinceEpoch,
          'rainNowPixels': _rainNowPixels,
          'rainFcstPixels': _rainFcstPixels,
          'snapshotTs': _radarSnapshotTs,
        }),
      );
      await prefs.setString(
        _prefRadarHistory,
        jsonEncode(_radarHistory.map((e) => e.toJson()).toList()),
      );
    } catch (_) {}

    _log('Rainbow.ai radar OK: z$radarZoom (${mapTiles.length} map [$mapCacheHits cached] / ${nowTiles.length} now / ${fcstTiles.length} +30m tiles), '
        'rain px now=$_rainNowPixels +30m=$_rainFcstPixels');
  }

  /// Formats compact `WEATHER:...` wire metadata for the Hasio Command BLE characteristic.
  String? buildWatchWireMeta() {
    final f = _forecast;
    if (f == null) return null;
    final t10 = (f.tempC * 10.0).round();
    final f10 = (f.feelsLikeC * 10.0).round();
    final hi10 = (f.highC * 10.0).round();
    final lo10 = (f.lowC * 10.0).round();
    final rain = f.precipProbPct.clamp(0, 100);
    final wind = f.windKmh.round().clamp(0, 999);
    final latestAt = (_radarFetchedAt != null && _radarFetchedAt!.isAfter(f.fetchedAt))
        ? _radarFetchedAt!
        : f.fetchedAt;
    final unixS = latestAt.millisecondsSinceEpoch ~/ 1000;
    String clean(String s, int maxLen) {
      final sb = StringBuffer();
      for (final r in s.runes) {
        if (r == 0x7C) {
          sb.write('/');
        } else if (r == 0x0A || r == 0x0D || r == 0x09) {
          sb.write(' ');
        } else if (r == 0x2013 || r == 0x2014) {
          sb.write('-');
        } else if (r == 0x2018 || r == 0x2019) {
          sb.write("'");
        } else if (r >= 32 && r <= 126) {
          sb.writeCharCode(r);
        }
      }
      final t = sb.toString().trim();
      return t.length > maxLen ? t.substring(0, maxLen) : t;
    }

    final hi60 = (f.high60mC * 10.0).round();
    final lo60 = (f.low60mC * 10.0).round();
    final rain60 = f.precipProb60mPct.clamp(0, 100);
    final wind60 = f.wind60mKmh.round().clamp(0, 999);

    final icon = clean(f.icon, 20);
    final place = clean(
      f.placeName.isNotEmpty
          ? f.placeName
          : '${f.lat.toStringAsFixed(2)}, ${f.lon.toStringAsFixed(2)}',
      22,
    );
    final header = 'WEATHER:$t10:$f10:$hi10:$lo10:$rain:$wind:$unixS:$icon|$place|';
    final stats60mSuffix = '|$hi60:$lo60:$rain60:$wind60';
    // Keep total BLE write <= 240 bytes with 24h & 60m summaries + 60m stats all intact
    final avail = math.max(32, 240 - header.length - stats60mSuffix.length - 1);
    final max24h = math.min(80, (avail * 55) ~/ 100);
    final summary24h = clean(
      f.daySummary.isNotEmpty ? f.daySummary : f.currentCondition,
      max24h,
    );
    final max60m = math.max(16, avail - summary24h.length);
    final summary60m = clean(
      f.minutelySummary.isNotEmpty ? f.minutelySummary : f.currentCondition,
      max60m,
    );
    return '$header$summary24h|$summary60m$stats60mSuffix';
  }

  /// Logs sanitized forecast + quantized watch radar payload to Android logcat (no API keys).
  void _dumpSanitizedSampleToLogcat() {
    if (_forecast != null) {
      debugPrint('[WEATHER_SAMPLE_FORECAST] ${jsonEncode(_forecast!.toJson())}');
    }
    if (_lastPirateRawSanitized != null) {
      final raw = jsonEncode(_lastPirateRawSanitized);
      const chunk = 700;
      for (int i = 0; i < raw.length; i += chunk) {
        final end = math.min(i + chunk, raw.length);
        debugPrint('[WEATHER_SAMPLE_RAW:${i ~/ chunk}] ${raw.substring(i, end)}');
      }
    }
    if (_radarPacked4bpp != null) {
      final b64 = base64Encode(_radarPacked4bpp!);
      debugPrint(
        '[WEATHER_SAMPLE_RADAR_META] w=$radarWidth h=$radarHeight z=$radarZoom '
        'snap=$_radarSnapshotTs nowOff=$_radarNowOffsetSec fcstOff=$_radarForecastOffsetSec '
        'nowPx=$_rainNowPixels fcstPx=$_rainFcstPixels b64Len=${b64.length}',
      );
      const chunk = 700;
      for (int i = 0; i < b64.length; i += chunk) {
        final end = math.min(i + chunk, b64.length);
        debugPrint('[WEATHER_SAMPLE_RADAR_4BPP:${i ~/ chunk}] ${b64.substring(i, end)}');
      }
      debugPrint('[WEATHER_SAMPLE_RADAR_END]');
    }
  }
}
