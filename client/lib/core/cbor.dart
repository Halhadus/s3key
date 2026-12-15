// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:typed_data';

import 'bytes.dart';

Uint8List _head(int major, int n) {
  if (n < 0) throw const FormatException('Invalid CBOR length');
  if (n < 24) return b([major << 5 | n]);
  final size = n <= 255
      ? 1
      : n <= 65535
      ? 2
      : n <= 0xffffffff
      ? 4
      : 8;
  return b([
    major << 5 | {1: 24, 2: 25, 4: 26, 8: 27}[size]!,
    ...number(BigInt.from(n), size),
  ]);
}

Uint8List cborEncode(dynamic value) {
  if (value == null) return b([0xf6]);
  if (value is bool) return b([value ? 0xf5 : 0xf4]);
  if (value is int)
    return _head(value >= 0 ? 0 : 1, value >= 0 ? value : -1 - value);
  if (value is Uint8List) return b([..._head(2, value.length), ...value]);
  if (value is String) {
    final bytes = text(value);
    return b([..._head(3, bytes.length), ...bytes]);
  }
  if (value is List)
    return b([
      ..._head(4, value.length),
      for (final item in value) ...cborEncode(item),
    ]);
  if (value is Map) {
    final entries = value.entries
        .map((e) => MapEntry(cborEncode(e.key), cborEncode(e.value)))
        .toList();
    entries.sort((a, c) {
      if (a.key.length != c.key.length)
        return a.key.length.compareTo(c.key.length);
      for (var i = 0; i < a.key.length; i++) {
        if (a.key[i] != c.key[i]) return a.key[i].compareTo(c.key[i]);
      }
      return 0;
    });
    return b([
      ..._head(5, entries.length),
      for (final e in entries) ...[...e.key, ...e.value],
    ]);
  }
  throw const FormatException('Unsupported CBOR value');
}

class CborReader {
  final Uint8List data;
  int at = 0;
  CborReader(List<int> value, {int maxBytes = 1048576}) : data = b(value) {
    if (data.length > maxBytes)
      throw const FormatException('CBOR exceeds capacity');
  }
  Uint8List take(int n) {
    if (n < 0 || at + n > data.length)
      throw const FormatException('Truncated CBOR');
    final result = b(data.sublist(at, at + n));
    at += n;
    return result;
  }

  dynamic read([int depth = 0]) {
    if (depth > 32)
      throw const FormatException('CBOR nesting exceeds capacity');
    final first = take(1)[0], major = first >> 5, info = first & 31;
    if (major == 7) {
      if (info == 20) return false;
      if (info == 21) return true;
      if (info == 22) return null;
      throw const FormatException('Unsupported CBOR simple value');
    }
    if (info > 27) throw const FormatException('Unsupported CBOR length');
    final n = info < 24 ? info : integer(take(1 << (info - 24))).toInt();
    if (major == 0) return n;
    if (major == 1) return -1 - n;
    if (major == 2) return take(n);
    if (major == 3) return utf8.decode(take(n));
    if (n > data.length)
      throw const FormatException('CBOR item count exceeds capacity');
    if (major == 4) return List.generate(n, (_) => read(depth + 1));
    if (major == 5) {
      final out = <dynamic, dynamic>{};
      final keys = <String>{};
      for (var i = 0; i < n; i++) {
        final key = read(depth + 1);
        if (!keys.add(base64Encode(cborEncode(key))))
          throw const FormatException('Duplicate CBOR key');
        out[key] = read(depth + 1);
      }
      return out;
    }
    throw const FormatException('Unsupported CBOR major type');
  }
}

dynamic cborDecode(List<int> data, {int maxBytes = 1048576}) {
  final reader = CborReader(data, maxBytes: maxBytes);
  final result = reader.read();
  if (reader.at != reader.data.length)
    throw const FormatException('Trailing CBOR');
  return result;
}
