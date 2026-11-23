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
  final int humidityPct;
  final String currentCondition;
  final String daySummary;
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
    required this.humidityPct,
    required this.currentCondition,
    required this.daySummary,
    required this.icon,
    required this.lat,
    required this.lon,
    required this.placeName,
    required this.fetchedAt,
  });

  Map<String, dynamic> toJson() => {
        'tempC': tempC,
        'feelsLikeC': feelsLikeC,
        'highC': highC,
        'lowC': lowC,
        'precipProbPct': precipProbPct,
        'precipIntensityMmH': precipIntensityMmH,
        'windKmh': windKmh,
        'humidityPct': humidityPct,
        'currentCondition': currentCondition,
        'daySummary': daySummary,
        'icon': icon,
        'lat': lat,
        'lon': lon,
        'placeName': placeName,
        'fetchedAtMs': fetchedAt.millisecondsSinceEpoch,
      };

  factory HasioWeatherForecast.fromJson(Map<String, dynamic> j) {
    return HasioWeatherForecast(
      tempC: (j['tempC'] as num?)?.toDouble() ?? 0.0,
      feelsLikeC: (j['feelsLikeC'] as num?)?.toDouble() ?? 0.0,
      highC: (j['highC'] as num?)?.toDouble() ?? 0.0,
      lowC: (j['lowC'] as num?)?.toDouble() ?? 0.0,
      precipProbPct: (j['precipProbPct'] as num?)?.toInt() ?? 0,
      precipIntensityMmH: (j['precipIntensityMmH'] as num?)?.toDouble() ?? 0.0,
      windKmh: (j['windKmh'] as num?)?.toDouble() ?? 0.0,
      humidityPct: (j['humidityPct'] as num?)?.toInt() ?? 0,
      currentCondition: (j['currentCondition'] as String?) ?? '',
      daySummary: (j['daySummary'] as String?) ?? '',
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

class HasioWeatherService extends ChangeNotifier {
  static const MethodChannel _channel =
      MethodChannel('com.hasio.hasio_companion/weather');
  static const String _keyPirateWeather = 'pirate_weather_api_key';
  static const String _keyRainbowAi = 'rainbow_ai_api_key';
  static const String _prefCachedForecast = 'hasio_cached_weather_forecast';

  static const int radarWidth = 176;
  static const int radarHeight = 152;
  static const int radarZoom = 7; // ~135 km x 116 km centered on phone (1:1 tile px)

  final void Function(String category, String message)? onLog;

  String _pirateWeatherKey = '';
  String _rainbowAiKey = '';
  HasioWeatherForecast? _forecast;
  Map<String, dynamic>? _lastPirateRawSanitized;

  Uint8List? _radarPacked4bpp;
  Uint8List? _radarPreviewPng;
  Uint8List? _radarCompositePng;
  Uint8List? _radarMapCropPng;
  Uint8List? _radarNowCropPng;
  Uint8List? _radarFcstCropPng;
  DateTime? _radarFetchedAt;
  int _radarSnapshotTs = 0;
  int _radarNowOffsetSec = 0;
  int _radarForecastOffsetSec = 1800;
  int _rainNowPixels = 0;
  int _rainFcstPixels = 0;

  bool _refreshing = false;
  String? _lastError;
  String? _lastSamplePath;
  bool _locationWhenInUse = false;
  bool _locationAlways = false;

  // In-memory cache of CartoDB Positron basemap PNGs keyed by "z/x/y"
  final Map<String, Uint8List> _mapTileCache = {};

  HasioWeatherService({this.onLog});

  bool get hasPirateWeatherKey => _pirateWeatherKey.isNotEmpty;
  bool get hasRainbowAiKey => _rainbowAiKey.isNotEmpty;
  String get maskedPirateWeatherKey => _maskApiKey(_pirateWeatherKey);
  String get maskedRainbowAiKey => _maskApiKey(_rainbowAiKey);

  HasioWeatherForecast? get forecast => _forecast;
  Uint8List? get radarPacked4bpp => _radarPacked4bpp;
  Uint8List? get radarPreviewPng => _radarPreviewPng;
  DateTime? get radarFetchedAt => _radarFetchedAt;
  int get rainNowPixels => _rainNowPixels;
  int get rainFcstPixels => _rainFcstPixels;
  bool get refreshing => _refreshing;
  String? get lastError => _lastError;
  String? get lastSamplePath => _lastSamplePath;
  bool get locationWhenInUse => _locationWhenInUse;
  bool get locationAlways => _locationAlways;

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
    }

    try {
      final prefs = await SharedPreferences.getInstance();
      final cachedJson = prefs.getString(_prefCachedForecast);
      if (cachedJson != null && cachedJson.isNotEmpty) {
        _forecast = HasioWeatherForecast.fromJson(
          jsonDecode(cachedJson) as Map<String, dynamic>,
        );
      }
    } catch (_) {}

    notifyListeners();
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

      if (hasPirateWeatherKey) {
        await _fetchPirateWeather(lat, lon, place);
      }

      if (hasRainbowAiKey) {
        await _fetchAndComposeRadar(lat, lon);
      }
    } catch (e) {
      _lastError = _redactSecrets(e.toString());
      _log('Weather refresh failed: $_lastError', isErr: true);
    } finally {
      _refreshing = false;
      notifyListeners();
    }
  }

  Future<Uint8List> _httpGetBytes(
    Uri uri, {
    Duration timeout = const Duration(seconds: 12),
    Map<String, String>? headers,
  }) async {
    final client = HttpClient();
    client.connectionTimeout = timeout;
    try {
      final req = await client.getUrl(uri).timeout(timeout);
      req.headers.set(HttpHeaders.userAgentHeader, 'HasioCompanion/1.0');
      headers?.forEach((k, v) => req.headers.set(k, v));
      final resp = await req.close().timeout(timeout);
      final bytes = await consolidateHttpClientResponseBytes(resp).timeout(timeout);
      if (resp.statusCode != 200) {
        throw HttpException('HTTP ${resp.statusCode} from ${uri.host}${_redactSecrets(uri.path)}');
      }
      return bytes;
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
    final j = jsonDecode(utf8.decode(bytes)) as Map<String, dynamic>;

    final cur = (j['currently'] as Map<String, dynamic>?) ?? const {};
    final hourly = (j['hourly'] as Map<String, dynamic>?) ?? const {};
    final daily = (j['daily'] as Map<String, dynamic>?) ?? const {};
    final dailyData = (daily['data'] as List<dynamic>?) ?? const [];
    final today = dailyData.isNotEmpty
        ? (dailyData.first as Map<String, dynamic>)
        : const <String, dynamic>{};

    final tempC = (cur['temperature'] as num?)?.toDouble() ?? 0.0;
    final feelsC = (cur['apparentTemperature'] as num?)?.toDouble() ?? tempC;
    final highC = (today['temperatureHigh'] as num?)?.toDouble() ?? tempC;
    final lowC = (today['temperatureLow'] as num?)?.toDouble() ?? tempC;

    // Max precip probability over next 6 hours (more useful than instantaneous 0% right before rain)
    double bestProb = (cur['precipProbability'] as num?)?.toDouble() ?? 0.0;
    final hourlyData = (hourly['data'] as List<dynamic>?) ?? const [];
    for (int i = 0; i < math.min(6, hourlyData.length); i++) {
      final h = hourlyData[i] as Map<String, dynamic>;
      final p = (h['precipProbability'] as num?)?.toDouble() ?? 0.0;
      if (p > bestProb) bestProb = p;
    }
    final precipProbPct = (bestProb * 100.0).round().clamp(0, 100);
    final precipMmH = (cur['precipIntensity'] as num?)?.toDouble() ?? 0.0;
    // PirateWeather units=si returns windSpeed in m/s -> convert to km/h
    final windMs = (cur['windSpeed'] as num?)?.toDouble() ?? 0.0;
    final windKmh = windMs * 3.6;
    final humPct = (((cur['humidity'] as num?)?.toDouble() ?? 0.0) * 100.0)
        .round()
        .clamp(0, 100);

    final curSummary = ((cur['summary'] as String?) ?? '').trim();
    final hourlySummary = ((hourly['summary'] as String?) ?? '').trim();
    final todaySummary = ((today['summary'] as String?) ?? '').trim();
    final daySummary = hourlySummary.isNotEmpty
        ? hourlySummary
        : (todaySummary.isNotEmpty ? todaySummary : curSummary);
    final icon = ((cur['icon'] as String?) ?? '').trim();

    _forecast = HasioWeatherForecast(
      tempC: tempC,
      feelsLikeC: feelsC,
      highC: highC,
      lowC: lowC,
      precipProbPct: precipProbPct,
      precipIntensityMmH: precipMmH,
      windKmh: windKmh,
      humidityPct: humPct,
      currentCondition: curSummary,
      daySummary: daySummary,
      icon: icon,
      lat: lat,
      lon: lon,
      placeName: place,
      fetchedAt: DateTime.now(),
    );

    // Keep sanitized copy (round lat/lon slightly for privacy if needed, no key anywhere)
    _lastPirateRawSanitized = {
      'latitude': double.parse(lat.toStringAsFixed(3)),
      'longitude': double.parse(lon.toStringAsFixed(3)),
      'timezone': j['timezone'],
      'currently': cur,
      'minutely_summary': (j['minutely'] as Map<String, dynamic>?)?['summary'],
      'hourly_summary': hourlySummary,
      'hourly_next6': hourlyData.take(6).toList(),
      'daily_today': today,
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

  Future<void> _fetchAndComposeRadar(double lat, double lon) async {
    // 1. Fetch latest Rainbow.ai snapshot timestamp
    final snapUri = Uri.https(
      'api.rainbow.ai',
      '/tiles/v1/snapshot',
      {'token': _rainbowAiKey},
    );
    final snapBytes = await _httpGetBytes(snapUri);
    final snapJson = jsonDecode(utf8.decode(snapBytes)) as Map<String, dynamic>;
    final snapTs = (snapJson['snapshot'] as num).toInt();

    final nowUtcSec = DateTime.now().toUtc().millisecondsSinceEpoch ~/ 1000;
    // Same two-layer timing as rain_radar/server/main.py: now (0 or 600s) + 30 min (1800s)
    final nowOffsetSec = (snapTs + 600 < nowUtcSec) ? 600 : 0;
    const fcstOffsetSec = 1800;

    // 2. Determine minimal set of Web Mercator tiles (1..4 tiles) covering 176x152 around phone
    final center = _latLonToMercatorPx(lat, lon, radarZoom);
    final originPxX = center.px.round() - (radarWidth ~/ 2);
    final originPxY = center.py.round() - (radarHeight ~/ 2);

    final tx0 = (originPxX / 256.0).floor();
    final tx1 = ((originPxX + radarWidth - 1) / 256.0).floor();
    final ty0 = (originPxY / 256.0).floor();
    final ty1 = ((originPxY + radarHeight - 1) / 256.0).floor();
    const maxTile = (1 << radarZoom) - 1;

    final mapTiles = <Map<String, dynamic>>[];
    final nowTiles = <Map<String, dynamic>>[];
    final fcstTiles = <Map<String, dynamic>>[];

    for (int tx = tx0; tx <= tx1; tx++) {
      final wrappedTx = ((tx % (1 << radarZoom)) + (1 << radarZoom)) % (1 << radarZoom);
      for (int ty = ty0; ty <= ty1; ty++) {
        if (ty < 0 || ty > maxTile) continue;

        // CartoDB Positron Light (cached in memory per z/x/y)
        final mapKey = '$radarZoom/$wrappedTx/$ty';
        Uint8List? mapBytes = _mapTileCache[mapKey];
        if (mapBytes == null) {
          final sub = ['a', 'b', 'c'][(wrappedTx + ty) % 3];
          final mapUri = Uri.https(
            '$sub.basemaps.cartocdn.com',
            '/light_nolabels/$radarZoom/$wrappedTx/$ty.png',
          );
          try {
            mapBytes = await _httpGetBytes(mapUri);
            _mapTileCache[mapKey] = mapBytes;
          } catch (e) {
            _log('Basemap tile $mapKey fetch warning: $e');
          }
        }
        if (mapBytes != null) {
          mapTiles.add({'tx': tx, 'ty': ty, 'bytes': mapBytes});
        }

        // Rainbow.ai Now precip tile (dbz_u8)
        final nowUri = Uri.https(
          'api.rainbow.ai',
          '/tiles/v1/precip/$snapTs/$nowOffsetSec/$radarZoom/$wrappedTx/$ty',
          {'token': _rainbowAiKey, 'color': 'dbz_u8'},
        );
        final nowBytes = await _httpGetBytes(nowUri);
        nowTiles.add({'tx': tx, 'ty': ty, 'bytes': nowBytes});

        // Rainbow.ai +30m forecast precip tile (dbz_u8)
        final fcstUri = Uri.https(
          'api.rainbow.ai',
          '/tiles/v1/precip/$snapTs/$fcstOffsetSec/$radarZoom/$wrappedTx/$ty',
          {'token': _rainbowAiKey, 'color': 'dbz_u8'},
        );
        final fcstBytes = await _httpGetBytes(fcstUri);
        fcstTiles.add({'tx': tx, 'ty': ty, 'bytes': fcstBytes});
      }
    }

    // 3. Composite + quantize natively in Android Bitmap / MIP 8-color space
    final composed = await _channel.invokeMapMethod<String, dynamic>(
      'composeRadarFrame',
      {
        'width': radarWidth,
        'height': radarHeight,
        'originPxX': originPxX,
        'originPxY': originPxY,
        'centerX': radarWidth ~/ 2,
        'centerY': radarHeight ~/ 2,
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
    _radarCompositePng = composed['compositePng'] as Uint8List?;
    _radarMapCropPng = composed['mapCropPng'] as Uint8List?;
    _radarNowCropPng = composed['nowCropPng'] as Uint8List?;
    _radarFcstCropPng = composed['fcstCropPng'] as Uint8List?;
    _rainNowPixels = (composed['rainNowPixels'] as num?)?.toInt() ?? 0;
    _rainFcstPixels = (composed['rainFcstPixels'] as num?)?.toInt() ?? 0;
    _radarSnapshotTs = snapTs;
    _radarNowOffsetSec = nowOffsetSec;
    _radarForecastOffsetSec = fcstOffsetSec;
    _radarFetchedAt = DateTime.now();

    _log('Rainbow.ai radar OK: z$radarZoom (${mapTiles.length} tiles), '
        'rain px now=$_rainNowPixels +30m=$_rainFcstPixels');
  }

  /// Saves sanitized sample data (no API keys!) into app external storage for `adb pull` into sim.
  Future<String?> exportSampleForSim() async {
    if (_forecast == null && _radarPacked4bpp == null) {
      return null;
    }
    final files = <String, dynamic>{};
    if (_forecast != null) {
      files['weather_parsed.json'] = const JsonEncoder.withIndent('  ').convert({
        'forecast': _forecast!.toJson(),
        'radar_meta': {
          'width': radarWidth,
          'height': radarHeight,
          'zoom': radarZoom,
          'snapshot_ts': _radarSnapshotTs,
          'now_offset_sec': _radarNowOffsetSec,
          'forecast_offset_sec': _radarForecastOffsetSec,
          'rain_now_pixels': _rainNowPixels,
          'rain_fcst_pixels': _rainFcstPixels,
        },
      });
    }
    if (_lastPirateRawSanitized != null) {
      files['pirateweather_sample.json'] =
          const JsonEncoder.withIndent('  ').convert(_lastPirateRawSanitized);
    }
    if (_radarPacked4bpp != null) {
      files['radar_176x152_4bpp.bin'] = _radarPacked4bpp!;
    }
    if (_radarPreviewPng != null) {
      files['radar_mip_preview.png'] = _radarPreviewPng!;
    }
    if (_radarCompositePng != null) {
      files['radar_composite.png'] = _radarCompositePng!;
    }
    if (_radarMapCropPng != null) {
      files['radar_basemap_crop.png'] = _radarMapCropPng!;
    }
    if (_radarNowCropPng != null) {
      files['radar_precip_now_crop.png'] = _radarNowCropPng!;
    }
    if (_radarFcstCropPng != null) {
      files['radar_precip_fcst_crop.png'] = _radarFcstCropPng!;
    }

    final dir = await _channel.invokeMethod<String>(
      'saveWeatherSample',
      {'files': files},
    );
    _lastSamplePath = dir;
    _log('Exported ${files.length} sanitized sim sample files -> $dir');
    notifyListeners();
    return dir;
  }
}
