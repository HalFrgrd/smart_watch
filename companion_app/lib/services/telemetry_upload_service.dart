import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'hssf_store.dart';

/// Abstraction for encrypted bearer-token persistence (Android Keystore on device,
/// in-memory fake in unit tests).
abstract class TelemetrySecretStore {
  Future<String?> read(String key);
  Future<void> write(String key, String value);
  Future<void> delete(String key);
}

class _AndroidKeystoreSecretStore implements TelemetrySecretStore {
  static const MethodChannel _channel =
      MethodChannel('com.hasio.hasio_companion/telemetry');

  @override
  Future<String?> read(String key) async {
    if (defaultTargetPlatform != TargetPlatform.android) return null;
    try {
      return await _channel.invokeMethod<String>('secureGet', {'key': key});
    } catch (_) {
      return null;
    }
  }

  @override
  Future<void> write(String key, String value) async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    await _channel.invokeMethod('secureSet', {'key': key, 'value': value});
  }

  @override
  Future<void> delete(String key) async {
    if (defaultTargetPlatform != TargetPlatform.android) return;
    await _channel.invokeMethod('secureDelete', {'key': key});
  }
}

enum HssfUploadSyncState {
  notUploaded,
  partial,
  synced,
  collision,
}

class HssfSegmentUploadRecord {
  final int uploadedBytes;
  final String? serverBlobHash;
  final String serverStatus;
  final bool collision;
  final int updatedAtMs;

  const HssfSegmentUploadRecord({
    required this.uploadedBytes,
    required this.serverBlobHash,
    required this.serverStatus,
    required this.collision,
    required this.updatedAtMs,
  });

  DateTime? get updatedAt => updatedAtMs > 0
      ? DateTime.fromMillisecondsSinceEpoch(updatedAtMs)
      : null;

  Map<String, dynamic> toJson() => {
        'uploadedBytes': uploadedBytes,
        'serverBlobHash': serverBlobHash,
        'serverStatus': serverStatus,
        'collision': collision,
        'updatedAtMs': updatedAtMs,
      };

  static HssfSegmentUploadRecord? fromJson(dynamic raw) {
    if (raw is! Map) return null;
    final uploadedBytes = (raw['uploadedBytes'] as num?)?.toInt() ?? 0;
    final hash = (raw['serverBlobHash'] as String?)?.trim();
    final status = (raw['serverStatus'] as String?) ?? '';
    final collision = raw['collision'] == true;
    final updatedAtMs = (raw['updatedAtMs'] as num?)?.toInt() ?? 0;
    return HssfSegmentUploadRecord(
      uploadedBytes: math.max(0, uploadedBytes),
      serverBlobHash: (hash != null && hash.isNotEmpty) ? hash : null,
      serverStatus: status,
      collision: collision,
      updatedAtMs: updatedAtMs,
    );
  }
}

class HssfSegmentUploadProgress {
  final HssfUploadSyncState state;
  final int uploadedBytes;
  final int totalBytes;
  final String serverStatus;
  final DateTime? updatedAt;

  const HssfSegmentUploadProgress({
    required this.state,
    required this.uploadedBytes,
    required this.totalBytes,
    required this.serverStatus,
    required this.updatedAt,
  });

  int get syncedBytesClamped => uploadedBytes.clamp(0, totalBytes);
  int get pendingBytes => math.max(0, totalBytes - uploadedBytes);

  double get fraction {
    if (totalBytes <= 0) return 0.0;
    return (uploadedBytes / totalBytes).clamp(0.0, 1.0);
  }

  int get percent => (fraction * 100.0).round().clamp(0, 100);
}

class TelemetryConnectionTestResult {
  final bool ok;
  final String message;

  const TelemetryConnectionTestResult({
    required this.ok,
    required this.message,
  });
}

class TelemetryUploadSummary {
  final int segmentsUploaded;
  final int segmentsAlreadySynced;
  final int bytesSent;
  final int failedSegments;
  final String? errorMessage;

  const TelemetryUploadSummary({
    required this.segmentsUploaded,
    required this.segmentsAlreadySynced,
    required this.bytesSent,
    required this.failedSegments,
    this.errorMessage,
  });
}

