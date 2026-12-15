// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:pointycastle/export.dart';

import 'bytes.dart';
import 'cbor.dart';
import 'crypto.dart';
import 'device.dart';
import 'fido.dart';
import 'cards.dart';

final archiveProtected = cborEncode({1: 31});
Map<int, dynamic> archiveHeader(int count) {
  final header = <int, dynamic>{
    1: 'S3KA',
    3: randomBytes(16),
    4: randomBytes(9),
    5: {1: 65536, 2: 3, 3: 4},
    6: count,
    7: 'argon2id',
  };
  validateArchiveHeader(header);
  return header;
}

void validateArchiveHeader(Map header) {
  if (!same(
        cborEncode(header.keys.toList()..sort()),
        cborEncode([1, 3, 4, 5, 6, 7]),
      ) ||
      header[1] != 'S3KA' ||
      header[7] != 'argon2id' ||
      header[3] is! Uint8List ||
      (header[3] as Uint8List).length != 16 ||
      header[4] is! Uint8List ||
      (header[4] as Uint8List).length != 9 ||
      header[6] is! int ||
      header[6] < 1 ||
      header[6] > 576 ||
      !same(cborEncode(header[5]), cborEncode({1: 65536, 2: 3, 3: 4})))
    throw const FormatException('Invalid S3KA header');
}

Future<Uint8List> archiveKey(Map header, String password) async {
  if (password.runes.length < 12 || text(password).length > 1024)
    throw ArgumentError('Use an archive password of 12 or more characters');
  final salt = b(header[3] as Uint8List);
  return Isolate.run(() {
    final kdf = Argon2BytesGenerator()
          ..init(
            Argon2Parameters(
              Argon2Parameters.ARGON2_id,
              salt,
              desiredKeyLength: 32,
              iterations: 3,
              lanes: 4,
              memory: 65536,
            ),
          ),
        bytes = text(password);
    try {
      return kdf.process(bytes);
    } finally {
      bytes.fillRange(0, bytes.length, 0);
    }
  });
}

Map<dynamic, dynamic> decodeArchive(Uint8List data) {
  if (data.length > 4194304)
    throw const FormatException('Archive exceeds 4 MiB');
  final value = cborDecode(data, maxBytes: 4194304);
  if (value is! Map ||
      value.length != 2 ||
      value[1] is! Uint8List ||
      value[2] is! List ||
      !same(cborEncode(value), data))
    throw const FormatException('Invalid S3KA archive');
  final header = cborDecode(value[1] as Uint8List);
  if (header is! Map) throw const FormatException('Invalid archive header');
  validateArchiveHeader(header);
  if (!same(cborEncode(header), value[1] as Uint8List) ||
      header[6] != (value[2] as List).length)
    throw const FormatException('Invalid archive record count');
  for (var i = 0; i < header[6]; i++) {
    final row = value[2][i], nonce = b([...header[4] as Uint8List, ...be32(i)]);
    if (row is! List ||
        row.length != 3 ||
        row[0] is! Uint8List ||
        !same(row[0], archiveProtected) ||
        row[1] is! Map ||
        !same(cborEncode(row[1]), cborEncode({5: nonce})) ||
        row[2] is! Uint8List ||
        row[2].length < 17 ||
        row[2].length > 1936)
      throw const FormatException('Invalid encrypted archive record');
  }
  return value;
}

void verifyArchive(Map archive, Uint8List key) {
  final header = cborDecode(archive[1] as Uint8List) as Map,
      seen = <String>{},
      blob = BytesBuilder();
  int? total;
  for (var i = 0; i < header[6]; i++) {
    final encrypted = archive[2][i] as List,
        cipher = CCMBlockCipher(AESEngine())
          ..init(
            false,
            AEADParameters(
              KeyParameter(key),
              128,
              encrypted[1][5] as Uint8List,
              cborEncode([
                'Encrypt0',
                archiveProtected,
                b([...digest(archive[1] as Uint8List), ...be32(i)]),
              ]),
            ),
          );
    final plain = cipher.process(encrypted[2] as Uint8List);
    dynamic decoded;
    try {
      final row = decoded = cborDecode(plain);
      if (row is! Map ||
          !same(cborEncode(row), plain) ||
          ![0, 1, 2].contains(row[0]))
        throw const FormatException('Invalid archive record');
      if (row[0] == 1) {
        if (row.length != 4 ||
            row[1] != blob.length ||
            row[2] is! int ||
            row[2] < 17 ||
            row[2] > 32768 ||
            total != null && total != row[2] ||
            row[3] is! Uint8List ||
            row[3].isEmpty ||
            row[3].length > 512 ||
            blob.length + row[3].length > row[2])
          throw const FormatException('Invalid large blob record');
        total = row[2] as int;
        blob.add(row[3] as Uint8List);
      } else {
        if (row.length != 17 ||
            row[1] is! Uint8List ||
            row[2] is! String ||
            row[7] is! Uint8List ||
            row[7].length != 32 ||
            row[13] != true ||
            row[15] != 0 ||
            !seen.add('${row[2]}:${base64Encode(row[1] as Uint8List)}') ||
            seen.length > 512)
          throw const FormatException('Invalid passkey record');
      }
    } finally {
      if (decoded is Map) {
        for (final value in decoded.values) {
          if (value is Uint8List) wipeBytes(value);
        }
      }
      wipeBytes(plain);
      cipher.reset();
    }
  }
  final bytes = blob.takeBytes();
  try {
    if (total != null &&
        (bytes.length != total ||
            !same(
              digest(bytes.sublist(0, bytes.length - 16)).sublist(0, 16),
              bytes.sublist(bytes.length - 16),
            )))
      throw const FormatException('Invalid large blob checksum');
  } finally {
    bytes.fillRange(0, bytes.length, 0);
  }
}

