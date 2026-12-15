// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart' hide same;
import 'package:s3key_client/core/archive.dart';
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/cbor.dart';
import 'package:s3key_client/core/crypto.dart';
import 'package:s3key_client/core/device.dart';
class _Io extends DeviceIo {
  final operations = <int>[];
  @override Future<T> hid<T>(Future<T> Function(HidSession) action) => action(_Hid(this));
}
class _Hid extends HidSession {
  final token = Uint8List(32)..fillRange(0, 32, 0x42);
  _Hid(super.io);
  @override Future<Map<dynamic, dynamic>> cbor(int cmd, [Map<dynamic, dynamic>? params]) async {
    final p = params!;
    if (cmd == 6 && p[2] == 2) return {1: {1: 2, 3: -25, -1: 1, -2: unhex('6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296'), -3: unhex('4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5')}};
    if (cmd == 6 && p[2] == 9) { expect(p[9], 32); final aes = hkdf((p[3] as Map)[-2] as Uint8List, 'CTAP2 AES key'), iv = Uint8List(16); return {2: b([...iv, ...cbc(aes, iv, token)])}; }
    expect(cmd, 0x50); final op = p[1] as int, data = p[2] as Uint8List; expect(p[4], mac(token, [...List.filled(32, 255), 0x50, op, ...digest(data)])); (io as _Io).operations.add(op);
    if (op == 2) expect((cborDecode(data) as Map)[6], 1);
    if (op == 5) expect(data, [1]);
    return {};
  }
}
void main() {
  final vector = jsonDecode(File('test/archive_vector.json').readAsStringSync()) as Map, bytes = base64Decode(vector['archive'] as String);
  test('S3KA decrypts a Python-generated passkey and large-blob archive', () { final archive = decodeArchive(bytes); verifyArchive(archive, unhex(vector['key'] as String)); expect((archive[2] as List).length, 2); });
  test('S3KA import has no credential-export policy prerequisite', () async { final io = _Io(), result = await PortableArchive(io).call('archive_import', {'data': vector['archive'], 'password': vector['password'], 'pin': '123456'}) as Map; expect(result['imported'], 2); expect(io.operations, [2, 4, 4, 5]); }, timeout: const Timeout(Duration(minutes: 2)));
}