/// Manages remote HSSF telemetry upload configuration, per-segment sync state,
/// incremental tail-byte appends, and 3-hour throttled background uploads.
class TelemetryUploadService extends ChangeNotifier {
  static const String _prefServerUrl = 'hasio_telemetry_server_url_v1';
  static const String _prefAutoUpload = 'hasio_telemetry_auto_upload_v1';
  static const String _prefLastUploadMs = 'hasio_telemetry_last_upload_ms_v1';
  static const String _prefSegmentStates = 'hasio_telemetry_upload_states_v1';
  static const String _keyBearerToken = 'telemetry_bearer_token';

  static const Duration autoUploadInterval = Duration(hours: 3);
  static const Duration _connectTimeout = Duration(seconds: 10);
  static const Duration _requestTimeout = Duration(seconds: 30);

  static const int hdmsProtocolVersion = 1;
  static const String headerProtocolVersion = 'x-hdms-protocol-version';
  static const String headerMinProtocolVersion = 'x-hdms-min-protocol-version';

  final void Function(String category, String message)? onLog;
  final TelemetrySecretStore _secretStore;
  final DateTime Function() _now;

  String _serverUrl = '';
  String _bearerToken = '';
  bool _autoUploadEnabled = true;
  DateTime? _lastUploadAt;
  bool _uploading = false;
  String _uploadProgressLabel = '';
  String? _lastError;
  final Map<String, HssfSegmentUploadRecord> _segmentStates = {};
  bool _initialized = false;

  TelemetryUploadService({
    this.onLog,
    TelemetrySecretStore? secretStore,
    DateTime Function()? clock,
  })  : _secretStore = secretStore ?? _AndroidKeystoreSecretStore(),
        _now = clock ?? DateTime.now;

  bool get initialized => _initialized;
  String get serverUrl => _serverUrl;
  bool get hasServerUrl => _serverUrl.isNotEmpty;
  bool get hasBearerToken => _bearerToken.isNotEmpty;
  bool get isConfigured => _serverUrl.isNotEmpty && _bearerToken.isNotEmpty;
  bool get autoUploadEnabled => _autoUploadEnabled;
  DateTime? get lastUploadAt => _lastUploadAt;
  bool get uploading => _uploading;
  String get uploadProgressLabel => _uploadProgressLabel;
  String? get lastError => _lastError;

  String get maskedBearerToken => maskBearerToken(_bearerToken);

  DateTime? get nextAutoUploadAt {
    if (!_autoUploadEnabled || !isConfigured) return null;
    if (_lastUploadAt == null) return _now();
    return _lastUploadAt!.add(autoUploadInterval);
  }

  bool get isAutoUploadDue {
    if (!_autoUploadEnabled || !isConfigured) return false;
    if (_lastUploadAt == null) return true;
    return _now().difference(_lastUploadAt!) >= autoUploadInterval;
  }

  static String segmentKey(String deviceId, int bootId, int fileSeq) =>
      '$deviceId:$bootId:$fileSeq';

  static String segmentKeyFor(HssfSegmentSummary seg) =>
      segmentKey(seg.deviceId, seg.bootId, seg.fileSeq);

  /// Normalizes a server base URL by trimming whitespace and removing trailing slashes.
  static String normalizeServerUrl(String raw) {
    var s = raw.trim();
    while (s.endsWith('/')) {
      s = s.substring(0, s.length - 1);
    }
    return s;
  }

  /// Validates an entered server URL; returns null when valid (or empty to clear).
  static String? validateServerUrl(String raw) {
    final normalized = normalizeServerUrl(raw);
    if (normalized.isEmpty) return null;
    final uri = Uri.tryParse(normalized);
    if (uri == null || !uri.hasScheme || uri.host.isEmpty) {
      return 'Enter a valid http:// or https:// URL (e.g. http://100.x.y.z:8450)';
    }
    if (uri.scheme != 'http' && uri.scheme != 'https') {
      return 'URL must start with http:// or https://';
    }
    return null;
  }

  /// Normalizes multi-word alphabetic passphrases (spaces, hyphens, underscores,
  /// commas, newlines) to canonical lowercase hyphen-joined form; preserves
  /// legacy opaque tokens verbatim after trimming.
  static String normalizeBearerToken(String raw) {
    final trimmed = raw.trim();
    if (trimmed.isEmpty) return '';
    final parts = trimmed
        .split(RegExp(r'[\s\-_,]+'))
        .where((s) => s.isNotEmpty)
        .toList();
    if (parts.length >= 2 &&
        parts.every((p) => RegExp(r'^[A-Za-z]+$').hasMatch(p))) {
      return parts.map((p) => p.toLowerCase()).join('-');
    }
    return trimmed;
  }

