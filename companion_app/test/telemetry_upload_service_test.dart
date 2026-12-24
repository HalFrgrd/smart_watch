import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/services/hssf_store.dart';
import 'package:hasio_companion/services/telemetry_upload_service.dart';
import 'package:shared_preferences/shared_preferences.dart';

class _MemorySecretStore implements TelemetrySecretStore {
  final Map<String, String> _data = {};

  @override
  Future<String?> read(String key) async => _data[key];

  @override
  Future<void> write(String key, String value) async {
    _data[key] = value;
  }

  @override
  Future<void> delete(String key) async {
    _data.remove(key);
  }
}

HssfSegmentSummary _makeSegment({
  required File file,
  required int byteSize,
  String deviceId = 'WATCH01',
  int bootId = 42,
  int fileSeq = 0,
  bool crcValid = true,
}) {
  return HssfSegmentSummary(
    fileName: HssfStore.formatSegmentFileName(bootId, fileSeq),
    filePath: file.path,
    bootId: bootId,
    fileSeq: fileSeq,
    byteSize: byteSize,
    deviceId: deviceId,
    fwVer: '1.0.0',
    tzOffsetMins: 0,
    headerCrc32: 0x12345678,
    dataOffset: 64,
    rawHeaderText: '',
    recordCount: 10,
    verifiedCheckpoints: 1,
    crcValid: crcValid,
    cleanlyClosed: false,
    truncated: false,
  );
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  group('Token & URL helpers', () {
    test('normalizes 8-word bearer token with mixed separators and case', () {
      const messy =
          '  Apple  BRAVO - charlie, delta\necho_foxtrot   golf  HOTEL ';
      expect(
        TelemetryUploadService.normalizeBearerToken(messy),
        'apple-bravo-charlie-delta-echo-foxtrot-golf-hotel',
      );
      expect(TelemetryUploadService.passphraseWordCount(messy), 8);
      expect(
        TelemetryUploadService.maskBearerToken(
          'apple-bravo-charlie-delta-echo-foxtrot-golf-hotel',
        ),
        'ap-------- (8 words)',
      );
    });

    test('preserves opaque tokens verbatim', () {
      expect(
        TelemetryUploadService.normalizeBearerToken('  AbCd1234-EfGh5678  '),
        'AbCd1234-EfGh5678',
      );
      expect(
        TelemetryUploadService.passphraseWordCount('AbCd1234-EfGh5678'),
        isNull,
      );
    });

    test('normalizes and validates server URLs', () {
      expect(
        TelemetryUploadService.normalizeServerUrl(' http://100.64.1.2:8450/// '),
        'http://100.64.1.2:8450',
      );
      expect(
        TelemetryUploadService.validateServerUrl('http://100.64.1.2:8450'),
        isNull,
      );
      expect(
        TelemetryUploadService.validateServerUrl('https://box.tailnet.ts.net'),
        isNull,
      );
      expect(TelemetryUploadService.validateServerUrl(''), isNull);
      expect(
        TelemetryUploadService.validateServerUrl('ftp://bad.host'),
        isNotNull,
      );
      expect(
        TelemetryUploadService.validateServerUrl('not-a-url'),
        isNotNull,
      );
    });
  });

  group('Incremental upload & 3-hour throttling', () {
    late Directory tmpDir;
    late HttpServer server;
    late HttpOverrides? prevHttpOverrides;
    late Map<String, List<int>> serverFiles;
    late Map<String, String> serverHashes;
    late List<Map<String, dynamic>> recordedRequests;
    late bool forceNextIncrementalConflict;
    late int serverMinProtocolVersion;
    late int serverProtocolVersion;

    const expectedToken =
        'alpha-bravo-charlie-delta-echo-foxtrot-golf-hotel';

    setUp(() async {
      prevHttpOverrides = HttpOverrides.current;
      HttpOverrides.global = null;
      SharedPreferences.setMockInitialValues({});
      tmpDir = await Directory.systemTemp.createTemp('hasio_upload_test_');
      serverFiles = {};
      serverHashes = {};
      recordedRequests = [];
      forceNextIncrementalConflict = false;
      serverMinProtocolVersion = 1;
      serverProtocolVersion = 1;

      server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
      server.listen((req) async {
        final auth = req.headers.value(HttpHeaders.authorizationHeader);
        if (auth != 'Bearer $expectedToken') {
          req.response.statusCode = HttpStatus.unauthorized;
          req.response.write(jsonEncode({'error': 'unauthorized'}));
          await req.response.close();
          return;
        }

        // Mirror hdms_server bearer_auth_middleware protocol version check
        final protoRaw = req.headers.value(
          TelemetryUploadService.headerProtocolVersion,
        );
        final clientVer = int.tryParse(protoRaw?.trim() ?? '') ?? 0;
        req.response.headers.set(
          TelemetryUploadService.headerProtocolVersion,
          serverProtocolVersion.toString(),
        );
        req.response.headers.set(
          TelemetryUploadService.headerMinProtocolVersion,
          serverMinProtocolVersion.toString(),
        );
        if (clientVer < serverMinProtocolVersion) {
          req.response.statusCode = HttpStatus.upgradeRequired;
          req.response.headers.contentType = ContentType.json;
          req.response.write(
            jsonEncode({
              'error': 'protocol_mismatch',
              'message': clientVer == 0
                  ? 'Client is outdated and did not send a protocol version (server requires v$serverMinProtocolVersion).'
                  : 'Client protocol v$clientVer is too old for this server (requires v$serverMinProtocolVersion).',
              'expected': 'v$serverMinProtocolVersion',
              'actual': 'v$clientVer',
            }),
          );
          await req.response.close();
          return;
        }

        if (req.method == 'GET' && req.uri.path == '/v1/hssf/status') {
          final dev = req.uri.queryParameters['device_id'] ?? '';
          final boot = req.uri.queryParameters['boot_id'] ?? '0';
          final seq = req.uri.queryParameters['file_seq'] ?? '0';
          final k = '$dev:$boot:$seq';
          final existing = serverFiles[k];
          req.response.statusCode = HttpStatus.ok;
          req.response.headers.contentType = ContentType.json;
          req.response.write(
            jsonEncode({
              'exists': existing != null,
              'object_id': existing != null ? 'obj_$k' : null,
              'staged_size_bytes': existing?.length ?? 0,
              'blob_hash': serverHashes[k],
              'dirty_staged': false,
            }),
          );
          await req.response.close();
          return;
        }

        if (req.method == 'POST' && req.uri.path == '/v1/hssf/upload') {
          final bytes = await req.fold<BytesBuilder>(
            BytesBuilder(copy: false),
            (b, chunk) => b..add(chunk),
          );
          final body = bytes.takeBytes();
          final offsetHdr = req.headers.value('x-hssf-offset');
          final baseHashHdr = req.headers.value('x-hssf-base-hash');
          final devHdr = req.headers.value('x-hssf-device-id');
          final bootHdr = req.headers.value('x-hssf-boot-id');
          final seqHdr = req.headers.value('x-hssf-file-seq');

          recordedRequests.add({
            'offset': offsetHdr,
            'baseHash': baseHashHdr,
            'deviceId': devHdr,
            'bootId': bootHdr,
            'fileSeq': seqHdr,
            'bodyLen': body.length,
          });

          const k = 'WATCH01:42:0';
          if (offsetHdr != null) {
            if (forceNextIncrementalConflict) {
              forceNextIncrementalConflict = false;
              req.response.statusCode = HttpStatus.conflict;
              req.response.headers.contentType = ContentType.json;
              req.response.write(
                jsonEncode({
                  'error': 'prefix_mismatch',
                  'message': 'PREFIX_MISMATCH',
                }),
              );
              await req.response.close();
              return;
            }
            final cur = serverFiles[k];
            final off = int.parse(offsetHdr);
            if (cur == null ||
                cur.length != off ||
                serverHashes[k] != baseHashHdr) {
              req.response.statusCode = HttpStatus.conflict;
              req.response.write(jsonEncode({'error': 'prefix_mismatch'}));
              await req.response.close();
              return;
            }
            final merged = <int>[...cur, ...body];
            serverFiles[k] = merged;
            final newHash = 'hash_${merged.length}';
            serverHashes[k] = newHash;
            req.response.statusCode = HttpStatus.ok;
            req.response.headers.contentType = ContentType.json;
            req.response.write(
              jsonEncode({
                'status': 'staged',
                'object_id': 'obj_$k',
                'blob_hash': newHash,
                'size_bytes': merged.length,
                'collision': false,
                'revision_committed': false,
                'pruned_blobs': 0,
              }),
            );
            await req.response.close();
            return;
          }

          serverFiles[k] = body;
          final newHash = 'hash_${body.length}';
          serverHashes[k] = newHash;
          req.response.statusCode = HttpStatus.ok;
          req.response.headers.contentType = ContentType.json;
          req.response.write(
            jsonEncode({
              'status': 'created',
              'object_id': 'obj_$k',
              'blob_hash': newHash,
              'size_bytes': body.length,
              'collision': false,
              'revision_committed': true,
              'pruned_blobs': 0,
            }),
          );
          await req.response.close();
          return;
        }

        req.response.statusCode = HttpStatus.notFound;
        await req.response.close();
      });
    });

    tearDown(() async {
      HttpOverrides.global = prevHttpOverrides;
      await server.close(force: true);
      if (tmpDir.existsSync()) {
        await tmpDir.delete(recursive: true);
      }
    });

    test('uploads full initially, appends tail bytes on growth, falls back on 409, and enforces 3h throttle', () async {
      var now = DateTime(2026, 12, 6, 10, 0, 0);
      final secrets = _MemorySecretStore();
      final svc = TelemetryUploadService(
        secretStore: secrets,
        clock: () => now,
      );
      await svc.init();
      await svc.setServerUrl('http://127.0.0.1:${server.port}/');
      await svc.setBearerToken(
        'Alpha Bravo Charlie Delta Echo Foxtrot Golf Hotel',
      );

      // 1. Test connection succeeds with normalized 8-word token
      final conn = await svc.testConnection();
      expect(conn.ok, isTrue);

      // 2. Write initial 100-byte segment and upload
      final segFile = File('${tmpDir.path}/b00042_000.hssf');
      final initialBytes = Uint8List.fromList(List.generate(100, (i) => i));
      await segFile.writeAsBytes(initialBytes);
      final seg1 = _makeSegment(file: segFile, byteSize: initialBytes.length);

      expect(
        svc.progressForSegment(seg1).state,
        HssfUploadSyncState.notUploaded,
      );

      final res1 = await svc.maybeAutoUpload([seg1]);
      expect(res1, isNotNull);
      expect(res1!.segmentsUploaded, 1);
      expect(res1.bytesSent, 100);
      expect(recordedRequests.length, 1);
      expect(recordedRequests.last['offset'], isNull);
      expect(svc.progressForSegment(seg1).state, HssfUploadSyncState.synced);
      expect(svc.progressForSegment(seg1).percent, 100);

      // 3. Grow file by +40 bytes -> segment shows partial sync (100/140 = 71%)
      final grownBytes = Uint8List.fromList(List.generate(140, (i) => i));
      await segFile.writeAsBytes(grownBytes);
      final seg2 = _makeSegment(file: segFile, byteSize: grownBytes.length);

      final partial = svc.progressForSegment(seg2);
      expect(partial.state, HssfUploadSyncState.partial);
      expect(partial.uploadedBytes, 100);
      expect(partial.pendingBytes, 40);
      expect(partial.percent, 71);

      // 4. Auto-upload after only 1 hour is throttled (< 3h)
      now = now.add(const Duration(hours: 1));
      final skipped = await svc.maybeAutoUpload([seg2]);
      expect(skipped, isNull);
      expect(recordedRequests.length, 1);

      // 5. After 3 hours total, auto-upload sends ONLY the 40-byte tail using X-HSSF-* headers
      now = now.add(const Duration(hours: 2));
      final res2 = await svc.maybeAutoUpload([seg2]);
      expect(res2, isNotNull);
      expect(res2!.segmentsUploaded, 1);
      expect(res2.bytesSent, 40);
      expect(recordedRequests.length, 2);
      expect(recordedRequests.last['offset'], '100');
      expect(recordedRequests.last['baseHash'], 'hash_100');
      expect(recordedRequests.last['deviceId'], 'WATCH01');
      expect(recordedRequests.last['bootId'], '42');
      expect(recordedRequests.last['fileSeq'], '0');
      expect(recordedRequests.last['bodyLen'], 40);
      expect(serverFiles['WATCH01:42:0'], grownBytes);
      expect(svc.progressForSegment(seg2).state, HssfUploadSyncState.synced);

      // 6. Grow again by +20 bytes, force 409 Conflict -> manual upload bypasses 3h throttle & falls back to full upload
      final grownAgain = Uint8List.fromList(List.generate(160, (i) => i));
      await segFile.writeAsBytes(grownAgain);
      final seg3 = _makeSegment(file: segFile, byteSize: grownAgain.length);
      forceNextIncrementalConflict = true;

      now = now.add(const Duration(minutes: 5));
      final res3 = await svc.uploadPendingSegments([seg3], manual: true);
      expect(res3.segmentsUploaded, 1);
      expect(res3.bytesSent, 160);
      expect(recordedRequests.length, 4); // failed tail + full fallback
      expect(recordedRequests[2]['offset'], '140');
      expect(recordedRequests[3]['offset'], isNull);
      expect(recordedRequests[3]['bodyLen'], 160);
      expect(svc.progressForSegment(seg3).state, HssfUploadSyncState.synced);
    });

    test('handles HTTP 426 protocol mismatch cleanly in testConnection and upload batch', () async {
      serverMinProtocolVersion = 2;
      serverProtocolVersion = 2;

      final svc = TelemetryUploadService(secretStore: _MemorySecretStore());
      await svc.init();
      await svc.setServerUrl('http://127.0.0.1:${server.port}/');
      await svc.setBearerToken(expectedToken);

      final conn = await svc.testConnection();
      expect(conn.ok, isFalse);
      expect(conn.message, contains('426'));
      expect(conn.message, contains('too old'));

      final segFile1 = File('${tmpDir.path}/b00042_000.hssf');
      final segFile2 = File('${tmpDir.path}/b00043_000.hssf');
      await segFile1.writeAsBytes(Uint8List.fromList(List.generate(64, (i) => i)));
      await segFile2.writeAsBytes(Uint8List.fromList(List.generate(64, (i) => i)));
      final s1 = _makeSegment(file: segFile1, byteSize: 64, bootId: 42);
      final s2 = _makeSegment(file: segFile2, byteSize: 64, bootId: 43);

      final res = await svc.uploadPendingSegments([s1, s2], manual: true);
      expect(res.segmentsUploaded, 0);
      expect(res.failedSegments, 2);
      expect(res.errorMessage, contains('426'));
      expect(recordedRequests, isEmpty);
    });
  });
}
