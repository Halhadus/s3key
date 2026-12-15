// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'bytes.dart';
import 'cards.dart' show Cards, oathBackupReference;
import 'crypto.dart';
import 'device.dart';
import 'linux_io.dart' show DeviceFailure;
import 'uri_match.dart';

const vaultRounds = 600000;
final vaultMagic = text('S3Key Vault\x01');
Map<String, dynamic> vaultInfo(Uint8List data) {
  if (data.length != 126 ||
      integer(data.sublist(2, 4)).toInt() != 256 ||
      integer(data.sublist(4, 6)).toInt() != 2048)
    throw const FormatException('Invalid vault information');
  return {
    'configured': data[0] != 0,
    'retries': data[1],
    'slots': 256,
    'record_max': 2048,
    'free_bytes': getLe(data, 6),
    'bitmap': b(data.sublist(10, 42)),
    'salt': b(data.sublist(42, 58)),
    'rounds': getLe(data, 58),
    'public': b(data.sublist(62, 94)),
    'challenge': b(data.sublist(94)),
  };
}

Future<Map<String, Uint8List>> stretch(String password, List<int> salt) async {
  if (password.runes.length < 12 || text(password).length > 1024)
    throw ArgumentError(
      'Use a master password of at least 12 characters and at most 1024 bytes',
    );
  final root = await pbkdf(password, salt, vaultRounds);
  try {
    return {
      'auth': mac(root, text('S3Key vault auth')),
      'wrap': mac(root, text('S3Key vault wrap')),
    };
  } finally {
    root.fillRange(0, root.length, 0);
  }
}

Future<Map<String, Uint8List>> makeConfig(String password) async {
  final salt = randomBytes(16), keys = await stretch(password, salt);
  try {
    return {
      'config': b([...salt, ...le32(vaultRounds), ...keys['auth']!]),
      'salt': salt,
    };
  } finally {
    wipeBytes(keys['auth']);
    wipeBytes(keys['wrap']);
  }
}

class VaultChannel {
  final VaultSession session;
  late Map<String, dynamic> info;
  Uint8List? key;
  int seq = 1;
  bool mutationAttempted = false;
  VaultChannel(this.session) {
    info = vaultInfo(session.selected);
  }
  Future<Map<String, Uint8List>> exchange() async {
    final public = info['public'] as Uint8List,
        agreement = await x25519Agreement(public),
        secret = agreement['secret']!,
        peer = agreement['public']!;
    try {
      final prk = mac([
        ...(info['challenge'] as Uint8List),
        ...public,
        ...peer,
        ...be32(session.cid),
      ], secret);
      try {
        return {
          'public': peer,
          'key': mac(prk, [...text('S3Key vault transport'), 1]),
        };
      } finally {
        wipeBytes(prk);
      }
    } finally {
      wipeBytes(secret);
    }
  }

  Future<void> configure(List<int> config) async {
    final exchange = await this.exchange(), transport = exchange['key']!;
    try {
      info = vaultInfo(
        await session.command(0x10, 0, [
          ...exchange['public']!,
          ...await seal(transport, config, text('setup')),
        ]),
      );
    } finally {
      wipeBytes(transport);
    }
  }

  Future<Uint8List> authenticate(
    List<int> credential, {
    bool password = false,
  }) async {
    close();
    final exchange = await this.exchange(),
        transport = exchange['key']!,
        proof = password
            ? b(credential)
            : mac(credential, [...text('resume'), ...transport]);
    try {
      final reply = await session.command(password ? 0x11 : 0x12, 0, [
        ...exchange['public']!,
        ...await seal(transport, proof, text(password ? 'unlock' : 'resume')),
      ]);
      Uint8List result;
      if (password) {
        if (reply.length != 92)
          throw const FormatException('Invalid vault authentication response');
        final responseKey = mac(transport, text('keys'));
        try {
          result = await open(responseKey, reply, text('keys'));
        } finally {
          wipeBytes(responseKey);
        }
      } else {
        if (!same(reply, mac(credential, [...text('resumed'), ...transport])))
          throw StateError('Invalid vault authentication response');
        result = Uint8List(0);
      }
      key = password
          ? mac(transport, text('session'))
          : mac(credential, [...text('session'), ...transport]);
      seq = 1;
      return result;
    } finally {
      wipeBytes(proof);
      wipeBytes(transport);
    }
  }

