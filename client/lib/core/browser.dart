// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'otp_qr.dart';
import 'bytes.dart';
import 'manager.dart';
import 'private_socket.dart';
import 'settings.dart';
import 'uri_match.dart';

class _Request {
  final String target, raw;
  final String? entryId;
  final int? slot;
  final bool code;
  final Stopwatch age = Stopwatch()..start();
  final Completer<Map<String, dynamic>> reply = Completer();
  _Request(this.target, this.raw, this.slot, this.entryId, this.code);
}

class BrowserBridge {
  final Manager manager;
  final ClientSettings settings;
  final pending = <String, _Request>{};
  ServerSocket? server;
  String? path;
  Future<void> Function()? onRequest, onOpenVault;
  Future<void> Function(String, int?, String?, Map<String, dynamic>?)?
  onEditLogin;
  final Future<Map<String, dynamic>> Function(
    Future<Map<String, dynamic>> Function(),
  )
  serialize;
  Object? listedIdentity;
  String? listRevision;
  BrowserBridge(this.manager, this.settings, this.serialize);
  String revision() {
    if (!identical(listedIdentity, manager.vault.contentRevision)) {
      listedIdentity = manager.vault.contentRevision;
      listRevision = hex(randomBytes(16));
    }
    return listRevision!;
  }

  Future<void> start() async {
    if (server != null) return;
    if (!acquireInstance()) throw StateError('S3Key client is already running');
    final candidate = socketPath();
    if (FileStat.statSync(candidate).type != FileSystemEntityType.notFound)
      File(candidate).deleteSync();
    server = await ServerSocket.bind(
      InternetAddress(candidate, type: InternetAddressType.unix),
      0,
    );
    path = candidate;
    privateMode(candidate, 0x180);
    server!.listen(_connection);
  }

