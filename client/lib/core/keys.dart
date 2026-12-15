// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:dartssh2/dartssh2.dart';

import 'bytes.dart';
import 'crypto.dart';
import 'device.dart';

const curveOids = {
  'p256': '2a8648ce3d030107',
  'k256': '2b8104000a',
  'p384': '2b81040022',
  'p521': '2b81040023',
  'brainpool256': '2b2403030208010107',
  'brainpool384': '2b240303020801010b',
  'brainpool512': '2b240303020801010d',
  'ed25519': '2b06010401da470f01',
  'x25519': '2b060104019755010501',
};
const pgpNames = ['sign', 'decrypt', 'authenticate', 'attest'];
final pgpRefs = {
  'sign': unhex('b600'),
  'decrypt': unhex('b800'),
  'authenticate': unhex('a400'),
  'attest': unhex('b603840181'),
};
const pivAlgorithms = {
  'rsa1024': 6,
  'rsa2048': 7,
  'rsa3072': 5,
  'rsa4096': 0x16,
  'p256': 0x11,
  'p384': 0x14,
  'ed25519': 0xe0,
  'x25519': 0xe1,
};
String fingerprint(List<int> value) =>
    'SHA256:${base64Encode(digest(value)).replaceAll('=', '')}';
Uint8List derInt(BigInt value) {
  final out = number(value);
  return tlv(2, out.first & 128 == 0 ? out : [0, ...out]);
}

Uint8List derSequence(List<int> value) => tlv(0x30, value);
String pem(String label, List<int> value) {
  final encoded = base64Encode(value);
  return '-----BEGIN $label-----\n${[for (var at = 0; at < encoded.length; at += 64) encoded.substring(at, (at + 64).clamp(0, encoded.length).toInt())].join('\n')}\n-----END $label-----\n';
}

Map<String, dynamic> describeKey(List<int> data, String algorithm) {
  final fields = parseTlv(parseTlv(data)[0x7f49]!);
  late Uint8List der;
  Uint8List? blob;
  String? sshType;
  if (fields.containsKey(0x81)) {
    final n = integer(fields[0x81]!), e = integer(fields[0x82]!);
    der = derSequence([
      ...derSequence([...tlv(6, unhex('2a864886f70d010101')), 5, 0]),
      ...tlv(3, [
        0,
        ...derSequence([...derInt(n), ...derInt(e)]),
      ]),
    ]);
    sshType = 'ssh-rsa';
    blob = b([...sshString(text(sshType)), ...mpint(e), ...mpint(n)]);
  } else {
    var point = fields[0x86]!;
    if (algorithm == 'ed25519' || algorithm == 'x25519') {
      if (point.length == 33 && point[0] == 0x40) point = b(point.sublist(1));
      if (point.length != 32) throw const FormatException('Invalid public key');
      der = derSequence([
        ...derSequence(
          tlv(6, unhex(algorithm == 'ed25519' ? '2b6570' : '2b656e')),
        ),
        ...tlv(3, [0, ...point]),
      ]);
      if (algorithm == 'ed25519') {
        sshType = 'ssh-ed25519';
        blob = b([...sshString(text(sshType)), ...sshString(point)]);
      }
    } else {
      final oid = curveOids[algorithm];
      if (oid == null || point.first != 4)
        throw const FormatException('Invalid EC public key');
      der = derSequence([
        ...derSequence([
          ...tlv(6, unhex('2a8648ce3d0201')),
          ...tlv(6, unhex(oid)),
        ]),
        ...tlv(3, [0, ...point]),
      ]);
      final curve = {
        'p256': 'nistp256',
        'p384': 'nistp384',
        'p521': 'nistp521',
      }[algorithm];
      if (curve != null) {
        sshType = 'ecdsa-sha2-$curve';
        blob = b([
          ...sshString(text(sshType)),
          ...sshString(text(curve)),
          ...sshString(point),
        ]);
      }
    }
  }
  return {
    'algorithm': algorithm,
    'spki': base64Encode(der),
    'pem': pem('PUBLIC KEY', der),
    'fingerprint': fingerprint(blob ?? der),
    if (blob != null) 'ssh': '$sshType ${base64Encode(blob)}',
  };
}