  /// Returns the word count if [raw] looks like an alphabetic multi-word passphrase.
  static int? passphraseWordCount(String raw) {
    final trimmed = raw.trim();
    if (trimmed.isEmpty) return null;
    final parts = trimmed
        .split(RegExp(r'[\s\-_,]+'))
        .where((s) => s.isNotEmpty)
        .toList();
    if (parts.length >= 2 &&
        parts.every((p) => RegExp(r'^[A-Za-z]+$').hasMatch(p))) {
      return parts.length;
    }
    return null;
  }

  /// Masks a stored bearer token for display (never reveals more than 2 chars).
  static String maskBearerToken(String token) {
    final trimmed = token.trim();
    if (trimmed.isEmpty) return 'Not set';
    final wc = passphraseWordCount(trimmed);
    final prefix = trimmed.length <= 2 ? trimmed : trimmed.substring(0, 2);
    if (wc != null) {
      return '$prefix-------- ($wc words)';
    }
    final hiddenLen = math.min(math.max(trimmed.length - 2, 6), 14);
    return '$prefix${'-' * hiddenLen}';
  }

  void _log(String msg, {bool isErr = false}) {
    onLog?.call(isErr ? 'ERR' : 'UPLOAD', msg);
  }

  Future<void> init() async {
    if (_initialized) return;
    final prefs = await SharedPreferences.getInstance();
    _serverUrl = normalizeServerUrl(prefs.getString(_prefServerUrl) ?? '');
    _autoUploadEnabled = prefs.getBool(_prefAutoUpload) ?? true;
    final lastMs = prefs.getInt(_prefLastUploadMs);
    if (lastMs != null && lastMs > 0) {
      _lastUploadAt = DateTime.fromMillisecondsSinceEpoch(lastMs);
    }

    final rawStates = prefs.getString(_prefSegmentStates);
    if (rawStates != null && rawStates.isNotEmpty) {
      try {
        final decoded = jsonDecode(rawStates);
        if (decoded is Map) {
          for (final entry in decoded.entries) {
            final rec = HssfSegmentUploadRecord.fromJson(entry.value);
            if (rec != null) {
              _segmentStates[entry.key.toString()] = rec;
            }
          }
        }
      } catch (_) {}
    }

    final storedToken = await _secretStore.read(_keyBearerToken);
    if (storedToken != null && storedToken.isNotEmpty) {
      _bearerToken = normalizeBearerToken(storedToken);
    }

    _initialized = true;
    notifyListeners();
  }

  Future<void> setServerUrl(String rawUrl) async {
    final normalized = normalizeServerUrl(rawUrl);
    final changed = normalized != _serverUrl;
    _serverUrl = normalized;
    _lastError = null;
    final prefs = await SharedPreferences.getInstance();
    if (normalized.isEmpty) {
      await prefs.remove(_prefServerUrl);
    } else {
      await prefs.setString(_prefServerUrl, normalized);
    }
    if (changed) {
      // Different endpoint -> clear cached remote byte offsets so status is re-verified.
      _segmentStates.clear();
      _lastUploadAt = null;
      await prefs.remove(_prefSegmentStates);
      await prefs.remove(_prefLastUploadMs);
    }
    _log(
      normalized.isEmpty
          ? 'Telemetry server URL cleared'
          : 'Telemetry server URL updated to $normalized',
    );
    notifyListeners();
  }

  Future<void> setBearerToken(String rawToken) async {
    final normalized = normalizeBearerToken(rawToken);
    _bearerToken = normalized;
    _lastError = null;
    if (normalized.isEmpty) {
      await _secretStore.delete(_keyBearerToken);
      _log('Telemetry bearer token cleared from Keystore');
    } else {
      await _secretStore.write(_keyBearerToken, normalized);
      _log('Telemetry bearer token saved in Keystore (${maskBearerToken(normalized)})');
    }
    notifyListeners();
  }

  Future<void> setAutoUploadEnabled(bool enabled) async {
    _autoUploadEnabled = enabled;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setBool(_prefAutoUpload, enabled);
    notifyListeners();
  }

  HssfSegmentUploadRecord? recordForSegment(HssfSegmentSummary seg) =>
      _segmentStates[segmentKeyFor(seg)];