  Future<Uint8List> changeConfig(List<int> data) async {
    final reply = await command(0x23, 0, data),
        tokenKey = mac(key!, text('token'));
    try {
      if (reply.length != 60)
        throw const FormatException('Invalid vault password change response');
      return await open(tokenKey, reply, text('token'));
    } finally {
      wipeBytes(tokenKey);
    }
  }

  Future<Uint8List> protectConfig(List<int> data) async {
    final changeKey = mac(key!, text('change'));
    try {
      return await seal(changeKey, data, text('change'));
    } finally {
      wipeBytes(changeKey);
    }
  }

  Future<Uint8List> command(
    int ins, [
    int slot = 0,
    List<int> data = const [],
  ]) async {
    if (key == null || seq > 0xffffffff)
      throw StateError('Unlock the vault first');
    if ({0x21, 0x22, 0x23}.contains(ins)) mutationAttempted = true;
    final payload = ins == 0x23 ? await protectConfig(data) : data,
        counter = le32(seq++),
        reply = await session.command(ins, slot, [
          ...counter,
          ...payload,
          ...mac(key!, [ins, slot, ...counter, ...payload]),
        ]);
    if (reply.length < 34 ||
        !same(
          reply.sublist(reply.length - 32),
          mac(key!, [82, ...counter, ...reply.sublist(0, reply.length - 32)]),
        ))
      throw StateError('Invalid vault response');
    final status = integer(reply.sublist(0, 2)).toInt();
    if (status != 0x9000) throw VaultFailure(status, authenticated: true);
    return b(reply.sublist(2, reply.length - 32));
  }

  void close() {
    key?.fillRange(0, key!.length, 0);
    key = null;
  }
}

void validateEntry(Map<String, dynamic> row) {
  if (row.keys.any(
        (k) => !{
          'id',
          'type',
          'name',
          'username',
          'password',
          'uris',
          'notes',
          'folder',
          'passkeys',
          'oath',
        }.contains(k),
      ) ||
      !{'folder', 'login'}.contains(row['type']))
    throw const FormatException('Invalid vault entry');
  if (row['id'] is! String ||
      !RegExp(
        r'^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$',
      ).hasMatch(row['id'] as String))
    throw const FormatException('Invalid entry identifier');
  for (final e in {
    'name': 128,
    'username': 256,
    'password': 512,
    'notes': 256,
    'folder': 36,
  }.entries) {
    final value = row[e.key] ?? '';
    if (value is! String || text(value).length > e.value)
      throw FormatException('Invalid ${e.key}');
  }
  if ((row['name'] as String? ?? '').trim().isEmpty)
    throw const FormatException('An entry name is required');
  validateUris(row['uris'] ?? []);
  final refs = row['passkeys'] ?? [];
  if (refs is! List ||
      refs.length > 8 ||
      refs.any((v) => v is! String || !RegExp(r'^[0-9a-f]{64}$').hasMatch(v)))
    throw const FormatException('Invalid passkey references');
  final oath = row['oath'] ?? '';
  if (oath is! String || base64Decode(oath).length > 64)
    throw const FormatException('Invalid OATH reference');
  if (row['type'] == 'folder' &&
      ([
            'username',
            'password',
            'folder',
            'oath',
            'notes',
          ].any((key) => (row[key] as String? ?? '').isNotEmpty) ||
          refs.isNotEmpty ||
          (row['uris'] as List? ?? []).isNotEmpty))
    throw const FormatException('Folders cannot contain login fields');
}

Map<String, dynamic> metadata(Map<String, dynamic> row) => {
  for (final e in row.entries)
    if (!['password', 'notes'].contains(e.key)) e.key: e.value,
};
Uint8List recordAad(String section, int slot, [String id = '']) =>
    b([...text('S3Key vault $section'), ...le32(slot), ...text(id)]);

