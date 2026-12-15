// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:io';
import 'dart:convert';
import 'dart:async';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:s3key_client/backend.dart';
import 'package:s3key_client/core/settings.dart';
import 'package:s3key_client/main.dart';
import 'package:shared_preferences_platform_interface/in_memory_shared_preferences_async.dart';
import 'package:shared_preferences_platform_interface/shared_preferences_async_platform_interface.dart';
class _Backend extends Backend {
  final bool configured, oathProtected, pinSet; int generated = 0, pendingHealth, applicationFailures; final calls = <String>[];
  _Backend({this.configured = false, this.oathProtected = false, this.pinSet = false, this.pendingHealth = 0, this.applicationFailures = 0});
  int get bootStatus { if (pendingHealth == 0) return 0; pendingHealth--; return 1; }
  Map<String, dynamic> get info => {'options': {'clientPin': pinSet, 'alwaysUv': true}, 'min_pin_length': 6, 'remaining_disc_creds': 512, 'pin_complexity_policy': false, 'force_pin_change': false};
  @override Future<void> start() async {}
  @override Future<void> close() async {}
  @override Future<dynamic> call(String method, [Map<String, dynamic> params = const {}]) async {
    calls.add(method);
    switch (method) {
      case 'devices': return [{'name': 'S3Key', 'path': '/test/s3key', 'generation': '1'}];
      case 'readers': return ['S3Key test reader'];
      case 'connect': case 'health': return {'health': {'firmware': 0x020100, 'boot_status': bootStatus, 'resident_slots': 512, 'resident_used': 0, 'secure_boot': 1, 'flash_encryption': 1, 'usb_jtag_disabled': 1, 'pad_jtag_disabled': 1, 'storage_ok': 1, 'crypto_fault': 0, 'cpu_current_mhz': 80, 'cpu_min_mhz': 80, 'cpu_max_mhz': 240, 'temperature_valid': 1, 'temperature_c': 38.0, 'peak_temperature_c': 40.0, 'credential_exportable': false}, 'fido': info};
      case 'vault.info': if (applicationFailures > 0) throw StateError('Vault unavailable'); return {'configured': configured, 'unlocked': false, 'retries': 8, 'slots': 256, 'free_bytes': 640000};
      case 'vault.status': case 'vault.list': return {'unlocked': false};
      case 'oath.info': if (applicationFailures > 0) { applicationFailures--; throw StateError('OATH unavailable'); } return {'password_set': oathProtected};
      case 'fido.info': return info;
      case 'fido.archive_info': return {'eligible': 0, 'large_blob_bytes': 17};
      case 'fido.list': case 'oath.list': case 'bridge.poll': return [];
      case 'generate': return {'value': 'generated-${++generated}'};
      default: return {};
    }
  }
}
class _Assets extends AssetBundle {
  final String actions; int reads = 0;
  _Assets(this.actions);
  @override Future<ByteData> load(String key) => rootBundle.load(key);
  @override Future<String> loadString(String key, {bool cache = true}) async { if (key != 'assets/actions.json') return super.loadString(key, cache: cache); reads++; return actions; }
}
Future<void> launch(WidgetTester tester, _Backend backend, {Size size = const Size(1400, 1000)}) async {
  tester.view.physicalSize = size; tester.view.devicePixelRatio = 1; addTearDown(tester.view.resetPhysicalSize); addTearDown(tester.view.resetDevicePixelRatio);
  final assets = _Assets(File('assets/actions.json').readAsStringSync());
  addTearDown(() async { await tester.pumpWidget(const SizedBox()); await tester.pump(); });
  await tester.pumpWidget(DefaultAssetBundle(bundle: assets, child: MaterialApp(home: ManagerScreen(backend: backend)))); await tester.pumpAndSettle();
  expect(assets.reads, 1); expect(backend.calls, contains('oath.info')); expect(find.byType(CircularProgressIndicator), findsNothing);
}
Future<void> close(WidgetTester tester) async { await tester.pumpWidget(const SizedBox()); await tester.pump(); }
void main() {
  setUp(() { SharedPreferencesAsyncPlatform.instance = InMemorySharedPreferencesAsync.empty(); });
  test('Queued unlock cannot run after a lock', () async { final backend = Backend(), gate = Completer<void>(); backend.queue = gate.future; final pending = backend.call('vault.unlock', {'password': 'test'}), assertion = expectLater(pending, throwsStateError); await backend.call('vault.lock'); gate.complete(); await assertion; expect(backend.manager.vault.unlocked, false); });
  testWidgets('Overview exposes firmware, capacity and current verification policy', (tester) async { await launch(tester, _Backend()); expect(find.text('Connected · Firmware 2.1.0'), findsOneWidget); expect(find.text('512'), findsOneWidget); expect(find.text('Always require verification'), findsOneWidget); expect(find.text('No master password has been set.'), findsNothing); expect(find.byType(PopupMenuButton<String>), findsNothing); await close(tester); });
  testWidgets('OTA validation completes before Vault and OATH queries', (tester) async { final backend = _Backend(pendingHealth: 3); await launch(tester, backend); expect(backend.calls.where((m) => m == 'health').length, 3); expect(backend.calls.indexOf('vault.info'), greaterThan(backend.calls.lastIndexOf('health'))); expect(backend.calls.indexOf('oath.info'), greaterThan(backend.calls.lastIndexOf('health'))); await close(tester); });
  testWidgets('Overview Refresh retries both failed application summaries', (tester) async { final backend = _Backend(applicationFailures: 1); await launch(tester, backend); expect(find.textContaining('Vault unavailable'), findsOneWidget); expect(find.textContaining('OATH unavailable'), findsOneWidget); await tester.tap(find.widgetWithText(OutlinedButton, 'Refresh')); await tester.pumpAndSettle(); expect(find.textContaining('Vault unavailable'), findsNothing); expect(find.textContaining('OATH unavailable'), findsNothing); expect(backend.calls.where((m) => m == 'vault.info').length, 2); expect(backend.calls.where((m) => m == 'oath.info').length, 2); await close(tester); });
  testWidgets('Unconfigured vault offers setup rather than unlock', (tester) async { await launch(tester, _Backend()); await tester.tap(find.widgetWithText(ListTile, 'Vault')); await tester.pumpAndSettle(); expect(find.text('Set master password'), findsOneWidget); expect(find.text('Create vault'), findsOneWidget); expect(find.text('Unlock'), findsNothing); expect(find.byType(AlertDialog), findsNothing); await close(tester); });
  testWidgets('Configured vault offers unlock rather than setup', (tester) async { await launch(tester, _Backend(configured: true)); await tester.tap(find.widgetWithText(ListTile, 'Vault')); await tester.pumpAndSettle(); expect(find.text('Unlock vault'), findsOneWidget); expect(find.text('Create vault'), findsNothing); await close(tester); });
  testWidgets('Unprotected OATH lists accounts without asking for a password', (tester) async { final backend = _Backend(); await launch(tester, backend); await tester.tap(find.widgetWithText(ListTile, 'One-time passwords')); await tester.pumpAndSettle(); expect(find.text('No OATH password set'), findsOneWidget); expect(find.text('OATH password'), findsNothing); expect(backend.calls, contains('oath.list')); expect(find.text('No OATH accounts'), findsOneWidget); expect(find.byType(AlertDialog), findsNothing); await close(tester); });
  testWidgets('Protected OATH waits for explicit authentication', (tester) async { final backend = _Backend(oathProtected: true); await launch(tester, backend); await tester.tap(find.widgetWithText(ListTile, 'One-time passwords')); await tester.pumpAndSettle(); expect(find.text('OATH password'), findsOneWidget); expect(backend.calls.where((m) => m == 'oath.list'), isEmpty); await close(tester); });
  testWidgets('Passkey page displays policy before authentication', (tester) async { await launch(tester, _Backend()); await tester.tap(find.widgetWithText(ListTile, 'Passkeys')); await tester.pumpAndSettle(); expect(find.text('Always require verification'), findsOneWidget); expect(find.text('FIDO configuration'), findsOneWidget); expect(find.text('Set a FIDO PIN'), findsOneWidget); await tester.tap(find.widgetWithText(ChoiceChip, 'Security')); await tester.pumpAndSettle(); expect(find.text('Set PIN'), findsOneWidget); expect(find.text('Change PIN'), findsNothing); await close(tester); });
  testWidgets('Configured FIDO PIN offers change instead of setup', (tester) async { await launch(tester, _Backend(pinSet: true)); await tester.tap(find.widgetWithText(ListTile, 'Passkeys')); await tester.pumpAndSettle(); expect(find.text('FIDO PIN'), findsOneWidget); await tester.tap(find.widgetWithText(ChoiceChip, 'Security')); await tester.pumpAndSettle(); expect(find.text('Change PIN'), findsOneWidget); expect(find.text('Set PIN'), findsNothing); await close(tester); });
  testWidgets('Generator remains open for repeated generation', (tester) async { final backend = _Backend(); await launch(tester, backend); await tester.tap(find.widgetWithText(ListTile, 'Generator')); await tester.pumpAndSettle(); await tester.tap(find.text('Generate')); await tester.pumpAndSettle(); expect(find.text('generated-1'), findsOneWidget); await tester.tap(find.text('Regenerate')); await tester.pumpAndSettle(); expect(find.text('generated-2'), findsOneWidget); expect(find.byType(AlertDialog), findsNothing); await close(tester); });
  test('Generator preferences persist the last snapshot and no secret', () async { final settings = ClientSettings(); settings.generator.length = 64; settings.generator.groups['symbols'] = false; final first = settings.saveGenerator(); settings.generator.mode = 'passphrase'; settings.generator.words = 9; settings.generator.unambiguous = true; final last = settings.saveGenerator(); await Future.wait([first, last]); final restored = ClientSettings(); await restored.load(); expect(restored.generator.toJson(), settings.generator.toJson()); expect(jsonDecode((await settings.storage.getString('generator.options'))!), {'mode': 'passphrase', 'length': 64, 'words': 9, 'lower': true, 'upper': true, 'digits': true, 'symbols': false, 'unambiguous': true}); });
  test('Generator rejects invalid stored mode and slider values', () async { final settings = ClientSettings(); await settings.storage.setString('generator.options', '{"mode":"pin","length":999,"words":0,"lower":"false","symbols":false}'); await settings.load(); expect(settings.generator.toJson(), {...GeneratorPreferences().toJson(), 'symbols': false}); await settings.storage.setString('generator.options', 'invalid'); await settings.load(); expect(settings.generator.toJson(), GeneratorPreferences().toJson()); });
  testWidgets('Generator restores mode and options after navigation without restoring generated output', (tester) async { final backend = _Backend(); await launch(tester, backend); await tester.tap(find.widgetWithText(ListTile, 'Generator')); await tester.pumpAndSettle(); tester.widget<Slider>(find.byType(Slider)).onChanged!(42); await tester.pumpAndSettle(); await tester.tap(find.widgetWithText(FilterChip, 'Exclude ambiguous')); await tester.pumpAndSettle(); await tester.tap(find.widgetWithText(ChoiceChip, 'Passphrase')); await tester.pumpAndSettle(); tester.widget<Slider>(find.byType(Slider)).onChanged!(9); await tester.pumpAndSettle(); await tester.tap(find.text('Generate')); await tester.pumpAndSettle(); expect(find.text('generated-1'), findsOneWidget); await tester.tap(find.widgetWithText(ListTile, 'Overview')); await tester.pumpAndSettle(); await tester.tap(find.widgetWithText(ListTile, 'Generator')); await tester.pumpAndSettle(); expect(tester.widget<ChoiceChip>(find.widgetWithText(ChoiceChip, 'Passphrase')).selected, true); expect(find.text('Words: 9'), findsOneWidget); expect(find.text('generated-1'), findsNothing); await tester.tap(find.widgetWithText(ChoiceChip, 'Password')); await tester.pumpAndSettle(); expect(find.text('Length: 42'), findsOneWidget); expect(tester.widget<FilterChip>(find.widgetWithText(FilterChip, 'Exclude ambiguous')).selected, true); await close(tester); });
  testWidgets('Overview fits a phone viewport', (tester) async { await launch(tester, _Backend(), size: const Size(360, 800)); expect(tester.takeException(), isNull); await close(tester); });
}
