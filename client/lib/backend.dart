// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'core/browser.dart';
import 'core/bytes.dart';
import 'core/device.dart';
import 'core/manager.dart';
import 'core/settings.dart';
import 'core/clipboard.dart';

import 'package:flutter/services.dart';
import 'package:public_suffix/public_suffix.dart';

class Backend {
  static const channel = DeviceIo.channel;
  final settings = ClientSettings(), clipboard = SensitiveClipboard();
  void Function()? onVaultLocked;
  final io = DeviceIo();
  late final Manager manager = Manager(io);
  BrowserBridge? bridge;
  Future<void> queue = Future.value();
  Future<void>? starting, bridgeStarting;
  bool started = false;
  bool closed = false;
  Future<void>? shutdown;
  Future<void> start() => starting ??= initialize().whenComplete(() {
    starting = null;
  });
  Future<void> initialize() async {
    if (started) return;
    if (closed) throw StateError('Client closed');
    DefaultSuffixRules.initFromString(
      await rootBundle.loadString('assets/public_suffix_list.dat'),
    );
    await settings.load();
    manager.vault.setTimeout(Duration(minutes: settings.timeoutMinutes));
    manager.vault.onRevoke = revokeVault;
    manager.vault.onLock = () {
      unawaited(
        clipboard.clear().catchError((Object error) {
          stderr.writeln('Clipboard clear failed: $error');
        }),
      );
      bridge?.cancel();
      onVaultLocked?.call();
    };
    await io.start();
    await ensureBridge();
    started = true;
  }

  void revokeVault(Uint8List proof) {
    final path = io.path, generation = io.generation;
    queue = queue.then((_) async {
      try {
        if (path == io.path &&
            generation == io.generation &&
            (path != null || generation != null))
          await io.vault((session) => session.command(3, 0, proof));
      } catch (error) {
        stderr.writeln('Vault revocation: $error');
      } finally {
        wipeBytes(proof);
      }
    });
  }

  Future<void> ensureBridge() =>
      bridgeStarting ??= startBridge().whenComplete(() {
        bridgeStarting = null;
      });
  Future<void> startBridge() async {
    if (Platform.isLinux && !closed && bridge == null) {
      bridge = BrowserBridge(
        manager,
        settings,
        serialize<Map<String, dynamic>>,
      );
      try {
        await bridge!.start();
      } catch (error) {
        stderr.writeln('Browser bridge initialization failed: $error');
        await bridge!.close();
        bridge = null;
      }
    }
  }

  Future<T> serialize<T>(Future<T> Function() action) {
    final result = queue.then((_) {
      if (closed) throw StateError('Client closed');
      return action();
    });
    queue = result.then<void>(
      (_) {},
      onError: (Object error, StackTrace stack) {},
    );
    return result;
  }

  Future<dynamic> call(
    String method, [
    Map<String, dynamic> params = const {},
  ]) {
    if (method == 'vault.lock') {
      manager.vault.lock();
      return Future.value(manager.vault.summary());
    }
    final epoch = manager.vault.lockEpoch, result = Completer<dynamic>();
    queue = queue.then((_) async {
      try {
        if (closed) throw StateError('Client closed');
        if ((method == 'vault.unlock' ||
                method == 'bridge.answer' ||
                method.startsWith('vault.') &&
                    ![
                      'vault.info',
                      'vault.status',
                      'vault.list',
                      'vault.reset',
                    ].contains(method)) &&
            !identical(epoch, manager.vault.lockEpoch))
          throw StateError('Vault locked before the operation started');
        dynamic value;
        if (method == 'bridge.poll') {
          value = bridge?.poll() ?? [];
        } else if (method == 'bridge.answer') {
          await bridge?.answer(params);
          value = {};
        } else {
          value = await manager.call(method, params);
        }
        if ((method == 'vault.unlock' ||
                method == 'vault.reveal' ||
                method == 'vault.export') &&
            !identical(epoch, manager.vault.lockEpoch))
          throw StateError('Vault locked during the operation');
        result.complete(jsonable(value));
      } catch (error, stack) {
        result.completeError(error, stack);
      }
    });
    return result.future;
  }

  void activity() {
    manager.vault.touch();
  }

  Future<void> close() => shutdown ??= finish();
  Future<void> finish() async {
    closed = true;
    manager.vault.lock();
    try {
      await starting;
      await bridgeStarting;
    } catch (error) {
      stderr.writeln('Backend initialization: $error');
    }
    await settings.generatorWrites;
    try {
      await clipboard.clear();
    } finally {
      try {
        await bridge?.close();
      } finally {
        await queue;
        await io.close();
      }
    }
  }
}

dynamic jsonable(dynamic value) {
  if (value is Uint8List) return base64Encode(value);
  if (value is Map)
    return {for (final e in value.entries) e.key.toString(): jsonable(e.value)};
  if (value is List) return value.map(jsonable).toList();
  return value;
}
