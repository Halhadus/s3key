// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/cbor.dart';
import 'package:s3key_client/core/crypto.dart';
import 'package:s3key_client/core/device.dart';
import 'package:s3key_client/core/private_socket.dart';
import 'package:s3key_client/core/vault.dart';
import 'package:s3key_client/core/ssh.dart';
void main() {
  test('SSH inspection rejects incomplete and trailing public-key fields', () { final header = sshString(text('ssh-ed25519')), valid = b([...header, ...sshString(List.filled(32, 1))]); expect(validateSshPublicBlob('ssh-ed25519', valid), true); expect(() => validateSshPublicBlob('ssh-ed25519', header), throwsFormatException); expect(() => validateSshPublicBlob('ssh-ed25519', b([...valid, 0])), throwsFormatException); });
  test('Private export atomically replaces the destination with mode 0600', () async { if (!Platform.isLinux) return; final folder = await Directory.systemTemp.createTemp('s3key-export-test'); try { final file = File('${folder.path}/key'); await file.writeAsString('old'); privateMode(file.path, 0x1a4); await writePrivateFile(file.path, text('new')); expect(await file.readAsString(), 'new'); expect((await file.stat()).mode & 0x1ff, 0x180); expect(await folder.list().length, 1); } finally { await folder.delete(recursive: true); } });
  test('Canonical CBOR retains false and byte strings', () {
    final encoded = cborEncode({7: {'rk': false}, 1: b([1, 2]), 6: {'hmac-secret': false}});
    final value = cborDecode(encoded) as Map;
    expect(value[7]['rk'], false); expect(value[6]['hmac-secret'], false); expect(value[1], isA<Uint8List>()); expect(cborDecode(cborEncode([-7, -8, -35, null, true])), [-7, -8, -35, null, true]);
    expect(hex(cborEncode({2: 0, 1: 1})), 'a201010200');
  });
  test('TLV retains repeated OATH account tags', () {
    final packet = b([...tlv(0x72, [0x21, 65]), ...tlv(0x72, [0x21, 66])]);
    expect(tlvEntries(packet).map((v) => utf8.decode(v.value.sublist(1))).toList(), ['A', 'B']);
    expect(parseTlv(tlv(0x7f49, tlv(0x86, List.filled(133, 4))))[0x7f49]!.length, 136);
  });
  test('SHA256 and HMAC vectors', () {
    expect(hex(digest(text('abc'))), 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
    expect(hex(mac(List.filled(20, 0x0b), text('Hi There'))), 'b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7');
  });
  test('PBKDF2 SHA256 vector', () async { expect(hex(await pbkdf('password', text('salt'), 1)), '120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b'); });
  test('CBC processes every block', () {
    final key = unhex('2b7e151628aed2a6abf7158809cf4f3c'), iv = unhex('000102030405060708090a0b0c0d0e0f'), plain = unhex('6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51'), cipher = cbc(key, iv, plain);
    expect(hex(cipher), '7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2'); expect(cbc(key, iv, cipher, encrypt: false), plain);
  });
  test('Vault record encryption binds slot', () async { final key = randomBytes(32), sealed = await seal(key, text('account'), [...text('S3Key vault record'), ...le32(7)]); expect(utf8.decode(await open(key, sealed, [...text('S3Key vault record'), ...le32(7)])), 'account'); });
  test('PIN protocol ECDH agrees with a valid generator point', () async { final gx = unhex('6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296'), gy = unhex('4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5'), result = await agreement(gx, gy); expect(result['secret'], result['x']); });
  test('Browser matching normalizes HTTPS ports', () { expect(originOf('https://EXAMPLE.com:443/path'), 'https://example.com'); expect(originOf('https://example.com:8443/x'), 'https://example.com:8443'); });
  test('Vault records validate independent references', () { final row = {'id': uuid(), 'type': 'login', 'name': 'Account', 'passkeys': ['a' * 64], 'oath': base64Encode(text('Example'))}; validateEntry(row); expect(row['type'], 'login'); });
}
