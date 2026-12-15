// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';

import 'package:flutter/services.dart';

import 'bytes.dart';
import 'cards.dart';
import 'device.dart';
import 'fido.dart';
import 'ssh.dart';
import 'vault.dart';
import 'status.dart';

class Manager {
  final DeviceIo io;
  late final VaultState vault = VaultState(io);
  late final Fido fido = Fido(io);
  late final Cards cards = Cards(io);
  late final Ssh ssh = Ssh(io, cards);
  String? attachment;
  Manager(this.io);
  Future<dynamic> call(String method, Map<String, dynamic> p) async {
    switch (method) {
      case 'devices':
        return io.call('devices');
      case 'readers':
        return io.call('readers');
      case 'select_reader':
        io.reader = p['reader'] as String?;
        return {};
      case 'connect':
        vault.lock();
        attachment = null;
        io.path = p['path'] as String?;
        io.reader = p['reader'] as String?;
        io.generation = null;
        try {
          final found = await io.call('devices') as List,
              selected = found
                  .where((d) => io.path == null || d['path'] == io.path)
                  .toList();
          if (selected.length != 1)
            throw StateError('Select one connected S3Key');
          io.generation = selected.single['generation'] as String?;
          return await health();
        } catch (_) {
          io.path = io.reader = io.generation = null;
          rethrow;
        }
      case 'health':
        return health();
      case 'generate':
        return {'value': await generate(p)};
      case 'vault.info':
        final info = await io.vault((s) async => vaultInfo(s.selected));
        if (vault.unlocked && !same(info['salt'], vault.salt!)) vault.lock();
        if (vault.unlocked) {
          try {
            await vault.channel((_) async {}, activity: false);
            vault.freeBytes = info['free_bytes'] as int;
          } catch (_) {
            if (vault.unlocked) vault.lock();
            rethrow;
          }
        }
        return {
          for (final key in [
            'configured',
            'retries',
            'slots',
            'record_max',
            'free_bytes',
          ])
            key: info[key],
          ...vault.summary(),
        };
      case 'vault.unlock':
        final epoch = vault.lockEpoch, identity = await deviceIdentity();
        if (!identical(epoch, vault.lockEpoch))
          throw StateError('Vault locked before unlock');
        if (identity == null) throw StateError('Select one connected S3Key');
        final result = await vault.unlock(
          p['password'] as String,
          p['create'] == true,
        );
        if (identity != await deviceIdentity() ||
            !identical(epoch, vault.lockEpoch)) {
          vault.lock();
          throw StateError(
            'The selected device disconnected; unlock the vault again',
          );
        }
        attachment = identity;
        return {...result, ...vault.summary()};
      case 'vault.lock':
        vault.lock();
        return vault.summary();
      case 'vault.status':
      case 'vault.list':
        if (vault.unlocked && await deviceIdentity() != attachment)
          vault.lock();
        return method == 'vault.status'
            ? {'unlocked': vault.unlocked}
            : vault.summary();
      case 'vault.oath_list':
      case 'vault.oath_create':
        vault.require();
        final ticket = vault.identity;
        if (await deviceIdentity() != attachment || attachment == null) {
          vault.lock();
          throw StateError('The selected device disconnected');
        }
        vault.check(ticket);
        if (method == 'vault.oath_list') {
          final rows = await cards.oath('list', {
            'password': p['password'] ?? '',
          });
          vault.check(ticket);
          return rows;
        }
        final name = (p['name'] as String).trim(),
            reference = base64Encode(text(name));
        await cards.oath('add', {
          ...p,
          'name': name,
          'type': 'totp',
          'counter': 0,
          'reject_existing': true,
        });
        if (!identical(ticket, vault.identity))
          throw StateError(
            'TOTP account created, but the vault was locked before linking. Link it after unlocking.',
          );
        return {
          'name': name,
          'reference': reference,
          'type': 'totp',
          'algorithm': p['algorithm'] ?? 'sha1',
        };
      case 'vault.save':
        final row = Map<String, dynamic>.from(p['entry'] as Map),
            slot = p['slot'] as int?;
        if (slot != null) vault.entryAt(slot, row['id'] as String);
        return vault.save(row, slot);
      case 'vault.delete':
        return vault.delete(p['slot'] as int, p['entry_id'] as String?);
      case 'vault.reveal':
        return vault.reveal(p['slot'] as int, p['entry_id'] as String?);
      case 'vault.password':
        return vault.changePassword(p['password'] as String);
      case 'vault.export':
        return download(
          's3key-vault.s3vault',
          await vault.exportData(
            p['password'] as String,
            oathPassword: p['oath_password'] as String? ?? '',
          ),
        );
      case 'vault.import':
        return vault.importData(
          binary(p['data']),
          p['password'] as String,
          oathPassword: p['oath_password'] as String? ?? '',
        );
      case 'vault.reset':
        vault.lock();
        await io.vault((s) => s.command(4, 0, [0xde, 0xad]));
        return vault.summary();
    }
    if (method.startsWith('fido.')) {
      final action = method.substring(5), epoch = vault.lockEpoch;
      if (!['delete', 'reset'].contains(action)) return fido.call(action, p);
      String? reference;
      final linked =
          vault.unlocked &&
          vault.entries.values.any(
            (e) => (e['passkeys'] as List? ?? []).isNotEmpty,
          );
      if (action == 'delete' && linked) {
        final supplied = p['reference'];
        if (supplied is String &&
            RegExp(r'^[0-9a-f]{64}$').hasMatch(supplied)) {
          reference = supplied;
        } else {
          try {
            final rows = await fido.call('list', p) as List;
            reference =
                rows
                        .where(
                          (row) => row['credential_id'] == p['credential_id'],
                        )
                        .firstOrNull?['reference']
                    as String?;
          } catch (_) {
            reference = null;
          }
        }
      }
      final result = await fido.call(action, p);
      if (!vault.unlocked || !identical(epoch, vault.lockEpoch))
        return {
          'warning': 'FIDO operation completed; unlock the vault and review linked passkeys.',
        };
      if (action == 'delete' && linked && reference == null)
        return {
          'warning':
              'Passkey deleted; its vault links could not be identified.',
        };
      try {
        for (final entry in vault.entries.entries.toList()) {
          final refs = entry.value['passkeys'] as List? ?? [];
          final updated = action == 'reset'
              ? []
              : refs.where((v) => v != reference).toList();
          if (updated.length != refs.length)
            await vault.save({...entry.value, 'passkeys': updated}, entry.key);
        }
      } catch (error) {
        return {
          'warning':
              'FIDO operation completed, but some vault links could not be updated: $error',
        };
      }
      return result;
    }
    if (method.startsWith('oath.')) {
      final action = method.substring(5),
          epoch = vault.lockEpoch,
          result = await cards.oath(action, p);
      if (['rename', 'delete', 'reset'].contains(action)) {
        if (!vault.unlocked || !identical(epoch, vault.lockEpoch))
          return {
            'warning': 'OATH operation completed; unlock the vault and review any linked accounts.',
          };
        final old = action == 'reset'
                ? null
                : base64Encode(text(p['name'] as String)),
            replacement = action == 'rename'
                ? base64Encode(text(p['new_name'] as String))
                : '';
        try {
          for (final entry in vault.entries.entries.toList()) {
            final reference = entry.value['oath'] as String? ?? '';
            if (reference.isNotEmpty && (old == null || reference == old)) {
              vault.require();
              if (!identical(epoch, vault.lockEpoch))
                throw StateError('Vault locked');
              await vault.save({
                ...entry.value,
                'oath': replacement,
              }, entry.key);
            }
          }
        } catch (error) {
          return {
            'warning':
                'OATH operation completed, but some vault links could not be updated: $error',
          };
        }
      }
      return result;
    }
    if (method.startsWith('openpgp.'))
      return cards.openpgp(method.substring(8), p);
    if (method.startsWith('piv.')) return cards.piv(method.substring(4), p);
    if (method.startsWith('ssh.')) return ssh.call(method.substring(4), p);
    throw ArgumentError('Unknown operation');
  }

