// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:s3key_client/core/status.dart';
void main() {
  test('Firmware labels use the firmware value', () { expect(firmwareLabel(0x020100), '2.1.0'); expect(firmwareLabel(null), 'Unavailable'); });
  test('Errors do not accumulate wrapper prefixes', () { expect(errorMessage(StateError('Bad state: Select the smart-card reader')), 'Select the smart-card reader'); });
  test('Health distinguishes missing, default, changed and unknown credentials', () { final data = Uint8List(100), view = ByteData.sublistView(data); view.setUint32(0, 0x334b5953, Endian.little); view.setUint32(96, 0x10000 | 1 | 2 << 2 | 1 << 10 | 2 << 12, Endian.little); final info = decodeHealth(data), security = info['application_security'] as Map; expect(security['openpgp_user_pin'], 'factory_default'); expect(security['openpgp_admin_pin'], 'changed'); expect(security['piv_pin'], 'unknown'); expect(security['oath_password'], 'not_set'); expect(security['vault_password'], 'set'); expect(info['credential_exportable'], true); });
}
