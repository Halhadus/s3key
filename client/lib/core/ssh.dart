// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:dartssh2/dartssh2.dart';

import 'bytes.dart';
import 'cards.dart';
import 'cbor.dart';
import 'crypto.dart';
import 'device.dart';
import 'fido.dart';
import 'keys.dart';

class Ssh {
  final DeviceIo io;
  final Cards cards;
  Ssh(this.io, this.cards);
  Future<dynamic> call(String action, Map<String, dynamic> p) async {
    if (action == 'openpgp_generate')
      return cards.openpgp('generate', {...p, 'slot': 'authenticate'});
    if (action == 'openpgp_public')
      return cards.openpgp('public', {'slot': 'authenticate'});
    if (action == 'inspect') {
      final fields = utf8
          .decode(binary(p['data']))
          .trim()
          .split(RegExp(r'\s+'));
      if (fields.length < 2)
        throw const FormatException('Choose an SSH public key file');
      final blob = base64Decode(fields[1]);
      if (blob.length < 4)
        throw const FormatException('Invalid SSH public key');
      final verified = validateSshPublicBlob(fields[0], blob);
      return {
        'public_key': fields.join(' '),
        'fingerprint': fingerprint(blob),
        'type': fields[0],
        'structure': verified
            ? 'Validated'
            : 'Unsupported key format; header only',
      };
    }
    if (action != 'create_sk') throw ArgumentError('Unknown SSH operation');
    final application = p['application'] as String? ?? 'ssh:',
        comment = p['comment'] as String? ?? 'S3Key',
        password = p['passphrase'] as String? ?? '',
        algorithm = {'es256': -7, 'ed25519': -8}[p['algorithm'] ?? 'es256'];
    if (!application.startsWith('ssh:') ||
        text(application).length > 253 ||
        comment.contains(RegExp(r'[\r\n\x00]')) ||
        password.isEmpty ||
        algorithm == null)
      throw ArgumentError(
        'Invalid SSH application, algorithm, comment or passphrase',
      );
    late Uint8List handle, blob;
    late String type;
    await io.hid((hid) async {
      final client = PinClient(hid);
      Uint8List? token;
      try {
        token = await client.token(p['pin'] as String, 1, application);
        final challenge = randomBytes(32),
            response = await hid.cbor(1, {
              1: challenge,
              2: {'id': application, 'name': 'SSH'},
              3: {
                'id': randomBytes(32),
                'name': comment,
                'displayName': comment,
              },
              4: [
                {'type': 'public-key', 'alg': algorithm},
              ],
              7: {'rk': p['resident'] == true},
              8: mac(token, challenge),
              9: 2,
            }),
            auth = response[2] as Uint8List;
        if (auth.length < 55 ||
            !same(auth.sublist(0, 32), digest(text(application))) ||
            auth[32] & 0x45 != 0x45)
          throw const FormatException('Invalid SSH credential response');
        final size = auth[53] << 8 | auth[54];
        if (size < 1 || 55 + size >= auth.length)
          throw const FormatException('Invalid SSH credential identifier');
        handle = b(auth.sublist(55, 55 + size));
        final reader = CborReader(auth.sublist(55 + size)),
            cose = reader.read() as Map;
        if (cose[3] != algorithm)
          throw const FormatException('SSH credential algorithm mismatch');
        if (algorithm == -7) {
          if (cose[1] != 2 ||
              cose[-1] != 1 ||
              (cose[-2] as Uint8List).length != 32 ||
              (cose[-3] as Uint8List).length != 32)
            throw const FormatException('Invalid ES256 public key');
          type = 'sk-ecdsa-sha2-nistp256@openssh.com';
          blob = b([
            ...sshString(text(type)),
            ...sshString(text('nistp256')),
            ...sshString([
              4,
              ...(cose[-2] as Uint8List),
              ...(cose[-3] as Uint8List),
            ]),
            ...sshString(text(application)),
          ]);
        } else {
          if (cose[1] != 1 ||
              cose[-1] != 6 ||
              (cose[-2] as Uint8List).length != 32)
            throw const FormatException('Invalid Ed25519 public key');
          type = 'sk-ssh-ed25519@openssh.com';
          blob = b([
            ...sshString(text(type)),
            ...sshString(cose[-2] as Uint8List),
            ...sshString(text(application)),
          ]);
        }
      } finally {
        token?.fillRange(0, token.length, 0);
        client.close();
      }
    });
    final flags = 1 | (p['verify'] == false ? 0 : 4),
        private = await Isolate.run(() {
          final check = randomBytes(4),
              raw = b([
                ...check,
                ...check,
                ...blob,
                flags,
                ...sshString(handle),
                ...sshString([]),
                ...sshString(text(comment)),
              ]);
          try {
            return OpenSSHKeyPairs.encrypted(
              publicKeys: [blob],
              unencryptedPrivateKeyBlob: raw,
              passphrase: password,
              rounds: 64,
            ).toPem();
          } finally {
            raw.fillRange(0, raw.length, 0);
          }
        });
    return {
      ...download('id_s3key_sk', text(private)),
      'public_key': '$type ${base64Encode(blob)} $comment',
      'fingerprint': fingerprint(blob),
      'resident': p['resident'] == true,
      'application': application,
    };
  }
}

bool validateSshPublicBlob(String type, Uint8List blob) {
  var at = 0;
  Uint8List field() {
    if (blob.length - at < 4)
      throw const FormatException('Truncated SSH public key');
    final size = integer(blob.sublist(at, at + 4)).toInt();
    at += 4;
    if (size > blob.length - at)
      throw const FormatException('Truncated SSH public key');
    final value = b(blob.sublist(at, at + size));
    at += size;
    return value;
  }

  void positive() {
    final value = field();
    if (value.isEmpty ||
        value.first & 128 != 0 ||
        integer(value) == BigInt.zero ||
        value.length > 1 && value.first == 0 && value[1] & 128 == 0)
      throw const FormatException('Invalid SSH mpint');
  }

  void sized(int size) {
    if (field().length != size)
      throw const FormatException('Invalid SSH public key length');
  }

  if (utf8.decode(field()) != type)
    throw const FormatException('Invalid SSH public key type');
  if (type == 'ssh-rsa') {
    positive();
    positive();
  } else if (type == 'ssh-dss') {
    for (var i = 0; i < 4; i++) {
      positive();
    }
  } else if (type == 'ssh-ed25519' || type == 'sk-ssh-ed25519@openssh.com') {
    sized(32);
    if (type.startsWith('sk-')) {
      if (utf8.decode(field()).isEmpty)
        throw const FormatException('Invalid SSH application');
    }
  } else if ([
    'ecdsa-sha2-nistp256',
    'ecdsa-sha2-nistp384',
    'ecdsa-sha2-nistp521',
    'sk-ecdsa-sha2-nistp256@openssh.com',
  ].contains(type)) {
    final curve = utf8.decode(field()),
        size = {'nistp256': 32, 'nistp384': 48, 'nistp521': 66}[curve];
    if (size == null ||
        type != 'ecdsa-sha2-$curve' &&
            !(curve == 'nistp256' &&
                type == 'sk-ecdsa-sha2-nistp256@openssh.com'))
      throw const FormatException('Invalid SSH curve');
    final point = field();
    if (point.length != 1 + 2 * size || point.first != 4)
      throw const FormatException('Invalid SSH EC point encoding');
    if (type.startsWith('sk-')) {
      if (utf8.decode(field()).isEmpty)
        throw const FormatException('Invalid SSH application');
    }
  } else {
    return false;
  }
  if (at != blob.length)
    throw const FormatException('Trailing SSH public key data');
  return true;
}
