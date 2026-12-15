// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/cards.dart';
import 'package:s3key_client/core/device.dart';
class _Io extends DeviceIo {
  final bool protected; final commands = <int>[]; _Io(this.protected);
  @override Future<T> card<T>(String application, Future<T> Function(CardSession) action) { final s = _Session(this); s.selected = b([...tlv(0x71, List.filled(8, 1)), ...tlv(0x79, [2, 1, 0]), if (protected) ...[...tlv(0x74, List.filled(8, 2)), ...tlv(0x7b, [1])]]); return action(s); }
}
class _Session extends CardSession {
  _Session(_Io io) : super(io, 'oath');
  @override Future<Uint8List> command(int ins, [int p1 = 0, int p2 = 0, List<int> data = const [], int cla = 0]) async { (io as _Io).commands.add(ins); if (ins == 0xa1) return b(tlv(0x72, [0x21, ...text('Example')])); if (ins == 1) return b([]); throw StateError('Unexpected APDU'); }
}
void main() {
  test('Unprotected OATH is listed without VALIDATE', () async { final io = _Io(false), rows = await Cards(io).oath('list', {}) as List; expect(rows.single['name'], 'Example'); expect(io.commands, [0xa1]); });
  test('Reading password state never authenticates', () async { final io = _Io(true), info = await Cards(io).oath('info', {}) as Map; expect(info['password_set'], true); expect(io.commands, isEmpty); });
  test('Vault account creation refuses to replace a duplicate', () async { final io = _Io(false); await expectLater(Cards(io).oath('add', {'name': 'Example', 'secret': 'JBSWY3DPEHPK3PXP', 'reject_existing': true}), throwsA(isA<StateError>())); expect(io.commands, [0xa1]); });
  test('Vault account creation accepts a new name', () async { final io = _Io(false); await Cards(io).oath('add', {'name': 'New', 'secret': 'JBSWY3DPEHPK3PXP', 'reject_existing': true}); expect(io.commands, [0xa1, 1]); });
  test('Missing password is rejected before an authentication attempt', () async { final io = _Io(true); await expectLater(Cards(io).oath('list', {}), throwsA(isA<StateError>())); expect(io.commands, isEmpty); });
}
