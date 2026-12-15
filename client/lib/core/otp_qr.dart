// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:zxing2/qrcode.dart';

import 'otp_uri.dart';

const otpImageLimit = 4 * 1024 * 1024;
const otpMessageLimit = 6 * 1024 * 1024;
Future<Map<String, dynamic>> decodeOtpImage(
  Uint8List bytes, {
  bool totpOnly = false,
}) async {
  if (bytes.isEmpty || bytes.length > otpImageLimit)
    throw const FormatException('QR image exceeds capacity');
  ui.ImmutableBuffer? buffer;
  ui.ImageDescriptor? descriptor;
  ui.Codec? codec;
  ui.Image? image;
  ByteData? rgba;
  String value;
  try {
    buffer = await ui.ImmutableBuffer.fromUint8List(bytes);
    descriptor = await ui.ImageDescriptor.encoded(buffer);
    if (descriptor.width * descriptor.height > 12000000)
      throw const FormatException('QR image exceeds pixel capacity');
    codec = await descriptor.instantiateCodec();
    image = (await codec.getNextFrame()).image;
    rgba = await image.toByteData(format: ui.ImageByteFormat.rawRgba);
    if (rgba == null) throw const FormatException('Cannot decode QR image');
    final source = RGBLuminanceSource(
      image.width,
      image.height,
      rgba.buffer.asInt32List(rgba.offsetInBytes, rgba.lengthInBytes ~/ 4),
    );
    value = QRCodeReader().decode(BinaryBitmap(HybridBinarizer(source))).text;
  } catch (_) {
    throw const FormatException('No readable QR code found in the image');
  } finally {
    if (rgba != null)
      rgba.buffer
          .asUint8List(rgba.offsetInBytes, rgba.lengthInBytes)
          .fillRange(0, rgba.lengthInBytes, 0);
    image?.dispose();
    codec?.dispose();
    descriptor?.dispose();
    buffer?.dispose();
  }
  return parseOtpUri(value, totpOnly: totpOnly);
}