class VaultState {
  final DeviceIo io;
  final Cards cards;
  Uint8List? dek, auth, salt;
  int? freeBytes;
  Uint8List? storageRevision;
  Object contentRevision = Object();
  final entries = <int, Map<String, dynamic>>{};
  final encryptedMetadata = <int, Uint8List>{};
  Duration timeout = const Duration(minutes: 5);
  Timer? expiry;
  Object identity = Object(), lockEpoch = Object();
  void Function()? onLock;
  void Function(Uint8List)? onRevoke;
  VaultState(this.io, {Cards? cards}) : cards = cards ?? Cards(io);
  void lock({bool notify = true, bool revoke = true}) {
    if (revoke) lockEpoch = Object();
    if (auth != null && onRevoke != null) onRevoke!(mac(auth!, text('revoke')));
    identity = Object();
    expiry?.cancel();
    expiry = null;
    for (final secret in [dek, auth, salt]) {
      if (secret != null) secret.fillRange(0, secret.length, 0);
    }
    dek = auth = salt = null;
    freeBytes = null;
    storageRevision = null;
    contentRevision = Object();
    entries.clear();
    encryptedMetadata.clear();
    if (notify) onLock?.call();
  }

  bool get unlocked => dek != null;
  void touch() {
    expiry?.cancel();
    if (unlocked && timeout != Duration.zero) expiry = Timer(timeout, lock);
  }

  void setTimeout(Duration value) {
    if (value.isNegative || value > const Duration(days: 1))
      throw ArgumentError('Invalid vault timeout');
    timeout = value;
    touch();
  }

  void require() {
    if (!unlocked) throw StateError('Unlock the vault first');
    touch();
  }

  void check(Object ticket) {
    if (!identical(ticket, identity))
      throw StateError('Vault locked during the operation');
  }

  Map<String, dynamic> summary() => unlocked
      ? {
          'unlocked': true,
          'slots': 256,
          'record_max': 2048,
          'free_bytes': freeBytes,
          'entries': [
            for (final e in entries.entries)
              {'slot': e.key, ...metadata(e.value)},
          ],
        }
      : {'unlocked': false};
  Future<T> channel<T>(
    Future<T> Function(VaultChannel) action, {
    bool mutation = false,
    bool activity = true,
  }) async {
    if (activity) {
      require();
    } else if (!unlocked) {
      throw StateError('Unlock the vault first');
    }
    final ticket = identity, credential = b(auth!), seasoning = b(salt!);
    var attempted = false, verified = false;
    try {
      return await io.vault((s) async {
        check(ticket);
        final c = VaultChannel(s);
        try {
          if (!same(c.info['salt'] as Uint8List, seasoning)) {
            lock();
            throw StateError('The connected vault changed; unlock it again');
          }
          wipeBytes(await c.authenticate(credential));
          check(ticket);
          await verifySnapshot(c, ticket);
          verified = true;
          final result = await action(c);
          check(ticket);
          if (mutation) {
            final nextRevision = await readRevision(c);
            check(ticket);
            storageRevision = nextRevision;
            contentRevision = Object();
            try {
              final space = vaultInfo(await s.command(1))['free_bytes'] as int;
              check(ticket);
              freeBytes = space;
            } catch (error) {
              if (identical(ticket, identity)) freeBytes = null;
              stderr.writeln('Vault free-space refresh failed: $error');
            }
          }
          check(ticket);
          if (activity) touch();
          return result;
        } finally {
          attempted = c.mutationAttempted;
          c.close();
        }
      });
    } catch (error) {
      if (identical(ticket, identity) &&
          (!verified ||
              error is VaultFailure &&
                  !error.definitelyRejected &&
                  error.status != 0x6a88 ||
              error is! VaultFailure && attempted ||
              error is DeviceFailure ||
              error is StateError && !attempted && verified))
        lock();
      rethrow;
    } finally {
      credential.fillRange(0, credential.length, 0);
      seasoning.fillRange(0, seasoning.length, 0);
    }
  }

  Never changed() {
    lock();
    throw StateError('Vault records changed; unlock the vault again');
  }

  Future<Uint8List> readRevision(VaultChannel c) async {
    final value = await c.command(0x26);
    if (value.length != 16)
      throw const FormatException('Invalid vault storage revision');
    return value;
  }

  Future<void> verifySnapshot(VaultChannel c, Object ticket) async {
    final actual = await readRevision(c);
    check(ticket);
    if (storageRevision == null || !same(actual, storageRevision!)) changed();
  }

  void verifyRecord(int slot, List<int> data) {
    final size = _metadataSize(data), cached = encryptedMetadata[slot];
    if (cached == null || !same(data.sublist(2, 2 + size), cached)) changed();
  }

