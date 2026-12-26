import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// Fetches NASA SVS Dial-A-Moon hourly renders (no API key), dithers them to a
/// crisp 144x144 1-bpp monochrome bitmap via native Android, caches locally,
/// and signals when a fresh frame is ready to push to the watch over BLE.
class HasioMoonService extends ChangeNotifier {
  static const MethodChannel _channel =
      MethodChannel('com.hasio.hasio_companion/weather');

  static const String _manifestUrl =
      'https://science.nasa.gov/specials/apps/dial-a-moon/jsons/manifest.json';
  static const String _defaultFrameBaseUrl =
      'https://assets.science.nasa.gov/content/dam/science/cds/svs/';

  static const String _prefManifestJson = 'hasio_moon_manifest_json_v1';
  static const String _prefManifestFetchedMs = 'hasio_moon_manifest_fetched_ms_v1';
  static const String _prefMoonPacked1bpp = 'hasio_moon_packed_1bpp_v1_b64';
  static const String _prefMoonPreviewPng = 'hasio_moon_preview_png_v1_b64';
  static const String _prefMoonMeta = 'hasio_moon_meta_v1';

  static const Duration _manifestCacheTtl = Duration(days: 30);

  static const int moonSize = 144;
  static const int moonRowBytes = 18; // 144 / 8
  static const int moonBytes = moonSize * moonRowBytes; // 2,592 B

  final void Function(String category, String message)? onLog;
  final double? Function()? getLatitude;
  Future<void> Function()? onMoonUpdated;

  Uint8List? _packed1bpp;
  Uint8List? _previewPng;
  DateTime? _fetchedAt;
  String _frameDateKey = '';
  String _orientation = 'north';
  int _frameNumber = 0;
  String _lastWatchPushDateKey = '';
  bool _refreshing = false;
  String? _lastError;

  Map<String, dynamic>? _manifest;
  DateTime? _manifestFetchedAt;

  HasioMoonService({this.onLog, this.getLatitude});

  Uint8List? get packed1bpp => _packed1bpp;
  Uint8List? get previewPng => _previewPng;
  DateTime? get fetchedAt => _fetchedAt;
  String get frameDateKey => _frameDateKey;
  String get orientation => _orientation;
  int get frameNumber => _frameNumber;
  bool get refreshing => _refreshing;
  String? get lastError => _lastError;

  static String dateKeyFor(DateTime localDt) {
    final y = localDt.year.toString().padLeft(4, '0');
    final m = localDt.month.toString().padLeft(2, '0');
    final d = localDt.day.toString().padLeft(2, '0');
    return '$y-$m-$d';
  }

  /// True if we have never fetched a moon bitmap or haven't fetched one today.
  bool get isDueForDailyRefresh {
    if (_packed1bpp == null || _packed1bpp!.length != moonBytes) {
      return true;
    }
    return _frameDateKey != dateKeyFor(DateTime.now());
  }

  /// True if we have a valid moon bitmap that hasn't been pushed for its date yet.
  bool get needsWatchPush {
    return _packed1bpp != null &&
        _packed1bpp!.length == moonBytes &&
        _frameDateKey.isNotEmpty &&
        _lastWatchPushDateKey != _frameDateKey;
  }

  void _log(String msg, {bool isErr = false}) {
    onLog?.call(isErr ? 'ERR' : 'TELEM', '[MOON] $msg');
    debugPrint('[MOON] $msg');
  }

  Future<void> init() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      final manifestStr = prefs.getString(_prefManifestJson);
      final manifestMs = prefs.getInt(_prefManifestFetchedMs) ?? 0;
      if (manifestStr != null && manifestStr.isNotEmpty) {
        _manifest = jsonDecode(manifestStr) as Map<String, dynamic>;
        if (manifestMs > 0) {
          _manifestFetchedAt = DateTime.fromMillisecondsSinceEpoch(manifestMs);
        }
      }

