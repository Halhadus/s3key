// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:io';

import 'package:flutter/services.dart';

import 'bytes.dart';
import 'cbor.dart';
import 'crypto.dart';
import 'linux_io.dart';

final aids = {
  'openpgp': unhex('d27600012401'),
  'piv': unhex('a000000308000010000100'),
  'oath': unhex('a0000005272101'),
};

class DeviceIo {
  static const channel = MethodChannel('rocks.halhadus.s3key/backend');
  LinuxIo? linux;
  String? path, reader, generation;
  Future<void> start() async {
    if (Platform.isLinux)
      linux = await LinuxIo.start();
    else if (!Platform.isAndroid)
      throw UnsupportedError('Linux and Android are supported');
  }

  Future<dynamic> call(
    String method, [
    Map<String, dynamic> params = const {},
  ]) async {
    if (linux != null) return linux!.call(method, params);
    if (method == 'devices') {
      try {
        final device = await channel.invokeMapMethod<String, dynamic>(
          'deviceIdentity',
        );
        return device == null ? [] : [device];
      } on PlatformException {
        return [];
      }
    }
    try {
      final result = await channel.invokeMethod(method, {
        for (final e in params.entries)
          e.key: e.value is Uint8List
              ? base64Encode(e.value as Uint8List)
              : e.value,
      });
      return method == 'readHid' || method == 'transmit'
          ? base64Decode(result as String)
          : result;
    } on PlatformException catch (error) {
      throw DeviceFailure(error.message ?? error.code);
    }
  }

  Future<T> card<T>(
    String application,
    Future<T> Function(CardSession) action,
  ) async {
    await call('openCard', {
      'reader': reader,
      'path': path,
      'generation': generation,
    });
    var failed = false;
    try {
      final session = CardSession(this, application);
      try {
        session.selected = await session.command(
          0xa4,
          4,
          0,
          aids[application]!,
        );
      } on CardFailure catch (error) {
        if (application != 'openpgp' || error.status != 0x6285) rethrow;
        session.terminated = true;
      }
      return await action(session);
    } catch (_) {
      failed = true;
      rethrow;
    } finally {
      try {
        await call('closeCard');
      } catch (error) {
        if (!failed) rethrow;
        stderr.writeln('Card cleanup: $error');
      }
    }
  }

  Future<T> hid<T>(Future<T> Function(HidSession) action) async {
    await call('openHid', {'path': path, 'generation': generation});
    var failed = false;
    try {
      final session = HidSession(this);
      await session.init();
      return await action(session);
    } catch (_) {
      failed = true;
      rethrow;
    } finally {
      try {
        await call('closeHid');
      } catch (error) {
        if (!failed) rethrow;
        stderr.writeln('HID cleanup: $error');
      }
    }
  }

  Future<T> vault<T>(Future<T> Function(VaultSession) action) =>
      hid((hid) async {
        final session = VaultSession(hid);
        var opened = false, failed = false;
        try {
          session.selected = await session.command(0);
          opened = true;
          return await action(session);
        } catch (_) {
          failed = true;
          rethrow;
        } finally {
          if (opened) {
            try {
              await session.command(2);
            } catch (_) {
              if (!failed) rethrow;
            }
          }
        }
      });
  Future<void> close() async {
    await linux?.close();
    linux = null;
  }
}

Uint8List tlvHeader(int tag, int size) => b([
  ...number(BigInt.from(tag)),
  if (size < 128)
    size
  else if (size < 256) ...[
    0x81,
    size,
  ] else ...[
    0x82,
    size >> 8,
    size & 255,
  ],
]);
Uint8List tlv(int tag, List<int> value) =>
    b([...tlvHeader(tag, value.length), ...value]);