  Future<Uint8List> readRecord(VaultChannel c, int slot, Object ticket) async {
    final bitmap = c.info['bitmap'] as Uint8List;
    if (bitmap[slot ~/ 8] & (1 << (slot % 8)) == 0) changed();
    try {
      final data = await c.command(0x20, slot);
      check(ticket);
      verifyRecord(slot, data);
      return data;
    } on VaultFailure catch (error) {
      if (error.status == 0x6a88) changed();
      rethrow;
    } on FormatException {
      if (identical(ticket, identity)) lock();
      rethrow;
    }
  }

  Map<String, dynamic> entryAt(int slot, [String? expectedId]) {
    require();
    final row = entries[slot];
    if (row == null || expectedId != null && row['id'] != expectedId)
      throw StateError('Entry changed; refresh the vault');
    return row;
  }

  Future<Map<String, dynamic>> unlock(String password, bool create) async {
    lock(notify: false, revoke: false);
    final ticket = identity;
    Uint8List? newDek, newAuth, newSalt, newRevision;
    final rows = <int, Map<String, dynamic>>{}, snapshots = <int, Uint8List>{};
    int? available;
    try {
      await io.vault((session) async {
        final c = VaultChannel(session);
        try {
          if (create) {
            if (c.info['configured'] == true)
              throw StateError('Vault is already configured');
            final conf = await makeConfig(password);
            try {
              check(ticket);
              await c.configure(conf['config']!);
            } finally {
              wipeBytes(conf['config']);
            }
          } else if (c.info['configured'] != true)
            throw StateError('Create a vault first');
          if (c.info['rounds'] != vaultRounds)
            throw const FormatException('Invalid vault KDF parameters');
          newSalt = b(c.info['salt'] as Uint8List);
          final keys = await stretch(password, newSalt!);
          try {
            check(ticket);
            final secrets = await c.authenticate(keys['auth']!, password: true);
            try {
              if (secrets.length != 64)
                throw const FormatException('Invalid vault keys');
              newDek = b(secrets.sublist(0, 32));
              newAuth = b(secrets.sublist(32));
            } finally {
              wipeBytes(secrets);
            }
          } finally {
            wipeBytes(keys['auth']);
            wipeBytes(keys['wrap']);
          }
          check(ticket);
          newRevision = await readRevision(c);
          available = c.info['free_bytes'] as int;
          final bitmap = c.info['bitmap'] as Uint8List,
              key = mac(newDek!, text('S3Key vault metadata'));
          try {
            for (var slot = 0; slot < 256; slot++) {
              if (bitmap[slot ~/ 8] & (1 << (slot % 8)) == 0) continue;
              check(ticket);
              final data = await c.command(0x25, slot),
                  plain = await open(key, data, recordAad('metadata', slot));
              try {
                final row = Map<String, dynamic>.from(
                  jsonDecode(utf8.decode(plain)) as Map,
                );
                if (row.containsKey('password') || row.containsKey('notes'))
                  throw const FormatException('Invalid vault metadata');
                validateEntry(row);
                if (rows.values.any((e) => e['id'] == row['id']))
                  throw const FormatException('Duplicate entry identifier');
                rows[slot] = row;
                snapshots[slot] = b(data);
              } finally {
                plain.fillRange(0, plain.length, 0);
              }
            }
          } finally {
            key.fillRange(0, key.length, 0);
          }
        } finally {
          c.close();
        }
      });
      check(ticket);
      for (final row in rows.values) {
        if ((row['folder'] as String? ?? '').isNotEmpty &&
            !rows.values.any(
              (e) => e['type'] == 'folder' && e['id'] == row['folder'],
            ))
          throw const FormatException('Entry references a missing folder');
      }
      dek = newDek;
      auth = newAuth;
      salt = newSalt;
      storageRevision = newRevision;
      contentRevision = Object();
      freeBytes = available;
      entries.addAll(rows);
      encryptedMetadata.addAll(snapshots);
      touch();
      return summary();
    } catch (_) {
      if (newAuth != null && onRevoke != null)
        onRevoke!(mac(newAuth!, text('revoke')));
      newDek?.fillRange(0, newDek!.length, 0);
      newAuth?.fillRange(0, newAuth!.length, 0);
      newSalt?.fillRange(0, newSalt!.length, 0);
      if (identical(ticket, identity)) lock(notify: false);
      rethrow;
    }
  }

