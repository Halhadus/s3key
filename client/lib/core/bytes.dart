// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:math';
import 'dart:typed_data';

Uint8List b(Iterable<int> value) => Uint8List.fromList(value.toList());
Uint8List text(String value) => b(utf8.encode(value));
final secureRandom = Random.secure();
Uint8List randomBytes(int size) =>
    b(List.generate(size, (_) => secureRandom.nextInt(256)));
String hex(List<int> value) =>
    value.map((v) => v.toRadixString(16).padLeft(2, '0')).join();
Uint8List unhex(String value) {
  if (!RegExp(r'^(?:[0-9a-fA-F]{2})*$').hasMatch(value))
    throw const FormatException('Invalid hex');
  return b(
    List.generate(
      value.length ~/ 2,
      (i) => int.parse(value.substring(i * 2, i * 2 + 2), radix: 16),
    ),
  );
}

Uint8List le32(int value) =>
    (ByteData(4)..setUint32(0, value, Endian.little)).buffer.asUint8List();
Uint8List be32(int value) =>
    (ByteData(4)..setUint32(0, value)).buffer.asUint8List();
int getLe(List<int> value, [int at = 0]) =>
    ByteData.sublistView(b(value)).getUint32(at, Endian.little);
Uint8List sshString(List<int> value) => b([...be32(value.length), ...value]);
bool same(List<int> a, List<int> c) {
  var difference = a.length ^ c.length;
  for (var i = 0; i < a.length && i < c.length; i++) {
    difference |= a[i] ^ c[i];
  }
  return difference == 0;
}

BigInt integer(List<int> value) =>
    value.fold(BigInt.zero, (n, v) => (n << 8) | BigInt.from(v));
Uint8List number(BigInt value, [int? size]) {
  if (value.isNegative) throw const FormatException('Negative integer');
  var encoded = value.toRadixString(16);
  if (encoded.length.isOdd) encoded = '0$encoded';
  final out = unhex(encoded);
  if (size == null) return out;
  if (out.length > size) throw const FormatException('Integer exceeds field');
  return b([...List.filled(size - out.length, 0), ...out]);
}

Uint8List mpint(BigInt value) {
  final bytes = number(value);
  return sshString(bytes.first & 128 == 0 ? bytes : b([0, ...bytes]));
}

String uuid() {
  final value = randomBytes(16);
  value[6] = (value[6] & 15) | 64;
  value[8] = (value[8] & 63) | 128;
  final h = hex(value);
  return '${h.substring(0, 8)}-${h.substring(8, 12)}-${h.substring(12, 16)}-${h.substring(16, 20)}-${h.substring(20)}';
}

void wipeBytes(Uint8List? value) {
  if (value != null) value.fillRange(0, value.length, 0);
}
