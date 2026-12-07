# SPDX-License-Identifier: GPL-3.0-or-later
import os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from config import WORKSPACE
import sdk
class SdkEnvironmentTests(unittest.TestCase):
    def temporary(self):return tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp')
    def test_missing_environment_has_an_actionable_setup_error(self):
        with self.temporary() as folder,patch.dict(os.environ,{},clear=True),patch.object(sdk,'tools_path',return_value=Path(folder)):
            with self.assertRaisesRegex(RuntimeError,'without --offline'):sdk.python_environment()
    def test_explicit_broken_environment_is_not_silently_replaced(self):
        with self.temporary() as folder,patch.dict(os.environ,{'IDF_PYTHON_ENV_PATH':folder},clear=True):
            with self.assertRaisesRegex(RuntimeError,'IDF_PYTHON_ENV_PATH'):sdk.python_environment()
    def test_discovery_uses_numeric_python_version_and_skips_broken_environments(self):
        with self.temporary() as folder,patch.dict(os.environ,{},clear=True),patch.object(sdk,'tools_path',return_value=Path(folder)):
            for version in ('3.9','3.12','3.14'):
                path=Path(folder)/'python_env'/('idf5.5_py'+version+'_env')/'bin/python';path.parent.mkdir(parents=True);path.write_text('interpreter placeholder')
            invalid=Path(folder)/'python_env/idf5.5_py3.99_env/bin';invalid.mkdir(parents=True);(invalid/'python').symlink_to(invalid/'absent');self.assertEqual(sdk.python_environment().name,'idf5.5_py3.14_env')
    def test_explicit_environment_and_sdk_tools_use_the_same_directory(self):
        with self.temporary() as folder,patch.dict(os.environ,{'IDF_PYTHON_ENV_PATH':folder},clear=True):
            path=Path(folder)/'bin';path.mkdir();(path/'python').write_text('interpreter placeholder');(path/'espsecure.py').write_text('tool placeholder');self.assertEqual(sdk.sdk_tool('espsecure.py'),str(path/'espsecure.py'))
    def test_export_expands_complete_variable_names_without_prefix_collisions(self):
        with self.temporary() as directory:
            root=Path(directory);(root/'tools').mkdir();(root/'tools/idf.py').write_text('placeholder');base={'P':'wrong-prefix','PATH':'/host/bin','IDF_PATH2':'/other-sdk'}
            with patch.object(sdk,'sdk_path',return_value=root),patch.object(sdk,'python_environment',return_value=root/'python'),patch.object(sdk,'tools_path',return_value=root/'idf-tools'),patch.object(sdk,'workspace_environment',return_value=base),patch.object(sdk.subprocess,'check_output',side_effect=[sdk.IDF_COMMIT,'PATH=/tool/bin:$PATH\nSDK=${IDF_PATH}\nOTHER=$IDF_PATH2\n']):result=sdk.environment()
            self.assertEqual(result['PATH'],'/tool/bin:/host/bin');self.assertEqual(result['SDK'],str(root));self.assertEqual(result['OTHER'],'/other-sdk')