  HssfSegmentUploadProgress progressForSegment(HssfSegmentSummary seg) {
    final rec = _segmentStates[segmentKeyFor(seg)];
    if (rec == null || (rec.uploadedBytes == 0 && !rec.collision)) {
      return HssfSegmentUploadProgress(
        state: HssfUploadSyncState.notUploaded,
        uploadedBytes: 0,
        totalBytes: seg.byteSize,
        serverStatus: '',
        updatedAt: rec?.updatedAt,
      );
    }
    if (rec.collision) {
      return HssfSegmentUploadProgress(
        state: HssfUploadSyncState.collision,
        uploadedBytes: rec.uploadedBytes,
        totalBytes: seg.byteSize,
        serverStatus: rec.serverStatus,
        updatedAt: rec.updatedAt,
      );
    }
    if (seg.byteSize > 0 && rec.uploadedBytes >= seg.byteSize) {
      return HssfSegmentUploadProgress(
        state: HssfUploadSyncState.synced,
        uploadedBytes: rec.uploadedBytes,
        totalBytes: seg.byteSize,
        serverStatus: rec.serverStatus,
        updatedAt: rec.updatedAt,
      );
    }
    return HssfSegmentUploadProgress(
      state: HssfUploadSyncState.partial,
      uploadedBytes: rec.uploadedBytes,
      totalBytes: seg.byteSize,
      serverStatus: rec.serverStatus,
      updatedAt: rec.updatedAt,
    );
  }

  ({int syncedCount, int partialCount, int pendingCount, int pendingBytes, int totalBytes})
      summarizeSegments(List<HssfSegmentSummary> segments) {
    int syncedCount = 0;
    int partialCount = 0;
    int pendingCount = 0;
    int pendingBytes = 0;
    int totalBytes = 0;

    for (final s in segments) {
      if (!s.crcValid || s.byteSize <= 0) continue;
      totalBytes += s.byteSize;
      final p = progressForSegment(s);
      switch (p.state) {
        case HssfUploadSyncState.synced:
        case HssfUploadSyncState.collision:
          syncedCount++;
          break;
        case HssfUploadSyncState.partial:
          partialCount++;
          pendingCount++;
          pendingBytes += p.pendingBytes;
          break;
        case HssfUploadSyncState.notUploaded:
          pendingCount++;
          pendingBytes += p.pendingBytes;
          break;
      }
    }

    return (
      syncedCount: syncedCount,
      partialCount: partialCount,
      pendingCount: pendingCount,
      pendingBytes: pendingBytes,
      totalBytes: totalBytes,
    );
  }

  Future<void> _persistStates() async {
    final prefs = await SharedPreferences.getInstance();
    final map = <String, dynamic>{};
    for (final entry in _segmentStates.entries) {
      map[entry.key] = entry.value.toJson();
    }
    await prefs.setString(_prefSegmentStates, jsonEncode(map));
  }

  Future<void> _persistLastUploadAt(DateTime dt) async {
    _lastUploadAt = dt;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setInt(_prefLastUploadMs, dt.millisecondsSinceEpoch);
  }

  HttpClient _createHttpClient() {
    final client = HttpClient();
    client.connectionTimeout = _connectTimeout;
    return client;
  }

  String _authHeaderValue() => 'Bearer $_bearerToken';

  void _applyHdmsHeaders(HttpClientRequest req) {
    req.headers.set(HttpHeaders.authorizationHeader, _authHeaderValue());
    req.headers.set(HttpHeaders.acceptHeader, 'application/json');
    req.headers.set(headerProtocolVersion, hdmsProtocolVersion.toString());
  }

  static String _parseHttpErrorMessage(
    int statusCode,
    String body, {
    String? fallback,
  }) {
    try {
      final decoded = jsonDecode(body);
      if (decoded is Map && decoded['message'] is String) {
        final msg = (decoded['message'] as String).trim();
        if (msg.isNotEmpty) return '$msg (HTTP $statusCode)';
      }
    } catch (_) {}
    return fallback ?? 'Server returned HTTP $statusCode.';
  }