  Future<void> _connection(Socket socket) async {
    StreamIterator<String>? input;
    try {
      var size = 0;
      final stream = socket
          .map<List<int>>((data) {
            size += data.length;
            if (size > otpMessageLimit)
              throw const FormatException('Autofill request exceeds capacity');
            return data;
          })
          .transform(utf8.decoder)
          .transform(const LineSplitter());
      final reader = input = StreamIterator<String>(stream);
      if (!await reader.moveNext().timeout(const Duration(seconds: 5))) return;
      final request = jsonDecode(reader.current) as Map,
          action = request['action'];
      if (size > 8192 &&
          !(action == 'scan_otp' ||
              action == 'new_login' && request['image'] != null))
        throw const FormatException('Autofill request exceeds capacity');
      Object? releaseEpoch;
      Map<String, dynamic> reply;
      if (action == 'open' || action == 'open_vault') {
        final activate = action == 'open_vault' ? onOpenVault : onRequest;
        if (activate == null) throw StateError('Window is not ready');
        await activate();
        reply = {'opened': true};
      } else if (action == 'lock') {
        manager.vault.lock();
        reply = {'locked': true};
      } else if (action == 'status') {
        reply = {
          'unlocked': manager.vault.unlocked,
          'device_selected': manager.io.path != null,
          'revision': revision(),
        };
      } else {
        final raw = request['url'] as String, target = targetUri(raw);
        if (target.startsWith('androidapp:'))
          throw const FormatException('The browser requires a website URL');
        if (action == 'list') {
          reply = await serialize(() async {
            if (manager.vault.unlocked &&
                await manager.deviceIdentity() != manager.attachment)
              manager.vault.lock();
            if (manager.vault.unlocked)
              await manager.vault.channel((_) async {}, activity: false);
            if (manager.vault.unlocked) releaseEpoch = manager.vault.lockEpoch;
            final ticket = manager.vault.identity;
            final rows = <Map<String, dynamic>>[];
            if (manager.vault.unlocked) {
              for (final e in manager.vault.entries.entries.toList()) {
                if (e.value['type'] != 'login') continue;
                rows.add({
                  'slot': e.key,
                  'entry_id': e.value['id'],
                  'name': e.value['name'],
                  'username': e.value['username'] ?? '',
                  'totp': (e.value['oath'] as String? ?? '').isNotEmpty,
                  'match': await matchesEntry(
                    e.value,
                    target,
                    settings.uriMode,
                    settings.equivalents,
                  ),
                });
              }
            }
            manager.vault.check(ticket);
            return {
              'url': raw,
              'unlocked': manager.vault.unlocked,
              'device_selected': manager.io.path != null,
              'revision': revision(),
              'entries': rows,
            };
          });
        } else if (['new_login', 'edit_login', 'scan_otp'].contains(action)) {
          manager.vault.require();
          final ticket = manager.vault.identity,
              creating = action == 'new_login',
              slot = request['slot'],
              id = request['entry_id'],
              image = request['image'];
          if (creating
              ? slot != null || id != null
              : slot is! int || id is! String)
            throw const FormatException('Invalid login selection');
          if (action == 'scan_otp' && image == null ||
              action == 'edit_login' && image != null)
            throw const FormatException('Invalid QR import request');
          Map<String, dynamic>? imported;
          var handedOff = false;
          try {
            if (image != null) {
              if (image is! String ||
                  image.length > (otpImageLimit * 4 ~/ 3 + 4))
                throw const FormatException('QR image exceeds capacity');
              late final Uint8List bytes;
              try {
                bytes = base64Decode(image);
              } on FormatException {
                throw const FormatException('Invalid QR image encoding');
              }
              try {
                imported = await decodeOtpImage(bytes, totpOnly: true);
              } finally {
                bytes.fillRange(0, bytes.length, 0);
              }
            }
            reply = await serialize(() async {
              manager.vault.check(ticket);
              manager.vault.require();
              final attached = await manager.deviceIdentity();
              manager.vault.check(ticket);
              if (attached == null || attached != manager.attachment) {
                manager.vault.lock();
                throw StateError('The connected device changed');
              }
              await manager.vault.channel((_) async {});
              manager.vault.check(ticket);
              if (!creating) {
                final row = manager.vault.entries[slot];
                if (row == null || row['id'] != id || row['type'] != 'login')
                  throw StateError('Login changed; refresh the list');
              }
              final open = onEditLogin;
              if (open == null) throw StateError('Window is not ready');
              await open(target, slot as int?, id as String?, imported);
              handedOff = true;
              return {'opened': true};
            });
          } finally {
            if (!handedOff) imported?.clear();
          }
        } else if (action == 'fill' || action == 'totp') {
          if (pending.length >= 8)
            throw StateError('Autofill request unavailable');
          manager.vault.require();
          releaseEpoch = manager.vault.lockEpoch;
          final slot = request['slot'] as int?,
              entryId = request['entry_id'] as String?;
          if (slot != null &&
              (entryId == null ||
                  manager.vault.entries[slot]?['id'] != entryId))
            throw StateError('Login changed; refresh the list');
          final id = hex(randomBytes(16)),
              item = _Request(target, raw, slot, entryId, action == 'totp');
          pending[id] = item;
          try {
            final activate = onRequest;
            if (activate != null) {
              try {
                await activate();
              } catch (error) {
                stderr.writeln('Window activation: $error');
              }
            }
            reply =
                await Future.any<Map<String, dynamic>>([
                  item.reply.future,
                  reader.moveNext().then(
                    (_) => {'error': 'Autofill connection closed'},
                  ),
                ]).timeout(
                  const Duration(minutes: 3),
                  onTimeout: () => {'error': 'Autofill request expired'},
                );
          } finally {
            pending.remove(id);
          }
        } else {
          throw const FormatException('Unknown browser operation');
        }
      }
      if (releaseEpoch != null &&
          (!manager.vault.unlocked ||
              !identical(releaseEpoch, manager.vault.lockEpoch)))
        reply = {'error': 'Vault locked'};
      socket.writeln(jsonEncode(reply));
      await socket.flush();
    } catch (error) {
      try {
        socket.writeln(jsonEncode({'error': error.toString()}));
        await socket.flush();
      } catch (error) {
        stderr.writeln('Browser response failed: $error');
      }
    } finally {
      socket.destroy();
      await input?.cancel();
    }
  }