  Future<Map<String, dynamic>> save(
    Map<String, dynamic> original, [
    int? slot,
  ]) async {
    require();
    final ticket = identity, row = Map<String, dynamic>.from(original);
    row.putIfAbsent('id', uuid);
    row.putIfAbsent('uris', () => <Map<String, dynamic>>[]);
    validateEntry(row);
    slot ??= List.generate(
      256,
      (i) => i,
    ).where((i) => !entries.containsKey(i)).firstOrNull;
    if (slot == null || slot < 0 || slot >= 256)
      throw StateError('Vault has no free entry slots');
    final at = slot;
    if (entries.entries.any((e) => e.key != at && e.value['id'] == row['id']) ||
        entries[at] != null &&
            (entries[at]!['id'] != row['id'] ||
                entries[at]!['type'] != row['type']))
      throw const FormatException('Invalid entry identifier');
    if (row['type'] == 'login' &&
        (row['folder'] as String? ?? '').isNotEmpty &&
        !entries.values.any(
          (e) => e['type'] == 'folder' && e['id'] == row['folder'],
        ))
      throw StateError('Folder not found');
    final meta = metadata(row), key = b(dek!);
    Uint8List? plain, secretPlain, metaKey, secretKey;
    try {
      plain = text(jsonEncode(meta));
      metaKey = mac(key, text('S3Key vault metadata'));
      secretKey = mac(key, text('S3Key vault secret'));
      final encryptedMeta = await seal(
        metaKey,
        plain,
        recordAad('metadata', at),
      );
      check(ticket);
      await channel((c) async {
        final secret = <String, dynamic>{'password': '', 'notes': ''};
        Uint8List? encryptedSecret;
        try {
          if (entries.containsKey(at) &&
              (!row.containsKey('password') || !row.containsKey('notes'))) {
            final old = await readRecord(c, at, ticket),
                size = _metadataSize(old);
            final oldCipher = b(old.sublist(2 + size)),
                decoded = await open(
                  secretKey!,
                  oldCipher,
                  recordAad('secret', at, row['id'] as String),
                );
            try {
              final previous = Map<String, dynamic>.from(
                jsonDecode(utf8.decode(decoded)) as Map,
              );
              try {
                if (previous.keys.any(
                  (name) => !['password', 'notes'].contains(name),
                ))
                  throw const FormatException('Invalid vault secret');
                validateEntry({...entries[at]!, ...previous});
                secret.addAll(previous);
              } finally {
                previous.clear();
              }
            } finally {
              wipeBytes(decoded);
            }
            if (!row.containsKey('password') && !row.containsKey('notes'))
              encryptedSecret = oldCipher;
          }
          for (final name in ['password', 'notes']) {
            if (row.containsKey(name)) secret[name] = row[name];
          }
          if (encryptedSecret == null) {
            secretPlain = text(jsonEncode(secret));
            encryptedSecret = await seal(
              secretKey!,
              secretPlain!,
              recordAad('secret', at, row['id'] as String),
            );
          }
          final encrypted = b([
            encryptedMeta.length >> 8,
            encryptedMeta.length & 255,
            ...encryptedMeta,
            ...encryptedSecret,
          ]);
          if (encrypted.length > 2048)
            throw const FormatException('Entry exceeds device record size');
          check(ticket);
          await c.command(0x21, at, encrypted);
        } finally {
          secret.clear();
        }
      }, mutation: true);
      check(ticket);
      entries[at] = meta;
      encryptedMetadata[at] = b(encryptedMeta);
      return summary();
    } finally {
      row.remove('password');
      row.remove('notes');
      for (final value in [key, plain, secretPlain, metaKey, secretKey]) {
        wipeBytes(value);
      }
    }
  }

  int _metadataSize(List<int> data) {
    final size = data.length >= 2 ? data[0] << 8 | data[1] : 0;
    if (size < 28 || size + 30 > data.length || data.length > 2048)
      throw const FormatException('Invalid encrypted record');
    return size;
  }

  Future<Map<String, dynamic>> delete(int slot, [String? expectedId]) async {
    final row = entryAt(slot, expectedId), ticket = identity;
    if (row['type'] == 'folder' &&
        entries.values.any((e) => e['folder'] == row['id']))
      throw StateError('Move entries out of this folder before deleting it');
    await channel((c) => c.command(0x22, slot), mutation: true);
    check(ticket);
    entries.remove(slot);
    encryptedMetadata.remove(slot);
    return summary();
  }

