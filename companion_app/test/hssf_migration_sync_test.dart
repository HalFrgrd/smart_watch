import 'dart:io';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:hssf/hssf.dart';
import 'package:hasio_companion/services/hssf_store.dart';

void main() {
  test(
    'Historical JSONL -> HSSF conversion + Watch BLE reconciliation + Incremental append',
    () async {
      final tempDir = Directory.systemTemp.createTempSync('hasio_hssf_test_');
      try {
        final store = HssfStore(tempDir);
        await store.initAndLoad();

        // 1. Simulate phone SharedPreferences with Boot #1 (early schema, rotated off watch)
        //    and Boot #2 (modern schema, missing tail 2 minutes that are still on watch).
        const int baseSec = 1795800000;
        final cachedJsonl = <String>[
          // Boot #1: early legacy schema ("type":"boot", "up_s", "soc")
          '{"type":"boot","fw":"a1b2c3","boot":1,"seq":0}',
          '{"type":"sensor","boot":1,"seq":1,"up_s":60,"unix_s":$baseSec,"time_src":"BLE","temp_c":21.35,"rh_pct":47.50,"steps":18,"act":"WALK","soc":92,"vbat_mv":4080,"dur_s":60}',
          '{"type":"sensor","boot":1,"seq":2,"up_s":120,"unix_s":${baseSec + 60},"time_src":"BLE","steps":0,"act":"STILL","soc":91,"vbat_mv":4072,"dur_s":60}',
          // Boot #2: modern schema ("type":"meta", "time_anchor", "sensor")
          '{"type":"meta","hw":"HalFgrd,rev13smartwatch","fw":"deadbeef","built":"2026-11-28","boot":2,"tz_min":60,"seq":10}',
          '{"type":"time_anchor","boot":2,"seq":11,"uptime_s":5,"unix_s":${baseSec + 3600},"prev_unix_s":0,"tz_min":60,"time_src":"BLE"}',
          '{"type":"sensor","boot":2,"seq":12,"uptime_s":65,"unix_s":${baseSec + 3660},"time_src":"BLE","temp_c":-1.25,"rh_pct":64.10,"steps":42,"act":"RUN","soc_pct":88,"vbat_mv":4010,"dur_s":60,"usb":true}',
        ];

        final mig = await store.migrateLegacyJsonlIfNeeded(
          cachedJsonlLines: cachedJsonl,
          fallbackDeviceId: 'AA:BB:CC:DD:EE:FF',
          fallbackTzOffsetMins: 0,
        );

        expect(mig.verified, isTrue);
        expect(mig.migratedSegments, 2);
        expect(store.segments.length, 2);
        expect(store.allCrcsValid, isTrue);
        expect(store.powerSamples.length, 3);
        expect(store.envSamples.length, 2); // second Boot #1 sample omitted temp_c
        expect(store.stepsSamples.length, 3);
        expect(store.envSamples.last.tempC, closeTo(-1.25, 0.001));

        // Cursor BEFORE watch sync must be (0, 0, 0) because all segments so far are 'migrated_jsonl'
        expect(store.watchSyncCursor, (bootId: 0, fileSeq: 0, byteOffset: 0));

        // 2. Simulate watch's authoritative Boot #2 (with an extra unsynced sample!)
        //    and active Boot #3 arriving in 234-byte BLE chunks.
        final watchBoot2Writer = HssfWriter(
          deviceId: 'F1C2D3E4A5B60718',
          bootId: 2,
          fileSeq: 0,
          fwVer: 'deadbeef',
          deviceDescription: HasioHssfIds.hardwareDescription,
          relTimeUnits: 'ms',
          tzOffsetMins: 60,
          userSchemas: HasioHssfIds.watchSchemas,
        );
        watchBoot2Writer.appendTimeSync(
          ts: 5000,
          unixUtc: (baseSec + 3600) * 1000,
          src: 'BLE',
        );
        for (int m = 0; m < 2; m++) {
          final ts = (65 + m * 60) * 1000;
          final pPwr = Uint8List(12);
          ByteData.sublistView(pPwr)
            ..setInt64(0, ts, Endian.little)
            ..setUint16(8, 4010 - m * 5, Endian.little)
            ..setUint8(10, 88 - m)
            ..setUint8(11, 0);
          watchBoot2Writer.appendPayload(HasioHssfIds.npm1300Power, pPwr);

          final pEnv = Uint8List(12);
          ByteData.sublistView(pEnv)
            ..setInt64(0, ts, Endian.little)
            ..setInt16(8, -125 + m * 50, Endian.little)
            ..setUint16(10, 6410, Endian.little);
          watchBoot2Writer.appendPayload(HasioHssfIds.sht41, pEnv);
        }
        final watchBoot2Bytes = watchBoot2Writer.close(
          ts: 130000,
          utcTs: (baseSec + 3725) * 1000,
          reason: 'MIGRATE',
        );

        // Stream watch Boot #2 in 234-byte chunks
        expect(
          store.beginSegmentSync(
            bootId: 2,
            fileSeq: 0,
            startOffset: 0,
            targetSize: watchBoot2Bytes.length,
          ),
          isTrue,
        );
        for (int off = 0; off < watchBoot2Bytes.length; off += 234) {
          final end = (off + 234 < watchBoot2Bytes.length)
              ? (off + 234)
              : watchBoot2Bytes.length;
          expect(
            store.appendSegmentChunk(
              bootId: 2,
              fileSeq: 0,
              offset: off,
              data: Uint8List.sublistView(watchBoot2Bytes, off, end),
            ),
            isTrue,
          );
        }

        // Stream active Watch Boot #3 (initial flush without summary)
        final watchBoot3Writer = HssfWriter(
          deviceId: 'F1C2D3E4A5B60718',
          bootId: 3,
          fileSeq: 0,
          fwVer: 'hssf_v1',
          deviceDescription: HasioHssfIds.hardwareDescription,
          relTimeUnits: 'ms',
          tzOffsetMins: 60,
          userSchemas: HasioHssfIds.watchSchemas,
        );
        watchBoot3Writer.appendTimeSync(
          ts: 1000,
          unixUtc: (baseSec + 7200) * 1000,
          src: 'RTC',
        );
        final p3a = Uint8List(12);
        ByteData.sublistView(p3a)
          ..setInt64(0, 60000, Endian.little)
          ..setUint16(8, 3990, Endian.little)
          ..setUint8(10, 85)
          ..setUint8(11, 0);
        watchBoot3Writer.appendPayload(HasioHssfIds.npm1300Power, p3a);
        final boot3Part1 = watchBoot3Writer.toFlushedBytes(60000);

        expect(
          store.beginSegmentSync(
            bootId: 3,
            fileSeq: 0,
            startOffset: 0,
            targetSize: boot3Part1.length,
          ),
          isTrue,
        );
        expect(
          store.appendSegmentChunk(
            bootId: 3,
            fileSeq: 0,
            offset: 0,
            data: boot3Part1,
          ),
          isTrue,
        );
        store.finishSyncSession();

        // Verify reconciliation:
        //  - Boot #1 ('migrated_jsonl') preserved intact!
        //  - Boot #2 replaced cleanly by watch's 2-sample version (no duplicates!)
        //  - Boot #3 mirrored up to boot3Part1.length
        expect(store.segments.length, 3);
        expect(store.segments[0].bootId, 1);
        expect(store.segments[0].origin, 'migrated_jsonl');
        expect(store.segments[1].bootId, 2);
        expect(store.segments[1].origin, 'watch');
        expect(store.segments[2].bootId, 3);
        expect(store.segments[2].origin, 'watch');
        expect(store.powerSamples.length, 2 + 2 + 1); // Boot1(2) + Boot2(2) + Boot3(1)
        expect(
          store.watchSyncCursor,
          (bootId: 3, fileSeq: 0, byteOffset: boot3Part1.length),
        );

        // 3. Watch appends another sample + closes Boot #3 -> incremental tail sync!
        final p3b = Uint8List(12);
        ByteData.sublistView(p3b)
          ..setInt64(0, 120000, Endian.little)
          ..setUint16(8, 3985, Endian.little)
          ..setUint8(10, 84)
          ..setUint8(11, 0);
        watchBoot3Writer.appendPayload(HasioHssfIds.npm1300Power, p3b);
        final boot3Full = watchBoot3Writer.close(
          ts: 125000,
          utcTs: (baseSec + 7325) * 1000,
          reason: 'REBOOT',
        );

        final cursor = store.watchSyncCursor;
        expect(
          store.beginSegmentSync(
            bootId: 3,
            fileSeq: 0,
            startOffset: cursor.byteOffset,
            targetSize: boot3Full.length,
          ),
          isTrue,
        );
        expect(
          store.appendSegmentChunk(
            bootId: 3,
            fileSeq: 0,
            offset: cursor.byteOffset,
            data: Uint8List.sublistView(boot3Full, cursor.byteOffset),
          ),
          isTrue,
        );
        store.finishSyncSession();

        // Byte-for-byte identical on disk!
        final mirroredBoot3 =
            File('${tempDir.path}/b00003_000.hssf').readAsBytesSync();
        expect(mirroredBoot3, equals(boot3Full));
        expect(store.allCrcsValid, isTrue);
        expect(store.segments[2].cleanlyClosed, isTrue);
        expect(store.segments[2].closeReason, 'REBOOT');
        expect(store.powerSamples.length, 6);
      } finally {
        if (tempDir.existsSync()) {
          tempDir.deleteSync(recursive: true);
        }
      }
    },
  );
}