class PortableArchive {
  final DeviceIo io;
  PortableArchive(this.io);
  Future<dynamic> call(String action, Map<String, dynamic> params) async {
    if (action == 'archive_info')
      return io.hid((hid) async {
        final info = await hid.cbor(0x50, {1: 0, 2: Uint8List(0)});
        return {
          'exportable': info[1],
          'eligible': info[2],
          'used': info[4],
          'large_blob_bytes': info[7],
        };
      });
    final importing = action == 'archive_import';
    if (!importing && action != 'archive_export')
      throw ArgumentError('Unknown archive action');
    Map<dynamic, dynamic>? archive;
    late Map header;
    Uint8List? key;
    try {
      if (importing) {
        final encoded = params['data'] as String;
        if (encoded.length > 5592408)
          throw const FormatException('Archive exceeds 4 MiB');
        archive = decodeArchive(base64Decode(encoded));
        header = cborDecode(archive[1] as Uint8List) as Map;
        key = await archiveKey(header, params['password'] as String);
        final validationKey = b(key);
        try {
          await Isolate.run(() => verifyArchive(archive!, validationKey));
        } finally {
          validationKey.fillRange(0, validationKey.length, 0);
        }
      }
      return await io.hid((hid) async {
        final pin = PinClient(hid);
        Uint8List? token;
        var begun = false, committed = false;
        try {
          token = await pin.token(params['pin'] as String, 32);
          Future<Map<dynamic, dynamic>> command(
            int op, [
            List<int> data = const [],
          ]) => hid.cbor(0x50, {
            1: op,
            2: b(data),
            if (op != 0) ...{
              3: 2,
              4: mac(token!, [
                ...List.filled(32, 255),
                0x50,
                op,
                ...digest(data),
              ]),
            },
          });
          if (!importing) {
            final info = await command(0),
                size = info[7] as int,
                count =
                    (info[2] as int) + (size > 17 ? (size + 511) ~/ 512 : 0);
            if (count == 0)
              throw StateError('No exportable credentials or large blobs');
            header = archiveHeader(count);
            key = await archiveKey(header, params['password'] as String);
          }
          await pin.agree();
          await command(
            2,
            cborEncode({
              1: pin.public,
              2: pin.encrypt(key!),
              3: header[4],
              4: digest(cborEncode(header)),
              5: header[6],
              6: importing ? 1 : 0,
            }),
          );
          begun = true;
          final records = <List<dynamic>>[];
          for (var i = 0; i < header[6]; i++) {
            if (importing) {
              await command(4, archive![2][i][2] as Uint8List);
            } else {
              final row = await command(3);
              records.add([
                archiveProtected,
                {
                  5: b([...header[4] as Uint8List, ...be32(i)]),
                },
                row[1],
              ]);
            }
          }
          final encoded = importing
              ? null
              : cborEncode({1: cborEncode(header), 2: records});
          if (encoded != null) {
            final decoded = decodeArchive(encoded), validationKey = b(key!);
            try {
              await Isolate.run(() => verifyArchive(decoded, validationKey));
            } finally {
              wipeBytes(validationKey);
            }
          }
          await command(5, [1]);
          committed = true;
          return importing
              ? {'imported': header[6]}
              : download('s3key-credentials.s3ka', encoded!);
        } finally {
          try {
            if (begun && !committed && token != null) {
              try {
                await hid.cbor(0x50, {
                  1: 5,
                  2: b([0]),
                  3: 2,
                  4: mac(token, [
                    ...List.filled(32, 255),
                    0x50,
                    5,
                    ...digest([0]),
                  ]),
                });
              } on CtapFailure catch (error) {
                if (error.status != 0x30) rethrow;
              }
            }
          } finally {
            wipeBytes(token);
            pin.close();
          }
        }
      });
    } finally {
      wipeBytes(key);
    }
  }
}