  Future<Map<String, dynamic>> reveal(int slot, [String? expectedId]) async {
    final row = entryAt(slot, expectedId), ticket = identity;
    final key = mac(dek!, text('S3Key vault secret'));
    Uint8List? plain;
    try {
      final data = await channel((c) async {
            return readRecord(c, slot, ticket);
          }),
          size = _metadataSize(data);
      plain = await open(
        key,
        data.sublist(2 + size),
        recordAad('secret', slot, row['id'] as String),
      );
      check(ticket);
      final secret = Map<String, dynamic>.from(
        jsonDecode(utf8.decode(plain)) as Map,
      );
      try {
        if (secret.keys.any((name) => !['password', 'notes'].contains(name)))
          throw const FormatException('Invalid vault secret');
        final result = {...row, ...secret};
        validateEntry(result);
        return result;
      } finally {
        secret.clear();
      }
    } finally {
      key.fillRange(0, key.length, 0);
      wipeBytes(plain);
    }
  }

  Future<Map<String, dynamic>> changePassword(String password) async {
    require();
    final ticket = identity, config = await makeConfig(password);
    Uint8List? payload;
    try {
      check(ticket);
      payload = b([...config['config']!, ...dek!]);
      await channel((c) async {
        final token = await c.changeConfig(payload!);
        try {
          if (!identical(ticket, identity) && onRevoke != null)
            onRevoke!(mac(token, text('revoke')));
          check(ticket);
          wipeBytes(auth);
          wipeBytes(salt);
          auth = b(token);
          salt = b(config['salt']!);
        } finally {
          wipeBytes(token);
        }
      }, mutation: true);
      return summary();
    } finally {
      wipeBytes(payload);
      wipeBytes(config['config']);
    }
  }

  Future<Uint8List> exportData(
    String password, {
    String oathPassword = '',
  }) async {
    require();
    final ticket = identity,
        rows = <Map<String, dynamic>>[],
        seasoning = randomBytes(16);
    Uint8List? plain;
    Map<String, Uint8List>? keys;
    List<Uint8List> accounts = [];
    try {
      keys = await stretch(password, seasoning);
      check(ticket);
      await channel((c) => verifySnapshot(c, ticket));
      for (final slot in entries.keys.toList()) {
        final row = await reveal(slot);
        row.remove('passkeys');
        rows.add(row);
      }
      accounts = await cards.exportOath(oathPassword, () {
        check(ticket);
        touch();
      });
      final references = {
        for (final account in accounts)
          if (account[2] & 0xf0 == 0x20) oathBackupReference(account),
      };
      for (final row in rows) {
        final reference = row['oath'] as String? ?? '';
        if (reference.isNotEmpty && !references.contains(reference))
          throw StateError(
            'A vault entry links to a missing TOTP account; repair its OATH link before exporting',
          );
      }
      await channel((c) => verifySnapshot(c, ticket));
      plain = text(
        jsonEncode({
          'entries': rows,
          'oath': accounts.map(base64Encode).toList(),
        }),
      );
      check(ticket);
      final result = b([
        ...vaultMagic,
        ...seasoning,
        ...await seal(keys['wrap']!, plain, [...vaultMagic, ...seasoning]),
      ]);
      check(ticket);
      return result;
    } finally {
      for (final row in rows) {
        row.clear();
      }
      for (final account in accounts) {
        wipeBytes(account);
      }
      rows.clear();
      wipeBytes(plain);
      if (keys != null) {
        for (final key in keys.values) {
          wipeBytes(key);
        }
      }
    }
  }

