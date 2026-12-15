// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:isolate';
import 'dart:ffi';
import 'dart:io';

import 'package:flutter/services.dart';
import 'package:ffi/ffi.dart';
import 'package:pointycastle/export.dart';
import 'package:cryptography/cryptography.dart' as crypt;

import 'bytes.dart';

Digest hashAlgorithm(String name) => Digest(
  {
        'sha1': 'SHA-1',
        'sha256': 'SHA-256',
        'sha384': 'SHA-384',
        'sha512': 'SHA-512',
      }[name] ??
      name,
);
Uint8List digest(List<int> data, [String name = 'sha256']) =>
    hashAlgorithm(name).process(b(data));
Uint8List mac(List<int> key, List<int> data, [String name = 'sha256']) {
  final h = HMac(
    hashAlgorithm(name),
    name == 'sha384' || name == 'sha512' ? 128 : 64,
  )..init(KeyParameter(b(key)));
  return h.process(b(data));
}

Future<Uint8List> pbkdf(
  String password,
  List<int> salt,
  int rounds, {
  int length = 32,
  String algorithm = 'sha256',
}) async {
  if (rounds < 1 ||
      rounds > 10000000 ||
      length < 1 ||
      length > 64 ||
      !['sha1', 'sha256', 'sha384', 'sha512'].contains(algorithm))
    throw ArgumentError('Invalid password derivation parameters');
  if (Platform.isAndroid && ServicesBinding.rootIsolateToken != null) {
    final result = await const MethodChannel('rocks.halhadus.s3key/backend')
        .invokeMethod<Uint8List>('pbkdf2', {
          'password': password,
          'salt': b(salt),
          'rounds': rounds,
          'length': length,
          'algorithm': algorithm,
        });
    if (result == null || result.length != length)
      throw StateError('Password derivation failed');
    return result;
  }
  return Isolate.run(() {
    if (Platform.isLinux)
      return nativePbkdf(password, salt, rounds, length, algorithm);
    final kdf = PBKDF2KeyDerivator(
      HMac(
        hashAlgorithm(algorithm),
        algorithm == 'sha512' || algorithm == 'sha384' ? 128 : 64,
      ),
    )..init(Pbkdf2Parameters(b(salt), rounds, length));
    final bytes = text(password);
    try {
      return kdf.process(bytes);
    } finally {
      bytes.fillRange(0, bytes.length, 0);
    }
  });
}

Uint8List hkdf(List<int> secret, String info) =>
    mac(mac(Uint8List(32), secret), [...text(info), 1]);
Uint8List cbc(
  List<int> key,
  List<int> iv,
  List<int> data, {
  bool encrypt = true,
  bool tripleDes = false,
}) {
  final cipher = CBCBlockCipher(tripleDes ? DESedeEngine() : AESEngine())
    ..init(encrypt, ParametersWithIV(KeyParameter(b(key)), b(iv)));
  if (data.length % cipher.blockSize != 0)
    throw const FormatException('Invalid block length');
  final out = Uint8List(data.length), input = b(data);
  try {
    for (var at = 0; at < input.length; at += cipher.blockSize) {
      cipher.processBlock(input, at, out, at);
    }
    return out;
  } finally {
    wipeBytes(input);
    cipher.reset();
  }
}

Future<Uint8List> seal(List<int> key, List<int> plain, List<int> aad) async {
  final nonce = randomBytes(12),
      box = await crypt.AesGcm.with256bits().encrypt(
        plain,
        secretKey: crypt.SecretKey(key),
        nonce: nonce,
        aad: aad,
      );
  return b([...nonce, ...box.cipherText, ...box.mac.bytes]);
}

Future<Uint8List> open(List<int> key, List<int> sealed, List<int> aad) async {
  if (sealed.length < 28)
    throw const FormatException('Truncated encrypted data');
  final value = crypt.SecretBox(
    sealed.sublist(12, sealed.length - 16),
    nonce: sealed.sublist(0, 12),
    mac: crypt.Mac(sealed.sublist(sealed.length - 16)),
  );
  return b(
    await crypt.AesGcm.with256bits().decrypt(
      value,
      secretKey: crypt.SecretKey(key),
      aad: aad,
    ),
  );
}