      final packedB64 = prefs.getString(_prefMoonPacked1bpp);
      if (packedB64 != null && packedB64.isNotEmpty) {
        final raw = base64Decode(packedB64);
        if (raw.length == moonBytes) {
          _packed1bpp = raw;
        }
      }
      final prevB64 = prefs.getString(_prefMoonPreviewPng);
      if (prevB64 != null && prevB64.isNotEmpty) {
        _previewPng = base64Decode(prevB64);
      }
      final metaStr = prefs.getString(_prefMoonMeta);
      if (metaStr != null && metaStr.isNotEmpty) {
        final m = jsonDecode(metaStr) as Map<String, dynamic>;
        final tsMs = (m['fetchedAtMs'] as num?)?.toInt() ?? 0;
        if (tsMs > 0) {
          _fetchedAt = DateTime.fromMillisecondsSinceEpoch(tsMs);
        }
        _frameDateKey = (m['frameDateKey'] as String?) ?? '';
        _orientation = (m['orientation'] as String?) ?? 'north';
        _frameNumber = (m['frameNumber'] as num?)?.toInt() ?? 0;
        _lastWatchPushDateKey = (m['lastWatchPushDateKey'] as String?) ?? '';
      }
    } catch (e) {
      _log('Cache load note: $e', isErr: true);
    }

    notifyListeners();

    if (isDueForDailyRefresh) {
      unawaited(refreshIfDue());
    }
  }

  Future<void> markWatchPushed() async {
    _lastWatchPushDateKey =
        _frameDateKey.isNotEmpty ? _frameDateKey : dateKeyFor(DateTime.now());
    await _persistMeta();
    notifyListeners();
  }

  /// Refreshes today's NASA Dial-A-Moon image if due (or when [force] is true).
  /// Returns true if a new bitmap was fetched & dithered.
  Future<bool> refreshIfDue({bool force = false}) async {
    if (_refreshing) return false;
    if (!force && !isDueForDailyRefresh) return false;
    if (defaultTargetPlatform != TargetPlatform.android) {
      return false;
    }

    _refreshing = true;
    _lastError = null;
    notifyListeners();

    try {
      final nowLocal = DateTime.now();
      final nowUtc = nowLocal.toUtc();
      final yearStr = nowUtc.year.toString();

      final manifest = await _loadManifest(requiredYear: yearStr);
      final years = manifest['years'] as Map<String, dynamic>?;
      final yearCfg = years?[yearStr] as Map<String, dynamic>?;
      if (yearCfg == null) {
        throw StateError('NASA Dial-A-Moon manifest has no entry for $yearStr');
      }

      final lat = getLatitude?.call();
      final orient = (lat != null && lat < 0.0) ? 'south' : 'north';
      final images = yearCfg['images'] as Map<String, dynamic>?;
      final imgCfg = (images?[orient] ?? images?['north']) as Map<String, dynamic>?;
      if (imgCfg == null) {
        throw StateError('NASA Dial-A-Moon manifest missing $orient image config for $yearStr');
      }

      final jan1Utc = DateTime.utc(nowUtc.year, 1, 1);
      final frameNum = (nowUtc.difference(jan1Utc).inHours + 1).clamp(1, 8784);
      final frameUrl = buildFrameUrl(manifest, imgCfg, frameNum);

      _log('Fetching NASA Dial-A-Moon ($yearStr #$frameNum $orient)...');
      final jpegBytes = await _httpGetBytes(Uri.parse(frameUrl));

      final composed = await _channel.invokeMapMethod<String, dynamic>(
        'composeMoonFrame',
        {
          'jpegBytes': jpegBytes,
          'size': moonSize,
        },
      );
      if (composed == null) {
        throw StateError('Native composeMoonFrame returned null');
      }

      final packed = composed['packed1bpp'] as Uint8List?;
      final preview = composed['previewPng'] as Uint8List?;
      if (packed == null || packed.length != moonBytes) {
        throw StateError('Invalid moon 1-bpp buffer (${packed?.length ?? 0} B)');
      }

      _packed1bpp = packed;
      _previewPng = preview;
      _fetchedAt = nowLocal;
      _frameDateKey = dateKeyFor(nowLocal);
      _orientation = orient;
      _frameNumber = frameNum;

      await _persistAll();
      _log('Dithered NASA moon ready (${packed.length} B, frame #$frameNum $orient)');

      notifyListeners();
      if (onMoonUpdated != null) {
        await onMoonUpdated!();
      }
      return true;
    } catch (e) {
      _lastError = e.toString();
      _log('NASA Dial-A-Moon refresh failed: $e', isErr: true);
      notifyListeners();
      return false;
    } finally {
      _refreshing = false;
      notifyListeners();
    }
  }

  Future<Map<String, dynamic>> _loadManifest({required String requiredYear}) async {
    final now = DateTime.now();
    final cachedYears = _manifest?['years'] as Map<String, dynamic>?;
    final fresh = _manifest != null &&
        cachedYears != null &&
        cachedYears.containsKey(requiredYear) &&
        _manifestFetchedAt != null &&
        now.difference(_manifestFetchedAt!) < _manifestCacheTtl;
    if (fresh) {
      return _manifest!;
    }

    final rawBytes = await _httpGetBytes(Uri.parse(_manifestUrl));
    final decoded = jsonDecode(utf8.decode(rawBytes)) as Map<String, dynamic>;
    _manifest = decoded;
    _manifestFetchedAt = now;
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_prefManifestJson, utf8.decode(rawBytes));
      await prefs.setInt(_prefManifestFetchedMs, now.millisecondsSinceEpoch);
    } catch (_) {}
    return decoded;
  }

  @visibleForTesting
  static String formatFrameFilename(String pattern, int frameNumber) {
    final p = pattern.isNotEmpty ? pattern : 'moon.%04d.jpg';
    return p.replaceAllMapped(RegExp(r'%0?(\d*)d'), (m) {
      final width = int.tryParse(m.group(1) ?? '') ?? 0;
      return frameNumber.toString().padLeft(width, '0');
    });
  }

  @visibleForTesting
  static String buildFrameUrl(
    Map<String, dynamic> manifest,
    Map<String, dynamic> imgCfg,
    int frameNumber,
  ) {
    final directUrl = imgCfg['url'] as String?;
    if (directUrl != null && directUrl.isNotEmpty) {
      return directUrl;
    }
    final base = ((manifest['frameBaseUrl'] as String?) ?? _defaultFrameBaseUrl)
        .replaceAll(RegExp(r'/+$'), '');
    final setPath = ((imgCfg['frameSetPath'] as String?) ?? '')
        .replaceAll(RegExp(r'^/+|/+$'), '');
    final itemPattern = (imgCfg['itemFilename'] as String?) ?? 'moon.%04d.jpg';
    final filename = formatFrameFilename(itemPattern, frameNumber);
    return '$base/$setPath/_jcr_content/items/$filename';
  }

  Future<Uint8List> _httpGetBytes(Uri uri) async {
    final client = HttpClient()..connectionTimeout = const Duration(seconds: 15);
    try {
      final req = await client.getUrl(uri);
      req.headers.set(HttpHeaders.userAgentHeader, 'HasioCompanion/1.0');
      final resp = await req.close().timeout(const Duration(seconds: 20));
      if (resp.statusCode != 200) {
        await resp.drain<void>();
        throw HttpException('HTTP ${resp.statusCode}', uri: uri);
      }
      return await consolidateHttpClientResponseBytes(resp)
          .timeout(const Duration(seconds: 20));
    } finally {
      client.close(force: true);
    }
  }

  Future<void> _persistAll() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      if (_packed1bpp != null) {
        await prefs.setString(_prefMoonPacked1bpp, base64Encode(_packed1bpp!));
      }
      if (_previewPng != null) {
        await prefs.setString(_prefMoonPreviewPng, base64Encode(_previewPng!));
      }
      await _persistMeta(prefs: prefs);
    } catch (_) {}
  }

  Future<void> _persistMeta({SharedPreferences? prefs}) async {
    try {
      final p = prefs ?? await SharedPreferences.getInstance();
      await p.setString(
        _prefMoonMeta,
        jsonEncode({
          'fetchedAtMs': _fetchedAt?.millisecondsSinceEpoch ?? 0,
          'frameDateKey': _frameDateKey,
          'orientation': _orientation,
          'frameNumber': _frameNumber,
          'lastWatchPushDateKey': _lastWatchPushDateKey,
        }),
      );
    } catch (_) {}
  }
}
