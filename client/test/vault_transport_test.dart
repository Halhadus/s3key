// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/bytes.dart';
import 'package:s3key_client/core/device.dart';
class _Wire extends DeviceIo {
  final methods = <String>[], operations = <int>[], packets = <Uint8List>[]; final request = <int>[]; int length = 0, command = 0, cid = 0; bool fail = false;
  void respond(List<int> data) { var at = 0, seq = 0; do { final first = at == 0, count = (data.length - at).clamp(0, first ? 57 : 59).toInt(); packets.add(b([...be32(cid), if (first) ...[command, data.length >> 8, data.length & 255] else seq++, ...data.sublist(at, at + count), ...List.filled((first ? 57 : 59) - count, 0)])); at += count; } while (at < data.length); }
  @override Future<dynamic> call(String method, [Map<String, dynamic> params = const {}]) async {
    methods.add(method);
    switch (method) {
      case 'openHid': case 'closeHid': return null;
      case 'readHid': return packets.removeAt(0);
      case 'writeHid':
        final packet = params['data'] as Uint8List; expect(packet.length, 64);
        if (packet[4] & 128 != 0) { cid = integer(packet.sublist(0, 4)).toInt(); command = packet[4]; length = packet[5] << 8 | packet[6]; request.clear(); request.addAll(packet.sublist(7, 7 + length.clamp(0, 57).toInt())); } else { request.addAll(packet.sublist(5, 5 + (length - request.length).clamp(0, 59).toInt())); }
        if (request.length == length) { if (command == 0x86) { respond([...request, ...be32(0x28764468), 2, 2, 1, 0, 5]); } else { expect(command, 0xc1); operations.add(request[0]); if (request[0] == 0) { respond([0x90, 0, ...List.filled(126, 0)]); } else if (request[0] == 2) { respond([0x90, 0]); } else if (fail) { respond([0x69, 0x82]); } else { respond([0x90, 0, ...request.sublist(2)]); } } }
        return null;
      default: throw StateError('Vault unexpectedly used $method');
    }
  }
}
void main() {
  test('Vault uses HID for open, full-size messages and close without PC/SC', () async {
    final io = _Wire(); await io.vault((session) async { expect(session.cid, 0x28764468); expect(session.selected.length, 126); final data = List.generate(4094, (i) => i & 255); expect(await session.command(0x21, 255, data), data); });
    expect(io.operations, [0, 0x21, 2]); expect(io.methods.first, 'openHid'); expect(io.methods.last, 'closeHid'); expect(io.methods.any((method) => ['openCard', 'transmit', 'readers'].contains(method)), false);
  });
  test('Vault closes its HID session after an operation error', () async { final io = _Wire()..fail = true; await expectLater(io.vault((session) => session.command(0x20)), throwsA(isA<VaultFailure>())); expect(io.operations, [0, 0x20, 2]); expect(io.methods.last, 'closeHid'); });
  test('Oversized Vault messages are rejected before transmission', () async { final io = _Wire(); await io.vault((session) async { await expectLater(session.command(0x21, 0, List.filled(4095, 0)), throwsFormatException); }); expect(io.operations, [0, 2]); });
}
