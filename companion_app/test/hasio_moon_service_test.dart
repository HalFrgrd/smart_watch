import 'dart:convert';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:hasio_companion/services/hasio_moon_service.dart';
import 'package:shared_preferences/shared_preferences.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  group('HasioMoonService URL & filename formatting', () {
    test('formats NASA Dial-A-Moon zero-padded frame filenames', () {
      expect(
        HasioMoonService.formatFrameFilename('moon.%04d.jpg', 1),
        'moon.0001.jpg',
      );
      expect(
        HasioMoonService.formatFrameFilename('moon.%04d.jpg', 8760),
        'moon.8760.jpg',
      );
      expect(
        HasioMoonService.formatFrameFilename('', 42),
        'moon.0042.jpg',
      );
    });

    test('builds full NASA CloudFront frame URL from manifest entry', () {
      final manifest = <String, dynamic>{
        'frameBaseUrl':
            'https://assets.science.nasa.gov/content/dam/science/cds/svs/',
      };
      final imgCfg = <String, dynamic>{
        'frameSetPath': 'a000000/a005500/a005587/frames/730x730_1x1_30p.jpg',
        'itemFilename': 'moon.%04d.jpg',
      };

      expect(
        HasioMoonService.buildFrameUrl(manifest, imgCfg, 17),
        'https://assets.science.nasa.gov/content/dam/science/cds/svs/'
        'a000000/a005500/a005587/frames/730x730_1x1_30p.jpg/'
        '_jcr_content/items/moon.0017.jpg',
      );
    });
  });

  group('HasioMoonService cache & daily refresh state', () {
    test('restores cached bitmap for today and tracks watch push state', () async {
      final todayKey = HasioMoonService.dateKeyFor(DateTime.now());
      final fakeBitmap = Uint8List.fromList(
        List<int>.generate(HasioMoonService.moonBytes, (i) => i & 0xFF),
      );
      SharedPreferences.setMockInitialValues({
        'hasio_moon_packed_1bpp_v1_b64': base64Encode(fakeBitmap),
        'hasio_moon_meta_v1': jsonEncode({
          'fetchedAtMs': DateTime.now().millisecondsSinceEpoch,
          'frameDateKey': todayKey,
          'orientation': 'north',
          'frameNumber': 123,
          'lastWatchPushDateKey': '',
        }),
      });

      final svc = HasioMoonService();
      await svc.init();

      expect(svc.packed1bpp, isNotNull);
      expect(svc.packed1bpp!.length, HasioMoonService.moonBytes);
      expect(svc.isDueForDailyRefresh, isFalse);
      expect(svc.needsWatchPush, isTrue);

      await svc.markWatchPushed();
      expect(svc.needsWatchPush, isFalse);
    });

    test('marks yesterday cached bitmap as due for daily refresh', () async {
      final yesterdayKey = HasioMoonService.dateKeyFor(
        DateTime.now().subtract(const Duration(days: 1)),
      );
      final fakeBitmap = Uint8List(HasioMoonService.moonBytes);
      SharedPreferences.setMockInitialValues({
        'hasio_moon_packed_1bpp_v1_b64': base64Encode(fakeBitmap),
        'hasio_moon_meta_v1': jsonEncode({
          'fetchedAtMs': DateTime.now()
              .subtract(const Duration(days: 1))
              .millisecondsSinceEpoch,
          'frameDateKey': yesterdayKey,
          'orientation': 'north',
          'frameNumber': 100,
          'lastWatchPushDateKey': yesterdayKey,
        }),
      });

      final svc = HasioMoonService();
      await svc.init();

      expect(svc.isDueForDailyRefresh, isTrue);
    });
  });
}
