// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:isolate';
import 'dart:typed_data';

import 'bytes.dart';
import 'crypto.dart';
import 'device.dart';
import 'keys.dart';

Uint8List binary(dynamic value) {
  if (value is! String || value.length > 2 * 1048576)
    throw const FormatException('Invalid binary value');
  return base64Decode(value);
}

Uint8List pin(dynamic value, [int minimum = 1, int maximum = 127]) {
  final data = text(value as String);
  if (data.length < minimum || data.length > maximum)
    throw ArgumentError('Invalid PIN length');
  return data;
}

Map<String, dynamic> download(
  String name,
  List<int> data, [
  String mime = 'application/octet-stream',
]) => {
  'download': {'name': name, 'data': base64Encode(data), 'mime': mime},
};
Uint8List base32(String input) {
  final value = input
      .toUpperCase()
      .replaceAll(' ', '')
      .replaceAll(RegExp(r'=+$'), '');
  var bits = 0, acc = 0;
  final out = <int>[];
  for (final char in value.codeUnits) {
    final n = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'.codeUnits.indexOf(char);
    if (n < 0) throw const FormatException('Invalid base32 secret');
    acc = acc << 5 | n;
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      out.add(acc >> bits & 255);
      acc &= (1 << bits) - 1;
    }
  }
  if (acc != 0 || !{0, 2, 4, 5, 7}.contains(value.length % 8))
    throw const FormatException('Invalid base32 padding');
  return b(out);
}

// Portable OATH record: lengths, type, digits, properties, counter, last, name, key.
String oathBackupReference(List<int> record) {
  if (record.length < 23 ||
      record[0] < 1 ||
      record[0] > 64 ||
      record[1] < 1 ||
      record[1] > 128 ||
      record.length != 21 + record[0] + record[1] ||
      ![0x10, 0x20].contains(record[2] & 0xf0) ||
      ![1, 2, 3].contains(record[2] & 15) ||
      record[3] < 6 ||
      record[3] > 8 ||
      record[4] & ~3 != 0)
    throw const FormatException('Invalid OATH backup record');
  final name = record.sublist(21, 21 + record[0]);
  utf8.decode(name);
  return base64Encode(name);
}

class Cards {
  final DeviceIo io;
  Cards(this.io);
  Future<List<Uint8List>> exportOath(
    String password,
    void Function() check,
  ) async {
    final records = <Uint8List>[];
    try {
      await io.card('oath', (s) async {
        check();
        await s.oathUnlock(password);
        final names = <String>{};
        for (var page = 0; page < 2; page++) {
          check();
          final raw = await s.command(6, 0, 0, [page]);
          try {
            final fields = tlvEntries(raw);
            try {
              if (fields.length > 32)
                throw const FormatException('Invalid OATH backup page');
              for (final field in fields) {
                if (field.key != 0x71 ||
                    !names.add(oathBackupReference(field.value)))
                  throw const FormatException(
                    'Invalid or duplicate OATH account',
                  );
                records.add(b(field.value));
              }
            } finally {
              for (final field in fields) {
                wipeBytes(field.value);
              }
            }
          } finally {
            wipeBytes(raw);
          }
          check();
        }
      });
      check();
      return records;
    } catch (_) {
      for (final record in records) {
        wipeBytes(record);
      }
      rethrow;
    }
  }

  Future<void> restoreOath(
    List<Uint8List> records,
    String password,
    void Function() check,
  ) async {
    if (records.isEmpty) return;
    final names = records.map(oathBackupReference).toSet();
    if (names.length != records.length || records.length > 64)
      throw const FormatException('Invalid OATH backup accounts');
    var restored = 0, attempted = false;
    try {
      await io.card('oath', (s) async {
        check();
        await s.oathUnlock(password);
        final existing = tlvEntries(await s.command(0xa1));
        if (existing.any(
          (e) => e.key != 0x72 || e.value.length < 2 || e.value.length > 65,
        ))
          throw const FormatException('Invalid OATH account response');
        if (existing.any(
          (e) => names.contains(base64Encode(e.value.sublist(1))),
        ))
          throw StateError(
            'An OATH backup account already exists on this device; remove conflicting accounts before restoring',
          );
        if (existing.length + records.length > 64)
          throw StateError('Not enough free OATH account slots');
        for (final record in records) {
          check();
          attempted = true;
          await s.command(7, 0, 0, record);
          restored++;
        }
        check();
      });
      check();
    } catch (error) {
      if (attempted)
        throw StateError(
          'OATH restore interrupted: $restored of ${records.length} accounts acknowledged; a further account may have been written. Inspect OATH before retrying. $error',
        );
      rethrow;
    }
  }