  /// Verifies server reachability and Bearer authentication using `/v1/hssf/status`.
  Future<TelemetryConnectionTestResult> testConnection() async {
    if (_serverUrl.isEmpty) {
      return const TelemetryConnectionTestResult(
        ok: false,
        message: 'Server URL is not set.',
      );
    }
    if (_bearerToken.isEmpty) {
      return const TelemetryConnectionTestResult(
        ok: false,
        message: 'Bearer token is not set.',
      );
    }

    final client = _createHttpClient();
    try {
      final uri = Uri.parse('$_serverUrl/v1/hssf/status').replace(
        queryParameters: const {
          'device_id': '_connection_check',
          'boot_id': '0',
          'file_seq': '0',
        },
      );
      final req = await client.getUrl(uri).timeout(_requestTimeout);
      _applyHdmsHeaders(req);
      final resp = await req.close().timeout(_requestTimeout);
      final body = await utf8.decodeStream(resp).timeout(_requestTimeout);

      if (resp.statusCode == HttpStatus.ok) {
        final decoded = jsonDecode(body);
        if (decoded is Map && decoded.containsKey('exists')) {
          _lastError = null;
          notifyListeners();
          _log('Telemetry server connection verified ($_serverUrl)');
          return const TelemetryConnectionTestResult(
            ok: true,
            message: 'Connected & authenticated.',
          );
        }
        return const TelemetryConnectionTestResult(
          ok: false,
          message: 'Unexpected response from server.',
        );
      }
      if (resp.statusCode == HttpStatus.unauthorized) {
        return const TelemetryConnectionTestResult(
          ok: false,
          message: 'Authentication failed (401). Check your 8-word token.',
        );
      }
      if (resp.statusCode == HttpStatus.upgradeRequired) {
        return TelemetryConnectionTestResult(
          ok: false,
          message: _parseHttpErrorMessage(
            resp.statusCode,
            body,
            fallback:
                'Protocol mismatch (HTTP 426). Update the companion app or HDMS server.',
          ),
        );
      }
      return TelemetryConnectionTestResult(
        ok: false,
        message: _parseHttpErrorMessage(resp.statusCode, body),
      );
    } on TimeoutException {
      return const TelemetryConnectionTestResult(
        ok: false,
        message: 'Connection timed out. Is Tailscale active?',
      );
    } on SocketException catch (e) {
      return TelemetryConnectionTestResult(
        ok: false,
        message: 'Network error: ${e.message}',
      );
    } catch (e) {
      return TelemetryConnectionTestResult(
        ok: false,
        message: 'Connection failed: $e',
      );
    } finally {
      client.close(force: true);
    }
  }

  /// Called after BLE HSSF sync completes; respects auto-upload toggle and 3-hour cooldown.
  Future<TelemetryUploadSummary?> maybeAutoUpload(
    List<HssfSegmentSummary> segments,
  ) async {
    if (!_initialized) await init();
    if (!_autoUploadEnabled || !isConfigured || _uploading) return null;
    if (!isAutoUploadDue) return null;

    final summary = summarizeSegments(segments);
    if (summary.pendingCount == 0) return null;

    return uploadPendingSegments(segments, manual: false);
  }

