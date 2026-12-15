// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:io';

import 'package:flutter/services.dart';

import 'bytes.dart';
import 'crypto.dart';

class SensitiveClipboard {
  Timer? timer;
  List<int>? fingerprint;
  Future<void> pending = Future.value();
  Future<void> serialized(Future<void> Function() action) {
    final result = pending.then((_) => action());
    pending = result.then<void>(
      (_) {},
      onError: (Object error, StackTrace stack) {},
    );
    return result;
  }

  Future<void> copy(String value, Duration lifetime) => serialized(() async {
    if (Platform.isAndroid) {
      await const MethodChannel('rocks.halhadus.s3key/backend').invokeMethod(
        'clipboardCopy',
        {'text': value, 'milliseconds': lifetime.inMilliseconds},
      );
      return;
    }
    final next = digest(text(value));
    await Clipboard.setData(ClipboardData(text: value));
    timer?.cancel();
    fingerprint = next;
    schedule(next, lifetime);
  });
  void schedule(List<int> expected, Duration lifetime) {
    timer = Timer(lifetime, () {
      unawaited(
        clear(expected).catchError((Object error) {
          stderr.writeln('Clipboard clear failed: $error');
          if (identical(fingerprint, expected))
            schedule(expected, const Duration(seconds: 1));
        }),
      );
    });
  }

  Future<void> clear([List<int>? expectedOwner]) => serialized(() async {
    if (expectedOwner != null && !identical(expectedOwner, fingerprint)) return;
    if (Platform.isAndroid) {
      await const MethodChannel('rocks.halhadus.s3key/backend')
          .invokeMethod('clipboardClear');
      return;
    }
    final expected = fingerprint;
    if (expected == null) return;
    final value = (await Clipboard.getData('text/plain'))?.text;
    if (value != null && same(digest(text(value)), expected))
      await Clipboard.setData(const ClipboardData(text: ''));
    timer?.cancel();
    timer = null;
    fingerprint = null;
  });
}
