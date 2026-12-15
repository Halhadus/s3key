// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:ffi';
import 'dart:io';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';
import 'package:dart_pcsc/dart_pcsc.dart' as pcsc;

import 'bytes.dart';
import 'status.dart';

class DeviceFailure implements Exception {
  final String message;
  DeviceFailure(this.message);
  @override
  String toString() => message;
}

final class PollFd extends Struct {
  @Int32()
  external int fd;
  @Int16()
  external int events;
  @Int16()
  external int revents;
}

class LinuxIo {
  final SendPort port;
  final ReceivePort replies;
  final Isolate isolate;
  final pending = <int, Completer<dynamic>>{};
  int sequence = 0;
  bool failed = false, disposed = false;
  LinuxIo._(this.port, this.replies, this.isolate) {
    replies.listen((dynamic response) {
      if (response == null || response is List && response.length != 3) {
        fail(StateError('Device worker exited'));
        return;
      }
      final item = pending.remove(response[0]);
      if (response[2] != null) {
        item?.completeError(DeviceFailure(response[2] as String));
      } else {
        item?.complete(response[1]);
      }
    });
  }
  static Future<LinuxIo> start() async {
    final ready = ReceivePort(), replies = ReceivePort();
    final isolate = await Isolate.spawn(
      _worker,
      [ready.sendPort, replies.sendPort],
      onExit: replies.sendPort,
      onError: replies.sendPort,
    );
    try {
      final port =
          await ready.first.timeout(const Duration(seconds: 5)) as SendPort;
      return LinuxIo._(port, replies, isolate);
    } catch (_) {
      isolate.kill();
      replies.close();
      rethrow;
    } finally {
      ready.close();
    }
  }

  Future<dynamic> call(
    String method, [
    Map<String, dynamic> params = const {},
  ]) async {
    if (failed || disposed)
      throw StateError('Device worker unavailable; restart S3Key');
    final id = ++sequence, result = Completer<dynamic>();
    pending[id] = result;
    port.send([id, method, params]);
    try {
      return await result.future.timeout(const Duration(seconds: 80));
    } on TimeoutException {
      pending.remove(id);
      fail(StateError('Device operation timed out; restart S3Key'));
      port.send([++sequence, 'shutdown', <String, dynamic>{}]);
      rethrow;
    } finally {
      pending.remove(id);
    }
  }

  void fail(Object error) {
    failed = true;
    for (final result in pending.values) {
      if (!result.isCompleted) result.completeError(error);
    }
    pending.clear();
  }

  Future<void> close() async {
    if (disposed) return;
    try {
      if (!failed) await call('shutdown');
    } finally {
      disposed = true;
      fail(StateError('Device service closed'));
      replies.close();
    }
  }
}

Future<void> _worker(List<SendPort> ports) async {
  final input = ReceivePort(), driver = _Driver();
  ports[0].send(input.sendPort);
  try {
    await for (final dynamic request in input) {
      try {
        ports[1].send([
          request[0],
          await driver.call(
            request[1] as String,
            Map<String, dynamic>.from(request[2] as Map),
          ),
          null,
        ]);
        if (request[1] == 'shutdown') {
          input.close();
          break;
        }
      } catch (error) {
        ports[1].send([request[0], null, errorMessage(error)]);
        if (request[1] == 'shutdown') break;
      }
    }
  } finally {
    input.close();
    driver.closeHid();
    await driver.closeCard();
  }
}

class _Driver {
  final libc = DynamicLibrary.open('libc.so.6');
  int fd = -1;
  pcsc.Context? context;
  pcsc.Card? card;
  Map<String, dynamic>? cardDevice;
  late final openFd = libc
      .lookupFunction<
        Int32 Function(Pointer<Utf8>, Int32),
        int Function(Pointer<Utf8>, int)
      >('open');
  late final closeFd = libc
      .lookupFunction<Int32 Function(Int32), int Function(int)>('close');
  late final readFd = libc
      .lookupFunction<
        IntPtr Function(Int32, Pointer<Uint8>, IntPtr),
        int Function(int, Pointer<Uint8>, int)
      >('read');
  late final writeFd = libc
      .lookupFunction<
        IntPtr Function(Int32, Pointer<Uint8>, IntPtr),
        int Function(int, Pointer<Uint8>, int)
      >('write');
  late final pollFd = libc
      .lookupFunction<
        Int32 Function(Pointer<PollFd>, UintPtr, Int32),
        int Function(Pointer<PollFd>, int, int)
      >('poll');
  List<Map<String, dynamic>> devices() {
    final root = Directory('/sys/class/hidraw');
    if (!root.existsSync()) return [];
    final result = <Map<String, dynamic>>[];
    for (final p in root.listSync()) {
      try {
        final file = File('${p.path}/device/uevent');
        if (!file.existsSync() ||
            !file.readAsStringSync().toUpperCase().contains(
              'HID_ID=0003:0000CAFE:00002876',
            ))
          continue;
        var ancestor = Directory('${p.path}/device').resolveSymbolicLinksSync();
        String? generation;
        for (var i = 0; i < 8; i++) {
          final devnum = File('$ancestor/devnum');
          if (devnum.existsSync()) {
            generation = '$ancestor:${devnum.readAsStringSync().trim()}';
            break;
          }
          final parent = Directory(ancestor).parent.path;
          if (parent == ancestor) break;
          ancestor = parent;
        }
        if (generation != null)
          result.add({
            'path': '/dev/${p.path.split('/').last}',
            'name': 'S3Key',
            'generation': generation,
          });
      } on FileSystemException catch (error) {
        if (error.osError?.errorCode != 2 && error.osError?.errorCode != 19)
          rethrow;
      }
    }
    return result
      ..sort((a, c) => (a['path'] as String).compareTo(c['path'] as String));
  }

