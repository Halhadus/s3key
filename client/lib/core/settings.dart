// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'dart:io';

import 'package:shared_preferences/shared_preferences.dart';

import 'uri_match.dart';

class GeneratorPreferences {
  String mode = 'password';
  int length = 24, words = 6;
  bool unambiguous = false;
  final groups = {
    'lower': true,
    'upper': true,
    'digits': true,
    'symbols': true,
  };
  GeneratorPreferences();
  GeneratorPreferences.fromJson(Map<String, dynamic> data) {
    final savedMode = data['mode'],
        savedLength = data['length'],
        savedWords = data['words'];
    if (savedMode == 'password' || savedMode == 'passphrase')
      mode = savedMode as String;
    if (savedLength is int && savedLength >= 8 && savedLength <= 128)
      length = savedLength;
    if (savedWords is int && savedWords >= 4 && savedWords <= 12)
      words = savedWords;
    if (data['unambiguous'] is bool) unambiguous = data['unambiguous'] as bool;
    for (final key in groups.keys) {
      if (data[key] is bool) groups[key] = data[key] as bool;
    }
  }
  Map<String, dynamic> toJson() => {
    'mode': mode,
    'length': length,
    'words': words,
    ...groups,
    'unambiguous': unambiguous,
  };
}

class ClientSettings {
  final SharedPreferencesAsync storage = SharedPreferencesAsync();
  GeneratorPreferences generator = GeneratorPreferences();
  Future<void> generatorWrites = Future.value();
  Future<void> loadGenerator() async {
    await generatorWrites;
    try {
      final value = await storage.getString('generator.options');
      if (value == null) {
        generator = GeneratorPreferences();
        return;
      }
      final data = jsonDecode(value);
      if (data is! Map<String, dynamic>)
        throw const FormatException('Invalid generator preferences');
      generator = GeneratorPreferences.fromJson(data);
    } on FormatException {
      generator = GeneratorPreferences();
      stderr.writeln('Invalid persisted generator preferences');
    } on TypeError {
      generator = GeneratorPreferences();
      stderr.writeln('Invalid persisted generator preferences');
    }
  }

  Future<void> saveGenerator() {
    final value = jsonEncode(generator.toJson());
    final write = generatorWrites.then(
      (_) => storage.setString('generator.options', value),
    );
    generatorWrites = write.then<void>(
      (_) {},
      onError: (Object error, StackTrace stack) {
        stderr.writeln('Generator preferences save failed: $error');
      },
    );
    return write;
  }

  int timeoutMinutes = 5, clipboardSeconds = 30;
  bool closeToTray = true, lockOnHide = true, includeTotp = true;
  String uriMode = 'domain', domainRules = '';
  List<List<String>> get equivalents => equivalentDomains(domainRules);
  Future<void> load() async {
    timeoutMinutes = await storage.getInt('vault.timeout') ?? 5;
    clipboardSeconds = await storage.getInt('clipboard.seconds') ?? 30;
    closeToTray = await storage.getBool('window.tray') ?? true;
    lockOnHide = await storage.getBool('vault.hide') ?? true;
    includeTotp = await storage.getBool('autofill.totp') ?? true;
    uriMode = await storage.getString('autofill.match') ?? 'domain';
    domainRules = await storage.getString('autofill.domains') ?? '';
    try {
      equivalentDomains(domainRules);
    } on FormatException catch (error) {
      stderr.writeln('Invalid persisted domain rules: $error');
      domainRules = '';
    }
    if (timeoutMinutes < 0 || timeoutMinutes > 1440) timeoutMinutes = 5;
    if (clipboardSeconds < 1 || clipboardSeconds > 300) clipboardSeconds = 30;
    if (!['domain', 'host', 'exact', 'prefix', 'never'].contains(uriMode))
      uriMode = 'domain';
    await loadGenerator();
  }

  Future<void> save() async {
    await storage.setInt('vault.timeout', timeoutMinutes);
    await storage.setInt('clipboard.seconds', clipboardSeconds);
    await storage.setBool('window.tray', closeToTray);
    await storage.setBool('vault.hide', lockOnHide);
    await storage.setBool('autofill.totp', includeTotp);
    await storage.setString('autofill.match', uriMode);
    await storage.setString('autofill.domains', domainRules);
  }
}
