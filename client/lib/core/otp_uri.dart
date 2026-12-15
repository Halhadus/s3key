// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';

import 'bytes.dart';
import 'cards.dart' show base32;

Map<String, dynamic> parseOtpUri(String input, {bool totpOnly = false}) {
  final value = input.trim();
  if (value.length > 4096)
    throw const FormatException('OTP URI exceeds capacity');
  try {
    final uri = Uri.parse(value),
        type = uri.host,
        params = uri.queryParametersAll;
    if (uri.scheme != 'otpauth' ||
        !uri.hasAuthority ||
        uri.userInfo.isNotEmpty ||
        uri.hasPort ||
        uri.hasFragment ||
        !{'totp', 'hotp'}.contains(type) ||
        uri.pathSegments.length != 1)
      throw const FormatException('Invalid otpauth URI');
    if (totpOnly && type != 'totp')
      throw const FormatException(
        'Only TOTP accounts can be linked to a vault login',
      );
    if (params.entries.any(
      (e) =>
          !{
            'secret',
            'issuer',
            'algorithm',
            'digits',
            'period',
            'counter',
          }.contains(e.key) ||
          e.value.length != 1,
    ))
      throw const FormatException('Unsupported or duplicate OTP parameter');
    String? param(String key) => params[key]?.single;
    final label = uri.pathSegments.single.trim(),
        issuer = param('issuer')?.trim() ?? '',
        colon = label.indexOf(':');
    if (label.isEmpty ||
        colon == 0 ||
        colon == label.length - 1 ||
        colon >= 0 &&
            issuer.isNotEmpty &&
            label.substring(0, colon).trim() != issuer)
      throw const FormatException('Invalid OTP account label or issuer');
    final name = issuer.isNotEmpty && colon < 0 ? '$issuer:$label' : label,
        secret = (param('secret') ?? '')
            .toUpperCase()
            .replaceAll(' ', '')
            .replaceAll(RegExp(r'=+$'), ''),
        algorithm = (param('algorithm') ?? 'SHA1').toLowerCase(),
        digits = int.tryParse(param('digits') ?? '6'),
        period = int.tryParse(param('period') ?? '30'),
        counter = int.tryParse(param('counter') ?? '0');
    if (utf8.encode(name).length > 64 ||
        name.codeUnits.any((c) => c < 32 || c == 127))
      throw const FormatException(
        'OTP account name exceeds capacity or contains control characters',
      );
    if (!{'sha1', 'sha256', 'sha512'}.contains(algorithm) ||
        digits == null ||
        digits < 6 ||
        digits > 8)
      throw const FormatException('Unsupported OTP algorithm or digits');
    if (type == 'totp' && (period != 30 || params.containsKey('counter')))
      throw const FormatException('S3Key supports a 30-second TOTP period');
    if (type == 'hotp' &&
        (!params.containsKey('counter') ||
            params.containsKey('period') ||
            counter == null ||
            counter < 0 ||
            counter > 0xffffffff))
      throw const FormatException('HOTP requires a valid 32-bit counter');
    final decoded = base32(secret);
    try {
      if (decoded.isEmpty || decoded.length > 128)
        throw const FormatException('Invalid OTP secret length');
    } finally {
      wipeBytes(decoded);
    }
    return {
      'name': name,
      'secret': secret,
      'type': type,
      'algorithm': algorithm,
      'digits': digits,
      'counter': type == 'hotp' ? counter : 0,
    };
  } on FormatException catch (e) {
    if (e.source != null) throw const FormatException('Invalid otpauth URI');
    rethrow;
  }
}