Future<Map<String, Uint8List>> x25519Agreement(List<int> peer) async {
  if (peer.length != 32)
    throw const FormatException('Invalid X25519 public key');
  final algorithm = crypt.X25519(), pair = await algorithm.newKeyPair();
  try {
    final public = await pair.extractPublicKey(),
        shared = await algorithm.sharedSecretKey(
          keyPair: pair,
          remotePublicKey: crypt.SimplePublicKey(
            peer,
            type: crypt.KeyPairType.x25519,
          ),
        );
    try {
      final secret = b(await shared.extractBytes());
      if (secret.every((v) => v == 0)) {
        wipeBytes(secret);
        throw const FormatException('Invalid X25519 shared secret');
      }
      return {'public': b(public.bytes), 'secret': secret};
    } finally {
      shared.destroy();
    }
  } finally {
    pair.destroy();
  }
}

Future<Map<String, Uint8List>> agreement(List<int> x, List<int> y) =>
    Isolate.run(() {
      final domain = ECDomainParameters('secp256r1'),
          prime = BigInt.parse(
            'ffffffff00000001000000000000000000000000ffffffffffffffffffffffff',
            radix: 16,
          );
      if (x.length != 32 ||
          y.length != 32 ||
          integer(x) >= prime ||
          integer(y) >= prime)
        throw const FormatException('Invalid ECDH point');
      final q = domain.curve.createPoint(integer(x), integer(y));
      if (q.isInfinity ||
          q.y!.square() !=
              q.x!.square() * q.x! + domain.curve.a! * q.x! + domain.curve.b!)
        throw const FormatException('Invalid ECDH point');
      final random = FortunaRandom()..seed(KeyParameter(randomBytes(32))),
          generator = ECKeyGenerator()
            ..init(
              ParametersWithRandom(ECKeyGeneratorParameters(domain), random),
            );
      final pair = generator.generateKeyPair(),
          private = pair.privateKey,
          public = pair.publicKey.Q!,
          shared = q * private.d;
      if (shared == null || shared.isInfinity)
        throw const FormatException('Invalid ECDH shared point');
      return {
        'x': number(public.x!.toBigInteger()!, 32),
        'y': number(public.y!.toBigInteger()!, 32),
        'secret': number(shared.x!.toBigInteger()!, 32),
      };
    });

Uint8List nativePbkdf(
  String password,
  List<int> salt,
  int rounds,
  int length,
  String algorithm,
) {
  final library = DynamicLibrary.open('libcrypto.so.3'),
      hash = library
          .lookupFunction<Pointer<Void> Function(), Pointer<Void> Function()>(
            'EVP_${algorithm}',
          ),
      derive = library
          .lookupFunction<
            Int32 Function(
              Pointer<Uint8>,
              Int32,
              Pointer<Uint8>,
              Int32,
              Int32,
              Pointer<Void>,
              Int32,
              Pointer<Uint8>,
            ),
            int Function(
              Pointer<Uint8>,
              int,
              Pointer<Uint8>,
              int,
              int,
              Pointer<Void>,
              int,
              Pointer<Uint8>,
            )
          >('PKCS5_PBKDF2_HMAC'),
      bytes = text(password),
      pass = calloc<Uint8>(bytes.length + 1),
      seasoning = calloc<Uint8>(salt.length + 1),
      output = calloc<Uint8>(length);
  try {
    pass.asTypedList(bytes.length).setAll(0, bytes);
    seasoning.asTypedList(salt.length).setAll(0, salt);
    if (derive(
          pass,
          bytes.length,
          seasoning,
          salt.length,
          rounds,
          hash(),
          length,
          output,
        ) !=
        1)
      throw StateError('Password derivation failed');
    return b(output.asTypedList(length));
  } finally {
    bytes.fillRange(0, bytes.length, 0);
    pass.asTypedList(bytes.length + 1).fillRange(0, bytes.length + 1, 0);
    seasoning.asTypedList(salt.length + 1).fillRange(0, salt.length + 1, 0);
    output.asTypedList(length).fillRange(0, length, 0);
    calloc.free(pass);
    calloc.free(seasoning);
    calloc.free(output);
  }
}