Map<String, dynamic> describeCredentialKey(Map key) {
  if (key.isEmpty) return {};
  final algorithm = key[3];
  if (algorithm is int && ![-8, -7, -35].contains(algorithm))
    return {'algorithm': 'COSE $algorithm (unsupported)'};
  if (algorithm == -8 &&
      key[1] == 1 &&
      key[-1] == 6 &&
      key[-2] is Uint8List &&
      (key[-2] as Uint8List).length == 32)
    return describeKey(tlv(0x7f49, tlv(0x86, key[-2] as Uint8List)), 'ed25519');
  final size = algorithm == -7
      ? 32
      : algorithm == -35
      ? 48
      : 0;
  if (size == 0 ||
      key[1] != 2 ||
      key[-1] != (size == 32 ? 1 : 2) ||
      key[-2] is! Uint8List ||
      key[-3] is! Uint8List ||
      key[-2].length != size ||
      key[-3].length != size)
    throw const FormatException('Invalid credential public key');
  return describeKey(
    tlv(
      0x7f49,
      tlv(0x86, [4, ...key[-2] as Uint8List, ...key[-3] as Uint8List]),
    ),
    size == 32 ? 'p256' : 'p384',
  );
}

Uint8List pgpAttribute(String algorithm, String slot) {
  if (!pgpNames.contains(slot)) throw ArgumentError('Invalid OpenPGP slot');
  if (algorithm.startsWith('rsa')) {
    final bits = int.parse(algorithm.substring(3));
    if (![2048, 3072, 4096].contains(bits))
      throw ArgumentError('Unsupported RSA size');
    return b([1, bits >> 8, bits & 255, 0, 32, 0]);
  }
  if (algorithm == 'ed25519' && slot == 'decrypt' ||
      algorithm == 'x25519' && slot != 'decrypt' ||
      slot == 'attest' && algorithm == 'ed25519')
    throw ArgumentError('Algorithm does not match OpenPGP slot');
  final oid = curveOids[algorithm];
  if (oid == null) throw ArgumentError('Unsupported curve');
  return b([
    algorithm == 'ed25519'
        ? 0x16
        : slot == 'decrypt'
        ? 0x12
        : 0x13,
    ...unhex(oid),
  ]);
}

class ImportedKey {
  final String algorithm;
  final List<MapEntry<int, Uint8List>> parts;
  ImportedKey(this.algorithm, this.parts);
}

Future<ImportedKey> loadKey(Uint8List data, String password) async {
  try {
    return await Isolate.run(() async {
      try {
        return await _loadKey(data, password);
      } finally {
        wipeBytes(data);
      }
    });
  } finally {
    wipeBytes(data);
  }
}