  Future<Map<String, dynamic>> health() => io.hid((hid) async {
    final response = await hid.call(0x40, [0]);
    if (response.isEmpty || response[0] != 0)
      throw StateError('Health request failed');
    return {
      'health': decodeHealth(b(response.sublist(1))),
      'fido': describeInfo(await hid.cbor(4)),
    };
  });
  Future<String?> deviceIdentity() async {
    final devices = await io.call('devices') as List,
        matches = devices
            .where((d) => io.path == null || d['path'] == io.path)
            .toList();
    if (matches.length != 1) return null;
    return jsonEncode(matches.single);
  }

  Future<String> generate(Map<String, dynamic> p) async {
    if (p['mode'] == 'key') {
      final size = p['bytes'] as int? ?? 32;
      if (![16, 24, 32].contains(size)) throw ArgumentError('Invalid key size');
      return hex(randomBytes(size));
    }
    if (p['mode'] == 'pin')
      return List.generate(
        8,
        (_) => secureRandom.nextInt(10).toString(),
      ).join();
    if (p['mode'] == 'passphrase') {
      final count = p['words'] as int? ?? 6;
      if (count < 4 || count > 12) throw ArgumentError('Choose 4–12 words');
      final words = (await rootBundle.loadString('assets/words.txt'))
          .trim()
          .split('\n');
      if (words.length != 7776)
        throw StateError('Passphrase dictionary is unavailable');
      return List.generate(
        count,
        (_) => words[secureRandom.nextInt(words.length)].trim(),
      ).join('-');
    }
    final length = p['length'] as int? ?? 24,
        source = {
          'lower': 'abcdefghijklmnopqrstuvwxyz',
          'upper': 'ABCDEFGHIJKLMNOPQRSTUVWXYZ',
          'digits': '0123456789',
          'symbols': '!@#\$%^&*()-_=+[]{}:,.?',
        },
        groups = <String>[];
    for (final e in source.entries) {
      if (p[e.key] == false) continue;
      var chars = e.value;
      if (p['unambiguous'] == true)
        chars = chars.replaceAll(RegExp('[O0Il1]'), '');
      groups.add(chars);
    }
    if (length < 8 || length > 128 || groups.isEmpty)
      throw ArgumentError(
        'Choose 8–128 characters and at least one character group',
      );
    final pool = groups.join();
    while (true) {
      final result = List.generate(
        length,
        (_) => pool[secureRandom.nextInt(pool.length)],
      ).join();
      if (groups.every(
        (g) => result.codeUnits.any((c) => g.codeUnits.contains(c)),
      ))
        return result;
    }
  }
}
