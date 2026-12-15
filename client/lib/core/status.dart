// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:typed_data';

import 'bytes.dart';

const securityNames = [
  'openpgp_user_pin',
  'openpgp_admin_pin',
  'piv_pin',
  'piv_puk',
  'piv_management_key',
  'oath_password',
  'vault_password',
];
Map<String, dynamic> decodeHealth(Uint8List data) {
  if (data.length != 100 || getLe(data) != 0x334b5953)
    throw const FormatException('Invalid health response');
  const names = [
    'magic',
    'firmware',
    'boot_status',
    'crypto_fault',
    'storage_ok',
    'secure_boot',
    'flash_encryption',
    'usb_jtag_disabled',
    'pad_jtag_disabled',
    'psram_bytes',
    'free_internal_bytes',
    'resident_slots',
    'resident_used',
    'storage_free_bytes',
    'usb_rom_download_disabled',
    'temperature_c',
    'peak_temperature_c',
    'temperature_valid',
    'thermal_throttled',
    'cpu_min_mhz',
    'cpu_max_mhz',
    'usb_suspended',
    'power_ok',
    'cpu_current_mhz',
  ];
  final result = <String, dynamic>{}, view = ByteData.sublistView(data);
  for (var i = 0; i < names.length; i++) {
    result[names[i]] = i == 15 || i == 16
        ? view.getInt32(i * 4, Endian.little)
        : view.getUint32(i * 4, Endian.little);
  }
  for (final name in ['temperature_c', 'peak_temperature_c']) {
    result[name] = result[name] == -2147483648
        ? null
        : (result[name] as int) / 1000;
  }
  for (final name in ['cpu_min_mhz', 'cpu_max_mhz', 'cpu_current_mhz']) {
    if (result[name] == 0xffffffff) result[name] = null;
  }
  final flags = view.getUint32(96, Endian.little);
  result['credential_exportable'] = flags & 0x10000 != 0;
  result['application_security'] = {
    for (var i = 0; i < securityNames.length; i++)
      securityNames[i]: [
        'unknown',
        i < 5 ? 'factory_default' : 'not_set',
        i < 5 ? 'changed' : 'set',
        'unknown',
      ][(flags >> (i * 2)) & 3],
  };
  return result;
}

String firmwareLabel(dynamic value) {
  if (value is! int) return 'Unavailable';
  return '${value >> 16 & 255}.${value >> 8 & 255}.${value & 255}';
}

String errorMessage(Object error) {
  var text = error.toString();
  while (RegExp(
    r'^(Bad state: |StateError: |Exception: |Invalid argument\(s\): |FormatException: )',
  ).hasMatch(text)) {
    text = text.replaceFirst(RegExp(r'^[^:]+: '), '');
  }
  return text;
}