  /// Uploads all valid `.hssf` segments that have unsynced bytes using incremental
  /// tail-byte appends where possible and full-file upload as fallback.
  Future<TelemetryUploadSummary> uploadPendingSegments(
    List<HssfSegmentSummary> segments, {
    bool manual = true,
  }) async {
    if (!_initialized) await init();
    if (_uploading) {
      return const TelemetryUploadSummary(
        segmentsUploaded: 0,
        segmentsAlreadySynced: 0,
        bytesSent: 0,
        failedSegments: 0,
        errorMessage: 'Upload already in progress',
      );
    }
    if (!isConfigured) {
      return const TelemetryUploadSummary(
        segmentsUploaded: 0,
        segmentsAlreadySynced: 0,
        bytesSent: 0,
        failedSegments: 0,
        errorMessage: 'Configure server URL and bearer token first',
      );
    }

    final candidates = segments
        .where((s) => s.crcValid && s.byteSize > 0)
        .toList()
      ..sort((a, b) {
        final bc = a.bootId.compareTo(b.bootId);
        return bc != 0 ? bc : a.fileSeq.compareTo(b.fileSeq);
      });

    final toProcess = <HssfSegmentSummary>[];
    int alreadySynced = 0;
    for (final seg in candidates) {
      final rec = _segmentStates[segmentKeyFor(seg)];
      if (rec != null && !rec.collision && rec.uploadedBytes >= seg.byteSize) {
        alreadySynced++;
      } else if (rec != null && rec.collision) {
        alreadySynced++;
      } else {
        toProcess.add(seg);
      }
    }

    if (toProcess.isEmpty) {
      if (manual) {
        await _persistLastUploadAt(_now());
      }
      _lastError = null;
      notifyListeners();
      return TelemetryUploadSummary(
        segmentsUploaded: 0,
        segmentsAlreadySynced: alreadySynced,
        bytesSent: 0,
        failedSegments: 0,
      );
    }

    _uploading = true;
    _lastError = null;
    _uploadProgressLabel = 'Checking ${toProcess.length} segment(s)...';
    notifyListeners();

    int uploadedCount = 0;
    int bytesSent = 0;
    int failedCount = 0;
    String? firstError;

    final client = _createHttpClient();
    try {
      for (int i = 0; i < toProcess.length; i++) {
        final seg = toProcess[i];
        _uploadProgressLabel =
            'Uploading ${seg.fileName} (${i + 1}/${toProcess.length})...';
        notifyListeners();

        final file = File(seg.filePath);
        if (!file.existsSync()) {
          continue;
        }
        final bytes = await file.readAsBytes();
        if (bytes.isEmpty) continue;

        final key = segmentKeyFor(seg);
        var curRec = _segmentStates[key];

        // If we have no cached remote offset/hash yet, probe `/v1/hssf/status`
        // first so already-uploaded segments are skipped without re-sending bytes.
        if (curRec == null ||
            curRec.uploadedBytes == 0 ||
            curRec.serverBlobHash == null) {
          final st = await _fetchRemoteStatus(client, seg);
          if (st.unauthorized) {
            firstError = 'Authentication failed (401). Check your 8-word token.';
            failedCount += (toProcess.length - i);
            break;
          }
          if (st.protocolMismatch) {
            firstError = st.error ??
                'Protocol mismatch (HTTP 426). Update the companion app or HDMS server.';
            failedCount += (toProcess.length - i);
            break;
          }
          if (st.error != null) {
            firstError ??= st.error;
            failedCount++;
            // Network/server outage -> stop batch early instead of timing out every file.
            if (st.isNetworkError) {
              failedCount += (toProcess.length - i - 1);
              break;
            }
            continue;
          }

          if (st.exists && st.stagedSizeBytes >= bytes.length) {
            _segmentStates[key] = HssfSegmentUploadRecord(
              uploadedBytes: st.stagedSizeBytes,
              serverBlobHash: st.blobHash,
              serverStatus: st.dirtyStaged ? 'staged' : 'committed',
              collision: false,
              updatedAtMs: _now().millisecondsSinceEpoch,
            );
            await _persistStates();
            alreadySynced++;
            notifyListeners();
            continue;
          }

          if (st.exists &&
              st.stagedSizeBytes > 0 &&
              st.stagedSizeBytes < bytes.length &&
              st.blobHash != null &&
              st.blobHash!.isNotEmpty) {
            curRec = HssfSegmentUploadRecord(
              uploadedBytes: st.stagedSizeBytes,
              serverBlobHash: st.blobHash,
              serverStatus: st.dirtyStaged ? 'staged' : 'committed',
              collision: false,
              updatedAtMs: _now().millisecondsSinceEpoch,
            );
            _segmentStates[key] = curRec;
            await _persistStates();
          }
        }

        _UploadCallOutcome outcome;
        if (curRec != null &&
            curRec.uploadedBytes > 0 &&
            curRec.uploadedBytes < bytes.length &&
            curRec.serverBlobHash != null &&
            curRec.serverBlobHash!.isNotEmpty) {
          final tail = Uint8List.sublistView(bytes, curRec.uploadedBytes);
          outcome = await _postHssfBytes(
            client,
            body: tail,
            offset: curRec.uploadedBytes,
            baseHash: curRec.serverBlobHash,
            deviceId: seg.deviceId,
            bootId: seg.bootId,
            fileSeq: seg.fileSeq,
          );
          if (outcome.prefixMismatch) {
            _log(
              'Prefix mismatch on ${seg.fileName}@${curRec.uploadedBytes}; '
              'falling back to full upload',
            );
            outcome = await _postHssfBytes(client, body: bytes);
            if (outcome.ok) {
              bytesSent += bytes.length;
            }
          } else if (outcome.ok) {
            bytesSent += tail.length;
          }
        } else {
          outcome = await _postHssfBytes(client, body: bytes);
          if (outcome.ok) {
            bytesSent += bytes.length;
          }
        }

        if (outcome.unauthorized) {
          firstError = 'Authentication failed (401). Check your 8-word token.';
          failedCount += (toProcess.length - i);
          break;
        }
        if (outcome.protocolMismatch) {
          firstError = outcome.error ??
              'Protocol mismatch (HTTP 426). Update the companion app or HDMS server.';
          failedCount += (toProcess.length - i);
          break;
        }
        if (!outcome.ok) {
          firstError ??= outcome.error ?? 'Upload failed';
          failedCount++;
          if (outcome.isNetworkError) {
            failedCount += (toProcess.length - i - 1);
            break;
          }
          continue;
        }

        _segmentStates[key] = HssfSegmentUploadRecord(
          uploadedBytes: outcome.sizeBytes ?? bytes.length,
          serverBlobHash: outcome.blobHash,
          serverStatus: outcome.status ?? 'staged',
          collision: outcome.collision,
          updatedAtMs: _now().millisecondsSinceEpoch,
        );
        await _persistStates();
        uploadedCount++;
        notifyListeners();
      }

      if (failedCount == 0) {
        await _persistLastUploadAt(_now());
        _lastError = null;
        _log(
          'HSSF upload complete: $uploadedCount uploaded '
          '(${_formatBytes(bytesSent)}), $alreadySynced already synced',
        );
      } else {
        if (uploadedCount > 0) {
          await _persistLastUploadAt(_now());
        }
        _lastError = firstError ?? 'Upload failed';
        _log(
          'HSSF upload finished with $failedCount error(s): $_lastError',
          isErr: true,
        );
      }
    } finally {
      client.close(force: true);
      _uploading = false;
      _uploadProgressLabel = '';
      notifyListeners();
    }

    return TelemetryUploadSummary(
      segmentsUploaded: uploadedCount,
      segmentsAlreadySynced: alreadySynced,
      bytesSent: bytesSent,
      failedSegments: failedCount,
      errorMessage: firstError,
    );
  }

