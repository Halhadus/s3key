// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import '../lib/core/private_socket.dart';
Future<Socket> connectClient({bool launch = true}) async { final address = InternetAddress(socketPath(), type: InternetAddressType.unix); try { return await Socket.connect(address, 0, timeout: const Duration(seconds: 2)); } on SocketException { if (!launch) rethrow; final executable = File(Platform.resolvedExecutable).parent.uri.resolve('s3key-client').toFilePath(); if (!File(executable).existsSync()) rethrow; await Process.start(executable, [], mode: ProcessStartMode.detached); for (var attempt = 0; attempt < 30; attempt++) { await Future<void>.delayed(const Duration(milliseconds: 100)); try { return await Socket.connect(address, 0, timeout: const Duration(milliseconds: 100)); } on SocketException { if (attempt == 29) rethrow; } } rethrow; } }
Future<void> main() async {
  final input = StreamIterator<List<int>>(stdin), bytes = <int>[];
  Future<Uint8List> read(int count) async { while (bytes.length < count) { if (!await input.moveNext()) throw const FormatException('Incomplete native message'); bytes.addAll(input.current); } final out = Uint8List.fromList(bytes.sublist(0, count)); bytes.removeRange(0, count); return out; }
  try { while (true) { Uint8List header; try { header = await read(4); } on FormatException { break; } final length = ByteData.sublistView(header).getUint32(0, Endian.little); if (length < 1 || length > 6 * 1024 * 1024) throw const FormatException('Invalid native message length'); Map<String, dynamic> result; Socket? socket;
    try { final request = jsonDecode(utf8.decode(await read(length))) as Map; if (!['fill', 'totp', 'list', 'open', 'open_vault', 'lock', 'status', 'scan_otp', 'new_login', 'edit_login'].contains(request['action'])) throw const FormatException('Unknown browser operation'); if (length > 8192 && !(request['action'] == 'scan_otp' || request['action'] == 'new_login' && request['image'] != null)) throw const FormatException('Invalid native message length'); if (request['url'] != null) originOf(request['url'] as String); socket = await connectClient(launch: request['action'] != 'status'); socket.writeln(jsonEncode(request)); await socket.flush(); var count = 0; final reply = await socket.map<List<int>>((data) { count += data.length; if (count > 262144) throw const FormatException('Autofill response exceeds capacity'); return data; }).transform(utf8.decoder).transform(const LineSplitter()).first.timeout(const Duration(seconds: 185)); result = Map<String, dynamic>.from(jsonDecode(reply) as Map); if (!result.containsKey('error') && result['url'] != null && result['url'] != request['url']) throw const FormatException('Autofill destination changed'); }
    catch (error) { result = {'error': error.toString()}; } finally { socket?.destroy(); }
    final encoded = utf8.encode(jsonEncode(result)); stdout.add((ByteData(4)..setUint32(0, encoded.length, Endian.little)).buffer.asUint8List()); stdout.add(encoded); await stdout.flush(); }
  } finally { await input.cancel(); }
}
