// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:io';
import 'dart:isolate';

import 'package:public_suffix/public_suffix.dart';

const uriModes = {
  'default': 'Default',
  'domain': 'Base domain',
  'host': 'Host',
  'exact': 'Exact',
  'prefix': 'Starts with',
  'regex': 'Regular expression',
  'never': 'Never',
};
String targetUri(String value) {
  if (value.length > 4096) throw const FormatException('URI exceeds capacity');
  final uri = Uri.parse(value);
  if (uri.scheme == 'androidapp' &&
      RegExp(r'^[A-Za-z][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)+$').hasMatch(uri.host) &&
      uri.path.isEmpty &&
      !uri.hasQuery &&
      !uri.hasFragment &&
      uri.userInfo.isEmpty &&
      !uri.hasPort)
    return 'androidapp://${uri.host}';
  if (!['https', 'http'].contains(uri.scheme) ||
      uri.host.isEmpty ||
      uri.userInfo.isNotEmpty ||
      uri.port < 1 ||
      uri.port > 65535)
    throw const FormatException(
      'Use an HTTP(S) address or Android application URI',
    );
  return uri.replace(host: uri.host.toLowerCase()).toString();
}

Map<String, dynamic> browserLoginDefaults(String target) {
  final uri = Uri.parse(targetUri(target));
  if (!['http', 'https'].contains(uri.scheme))
    throw const FormatException('Use an HTTP(S) address');
  final origin = uri.origin;
  return {
    'name': uri.host.length <= 128 ? uri.host : '',
    'uris': <Map<String, dynamic>>[
      if (origin.length <= 512) {'uri': origin, 'match': 'default'},
    ],
  };
}

Uri website(String value) =>
    Uri.parse(targetUri(value.contains('://') ? value : 'https://$value'));
String? baseDomain(Uri uri) {
  if (uri.scheme == 'androidapp' || InternetAddress.tryParse(uri.host) != null)
    return null;
  final result = PublicSuffix(urlString: uri.toString());
  return result.hasValidDomain(acceptDefaultRule: false) ? result.domain : null;
}

Future<bool> regexMatch(String pattern, String target) async {
  final port = ReceivePort();
  Isolate? worker;
  try {
    worker = await Isolate.spawn((List<dynamic> args) {
      final send = args[0] as SendPort;
      try {
        send.send(
          RegExp(
            args[1] as String,
            caseSensitive: false,
          ).hasMatch(args[2] as String),
        );
      } catch (_) {
        send.send(false);
      }
    }, [port.sendPort, pattern, target]);
    return await port.first.timeout(
          const Duration(milliseconds: 100),
          onTimeout: () => false,
        ) ==
        true;
  } finally {
    worker?.kill(priority: Isolate.immediate);
    port.close();
  }
}

Future<bool> matchesUri(
  Map rule,
  String target, [
  String defaultMode = 'domain',
  List<List<String>> equivalents = const [],
]) async {
  final mode = rule['match'] == null || rule['match'] == 'default'
      ? defaultMode
      : rule['match'];
  final value = rule['uri'] as String? ?? '';
  if (mode == 'never' || value.isEmpty) return false;
  if (mode == 'regex') return regexMatch(value, target);
  try {
    final saved = website(value), current = website(target);
    if (saved.scheme == 'androidapp' || current.scheme == 'androidapp')
      return saved.toString() == current.toString();
    switch (mode) {
      case 'domain':
        final domain = baseDomain(saved);
        final other = baseDomain(current);
        return domain != null &&
            other != null &&
            (domain == other ||
                equivalents.any(
                  (group) => group.contains(domain) && group.contains(other),
                ));
      case 'host':
        return saved.host == current.host &&
            (!saved.hasPort || saved.port == current.port);
      case 'exact':
        return saved.toString() == current.toString();
      case 'prefix':
        return current.toString().startsWith(saved.toString());
      default:
        return false;
    }
  } catch (_) {
    return false;
  }
}

Future<bool> matchesEntry(
  Map row,
  String target, [
  String defaultMode = 'domain',
  List<List<String>> equivalents = const [],
]) async {
  for (final rule in row['uris'] as List? ?? []) {
    if (await matchesUri(rule as Map, target, defaultMode, equivalents))
      return true;
  }
  return false;
}

String entryUris(Map row) => (row['uris'] as List? ?? [])
    .map((rule) => (rule as Map)['uri'])
    .join(' · ');
void validateUris(dynamic rules) {
  if (rules is! List || rules.length > 8)
    throw const FormatException('Use at most eight URIs');
  for (final rule in rules) {
    if (rule is! Map ||
        rule.keys.any((key) => !['uri', 'match'].contains(key)) ||
        rule['uri'] is! String ||
        (rule['uri'] as String).isEmpty ||
        (rule['uri'] as String).length > 512 ||
        !uriModes.containsKey(rule['match']))
      throw const FormatException('Invalid URI rule');
    if (rule['match'] == 'regex') {
      RegExp(rule['uri'] as String, caseSensitive: false);
    } else if (rule['match'] != 'never') {
      website(rule['uri'] as String);
    }
  }
}

List<List<String>> equivalentDomains(String value) {
  final groups = <List<String>>[];
  if (value.length > 8192) throw const FormatException('Too many domain rules');
  for (final line
      in value.split('\n').where((line) => line.trim().isNotEmpty)) {
    final group = line
        .split(',')
        .map((part) => part.trim().toLowerCase())
        .toSet()
        .toList();
    if (group.length < 2 ||
        group.length > 16 ||
        group.any((name) {
          final uri = website(name);
          return uri.host != name || baseDomain(uri) != name;
        }))
      throw const FormatException(
        'Use comma-separated base domains, one group per line',
      );
    groups.add(group);
  }
  if (groups.length > 32)
    throw const FormatException('Use at most 32 equivalent-domain groups');
  return groups;
}