  Future<_RemoteStatusOutcome> _fetchRemoteStatus(
    HttpClient client,
    HssfSegmentSummary seg,
  ) async {
    try {
      final uri = Uri.parse('$_serverUrl/v1/hssf/status').replace(
        queryParameters: {
          'device_id': seg.deviceId,
          'boot_id': seg.bootId.toString(),
          'file_seq': seg.fileSeq.toString(),
        },
      );
      final req = await client.getUrl(uri).timeout(_requestTimeout);
      _applyHdmsHeaders(req);
      final resp = await req.close().timeout(_requestTimeout);
      final body = await utf8.decodeStream(resp).timeout(_requestTimeout);

      if (resp.statusCode == HttpStatus.unauthorized) {
        return const _RemoteStatusOutcome(unauthorized: true);
      }
      if (resp.statusCode == HttpStatus.upgradeRequired) {
        return _RemoteStatusOutcome(
          protocolMismatch: true,
          error: _parseHttpErrorMessage(
            resp.statusCode,
            body,
            fallback:
                'Protocol mismatch (HTTP 426). Update the companion app or HDMS server.',
          ),
        );
      }
      if (resp.statusCode != HttpStatus.ok) {
        return _RemoteStatusOutcome(
          error: _parseHttpErrorMessage(
            resp.statusCode,
            body,
            fallback: 'Status check HTTP ${resp.statusCode}',
          ),
        );
      }
      final j = jsonDecode(body);
      if (j is! Map) {
        return const _RemoteStatusOutcome(error: 'Invalid status JSON');
      }
      return _RemoteStatusOutcome(
        exists: j['exists'] == true,
        stagedSizeBytes: (j['staged_size_bytes'] as num?)?.toInt() ?? 0,
        blobHash: (j['blob_hash'] as String?)?.trim(),
        dirtyStaged: j['dirty_staged'] == true,
      );
    } on TimeoutException {
      return const _RemoteStatusOutcome(
        error: 'Connection timed out',
        isNetworkError: true,
      );
    } on SocketException catch (e) {
      return _RemoteStatusOutcome(
        error: 'Network error: ${e.message}',
        isNetworkError: true,
      );
    } catch (e) {
      return _RemoteStatusOutcome(error: '$e');
    }
  }

