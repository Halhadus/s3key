// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:typed_data';

import 'bytes.dart';
import 'cbor.dart';
import 'crypto.dart';
import 'device.dart';
import 'archive.dart';
import 'keys.dart';

const infoNames = {
  1: 'versions',
  2: 'extensions',
  3: 'aaguid',
  4: 'options',
  5: 'max_msg_size',
  6: 'pin_uv_protocols',
  7: 'max_creds_in_list',
  8: 'max_cred_id_length',
  9: 'transports',
  10: 'algorithms',
  11: 'max_large_blob',
  12: 'force_pin_change',
  13: 'min_pin_length',
  14: 'firmware_version',
  15: 'max_cred_blob_length',
  16: 'max_rpids_for_min_pin',
  17: 'preferred_platform_uv_attempts',
  18: 'uv_modality',
  19: 'certifications',
  20: 'remaining_disc_creds',
  21: 'vendor_prototype_config_commands',
  22: 'attestation_formats',
  23: 'uv_count_since_pin',
  24: 'long_touch_for_reset',
  25: 'enc_identifier',
  26: 'transports_for_reset',
  27: 'pin_complexity_policy',
  28: 'pin_complexity_policy_url',
  29: 'max_pin_length',
  30: 'enc_cred_store_state',
  31: 'authenticator_config_commands',
};
Map<String, dynamic> describeInfo(Map<dynamic, dynamic> value) => {
  for (final e in value.entries) infoNames[e.key] ?? e.key.toString(): e.value,
};

class PinClient {
  final HidSession hid;
  Uint8List? aes, hmac;
  Map<dynamic, dynamic>? public;
  PinClient(this.hid);
  Future<void> agree() async {
    close();
    final response = await hid.cbor(6, {1: 2, 2: 2}), peer = response[1] as Map;
    if (peer[1] != 2 || peer[3] != -25 || peer[-1] != 1)
      throw const FormatException('Invalid PIN key agreement');
    final pair = await agreement(peer[-2] as Uint8List, peer[-3] as Uint8List);
    public = {1: 2, 3: -25, -1: 1, -2: pair['x'], -3: pair['y']};
    aes = hkdf(pair['secret']!, 'CTAP2 AES key');
    hmac = hkdf(pair['secret']!, 'CTAP2 HMAC key');
    pair['secret']!.fillRange(0, 32, 0);
  }

  Uint8List encrypt(List<int> value) {
    final iv = randomBytes(16);
    return b([...iv, ...cbc(aes!, iv, value)]);
  }

  Uint8List decrypt(List<int> value) {
    if (value.length < 32 || value.length % 16 != 0)
      throw const FormatException('Invalid PIN protocol ciphertext');
    return cbc(aes!, value.sublist(0, 16), value.sublist(16), encrypt: false);
  }

  Future<Uint8List> token(String pin, int permission, [String? rp]) async {
    if (text(pin).isEmpty || text(pin).length > 63)
      throw ArgumentError('Invalid FIDO PIN length');
    await agree();
    final response = await hid.cbor(6, {
      1: 2,
      2: 9,
      3: public,
      6: encrypt(digest(text(pin)).sublist(0, 16)),
      9: permission,
      if (rp != null) 10: rp,
    });
    final token = decrypt(response[2] as Uint8List);
    if (token.length != 32) throw const FormatException('Invalid PIN token');
    return token;
  }

  Future<void> setPin(String pin, [String? old]) async {
    final info = await hid.cbor(4), min = info[13] as int? ?? 4;
    if (pin.runes.length < min || text(pin).length > 63 || pin.contains('\x00'))
      throw ArgumentError('Invalid FIDO PIN length');
    await agree();
    final padded = Uint8List(64)..setAll(0, text(pin)),
        encrypted = encrypt(padded),
        oldHash = old == null
            ? Uint8List(0)
            : encrypt(digest(text(old)).sublist(0, 16));
    try {
      await hid.cbor(6, {
        1: 2,
        2: old == null ? 3 : 4,
        3: public,
        4: mac(hmac!, [...encrypted, ...oldHash]),
        5: encrypted,
        if (old != null) 6: oldHash,
      });
    } finally {
      wipeBytes(padded);
    }
  }

  void close() {
    aes?.fillRange(0, aes!.length, 0);
    hmac?.fillRange(0, hmac!.length, 0);
    aes = hmac = null;
    public = null;
  }
}