  Future<dynamic> oath(
    String action,
    Map<String, dynamic> p,
  ) => io.card('oath', (s) async {
    final info = parseTlv(s.selected);
    if (info[0x71] == null || info[0x71]!.isEmpty)
      throw const FormatException('Missing OATH identity');
    if (action == 'info')
      return {
        'id': hex(info[0x71]!),
        'version': info[0x79]?.toList(),
        'password_set': info.containsKey(0x74),
      };
    if (info.containsKey(0x74) && action != 'reset')
      await s.oathUnlock(p['password'] as String? ?? '');
    final name = text(p['name'] as String? ?? '');
    if (action == 'list') {
      final rows = tlvEntries(await s.command(0xa1));
      if (rows.any(
        (e) =>
            e.key != 0x72 ||
            e.value.length < 2 ||
            e.value.length > 65 ||
            ![0x10, 0x20].contains(e.value[0] & 0xf0),
      ))
        throw const FormatException('Invalid OATH account response');
      return [
        for (final e in rows)
          {
            'name': utf8.decode(e.value.sublist(1)),
            'reference': base64Encode(e.value.sublist(1)),
            'type': e.value[0] & 0xf0 == 0x20 ? 'totp' : 'hotp',
            'algorithm': {1: 'sha1', 2: 'sha256', 3: 'sha512'}[e.value[0] & 15],
          },
      ];
    }
    if (action == 'calculate') {
      final now = DateTime.now().millisecondsSinceEpoch ~/ 1000,
          challenge = number(BigInt.from(now ~/ 30), 8),
          value = parseTlv(
            await s.command(0xa2, 0, 1, [
              ...tlv(0x71, name),
              ...tlv(0x74, challenge),
            ]),
          )[0x76];
      if (value == null || value.length != 5 || value[0] < 6 || value[0] > 8)
        throw const FormatException('Invalid OATH code');
      var divisor = 1;
      for (var i = 0; i < value[0]; i++) {
        divisor *= 10;
      }
      return {
        'code': (integer(value.sublist(1)).toInt() % divisor)
            .toString()
            .padLeft(value[0], '0'),
        'remaining':
            ((now ~/ 30 + 1) * 30 -
                    DateTime.now().millisecondsSinceEpoch ~/ 1000)
                .clamp(0, 30),
        'expires_at': (now ~/ 30 + 1) * 30000,
      };
    }
    if (action == 'add') {
      final secret = base32(p['secret'] as String),
          hash = {
            'sha1': 1,
            'sha256': 2,
            'sha512': 3,
          }[p['algorithm'] ?? 'sha1'],
          type = p['type'] ?? 'totp',
          digits = p['digits'] as int? ?? 6,
          counter = p['counter'] as int? ?? 0;
      try {
        if (name.isEmpty ||
            name.length > 64 ||
            secret.isEmpty ||
            secret.length > 128 ||
            hash == null ||
            !{'totp', 'hotp'}.contains(type) ||
            digits < 6 ||
            digits > 8 ||
            counter < 0 ||
            counter > 0xffffffff)
          throw ArgumentError('Invalid OATH account');
        if (p['reject_existing'] == true) {
          final rows = tlvEntries(await s.command(0xa1));
          if (rows.any(
            (e) =>
                e.key != 0x72 ||
                e.value.length < 2 ||
                e.value.length > 65 ||
                ![0x10, 0x20].contains(e.value[0] & 0xf0),
          ))
            throw const FormatException('Invalid OATH account response');
          if (rows.any((e) => same(e.value.sublist(1), name)))
            throw StateError(
              'An OATH account with this name already exists; link the existing account or choose another name',
            );
        }
        await s.command(1, 0, 0, [
          ...tlv(0x71, name),
          ...tlv(0x73, [
            (type == 'hotp' ? 0x10 : 0x20) | hash,
            digits,
            ...secret,
          ]),
          0x78,
          p['touch'] == false ? 0 : 2,
          if (type == 'hotp') ...tlv(0x7a, be32(counter)),
        ]);
      } finally {
        wipeBytes(secret);
      }
    } else if (action == 'delete') {
      await s.command(2, 0, 0, tlv(0x71, name));
    } else if (action == 'rename') {
      await s.command(5, 0, 0, [
        ...tlv(0x71, name),
        ...tlv(0x71, text(p['new_name'] as String)),
      ]);
    } else if (action == 'password') {
      final password = p['new_password'] as String;
      if (password.isEmpty) {
        await s.command(3, 0, 0, tlv(0x73, []));
      } else {
        final key = await pbkdf(
              password,
              info[0x71]!,
              1000,
              length: 16,
              algorithm: 'sha1',
            ),
            challenge = randomBytes(8);
        try {
          await s.command(3, 0, 0, [
            ...tlv(0x73, [1, ...key]),
            ...tlv(0x74, challenge),
            ...tlv(0x75, mac(key, challenge, 'sha1')),
          ]);
        } finally {
          key.fillRange(0, key.length, 0);
        }
      }
    } else if (action == 'reset') {
      await s.command(4, 0xde, 0xad);
    } else {
      throw ArgumentError('Unknown OATH operation');
    }
    return {};
  });
  Future<dynamic> openpgp(
    String action,
    Map<String, dynamic> p,
  ) => io.card('openpgp', (s) async {
    if (s.terminated) {
      if (action == 'info')
        return {'terminated': true, 'keys': <Map<String, dynamic>>[]};
      if (action == 'reset') {
        await s.command(0x44);
        return {};
      }
      throw StateError(
        'OpenPGP is deactivated; reset the card to reactivate it',
      );
    }
    Future<Uint8List> get(int tag) => s.command(0xca, tag >> 8, tag & 255);
    Future<void> put(int tag, List<int> value) async {
      await s.command(0xda, tag >> 8, tag & 255, value);
    }

    Future<String> algorithm(String slot) async {
      final i = pgpNames.indexOf(slot);
      if (i < 0) throw ArgumentError('Invalid slot');
      final attr = await get(i == 3 ? 0xda : 0xc1 + i);
      if (attr.isEmpty) throw const FormatException('Missing algorithm');
      if (attr[0] == 1 && attr.length >= 3)
        return 'rsa${attr[1] << 8 | attr[2]}';
      final oid = hex(attr.sublist(1)),
          name = curveOids.entries
              .where((e) => e.value == oid)
              .firstOrNull
              ?.key;
      if (name == null)
        throw const FormatException('Unsupported key algorithm');
      return name;
    }

    Future<Map<String, dynamic>> public(String slot) async => describeKey(
      await s.command(0x47, 0x81, 0, pgpRefs[slot]!),
      await algorithm(slot),
    );
    Future<Uint8List> pw(String value, int ref) async {
      pin(value, ref == 0x83 ? 8 : 6);
      final doc = parseTlv(await get(0xf9));
      if (same(doc[0x81] ?? [], [3])) {
        final salt = doc[ref == 0x83 ? 0x86 : 0x84]!,
            iterations = integer(doc[0x83]!).toInt();
        if (!same(doc[0x82] ?? [], [8]) ||
            iterations < 1 ||
            iterations > 16777216)
          throw const FormatException('Unsupported OpenPGP KDF parameters');
        return Isolate.run(() {
          final data = b([...salt, ...text(value)]),
              hash = hashAlgorithm('sha256');
          var count = iterations < data.length ? data.length : iterations;
          while (count > 0) {
            final n = count.clamp(0, data.length).toInt();
            hash.update(data, 0, n);
            count -= n;
          }
          final result = Uint8List(32);
          hash.doFinal(result, 0);
          wipeBytes(data);
          return result;
        });
      }
      return pin(value, ref == 0x83 ? 8 : 6);
    }

    Future<void> verify(String value, int ref) async {
      await s.command(0x20, 0, ref, await pw(value, ref));
    }

    Future<void> certificate(String slot) async {
      final index = {'authenticate': 0, 'decrypt': 1, 'sign': 2}[slot];
      if (index == null) throw ArgumentError('Invalid certificate slot');
      await s.command(0xa5, index, 4, tlv(0x60, tlv(0x5c, [0x7f, 0x21])));
    }

    if (action == 'info') {
      final status = await get(0xc4),
          holder = parseTlv(await get(0x65)),
          rows = <Map<String, dynamic>>[];
      if (status.length < 7)
        throw const FormatException('Invalid OpenPGP status');
      for (final slot in pgpNames) {
        final row = <String, dynamic>{
          'slot': slot,
          'touch_policy': (await get(0xd6 + pgpNames.indexOf(slot)))[0],
          'algorithm': await algorithm(slot),
        };
        try {
          row.addAll({'configured': true, ...await public(slot)});
        } on CardFailure catch (error) {
          if (error.status != 0x6a88) rethrow;
          row['configured'] = false;
        }
        rows.add(row);
      }
      return {
        'terminated': false,
        'name': utf8.decode(holder[0x5b] ?? [], allowMalformed: true),
        'language': utf8.decode(holder[0x5f2d] ?? [], allowMalformed: true),
        'login': utf8.decode(await get(0x5e), allowMalformed: true),
        'url': utf8.decode(await get(0x5f50), allowMalformed: true),
        'user_retries': status[4],
        'reset_retries': status[5],
        'admin_retries': status[6],
        'multiple_signatures': status[0] != 0,
        'kdf_enabled': !same(parseTlv(await get(0xf9))[0x81] ?? [], [0]),
        'keys': rows,
      };
    }
    if (action == 'public') return public(p['slot'] as String);
    if (action == 'certificate_read') {
      await certificate(p['slot'] as String);
      return download('openpgp-certificate.der', await get(0x7f21));
    }
    if (action == 'attestation_root')
      return download('openpgp-attestation.der', await get(0xfc));
    if (action == 'attest') {
      final slot = p['slot'] as String;
      await s.command(0xfb, pgpNames.indexOf(slot) + 1, 0, [], 0x80);
      await certificate(slot);
      return download('openpgp-attestation.der', await get(0x7f21));
    }
    if (action == 'change_pin') {
      final ref = p['admin'] == true ? 0x83 : 0x81;
      await s.command(0x24, 0, ref, [
        ...await pw(p['old'] as String, ref),
        ...await pw(p['pin'] as String, ref),
      ]);
      return {};
    }
    if (action == 'read_private') {
      final tag = int.parse(p['tag'] as String, radix: 16);
      if (![0x103, 0x104].contains(tag))
        throw ArgumentError('Invalid private object');
      await verify(p['pin'] as String, tag == 0x104 ? 0x83 : 0x82);
      return {'data': base64Encode(await get(tag))};
    }
    if (action == 'reset') {
      final admin = p['admin_pin'] as String? ?? '';
      if (admin.isNotEmpty) await verify(admin, 0x83);
      await s.command(0xe6);
      await s.command(0x44);
      return {};
    }
    await verify(p['admin_pin'] as String, 0x83);
    switch (action) {
      case 'generate':
        final slot = p['slot'] as String,
            attribute = pgpAttribute(p['algorithm'] as String, slot);
        await put(
          slot == 'attest' ? 0xda : 0xc1 + pgpNames.indexOf(slot),
          attribute,
        );
        try {
          await s.command(0x47, 0x80, 0, pgpRefs[slot]!);
        } catch (error) {
          throw StateError(
            'OpenPGP key attributes may have changed; generation failed, inspect the slot: $error',
          );
        }
        return public(slot);
      case 'import_key':
        final key = await loadKey(
              binary(p['data']),
              p['passphrase'] as String? ?? '',
            ),
            slot = p['slot'] as String;
        final parts = <MapEntry<int, Uint8List>>[];
        var attributesChanged = false;
        try {
          await put(
            slot == 'attest' ? 0xda : 0xc1 + pgpNames.indexOf(slot),
            pgpAttribute(key.algorithm, slot),
          );
          attributesChanged = true;
          parts.addAll([
            for (final e in key.parts)
              MapEntry(
                e.key,
                key.algorithm == 'x25519' ? b(e.value.reversed) : e.value,
              ),
          ]);
          await s.command(
            0xdb,
            0x3f,
            0xff,
            tlv(0x4d, [
              ...pgpRefs[slot]!,
              ...tlv(0x7f48, [
                for (final e in parts) ...tlvHeader(e.key, e.value.length),
              ]),
              ...tlv(0x5f48, [for (final e in parts) ...e.value]),
            ]),
          );
        } catch (error) {
          if (attributesChanged)
            throw StateError(
              'OpenPGP key attributes changed but import failed; inspect the slot: $error',
            );
          rethrow;
        } finally {
          for (final e in [...key.parts, ...parts]) {
            wipeBytes(e.value);
          }
        }
        break;
      case 'touch':
        await put(0xd6 + pgpNames.indexOf(p['slot'] as String), [
          p['policy'] as int,
          0x20,
        ]);
        break;
      case 'holder':
        for (final e in {
          0x5b: 'name',
          0x5e: 'login',
          0x5f50: 'url',
          0x5f2d: 'language',
        }.entries) {
          if (p.containsKey(e.value))
            await put(e.key, text(p[e.value] as String));
        }
        break;
      case 'reset_code':
        await put(
          0xd3,
          (p['reset_code'] as String).isEmpty ? [] : pin(p['reset_code'], 8),
        );
        break;
      case 'unblock':
        await s.command(0x2c, 2, 0x81, await pw(p['pin'] as String, 0x81));
        break;
      case 'certificate':
        await certificate(p['slot'] as String);
        await put(0x7f21, binary(p['data']));
        break;
      case 'write_private':
        final tag = int.parse(p['tag'] as String, radix: 16);
        if (![0x101, 0x102, 0x103, 0x104].contains(tag))
          throw ArgumentError('Invalid private object');
        if (tag == 0x101 || tag == 0x103)
          await verify(p['pin'] as String, 0x82);
        await put(tag, text(p['value'] as String));
        break;
      case 'multiple_signatures':
        await put(0xc4, [p['enabled'] == true ? 1 : 0]);
        break;
      case 'retries':
        await s.command(0xf2, 0, 0, [
          p['user'] as int,
          p['reset'] as int,
          p['admin'] as int,
        ]);
        break;
      case 'import_ds':
        await s.command(0xf3, pgpNames.indexOf(p['slot'] as String) + 1, 0, [
          ...binary(p['data']),
          ...tlv(0xab, [p['touch_policy'] as int? ?? 1]),
        ]);
        break;
      case 'kdf':
        await put(0xf9, binary(p['data']));
        break;
      case 'aes_key':
        await put(0xd5, binary(p['data']));
        break;
      default:
        throw ArgumentError('Unknown OpenPGP operation');
    }
    return {};
  });
  Future<dynamic> piv(String action, Map<String, dynamic> p) => io.card('piv', (
    s,
  ) async {
    if (action == 'info') {
      final rows = <Map<String, dynamic>>[];
      for (final slot in [
        0x9a,
        0x9c,
        0x9d,
        0x9e,
        ...List.generate(20, (i) => 0x82 + i),
        0xf9,
        0x80,
        0x81,
        0x9b,
      ]) {
        try {
          final m = parseTlv(await s.command(0xf7, 0, slot));
          for (final field in {1: 1, 2: 2, 3: 1, 5: 1, 6: 2}.entries) {
            if (m.containsKey(field.key) && m[field.key]!.length != field.value)
              throw const FormatException('Invalid PIV metadata');
          }
          if (slot == 0x9b && !m.containsKey(1))
            throw const FormatException('Missing management algorithm');
          final algorithm =
              pivAlgorithms.entries
                  .where((e) => same(m[1] ?? [], [e.value]))
                  .firstOrNull
                  ?.key ??
              hex(m[1] ?? []);
          rows.add({
            'slot': slot.toRadixString(16),
            if (slot == 0x9b) 'management_algorithm': m[1]![0],
            'algorithm': algorithm,
            if (m.containsKey(2)) ...{
              'pin_policy': m[2]![0],
              'touch_policy': m[2]![1],
            },
            if (m.containsKey(3))
              'origin': m[3]![0] == 1 ? 'generated' : 'imported',
            if (m.containsKey(5)) 'factory_default': m[5]![0] != 0,
            if (m.containsKey(6)) ...{
              'retry_limit': m[6]![0],
              'retries': m[6]![1],
            },
            if (m.containsKey(4)) ...describeKey(tlv(0x7f49, m[4]!), algorithm),
          });
        } on CardFailure catch (error) {
          if (error.status != 0x6a88) rethrow;
          if ([0x9a, 0x9c, 0x9d, 0x9e].contains(slot))
            rows.add({'slot': slot.toRadixString(16), 'configured': false});
        }
      }
      return {'slots': rows};
    }
    Uint8List padded(dynamic value, int min) {
      final bytes = pin(value, min, 8);
      if (bytes.any((c) => c < 48 || c > 57))
        throw ArgumentError('Use $min–8 digits');
      final out = Uint8List(8)..fillRange(0, 8, 255);
      out.setAll(0, bytes);
      return out;
    }

    if (['change_pin', 'change_puk', 'unblock'].contains(action)) {
      await s.command(
        action == 'unblock' ? 0x2c : 0x24,
        0,
        action == 'change_puk' ? 0x81 : 0x80,
        [
          ...padded(p['old'], action == 'change_pin' ? 6 : 8),
          ...padded(p['pin'], action == 'change_puk' ? 8 : 6),
        ],
      );
      return {};
    }
    if (action == 'reset') {
      await s.command(0xfb);
      return {};
    }
    final slot = int.parse(p['slot'] as String? ?? '9a', radix: 16);
    if (slot < 0 || slot > 255) throw ArgumentError('Invalid PIV slot');
    if (action == 'attest')
      return download('piv-attestation.der', await s.command(0xf9, slot));
    Uint8List object() =>
        number(BigInt.from(int.parse(p['object'] as String, radix: 16)), 3);
    if (action == 'certificate_read') {
      final raw = parseTlv(
        await s.command(0xcb, 0x3f, 0xff, tlv(0x5c, object())),
      )[0x53]!;
      final fields = parseTlv(raw), compression = fields[0x71];
      if (compression != null &&
          (compression.length != 1 || compression[0] != 0))
        throw const FormatException('Unsupported certificate compression');
      return download('piv-certificate.der', fields[0x70]!);
    }
    if ((p['management_key'] as String? ?? '').isEmpty) {
      final metadata = parseTlv(await s.command(0xf7, 0, 0x9b));
      if (!same(metadata[5] ?? [], [1]))
        throw ArgumentError('Enter the current PIV management key');
    }
    final management = unhex(
      (p['management_key'] as String? ?? '').isEmpty
          ? '0102030405060708' * 3
          : p['management_key'] as String,
    );
    final selected = p['management_algorithm'];
    try {
      await s.pivManagement(
        management,
        selected is int
            ? selected
            : selected is String && selected.isNotEmpty
            ? int.parse(selected)
            : null,
      );
    } finally {
      wipeBytes(management);
    }
    final policies = [
      ...tlv(0xaa, [p['pin_policy'] as int? ?? 2]),
      ...tlv(0xab, [p['touch_policy'] as int? ?? 2]),
    ];
    switch (action) {
      case 'generate':
        final algorithm = p['algorithm'] as String,
            id = pivAlgorithms[algorithm];
        if (id == null) throw ArgumentError('Unsupported PIV algorithm');
        return describeKey(
          await s.command(
            0x47,
            0,
            slot,
            tlv(0xac, [
              ...tlv(0x80, [id]),
              ...policies,
            ]),
          ),
          algorithm,
        );
      case 'import_key':
        final key = await loadKey(
              binary(p['data']),
              p['passphrase'] as String? ?? '',
            ),
            id = pivAlgorithms[key.algorithm];
        try {
          if (id == null) throw ArgumentError('Unsupported PIV algorithm');
          if (key.algorithm.startsWith('rsa') &&
              integer(key.parts[0].value) != BigInt.from(65537))
            throw const FormatException('PIV requires RSA exponent 65537');
          final material = key.algorithm.startsWith('rsa')
              ? [...tlv(1, key.parts[1].value), ...tlv(2, key.parts[2].value)]
              : tlv(6, key.parts.single.value);
          await s.command(0xfe, id, slot, [...material, ...policies]);
        } finally {
          for (final e in key.parts) {
            e.value.fillRange(0, e.value.length, 0);
          }
        }
        break;
      case 'management_key':
        final key = unhex(p['new_key'] as String),
            algorithm = p['algorithm'] as int;
        try {
          if ({3: 24, 8: 16, 10: 24, 12: 32}[algorithm] != key.length)
            throw ArgumentError(
              'Management key length does not match algorithm',
            );
          await s.command(0xff, 0xff, p['touch'] == true ? 0xfe : 0xff, [
            algorithm,
            0x9b,
            key.length,
            ...key,
          ]);
        } finally {
          wipeBytes(key);
        }
        break;
      case 'move':
        await s.command(
          0xf6,
          int.parse(p['destination'] as String, radix: 16),
          slot,
        );
        break;
      case 'delete':
        await s.command(0xf6, 0xff, slot);
        break;
      case 'import_ds':
        await s.command(0xf3, 0, slot, [...binary(p['data']), ...policies]);
        break;
      case 'certificate_write':
        await s.command(0xdb, 0x3f, 0xff, [
          ...tlv(0x5c, object()),
          ...tlv(0x53, [
            ...tlv(0x70, binary(p['data'])),
            ...tlv(0x71, [0]),
            ...tlv(0xfe, []),
          ]),
        ]);
        break;
      case 'retries':
        await s.command(0x20, 0, 0x80, padded(p['pin'], 6));
        await s.command(0xfa, p['pin_retries'] as int, p['puk_retries'] as int);
        break;
      default:
        throw ArgumentError('Unknown PIV operation');
    }
    return {};
  });
}
