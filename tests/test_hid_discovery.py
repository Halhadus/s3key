# SPDX-License-Identifier: GPL-3.0-or-later
import ast,re,unittest
from pathlib import Path
from unittest.mock import patch,Mock
from fido2.hid.base import HidDescriptor,parse_report_descriptor
import device
from config import ROOT,USB_VID,USB_PID
class HidDiscoveryTests(unittest.TestCase):
    def test_firmware_report_is_recognized_by_the_pinned_client(self):
        source=(ROOT/'firmware/usb_esp.c').read_text();report=bytes(ast.literal_eval('['+re.search(r'static const uint8_t report\[\]=\{([^}]+)\}',source)[1]+']'))
        self.assertEqual(parse_report_descriptor(report),(64,64))
    def test_selection_precedes_handshake_and_failed_handshake_closes(self):
        selected=HidDescriptor('/dev/hidraw7',USB_VID,USB_PID,64,64,'S3Key',None);other=HidDescriptor('/dev/hidraw8',1,2,64,64,'Other key',None);connection=Mock()
        with patch.object(device,'list_descriptors',return_value=[other,selected]),patch.object(device,'open_connection',return_value=connection) as opened,patch.object(device,'CtapHidDevice',side_effect=RuntimeError('Handshake failed')):
            with self.assertRaisesRegex(RuntimeError,'Handshake failed'):device.connect()
            opened.assert_called_once_with(selected);connection.close.assert_called_once_with()
    def test_zero_and_multiple_devices_have_distinct_errors(self):
        selected=HidDescriptor('/dev/hidraw7',USB_VID,USB_PID,64,64,'S3Key',None)
        for descriptors,message in (([],'No accessible'),([selected,selected],'Multiple')):
            with patch.object(device,'list_descriptors',return_value=descriptors),patch.object(device,'open_connection') as opened:
                with self.assertRaisesRegex(RuntimeError,message):device.connect()
                opened.assert_not_called()
if __name__=='__main__':unittest.main()
