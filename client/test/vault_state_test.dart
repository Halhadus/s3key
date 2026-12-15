// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'dart:convert';
import 'package:fake_async/fake_async.dart';
import 'package:cryptography/cryptography.dart' as crypt;
import 'package:flutter_test/flutter_test.dart' hide same;
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/crypto.dart';
import 'package:s3key_client/core/cards.dart';
import 'package:s3key_client/core/device.dart';
import 'package:s3key_client/core/vault.dart';
class _VaultIo extends DeviceIo {
  bool failInfo = false, failAfterAction = false; int? rejectSlot; int revision = 0, metadataReads = 0; Uint8List? config, dek, token; final records = <int, Uint8List>{};
  Uint8List info([List<int>? public, List<int>? challenge]) { final out = Uint8List(126); out[0] = config == null ? 0 : 1; out[1] = 8; out[2] = 1; out[4] = 8; out.setRange(6, 10, le32(620000 - records.values.fold<int>(0, (n, data) => n + data.length))); for (final slot in records.keys) { out[10 + slot ~/ 8] |= 1 << (slot % 8); } if (config != null) { out.setRange(42, 62, config!.sublist(0, 20)); } if (public != null) out.setRange(62, 94, public); if (challenge != null) out.setRange(94, 126, challenge); return out; }
  @override Future<T> vault<T>(Future<T> Function(VaultSession) action) async { final session = _Session(this); try { session.selected = await session.info(); final result = await action(session); if (failAfterAction) throw StateError('Session close failed'); return result; } finally { session.pair?.destroy(); wipeBytes(session.key); } }
  @override Future<T> card<T>(String application, Future<T> Function(CardSession) action) => throw StateError('Vault must not use PC/SC');
}
class _BackupCards extends Cards {
  final records = <Uint8List>[];
  _BackupCards(super.io);
  @override Future<List<Uint8List>> exportOath(String password, void Function() check) async { check(); return records.map(b).toList(); }
  @override Future<void> restoreOath(List<Uint8List> accounts, String password, void Function() check) async { check(); if (accounts.any((account) => records.any((old) => oathBackupReference(old) == oathBackupReference(account)))) throw StateError('Duplicate account'); records.addAll(accounts.map(b)); }
}
class _Session extends VaultSession {
  final _VaultIo device;
  Uint8List? key; crypt.SimpleKeyPair? pair; late Uint8List current;
  _Session(this.device) : super(HidSession(device)) { hid.cid = 0x28764468; }
  Future<Uint8List> info() async { pair?.destroy(); final next = await crypt.X25519().newKeyPair(); pair = next; return current = device.info((await next.extractPublicKey()).bytes, randomBytes(32)); }
  Future<Uint8List> exchange(List<int> peer) async { final private = pair!; pair = null; try { final secret = await crypt.X25519().sharedSecretKey(keyPair: private, remotePublicKey: crypt.SimplePublicKey(peer, type: crypt.KeyPairType.x25519)); try { return mac(mac([...current.sublist(94), ...current.sublist(62, 94), ...peer, ...be32(cid)], await secret.extractBytes()), [...text('S3Key vault transport'), 1]); } finally { secret.destroy(); } } finally { private.destroy(); } }
  @override Future<Uint8List> command(int ins, [int p1 = 0, List<int> data = const []]) async {
    if (ins == 1) { if (device.failInfo) throw StateError('Free space unavailable'); return info(); }
    if (ins == 0x10) { expect(device.config, isNull); final transport = await exchange(data.sublist(0, 32)); try { device.config = await open(transport, data.sublist(32), text('setup')); device.dek = randomBytes(32); device.revision++; return await info(); } finally { wipeBytes(transport); } }
    if (ins == 3) { if (device.token != null && !same(data, mac(device.token!, text('revoke')))) throw VaultFailure(0x6982); wipeBytes(device.token); device.token = null; return Uint8List(0); }
    if (ins == 0x11 || ins == 0x12) { final transport = await exchange(data.sublist(0, 32)); try { final credential = await open(transport, data.sublist(32), text(ins == 0x11 ? 'unlock' : 'resume')); if (ins == 0x12 && device.token == null || !same(credential, ins == 0x11 ? device.config!.sublist(20, 52) : mac(device.token!, [...text('resume'), ...transport]))) throw VaultFailure(ins == 0x11 ? 0x63c7 : 0x6982); if (ins == 0x11) { wipeBytes(device.token); device.token = randomBytes(32); } key = ins == 0x11 ? mac(transport, text('session')) : mac(device.token!, [...text('session'), ...transport]); return ins == 0x11 ? await seal(mac(transport, text('keys')), [...device.dek!, ...device.token!], text('keys')) : mac(device.token!, [...text('resumed'), ...transport]); } finally { wipeBytes(transport); } }
    final counter = data.sublist(0, 4), payload = data.sublist(4, data.length - 32); expect(same(data.sublist(data.length - 32), mac(key!, [ins, p1, ...counter, ...payload])), true); var reply = Uint8List(0);
    if (ins == 0x21 && device.rejectSlot == p1) { final body = b([0x69, 0x85]); return b([...body, ...mac(key!, [82, ...counter, ...body])]); }
    switch (ins) { case 0x20: reply = device.records[p1]!; case 0x26: reply = b([...le32(device.revision), ...List.filled(12, 0)]); case 0x25: device.metadataReads++; final value = device.records[p1]!; reply = b(value.sublist(2, 2 + (value[0] << 8 | value[1]))); case 0x21: device.records[p1] = b(payload); device.revision++; case 0x22: device.records.remove(p1); device.revision++; case 0x23: final next = await open(mac(key!, text('change')), payload, text('change')); expect(same(next.sublist(52), device.dek!), true); device.config = b(next.sublist(0, 52)); wipeBytes(next); device.token = randomBytes(32); reply = await seal(mac(key!, text('token')), device.token!, text('token')); device.revision++; default: throw StateError('Unexpected vault command'); }
    final body = b([0x90, 0, ...reply]); return b([...body, ...mac(key!, [82, ...counter, ...body])]);
  }
}
void main() {
  test('Timeout is configurable, activity renews it and polling does not', () { fakeAsync((clock) { final vault = VaultState(_VaultIo())..dek = Uint8List(32); vault.setTimeout(const Duration(minutes: 1)); clock.elapse(const Duration(seconds: 50)); vault.touch(); clock.elapse(const Duration(seconds: 50)); expect(vault.summary()['unlocked'], true); clock.elapse(const Duration(seconds: 11)); expect(vault.unlocked, false); vault.dek = Uint8List(32); vault.setTimeout(Duration.zero); clock.elapse(const Duration(days: 2)); expect(vault.unlocked, true); vault.lock(); }); });
  test('Client vault creates, saves, reopens and preserves the data key', () async {
    final io = _VaultIo(), vault = VaultState(io); expect(vaultInfo(io.info())['configured'], false);
    await vault.unlock('first master password', true); await vault.save({'type': 'login', 'name': 'Example', 'username': 'alice', 'password': 'login secret', 'uris': [{'uri': 'https://example.com', 'match': 'default'}]}); final ciphertext = b(io.records[0]!); expect((await vault.reveal(0))['username'], 'alice'); expect(vault.entries[0]!.containsKey('password'), false); expect(vault.entries[0]!.containsKey('notes'), false); expect(vault.summary()['entries'][0].containsKey('password'), false);
    vault.lock(); await vault.unlock('first master password', false); expect((await vault.reveal(0))['password'], 'login secret'); await vault.changePassword('second master password'); expect(io.records[0], ciphertext);
    vault.lock(); await vault.unlock('second master password', false); expect((await vault.reveal(0))['password'], 'login secret'); final row = Map<String, dynamic>.from(vault.entries[0]!); row['name'] = 'Renamed'; await vault.save(row, 0); expect((await vault.reveal(0))['password'], 'login secret'); vault.lock(); expect(vault.unlocked, false);
  }, timeout: const Timeout(Duration(minutes: 2)));
  test('Committed writes survive free-space refresh failure; uncertain commits lock the cache', () async {
    final io = _VaultIo(), vault = VaultState(io); await vault.unlock('master password', true); io.failInfo = true;
    await vault.save({'type': 'login', 'name': 'First', 'password': 'secret'}); await vault.save({'type': 'login', 'name': 'Second'}); expect(io.records.keys, unorderedEquals([0, 1])); expect(vault.entries.keys, unorderedEquals([0, 1])); expect(io.metadataReads, 0);
    io.failInfo = false; io.failAfterAction = true; await expectLater(vault.save({'type': 'login', 'name': 'Third'}), throwsStateError); expect(vault.unlocked, false); expect(vault.entries, isEmpty); expect(io.records.keys, unorderedEquals([0, 1, 2]));
    io.failAfterAction = false; await vault.unlock('master password', false); expect(vault.entries.keys, unorderedEquals([0, 1, 2])); vault.lock();
  }, timeout: const Timeout(Duration(minutes: 2)));
  test('A second client cannot make a stale slot overwrite a record', () async {
    final io = _VaultIo(), first = VaultState(io), second = VaultState(io); await first.unlock('master password', true); await second.unlock('master password', false);
    await second.save({'type': 'login', 'name': 'Other client', 'password': 'keep'}); await expectLater(first.save({'type': 'login', 'name': 'Stale write'}), throwsA(isA<VaultFailure>())); expect(first.unlocked, false); expect((await second.reveal(0))['password'], 'keep'); second.lock();
  }, timeout: const Timeout(Duration(minutes: 2)));
  test('Reveal detects changed metadata and validates the expected UUID', () async {
    final io = _VaultIo(), first = VaultState(io), second = VaultState(io); await first.unlock('master password', true); await first.save({'type': 'login', 'name': 'Old', 'password': 'secret'});
    await expectLater(first.reveal(0, 'wrong-id'), throwsStateError); expect(first.unlocked, true); await second.unlock('master password', false); await second.save({...second.entries[0]!, 'name': 'New'}, 0); await expectLater(first.reveal(0), throwsA(isA<VaultFailure>())); expect(first.unlocked, false); second.lock();
  }, timeout: const Timeout(Duration(minutes: 2)));
  test('Authenticated rejection keeps cache available for import rollback', () async {
    final io = _VaultIo(), vault = VaultState(io, cards: _BackupCards(io)); await vault.unlock('master password', true); await vault.save({'type': 'login', 'name': 'One'}); await vault.save({'type': 'login', 'name': 'Two'}); final backup = await vault.exportData('backup password'); io.rejectSlot = 3;
    await expectLater(vault.importData(backup, 'backup password'), throwsA(isA<VaultFailure>())); expect(vault.unlocked, true); expect(io.records.keys, unorderedEquals([0, 1])); expect(vault.entries.keys, unorderedEquals([0, 1])); vault.lock();
  }, timeout: const Timeout(Duration(minutes: 2)));

  test('Portable backup restores linked and standalone OATH records without passkeys', () async {
    final io = _VaultIo(), cards = _BackupCards(io), vault = VaultState(io, cards: cards); await vault.unlock('master password', true); final name = text('Test:alice'), secret = text('example test secret'), record = b([name.length, secret.length, 0x21, 6, 2, ...List.filled(16, 0), ...name, ...secret]), hotp = b([1, 1, 0x12, 8, 2, ...number(BigInt.one << 40, 8), ...List.filled(8, 0), 65, 42]); cards.records.addAll([record, hotp]); await vault.save({'type': 'login', 'name': 'Account', 'password': 'example password', 'oath': base64Encode(name), 'passkeys': ['a' * 64]}); final backup = await vault.exportData('backup password'); await expectLater(vault.importData(backup, 'backup password'), throwsStateError); expect(vault.entries.length, 1); cards.records.clear(); await vault.importData(backup, 'backup password'); expect(cards.records, [record, hotp]); final restored = await vault.reveal(1); expect(restored['oath'], base64Encode(name)); expect(restored['passkeys'], isNull); expect(restored['password'], 'example password'); vault.lock();
  }, timeout: const Timeout(Duration(minutes: 2)));

}