List<MapEntry<int, Uint8List>> tlvEntries(List<int> data) {
  final result = <MapEntry<int, Uint8List>>[];
  var at = 0;
  while (at < data.length) {
    var tag = data[at++];
    if (tag & 31 == 31) {
      var count = 0;
      do {
        if (at >= data.length || ++count > 3)
          throw const FormatException('Malformed TLV tag');
        final next = data[at++];
        tag = tag << 8 | next;
        if (next & 128 == 0) break;
      } while (true);
    }
    if (at >= data.length) throw const FormatException('Missing TLV length');
    var n = data[at++];
    if (n & 128 != 0) {
      final size = n & 127;
      if (size < 1 || size > 3 || at + size > data.length)
        throw const FormatException('Malformed TLV length');
      n = integer(data.sublist(at, at + size)).toInt();
      at += size;
    }
    if (at + n > data.length) throw const FormatException('Truncated TLV');
    result.add(MapEntry(tag, b(data.sublist(at, at + n))));
    at += n;
  }
  return result;
}

Map<int, Uint8List> parseTlv(List<int> data) {
  final result = <int, Uint8List>{};
  for (final e in tlvEntries(data)) {
    if (result.containsKey(e.key))
      throw const FormatException('Duplicate TLV field');
    result[e.key] = e.value;
  }
  return result;
}

class CardFailure implements Exception {
  final int status;
  CardFailure(this.status);
  @override
  String toString() {
    final message = status & 0xfff0 == 0x63c0
        ? 'Incorrect PIN or password; ${status & 15} attempts remaining'
        : {
                0x6983: 'Authentication is blocked',
                0x6982: 'Authentication is required',
                0x6985: 'Operation or device confirmation was not accepted',
                0x6a80: 'Invalid application data',
                0x6a84: 'Application storage is full',
                0x6a88: 'Entry or key was not found',
                0x6581: 'Device storage operation failed',
              }[status] ??
              'Card operation failed';
    return '$message (0x${status.toRadixString(16).padLeft(4, '0')})';
  }
}

class CardSession {
  final DeviceIo io;
  final String application;
  bool terminated = false;
  Uint8List selected = Uint8List(0);
  CardSession(this.io, this.application);
  Future<Uint8List> command(
    int ins, [
    int p1 = 0,
    int p2 = 0,
    List<int> data = const [],
    int cla = 0,
  ]) async {
    if (data.length > 8192)
      throw const FormatException('APDU exceeds capacity');
    Uint8List reply = Uint8List(0);
    var at = 0;
    do {
      final end = (at + 240).clamp(0, data.length).toInt(),
          chunk = data.sublist(at, end);
      reply = await io.call('transmit', {
        'data': b([
          cla | (end < data.length ? 0x10 : 0),
          ins,
          p1,
          p2,
          if (chunk.isNotEmpty) ...[chunk.length, ...chunk],
        ]),
      }) as Uint8List;
      if (reply.length < 2)
        throw const FormatException('Truncated APDU response');
      if (end < data.length && !same(reply, [0x90, 0]))
        throw CardFailure(integer(reply.sublist(reply.length - 2)).toInt());
      at = end;
    } while (at < data.length);
    final out = <int>[];
    var rounds = 0;
    while (true) {
      if (reply.length < 2)
        throw const FormatException('Truncated APDU response');
      out.addAll(reply.sublist(0, reply.length - 2));
      final status = integer(reply.sublist(reply.length - 2)).toInt();
      if (out.length > 8192 || rounds++ > 64)
        throw const FormatException('APDU response exceeds capacity');
      if (status >> 8 != 0x61) {
        if (status != 0x9000) throw CardFailure(status);
        return b(out);
      }
      reply = await io.call('transmit', {
        'data': b([0, application == 'oath' ? 0xa5 : 0xc0, 0, 0, status & 255]),
      }) as Uint8List;
    }
  }