  Future<Map<String, dynamic>> importData(
    Uint8List data,
    String password, {
    String oathPassword = '',
  }) async {
    require();
    final ticket = identity;
    if (data.length < vaultMagic.length + 44 ||
        data.length > 1048576 ||
        !same(data.sublist(0, vaultMagic.length), vaultMagic))
      throw const FormatException('Invalid vault backup');
    final at = vaultMagic.length,
        seasoning = data.sublist(at, at + 16),
        keys = await stretch(password, seasoning);
    late Map archive;
    try {
      check(ticket);
      final plain = await open(keys['wrap']!, data.sublist(at + 16), [
        ...vaultMagic,
        ...seasoning,
      ]);
      try {
        final decoded = jsonDecode(utf8.decode(plain));
        if (decoded is! Map ||
            decoded.length != 2 ||
            decoded['entries'] is! List ||
            decoded['oath'] is! List)
          throw const FormatException('Invalid vault backup payload');
        archive = decoded;
      } finally {
        wipeBytes(plain);
      }
    } finally {
      for (final key in keys.values) {
        wipeBytes(key);
      }
    }
    final rows = archive['entries'] as List,
        oathRows = archive['oath'] as List,
        validated = <Map<String, dynamic>>[],
        accounts = <Uint8List>[];
    try {
      if (rows.length > 256 - entries.length)
        throw StateError('Not enough free entry slots');
      if (oathRows.length > 64)
        throw const FormatException('Too many OATH backup accounts');
      final references = <String>{}, totpReferences = <String>{};
      for (final item in oathRows) {
        if (item is! String || item.length > 284)
          throw const FormatException('Invalid OATH backup record');
        final account = base64Decode(item);
        accounts.add(account);
        final reference = oathBackupReference(account);
        if (!references.add(reference))
          throw const FormatException('Duplicate OATH backup account');
        if (account[2] & 0xf0 == 0x20) totpReferences.add(reference);
      }
      final ids = <String, String>{}, folders = <String>{};
      for (final item in rows) {
        final row = Map<String, dynamic>.from(item as Map);
        validateEntry(row);
        if (row.containsKey('passkeys'))
          throw const FormatException('Passkeys require a separate archive');
        final reference = row['oath'] as String? ?? '';
        if (reference.isNotEmpty && !totpReferences.contains(reference))
          throw const FormatException(
            'Backup references a missing TOTP account',
          );
        if (ids.containsKey(row['id']))
          throw const FormatException('Duplicate backup entry');
        ids[row['id'] as String] = uuid();
        if (row['type'] == 'folder') folders.add(row['id'] as String);
      }
      for (final item in rows) {
        final row = Map<String, dynamic>.from(item as Map);
        row['id'] = ids[row['id']];
        if ((row['folder'] as String? ?? '').isNotEmpty) {
          if (!folders.contains(row['folder']))
            throw const FormatException('Backup references a missing folder');
          row['folder'] = ids[row['folder']];
        }
        final metaSize = text(jsonEncode(metadata(row))).length,
            secretSize = text(
              jsonEncode({
                'password': row['password'] ?? '',
                'notes': row['notes'] ?? '',
              }),
            ).length;
        if (metaSize + secretSize + 58 > 2048)
          throw const FormatException(
            'Backup entry exceeds device record size',
          );
        validated.add(row);
      }
      validated.sort(
        (a, c) => (a['type'] == 'folder' ? 0 : 1).compareTo(
          c['type'] == 'folder' ? 0 : 1,
        ),
      );
      await channel((c) => verifySnapshot(c, ticket));
      await cards.restoreOath(accounts, oathPassword, () {
        check(ticket);
        touch();
      });
      final added = <int>[];
      try {
        for (final row in validated) {
          check(ticket);
          final slot = List.generate(
            256,
            (i) => i,
          ).firstWhere((i) => !entries.containsKey(i));
          await save(row, slot);
          added.add(slot);
        }
        check(ticket);
        return summary();
      } catch (error) {
        var rolledBack = 0;
        if (unlocked && identical(ticket, identity)) {
          for (final slot in added.reversed) {
            try {
              await delete(slot);
              rolledBack++;
            } catch (_) {
              break;
            }
          }
        }
        if (accounts.isNotEmpty)
          throw StateError(
            'Vault restore interrupted: $error. All ${accounts.length} OATH accounts were restored and retained; $rolledBack of ${added.length} acknowledged vault records rolled back. Inspect both applications before retrying.',
          );
        if (rolledBack != added.length || !identical(ticket, identity))
          throw StateError(
            'Import interrupted: $error. $rolledBack of ${added.length} acknowledged records rolled back; device state may have changed. Unlock and inspect the vault.',
          );
        rethrow;
      }
    } finally {
      for (final row in validated) {
        row.clear();
      }
      for (final item in rows) {
        if (item is Map) item.clear();
      }
      for (final account in accounts) {
        wipeBytes(account);
      }
      rows.clear();
      oathRows.clear();
      archive.clear();
    }
  }
}
