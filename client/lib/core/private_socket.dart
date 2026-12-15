// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:ffi';
import 'dart:io';

import 'package:ffi/ffi.dart';

final _libc = DynamicLibrary.open('libc.so.6');
void privateMode(String path, int mode) {
  final chmod = _libc
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Uint32),
            int Function(Pointer<Utf8>, int)
          >('chmod'),
      name = path.toNativeUtf8();
  try {
    if (chmod(name, mode) != 0)
      throw FileSystemException('Cannot secure socket path', path);
  } finally {
    calloc.free(name);
  }
}

String socketPath() {
  final uid = _libc.lookupFunction<Uint32 Function(), int Function()>(
        'getuid',
      )(),
      root = Platform.environment['XDG_RUNTIME_DIR'] ?? '/run/user/$uid';
  final parent = Directory(root);
  if (!parent.existsSync() ||
      parent.statSync().mode & 0x3f != 0 ||
      FileSystemEntity.isLinkSync(root))
    throw StateError('A private runtime directory is required');
  final folder = Directory('$root/s3key-client');
  if (!folder.existsSync()) folder.createSync(recursive: true);
  final stat = folder.statSync();
  if (stat.type != FileSystemEntityType.directory ||
      FileSystemEntity.isLinkSync(folder.path))
    throw StateError('Invalid runtime directory');
  privateMode(folder.path, 0x1c0);
  return '${folder.path}/autofill.sock';
}

int? _instanceFd;
bool acquireInstance() {
  if (_instanceFd != null) return true;
  final open = _libc
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Int32, Uint32),
            int Function(Pointer<Utf8>, int, int)
          >('open'),
      close = _libc.lookupFunction<Int32 Function(Int32), int Function(int)>(
        'close',
      ),
      flock = _libc
          .lookupFunction<Int32 Function(Int32, Int32), int Function(int, int)>(
            'flock',
          );
  final name = '${File(socketPath()).parent.path}/instance.lock'.toNativeUtf8();
  int fd;
  try {
    fd = open(name, 2 | 0x40 | 0x80000 | 0x20000, 0x180);
  } finally {
    calloc.free(name);
  }
  if (fd < 0) throw StateError('Cannot open instance lock');
  if (flock(fd, 2 | 4) != 0) {
    final errno = _libc
        .lookupFunction<Pointer<Int32> Function(), Pointer<Int32> Function()>(
          '__errno_location',
        )()
        .value;
    close(fd);
    if (errno != 11)
      throw StateError('Cannot acquire instance lock (errno $errno)');
    return false;
  }
  _instanceFd = fd;
  return true;
}

Future<void> writePrivateFile(String path, List<int> data) async {
  final destination = File(path).absolute,
      folder = await destination.parent.createTemp('.s3key-');
  try {
    privateMode(folder.path, 0x1c0);
    final temporary = File('${folder.path}/export');
    await temporary.create();
    privateMode(temporary.path, 0x180);
    await temporary.writeAsBytes(data, flush: true);
    await temporary.rename(destination.path);
  } finally {
    await folder.delete(recursive: true);
  }
}

String originOf(String value) {
  final uri = Uri.parse(value);
  if (!['https', 'http'].contains(uri.scheme) ||
      uri.host.isEmpty ||
      uri.userInfo.isNotEmpty ||
      uri.port < 1 ||
      uri.port > 65535)
    throw const FormatException('Autofill requires an HTTP(S) origin');
  return Uri(
    scheme: uri.scheme,
    host: uri.host.toLowerCase(),
    port: uri.port,
  ).origin;
}