class Fido {
  final DeviceIo io;
  Fido(this.io);
  Future<dynamic> call(String action, Map<String, dynamic> p) {
    if (action.startsWith('archive_'))
      return PortableArchive(io).call(action, p);
    return io.hid((hid) async {
      if (action == 'info') {
        final info = describeInfo(await hid.cbor(4)),
            retries = await hid.cbor(6, {1: 2, 2: 1});
        return {
          ...info,
          'pin_retries': retries[3],
          'power_cycle_required': retries[4] ?? false,
        };
      }
      if (action == 'reset') {
        await hid.cbor(7);
        return {};
      }
      if (action == 'retries') {
        final result = await hid.cbor(6, {1: 2, 2: 1});
        return {
          'retries': result[3],
          'power_cycle_required': result[4] ?? false,
        };
      }
      final client = PinClient(hid);
      Uint8List? token;
      try {
        if (action == 'set_pin' || action == 'change_pin') {
          await client.setPin(
            p['pin'] as String,
            action == 'change_pin' ? p['old'] as String : null,
          );
          return {};
        }
        final management = {'list', 'delete', 'update_user'}.contains(action);
        token = await client.token(p['pin'] as String, management ? 4 : 32);
        Future<Map<dynamic, dynamic>> command(
          int sub, [
          Map<dynamic, dynamic>? params,
        ]) => hid.cbor(10, {
          1: sub,
          if (params != null) 2: params,
          3: 2,
          4: mac(token!, [sub, if (params != null) ...cborEncode(params)]),
        });
        if (management) {
          if (action == 'delete') {
            await command(6, {
              2: {
                'id': base64Decode(p['credential_id'] as String),
                'type': 'public-key',
              },
            });
            return {};
          }
          if (action == 'update_user') {
            await command(7, {
              2: {
                'id': base64Decode(p['credential_id'] as String),
                'type': 'public-key',
              },
              3: {
                'id': base64Decode(p['user_id'] as String),
                'name': p['name'],
                'displayName': p['display_name'],
              },
            });
            return {};
          }
          final rows = <Map<String, dynamic>>[];
          Map<dynamic, dynamic> rp;
          try {
            rp = await command(2);
          } on CtapFailure catch (error) {
            if (error.status == 0x2e) return rows;
            rethrow;
          }
          final totalRp = rp[5] as int;
          if (totalRp < 1 || totalRp > 512)
            throw const FormatException('Invalid RP count');
          final rps = [rp];
          for (var i = 1; i < totalRp; i++) {
            rps.add(await command(3));
          }
          for (final entry in rps) {
            final rpHash = entry[4] as Uint8List;
            var credential = await command(4, {1: rpHash});
            final count = credential[9] as int;
            if (count < 1 || count > 512 - rows.length)
              throw const FormatException('Invalid credential count');
            for (var j = 0; j < count; j++) {
              if (j > 0) credential = await command(5);
              final cid = (credential[7] as Map)['id'] as Uint8List;
              rows.add({
                'reference': hex(digest([...rpHash, ...cid])),
                'rp': entry[3],
                'user': credential[6],
                'credential_id': base64Encode(cid),
                'public_key': credential[8] ?? {},
                ...describeCredentialKey(credential[8] as Map? ?? {}),
                'protection': credential[10],
              });
            }
          }
          return rows;
        }
        final sub = action == 'always_uv'
            ? 2
            : action == 'exportable'
            ? 255
            : 3;
        Map<dynamic, dynamic>? params;
        if (action == 'always_uv') {
          final info = await hid.cbor(4);
          if (((info[4] as Map)['alwaysUv'] == true) == (p['enabled'] == true))
            return describeInfo(info);
        } else if (action == 'minimum_pin') {
          params = {
            1: p['length'],
            if ((p['rp_ids'] as List? ?? []).isNotEmpty) 2: p['rp_ids'],
            3: p['force_change'] == true,
          };
        } else if (action == 'pin_complexity') {
          params = {4: p['enabled'] == true};
        } else if (action == 'exportable') {
          params = {1: 0x2876d868eeca4417, 2: p['enabled'] == true};
        } else {
          throw ArgumentError('Unknown FIDO operation');
        }
        await hid.cbor(13, {
          1: sub,
          if (params != null) 2: params,
          3: 2,
          4: mac(token, [
            ...List.filled(32, 255),
            13,
            sub,
            if (params != null) ...cborEncode(params),
          ]),
        });
        return describeInfo(await hid.cbor(4));
      } finally {
        token?.fillRange(0, token.length, 0);
        client.close();
      }
    });
  }
}