Future<ImportedKey> _loadKey(Uint8List data, String password) async {
  final value = utf8.decode(data).trim();
  if (!value.contains('BEGIN PRIVATE KEY') &&
      !value.contains('BEGIN ENCRYPTED PRIVATE KEY')) {
    final pairs = SSHKeyPair.fromPem(value, password.isEmpty ? null : password);
    if (pairs.length != 1)
      throw const FormatException('Choose one private key');
    final key = pairs.single;
    if (key is OpenSSHRsaKeyPair)
      return ImportedKey('rsa${key.n.bitLength}', [
        MapEntry(0x91, number(key.e)),
        MapEntry(0x92, number(key.p)),
        MapEntry(0x93, number(key.q)),
      ]);
    if (key is OpenSSHEcdsaKeyPair) {
      final algorithm = {
        'nistp256': 'p256',
        'nistp384': 'p384',
        'nistp521': 'p521',
      }[key.curveId];
      if (algorithm == null) throw const FormatException('Unsupported curve');
      return ImportedKey(algorithm, [
        MapEntry(0x92, number(key.d, (key.q.length - 1) ~/ 2)),
      ]);
    }
    if (key is OpenSSHEd25519KeyPair)
      return ImportedKey('ed25519', [
        MapEntry(0x92, b(key.privateKey.sublist(0, 32))),
      ]);
    throw const FormatException('Unsupported private key');
  }
  var der = base64Decode(
    value.split(RegExp(r'\r?\n')).where((s) => !s.startsWith('-----')).join(),
  );
  try {
    if (value.contains('BEGIN ENCRYPTED PRIVATE KEY')) {
      final top = tlvEntries(parseTlv(der)[0x30]!),
          alg = tlvEntries(top[0].value);
      if (hex(alg[0].value) != '2a864886f70d01050d')
        throw const FormatException('Unsupported PKCS#8 encryption');
      final parameters = tlvEntries(alg[1].value),
          kdf = tlvEntries(parameters[0].value);
      if (hex(kdf[0].value) != '2a864886f70d01050c')
        throw const FormatException('Unsupported PKCS#8 KDF');
      final kp = tlvEntries(kdf[1].value),
          salt = kp[0].value,
          rounds = integer(kp[1].value).toInt();
      if (salt.isEmpty || salt.length > 1024 || rounds < 1 || rounds > 10000000)
        throw const FormatException('Invalid PKCS#8 KDF parameters');
      final prf = kp.where((e) => e.key == 0x30).firstOrNull,
          hash = prf == null
              ? 'sha1'
              : {
                  '2a864886f70d0207': 'sha1',
                  '2a864886f70d0209': 'sha256',
                  '2a864886f70d020a': 'sha384',
                  '2a864886f70d020b': 'sha512',
                }[hex(tlvEntries(prf.value).first.value)];
      if (hash == null) throw const FormatException('Unsupported PKCS#8 PRF');
      final cipher = tlvEntries(parameters[1].value),
          size = {
            '608648016503040102': 16,
            '608648016503040116': 24,
            '60864801650304012a': 32,
          }[hex(cipher[0].value)];
      if (size == null || cipher[1].value.length != 16)
        throw const FormatException('Unsupported PKCS#8 cipher');
      final explicitSize = kp.skip(2).where((e) => e.key == 2).firstOrNull;
      if (explicitSize != null && integer(explicitSize.value).toInt() != size)
        throw const FormatException('PKCS#8 key length mismatch');
      final key = await pbkdf(
        password,
        salt,
        rounds,
        length: size,
        algorithm: hash,
      );
      try {
        der = cbc(key, cipher[1].value, top[1].value, encrypt: false);
      } finally {
        key.fillRange(0, key.length, 0);
      }
      if (der.isEmpty)
        throw const FormatException('Invalid encrypted private key');
      final padding = der.last;
      if (padding < 1 ||
          padding > 16 ||
          padding > der.length ||
          der.sublist(der.length - padding).any((v) => v != padding))
        throw const FormatException(
          'Incorrect passphrase or invalid private key',
        );
      final unpadded = b(der.sublist(0, der.length - padding));
      wipeBytes(der);
      der = unpadded;
    }
    final fields = tlvEntries(parseTlv(der)[0x30]!),
        algorithm = tlvEntries(fields[1].value),
        oid = hex(algorithm[0].value),
        secret = fields[2].value;
    if (oid == '2a864886f70d010101') {
      final rsa = tlvEntries(parseTlv(secret)[0x30]!);
      return ImportedKey('rsa${integer(rsa[1].value).bitLength}', [
        MapEntry(0x91, number(integer(rsa[2].value))),
        MapEntry(0x92, number(integer(rsa[4].value))),
        MapEntry(0x93, number(integer(rsa[5].value))),
      ]);
    }
    if (oid == '2a8648ce3d0201') {
      final curve = hex(algorithm[1].value),
          name = curveOids.entries
              .where((e) => e.value == curve)
              .firstOrNull
              ?.key;
      if (name == null) throw const FormatException('Unsupported curve');
      final fields = tlvEntries(parseTlv(secret)[0x30]!);
      return ImportedKey(name, [MapEntry(0x92, fields[1].value)]);
    }
    if (oid == '2b6570' || oid == '2b656e') {
      final raw = parseTlv(secret)[4]!;
      if (raw.length != 32)
        throw const FormatException('Invalid private key length');
      return ImportedKey(oid == '2b6570' ? 'ed25519' : 'x25519', [
        MapEntry(0x92, raw),
      ]);
    }
    throw const FormatException('Unsupported private key');
  } finally {
    wipeBytes(der);
  }
}
