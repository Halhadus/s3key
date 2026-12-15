// SPDX-License-Identifier: GPL-3.0-or-later
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/clipboard.dart';
void main() {
  TestWidgetsFlutterBinding.ensureInitialized(); String clipboard = '';
  setUp(() { TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger.setMockMethodCallHandler(SystemChannels.platform, (call) async { if (call.method == 'Clipboard.setData') { clipboard = (call.arguments as Map)['text'] as String; return null; } if (call.method == 'Clipboard.getData') return {'text': clipboard}; return null; }); });
  tearDown(() => TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger.setMockMethodCallHandler(SystemChannels.platform, null));
  test('Lock clears the owned clipboard without changing later user copies', () async { final service = SensitiveClipboard(); await service.copy('vault password', const Duration(seconds: 30)); expect(clipboard, 'vault password'); await service.clear(); expect(clipboard, ''); await service.copy('secret', const Duration(seconds: 30)); clipboard = 'user copy'; await service.clear(); expect(clipboard, 'user copy'); });
  test('Failed replacement retains the previous clipboard ownership', () async { final service = SensitiveClipboard(); await service.copy('secret', const Duration(seconds: 30)); TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger.setMockMethodCallHandler(SystemChannels.platform, (call) async { if (call.method == 'Clipboard.setData') { final value = (call.arguments as Map)['text'] as String; if (value == 'replacement') throw PlatformException(code: 'COPY'); clipboard = value; } if (call.method == 'Clipboard.getData') return {'text': clipboard}; return null; }); await expectLater(service.copy('replacement', const Duration(seconds: 30)), throwsA(isA<PlatformException>())); await service.clear(); expect(clipboard, ''); });
  test('Clear serializes behind an unfinished copy', () async { final service = SensitiveClipboard(), copy = service.copy('secret', const Duration(seconds: 30)), clear = service.clear(); await copy; await clear; expect(clipboard, ''); });
}