  bool hasRequest(dynamic id) {
    final request = pending[id];
    return request != null &&
        !request.reply.isCompleted &&
        request.age.elapsed < const Duration(minutes: 3);
  }

  List<Map<String, dynamic>> poll() => [
    for (final e in pending.entries)
      if (!e.value.reply.isCompleted &&
          e.value.age.elapsed < const Duration(minutes: 3))
        {
          'id': e.key,
          'origin': Uri.parse(e.value.target).origin,
          'url': e.value.target,
          'slot': e.value.slot,
          'entry_id': e.value.entryId,
          'code_only': e.value.code,
        },
  ];
  Future<void> answer(Map<String, dynamic> p) async {
    final request = pending[p['id']];
    if (request == null ||
        request.age.elapsed >= const Duration(minutes: 3) ||
        request.reply.isCompleted)
      throw StateError('Autofill request expired');
    var reply = <String, dynamic>{'error': 'Autofill cancelled'};
    Map<String, dynamic>? row;
    try {
      if (p['allow'] == true) {
        manager.vault.require();
        final ticket = manager.vault.identity;
        final slot = p['slot'] as int;
        if (request.slot != null &&
            (slot != request.slot ||
                manager.vault.entries[slot]?['id'] != request.entryId))
          throw StateError('Login changed; refresh the list');
        row = await manager.vault.reveal(
          slot,
          request.entryId ?? p['entry_id'] as String?,
        );
        if (row['type'] != 'login' ||
            !await matchesEntry(
                  row,
                  request.target,
                  settings.uriMode,
                  settings.equivalents,
                ) &&
                p['override'] != true ||
            request.target.startsWith('http:') && p['http_confirmed'] != true)
          throw StateError('Confirm the selected login and destination');
        reply = {
          'url': request.raw,
          'origin': Uri.parse(request.target).origin,
          if (!request.code) ...{
            'username': row['username'] ?? '',
            'password': row['password'] ?? '',
          },
        };
        if (p['totp'] == true && (row['oath'] as String? ?? '').isNotEmpty) {
          try {
            final name = utf8.decode(base64Decode(row['oath'] as String)),
                params = {'password': p['oath_password'] ?? ''},
                accounts = await manager.cards.oath('list', params) as List;
            if (!accounts.any(
              (v) => v['reference'] == row!['oath'] && v['type'] == 'totp',
            ))
              throw StateError('Linked TOTP account is unavailable');
            final code = await manager.cards.oath('calculate', {
              'name': name,
              ...params,
            }) as Map;
            reply.addAll({
              'totp': code['code'],
              'expires_at': code['expires_at'],
            });
          } catch (error) {
            if (request.code) rethrow;
            reply['warning'] = 'Linked TOTP unavailable: $error';
          }
        }
        if (request.code && !reply.containsKey('totp'))
          throw StateError('No linked TOTP code is available');
        manager.vault.check(ticket);
        manager.vault.touch();
      }
      if (!request.reply.isCompleted &&
          request.age.elapsed < const Duration(minutes: 3) &&
          identical(pending[p['id']], request))
        request.reply.complete(reply);
    } catch (error) {
      if (!request.reply.isCompleted)
        request.reply.complete({'error': error.toString()});
      rethrow;
    } finally {
      row?.clear();
    }
  }

  void cancel() {
    for (final request in pending.values) {
      if (!request.reply.isCompleted)
        request.reply.complete({'error': 'Vault locked'});
    }
  }

  Future<void> close() async {
    cancel();
    final owned = path;
    path = null;
    await server?.close();
    server = null;
    if (owned != null &&
        FileStat.statSync(owned).type != FileSystemEntityType.notFound)
      File(owned).deleteSync();
  }
}
