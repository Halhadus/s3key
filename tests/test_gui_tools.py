# SPDX-License-Identifier: GPL-3.0-or-later
import unittest
from unittest.mock import patch
import gui
class GuiToolsTests(unittest.TestCase):
    def test_health_temperature_values_and_missing_measurement(self):
        import device,struct
        for temperature,peak,expected in ((31400,42000,(31.4,42.0)),(-2147483648,-2147483648,(None,None))):
            output=[];data=struct.pack('<15I2i7I',0x334b5953,0x010003,*([0]*13),temperature,peak,1,0,80,240,0,1,160)
            with patch('device.connect') as connection,patch('device.vendor',return_value=data):device.main(['health'],emit=output.append);connection.return_value.close.assert_called_once_with()
            self.assertEqual((output[0]['temperature_c'],output[0]['peak_temperature_c']),expected)
            self.assertEqual(output[0]['cpu_current_mhz'],160)
            self.assertNotIn('schema',output[0]);self.assertEqual(output[0]['firmware'],0x010003)
    def test_health_missing_clock_values_remain_unknown(self):
        import device,struct
        output=[];data=struct.pack('<15I2i7I',0x334b5953,0x010003,*([0]*13),25000,25000,1,0,0xffffffff,0xffffffff,0,0,0xffffffff)
        with patch('device.connect'),patch('device.vendor',return_value=data):device.main(['health'],emit=output.append)
        self.assertEqual([output[0][name] for name in ('cpu_min_mhz','cpu_max_mhz','cpu_current_mhz')],[None,None,None]);self.assertEqual(output[0]['power_ok'],0)
    def test_fido_and_reader_selection_are_explicit_arguments(self):
        self.assertEqual(gui.command_args('fido','credentials',{},'/dev/hidraw7'),['--path','/dev/hidraw7','credentials']);self.assertEqual(gui.command_args('oath','calculate',{'name':'account name'},'S3Key reader'),['oath','--reader','S3Key reader','calculate','account name'])
    def test_flags_choices_and_required_output(self):
        with self.assertRaises(ValueError):gui.command_args('piv','generate',{})
        args=gui.command_args('piv','generate',{'--output':'public.pem'});self.assertIn('--touch',args);self.assertEqual(args[-2:],['--output','public.pem'])
        with self.assertRaises(ValueError):gui.command_args('fido','always-uv',{'value':'invalid'})
        with self.assertRaises(ValueError):gui.command_args('oath','info',{'password':'secret'})
    def test_backend_receives_callbacks_without_global_prompt_changes(self):
        ask=lambda prompt:'pin';output=[]
        with patch('device.main') as backend:gui.invoke('fido',['credentials'],ask,output.append);backend.assert_called_once_with(['credentials'],ask,output.append)
        with patch('card.main') as backend:gui.invoke('oath',['oath','list'],ask,output.append);backend.assert_called_once_with(['oath','list'],ask,output.append)
    def test_fido_pin_dialog_values_are_not_emitted_and_connection_closes(self):
        import device
        output=[]
        with patch('device.connect') as connection,patch('fido2.ctap2.Ctap2'),patch('fido2.ctap2.ClientPin') as pin:
            device.main(['set-pin'],lambda prompt:'923847',output.append);pin.return_value.set_pin.assert_called_once_with('923847');connection.return_value.close.assert_called_once_with()
        self.assertEqual(output,['PIN updated'])
    def test_cancelled_secret_prompt_closes_the_connection(self):
        import device
        def cancelled(prompt):raise RuntimeError('Operation cancelled')
        with patch('device.connect') as connection,patch('fido2.ctap2.Ctap2'),patch('fido2.ctap2.ClientPin'):
            with self.assertRaises(RuntimeError):device.main(['change-pin'],cancelled)
            connection.return_value.close.assert_called_once_with()
