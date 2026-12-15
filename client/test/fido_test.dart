// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/crypto.dart';
import 'package:s3key_client/core/device.dart';
import 'package:s3key_client/core/fido.dart';
class _Io extends DeviceIo { @override Future<T> hid<T>(Future<T> Function(HidSession) action) => action(_Hid(this)); }
class _Hid extends HidSession {
  int rps = 0; final token = Uint8List(32)..fillRange(0, 32, 0x42);
  _Hid(super.io);
  @override Future<Map<dynamic, dynamic>> cbor(int cmd, [Map<dynamic, dynamic>? params]) async {
    final p = params ?? {};
    if (cmd == 6 && p[2] == 2) return {1: {1: 2, 3: -25, -1: 1, -2: unhex('6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296'), -3: unhex('4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5')}};
    if (cmd == 6 && p[2] == 9) { expect(p[9], 4); final shared = (p[3] as Map)[-2] as Uint8List, aes = hkdf(shared, 'CTAP2 AES key'), encrypted = p[6] as Uint8List; expect(cbc(aes, encrypted.sublist(0, 16), encrypted.sublist(16), encrypt: false), digest(text('123456')).sublist(0, 16)); final iv = Uint8List(16); return {2: b([...iv, ...cbc(aes, iv, token)])}; }
    expect(cmd, 10); final sub = p[1] as int;
    if (sub == 2 || sub == 3) { if (sub == 2) rps = 0; final i = rps++; return {3: {'id': '$i.example'}, 4: Uint8List(32)..fillRange(0, 32, i), if (sub == 2) 5: 3}; }
    if (sub == 4) { expect(rps, 3, reason: 'RP enumeration must finish before credential enumeration'); final hash = (p[2] as Map)[1] as Uint8List, i = hash[0]; return {6: {'id': b([i]), 'name': 'User $i'}, 7: {'id': b([i, 42]), 'type': 'public-key'}, 8: {1: 1, 3: -8, -1: 6, -2: Uint8List(32)}, 9: 1, 10: 1}; }
    throw StateError('Unexpected credential management command');
  }
}
void main() { test('Multiple RP passkey listing completes both enumeration phases', () async { final rows = await Fido(_Io()).call('list', {'pin': '123456'}) as List; expect(rows.length, 3); expect(rows.map((r) => r['rp']['id']).toList(), ['0.example', '1.example', '2.example']); expect(rows.map((r) => r['reference']).toSet().length, 3); }); }