  void closeHid() {
    final old = fd;
    fd = -1;
    if (old >= 0) closeFd(old);
  }

  Uint8List transfer(
    bool write, [
    List<int> data = const [],
    int timeoutMs = 35000,
  ]) {
    if (fd < 0) throw StateError('HID is closed');
    final descriptor = calloc<PollFd>(), memory = calloc<Uint8>(65);
    try {
      descriptor.ref.fd = fd;
      descriptor.ref.events = write ? 4 : 1;
      if (pollFd(
                descriptor,
                1,
                write ? 5000 : timeoutMs.clamp(1, 35000).toInt(),
              ) <=
              0 ||
          descriptor.ref.revents & (8 | 16 | 32) != 0)
        throw StateError('HID transfer failed or timed out');
      if (write) {
        if (data.length != 64)
          throw const FormatException('Invalid HID report');
        memory.asTypedList(65).setAll(1, data);
        if (writeFd(fd, memory, 65) != 65) throw StateError('HID write failed');
        return Uint8List(0);
      }
      if (readFd(fd, memory, 64) != 64) throw StateError('HID read failed');
      return b(memory.asTypedList(64));
    } finally {
      memory.asTypedList(65).fillRange(0, 65, 0);
      calloc.free(memory);
      calloc.free(descriptor);
    }
  }

  Future<void> closeCard() async {
    final oldCard = card, oldContext = context;
    card = null;
    context = null;
    cardDevice = null;
    try {
      if (oldCard != null) await oldCard.disconnect(pcsc.Disposition.resetCard);
    } finally {
      if (oldContext != null) await oldContext.release();
    }
  }

  Future<dynamic> call(String method, Map<String, dynamic> p) async {
    switch (method) {
      case 'shutdown':
        closeHid();
        await closeCard();
        return null;
      case 'devices':
        return devices();
      case 'openHid':
        closeHid();
        final matches = devices()
            .where((d) => p['path'] == null || p['path'] == d['path'])
            .toList();
        if (matches.length != 1 ||
            p['generation'] != null &&
                matches.single['generation'] != p['generation'])
          throw StateError('Select the connected S3Key USB device again');
        final name = (matches.single['path'] as String).toNativeUtf8();
        try {
          fd = openFd(name, 2 | 0x800 | 0x80000);
        } finally {
          calloc.free(name);
        }
        if (fd < 0)
          throw StateError('Cannot open HID device; check USB permissions');
        try {
          final current = devices()
              .where((d) => d['path'] == matches.single['path'])
              .toList();
          if (current.length != 1 ||
              current.single['generation'] != matches.single['generation'])
            throw StateError('S3Key changed during HID selection');
        } catch (_) {
          closeHid();
          rethrow;
        }
        return null;
      case 'closeHid':
        closeHid();
        return null;
      case 'readHid':
        return transfer(false, const [], p['timeout_ms'] as int? ?? 35000);
      case 'writeHid':
        transfer(true, p['data'] as Uint8List);
        return null;
      case 'readers':
        final c = pcsc.Context(pcsc.Scope.user);
        await c.establish();
        try {
          return (await c.listReaders())
              .where((name) => name.toLowerCase().contains('s3key'))
              .toList();
        } finally {
          await c.release();
        }
      case 'openCard':
        await closeCard();
        final attached = devices();
        if (attached.length != 1 ||
            p['path'] != null && attached.single['path'] != p['path'] ||
            p['generation'] != null &&
                attached.single['generation'] != p['generation'])
          throw StateError(
            'Cannot identify the smart-card reader: connect exactly one S3Key',
          );
        final usb = Directory('/sys/bus/usb/devices').listSync().where((d) {
          final vendor = File('${d.path}/idVendor'),
              product = File('${d.path}/idProduct');
          return vendor.existsSync() &&
              product.existsSync() &&
              vendor.readAsStringSync().trim().toLowerCase() == 'cafe' &&
              product.readAsStringSync().trim().toLowerCase() == '2876';
        }).length;
        if (usb != 1)
          throw StateError(
            'Cannot identify the physical S3Key smart-card reader',
          );
        final c = pcsc.Context(pcsc.Scope.user);
        try {
          await c.establish();
          context = c;
          final matches = (await c.listReaders())
              .where((name) => name.toLowerCase().contains('s3key'))
              .toList();
          if (p['reader'] != null && !matches.contains(p['reader']))
            throw StateError('Selected reader is not a connected S3Key');
          if (matches.isEmpty)
            throw StateError(
              'No S3Key smart-card reader is available. Check PC/SC and CCID setup.',
            );
          if (matches.length != 1)
            throw StateError('Select the smart-card reader for this S3Key');
          card = await c.connect(
            matches.single,
            pcsc.ShareMode.exclusive,
            pcsc.Protocol.any,
          );
          final current = devices();
          if (current.length != 1 ||
              current.single['path'] != attached.single['path'] ||
              current.single['generation'] != attached.single['generation'])
            throw StateError('S3Key changed during reader selection');
          cardDevice = current.single;
        } catch (_) {
          await closeCard();
          rethrow;
        }
        return null;
      case 'closeCard':
        await closeCard();
        return null;
      case 'transmit':
        if (card == null || cardDevice == null)
          throw StateError('Card is closed');
        final current = devices();
        if (current.length != 1 ||
            current.single['path'] != cardDevice!['path'] ||
            current.single['generation'] != cardDevice!['generation']) {
          await closeCard();
          throw StateError('S3Key changed during card operation');
        }
        return b(await card!.transmit(p['data'] as Uint8List));
      default:
        throw ArgumentError('Unknown device operation');
    }
  }
}