  Future<_UploadCallOutcome> _postHssfBytes(
    HttpClient client, {
    required Uint8List body,
    int? offset,
    String? baseHash,
    String? deviceId,
    int? bootId,
    int? fileSeq,
  }) async {
    try {
      final uri = Uri.parse('$_serverUrl/v1/hssf/upload');
      final req = await client.postUrl(uri).timeout(_requestTimeout);
      _applyHdmsHeaders(req);
      req.headers.set(HttpHeaders.contentTypeHeader, 'application/octet-stream');
      if (offset != null) {
        req.headers.set('x-hssf-offset', offset.toString());
        if (baseHash != null) req.headers.set('x-hssf-base-hash', baseHash);
        if (deviceId != null) req.headers.set('x-hssf-device-id', deviceId);
        if (bootId != null) req.headers.set('x-hssf-boot-id', bootId.toString());
        if (fileSeq != null) {
          req.headers.set('x-hssf-file-seq', fileSeq.toString());
        }
      }
      req.contentLength = body.length;
      req.add(body);
      final resp = await req.close().timeout(_requestTimeout);
      final respText = await utf8.decodeStream(resp).timeout(_requestTimeout);

      if (resp.statusCode == HttpStatus.unauthorized) {
        return const _UploadCallOutcome(unauthorized: true);
      }
      if (resp.statusCode == HttpStatus.upgradeRequired) {
        return _UploadCallOutcome(
          protocolMismatch: true,
          error: _parseHttpErrorMessage(
            resp.statusCode,
            respText,
            fallback:
                'Protocol mismatch (HTTP 426). Update the companion app or HDMS server.',
          ),
        );
      }
      if (resp.statusCode == HttpStatus.conflict) {
        return const _UploadCallOutcome(prefixMismatch: true);
      }
      if (resp.statusCode != HttpStatus.ok) {
        return _UploadCallOutcome(
          error: _parseHttpErrorMessage(
            resp.statusCode,
            respText,
            fallback: 'HTTP ${resp.statusCode}',
          ),
        );
      }

      final j = jsonDecode(respText);
      if (j is! Map) {
        return const _UploadCallOutcome(error: 'Invalid upload response JSON');
      }
      return _UploadCallOutcome(
        ok: true,
        status: (j['status'] as String?) ?? 'staged',
        blobHash: (j['blob_hash'] as String?)?.trim(),
        sizeBytes: (j['size_bytes'] as num?)?.toInt(),
        collision: j['collision'] == true,
      );
    } on TimeoutException {
      return const _UploadCallOutcome(
        error: 'Upload timed out',
        isNetworkError: true,
      );
    } on SocketException catch (e) {
      return _UploadCallOutcome(
        error: 'Network error: ${e.message}',
        isNetworkError: true,
      );
    } catch (e) {
      return _UploadCallOutcome(error: '$e');
    }
  }

  static String _formatBytes(int bytes) {
    if (bytes < 1024) return '$bytes B';
    if (bytes < 1024 * 1024) return '${(bytes / 1024.0).toStringAsFixed(1)} KB';
    return '${(bytes / (1024.0 * 1024.0)).toStringAsFixed(2)} MB';
  }
}

class _RemoteStatusOutcome {
  final bool exists;
  final int stagedSizeBytes;
  final String? blobHash;
  final bool dirtyStaged;
  final bool unauthorized;
  final bool protocolMismatch;
  final bool isNetworkError;
  final String? error;

  const _RemoteStatusOutcome({
    this.exists = false,
    this.stagedSizeBytes = 0,
    this.blobHash,
    this.dirtyStaged = false,
    this.unauthorized = false,
    this.protocolMismatch = false,
    this.isNetworkError = false,
    this.error,
  });
}

class _UploadCallOutcome {
  final bool ok;
  final bool unauthorized;
  final bool protocolMismatch;
  final bool prefixMismatch;
  final bool isNetworkError;
  final String? status;
  final String? blobHash;
  final int? sizeBytes;
  final bool collision;
  final String? error;

  const _UploadCallOutcome({
    this.ok = false,
    this.unauthorized = false,
    this.protocolMismatch = false,
    this.prefixMismatch = false,
    this.isNetworkError = false,
    this.status,
    this.blobHash,
    this.sizeBytes,
    this.collision = false,
    this.error,
  });
}