  Future<void> oathUnlock(String password) async {
    final fields = parseTlv(selected);
    if (!fields.containsKey(0x74)) return;
    if (password.isEmpty) throw StateError('Enter the OATH password');
    final algorithm = {
      1: 'sha1',
      2: 'sha256',
      3: 'sha512',
    }[fields[0x7b]?.firstOrNull];
    if (algorithm == null || fields[0x71] == null)
      throw const FormatException('Invalid OATH authentication information');
    final key = await pbkdf(
          password,
          fields[0x71]!,
          1000,
          length: 16,
          algorithm: 'sha1',
        ),
        challenge = randomBytes(8);
    try {
      final reply = parseTlv(
        await command(0xa3, 0, 0, [
          ...tlv(0x75, mac(key, fields[0x74]!, algorithm)),
          ...tlv(0x74, challenge),
        ]),
      );
      if (!same(reply[0x75] ?? [], mac(key, challenge, algorithm)))
        throw StateError('OATH authentication response mismatch');
    } on CardFailure catch (error) {
      if (error.status == 0x6a80 || error.status == 0x6984)
        throw StateError('Incorrect OATH password');
      rethrow;
    } finally {
      key.fillRange(0, key.length, 0);
    }
  }

  Future<void> pivManagement(List<int> key, [int? algorithm]) async {
    algorithm ??= {16: 8, 24: 3, 32: 12}[key.length];
    if ({3: 24, 8: 16, 10: 24, 12: 32}[algorithm] != key.length)
      throw const FormatException(
        'Management key length does not match algorithm',
      );
    final witness = parseTlv(
      parseTlv(
        await command(0x87, algorithm!, 0x9b, tlv(0x7c, tlv(0x80, []))),
      )[0x7c]!,
    )[0x80]!;
    final plain = cbc(
          key,
          Uint8List(witness.length),
          witness,
          encrypt: false,
          tripleDes: algorithm == 3,
        ),
        challenge = randomBytes(witness.length),
        response = parseTlv(
          parseTlv(
            await command(
              0x87,
              algorithm,
              0x9b,
              tlv(0x7c, [...tlv(0x80, plain), ...tlv(0x81, challenge)]),
            ),
          )[0x7c]!,
        )[0x82]!;
    if (!same(
      response,
      cbc(key, Uint8List(witness.length), challenge, tripleDes: algorithm == 3),
    ))
      throw StateError('PIV authentication response mismatch');
  }
}

class CtapFailure implements Exception {
  final int status;
  CtapFailure(this.status);
  @override
  String toString() {
    final message =
        {
          0x2e: 'No matching credentials',
          0x2f: 'Device confirmation timed out',
          0x30: 'Operation is not allowed in the current device state',
          0x31: 'Incorrect FIDO PIN',
          0x32: 'FIDO PIN is blocked',
          0x33: 'FIDO authorization is invalid or expired',
          0x34: 'FIDO PIN is temporarily blocked; reconnect the device',
          0x35: 'Set a FIDO PIN first',
          0x36: 'FIDO PIN is required',
          0x37: 'PIN does not meet device policy',
          0x38: 'FIDO authorization expired',
        }[status] ??
        'FIDO operation failed';
    return '$message (CTAP 0x${status.toRadixString(16).padLeft(2, '0')})';
  }
}

const hidMessageMax = 4096;

class HidSession {
  final DeviceIo io;
  int cid = 0xffffffff;
  HidSession(this.io);
  Future<void> init() async {
    final nonce = randomBytes(8), reply = await call(6, nonce);
    if (reply.length != 17 || !same(nonce, reply.sublist(0, 8)))
      throw const FormatException('Invalid CTAPHID INIT');
    cid = integer(reply.sublist(8, 12)).toInt();
    if (cid == 0 || cid == 0xffffffff)
      throw const FormatException('Invalid CTAPHID channel');
  }

  Future<Uint8List> call(int cmd, List<int> data) async {
    if (data.length > hidMessageMax)
      throw const FormatException('HID message exceeds capacity');
    var at = 0, seq = 0;
    final first = data.length.clamp(0, 57).toInt();
    await io.call('writeHid', {
      'data': b([
        ...be32(cid),
        cmd | 128,
        data.length >> 8,
        data.length & 255,
        ...data.sublist(0, first),
        ...List.filled(57 - first, 0),
      ]),
    });
    at = first;
    while (at < data.length) {
      final n = (data.length - at).clamp(0, 59).toInt();
      await io.call('writeHid', {
        'data': b([
          ...be32(cid),
          seq++,
          ...data.sublist(at, at + n),
          ...List.filled(59 - n, 0),
        ]),
      });
      at += n;
    }
    final timer = Stopwatch()..start();
    var length = -1;
    seq = 0;
    final out = <int>[];
    while (timer.elapsed.inSeconds < 65) {
      final remaining = (65000 - timer.elapsedMilliseconds)
              .clamp(1, 35000)
              .toInt(),
          packet =
              await io.call('readHid', {'timeout_ms': remaining}) as Uint8List;
      if (timer.elapsedMilliseconds >= 65000)
        throw StateError('HID operation timed out');
      if (packet.length != 64)
        throw const FormatException('Invalid HID packet');
      if (integer(packet.sublist(0, 4)).toInt() != cid) continue;
      final marker = packet[4];
      if (marker == 0xbb) {
        if (length >= 0 ||
            packet[5] != 0 ||
            packet[6] != 1 ||
            packet[7] < 1 ||
            packet[7] > 2)
          throw const FormatException('Invalid KEEPALIVE');
        continue;
      }
      if (marker == 0xbf) {
        if (packet[5] != 0 || packet[6] != 1)
          throw const FormatException('Invalid HID error response');
        throw StateError('HID error ${packet[7]}');
      }
      if (length < 0) {
        if (marker != cmd | 128)
          throw const FormatException('Unexpected HID response');
        length = packet[5] << 8 | packet[6];
        if (length > hidMessageMax)
          throw const FormatException('HID response exceeds capacity');
        out.addAll(packet.sublist(7, 7 + length.clamp(0, 57).toInt()));
      } else {
        if (marker != seq++)
          throw const FormatException('Invalid HID sequence');
        out.addAll(
          packet.sublist(5, 5 + (length - out.length).clamp(0, 59).toInt()),
        );
      }
      if (out.length == length) return b(out);
    }
    throw StateError('HID operation timed out');
  }

  Future<Map<dynamic, dynamic>> cbor(
    int cmd, [
    Map<dynamic, dynamic>? params,
  ]) async {
    final response = await call(0x10, [
      cmd,
      if (params != null) ...cborEncode(params),
    ]);
    if (response.isEmpty) throw const FormatException('Missing CTAP status');
    if (response[0] != 0) throw CtapFailure(response[0]);
    return response.length == 1
        ? {}
        : Map<dynamic, dynamic>.from(cborDecode(response.sublist(1)) as Map);
  }
}

class VaultFailure implements Exception {
  final int status;
  final bool authenticated;
  VaultFailure(this.status, {this.authenticated = false});
  bool get definitelyRejected =>
      authenticated && {0x6985, 0x6a86, 0x6a80}.contains(status);
  @override
  String toString() => status & 0xfff0 == 0x63c0
      ? 'Incorrect vault password; ${status & 15} attempts remaining'
      : {
              0x6983: 'Vault authentication is blocked or the vault is not configured',
              0x6982: 'Vault authentication is required or the session expired',
              0x6985: 'Vault operation or device confirmation was not accepted',
              0x6a84: 'Vault storage is full',
              0x6a88: 'Vault entry was not found',
              0x6581: 'Vault storage or cryptographic operation failed',
            }[status] ??
            'Vault operation failed (0x${status.toRadixString(16)})';
}

class VaultSession {
  final HidSession hid;
  Uint8List selected = Uint8List(0);
  VaultSession(this.hid);
  int get cid => hid.cid;
  Future<Uint8List> command(
    int op, [
    int slot = 0,
    List<int> data = const [],
  ]) async {
    if (op < 0 ||
        op > 255 ||
        slot < 0 ||
        slot > 255 ||
        data.length > hidMessageMax - 2)
      throw const FormatException('Invalid vault request');
    final response = await hid.call(0x41, [op, slot, ...data]);
    if (response.length < 2)
      throw const FormatException('Truncated vault response');
    final status = response[0] << 8 | response[1];
    if (status != 0x9000) throw VaultFailure(status);
    return b(response.sublist(2));
  }
}
