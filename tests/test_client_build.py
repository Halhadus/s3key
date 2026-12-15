# SPDX-License-Identifier: GPL-3.0-or-later
import importlib.util,json,os,subprocess,sys,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from config import ROOT,WORKSPACE
spec=importlib.util.spec_from_file_location('client_build',ROOT/'client/tools/build.py');client_build=importlib.util.module_from_spec(spec);spec.loader.exec_module(client_build)
class ClientBuildTests(unittest.TestCase):
    def temporary(self):return tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp')
    def test_workspace_cannot_replace_client_source(self):
        for path in (ROOT/'client',ROOT,ROOT/'client/lib'):
            with self.subTest(path=path),patch.object(client_build,'WORKSPACE',path),self.assertRaises(ValueError):client_build.environment()
    def test_project_staging_is_independent_of_firmware_sources(self):
        with self.temporary() as folder:
            work=Path(folder);build=work/'build/client';calls=[]
            def run(args,**kwargs):
                calls.append((args,kwargs));self.assertEqual(kwargs['env']['PUB_CACHE'],str(work/'deps/pub-cache'));self.assertEqual(kwargs['env']['GRADLE_USER_HOME'],str(work/'deps/gradle'))
                if args[1]=='create':
                    target=Path(args[-1]);(target/'linux/runner').mkdir(parents=True);(target/'linux/CMakeLists.txt').write_text('rocks.halhadus.s3key_client');(target/'linux/runner/my_application.cc').write_text('s3key_client');(target/'android/app/src/main/kotlin/rocks/halhadus/s3key_client').mkdir(parents=True)
            with patch.object(client_build,'WORKSPACE',work),patch.object(client_build,'BUILD',build),patch.object(client_build.shutil,'which',return_value='/flutter/bin/flutter'),patch.object(client_build.subprocess,'run',side_effect=run):
                flutter,target=client_build.project(client_build.environment())
            self.assertEqual(flutter,'/flutter/bin/flutter');self.assertEqual(target,build/'project');self.assertEqual([x[0][1] for x in calls],['create','pub']);self.assertEqual((target/'lib/main.dart').read_bytes(),(ROOT/'client/lib/main.dart').read_bytes());self.assertTrue((target/'android/app/src/main/kotlin/rocks/halhadus/s3key/MainActivity.kt').is_file());self.assertFalse((target/'source').exists());self.assertFalse((target/'android/app/src/main/kotlin/rocks/halhadus/s3key_client').exists());self.assertIn('rocks.halhadus.s3key',(target/'linux/CMakeLists.txt').read_text())
    def test_linux_build_only_publishes_bundle_in_workspace(self):
        with self.temporary() as folder:
            work=Path(folder);build=work/'build/client';target=build/'project';bundle=target/'build/linux/x64/release/bundle';bundle.mkdir(parents=True);(bundle/'lib').mkdir();(bundle/'s3key_client').write_bytes(b'test-runner');(bundle/'s3key_client').chmod(0o755);calls=[]
            def run(args,**kwargs):
                calls.append(args)
                if len(args)>2 and args[1:3]==['compile','exe']:Path(args[-1]).write_bytes(b'test-native-host')
            with patch.object(client_build,'WORKSPACE',work),patch.object(client_build,'BUILD',build),patch.object(client_build,'project',return_value=('/flutter/bin/flutter',target)),patch.object(client_build.subprocess,'run',side_effect=run),patch.object(sys,'argv',['build.py','linux']):client_build.main()
            self.assertEqual((build/'linux/s3key-client').read_bytes(),b'test-runner');self.assertEqual((build/'linux/native-host').read_bytes(),b'test-native-host');self.assertTrue((build/'linux/NOTICE').is_file());self.assertFalse(any('install' in call for call in calls));self.assertFalse((work/'.mozilla').exists())
    def test_extension_package_needs_no_flutter_or_home_registration(self):
        with self.temporary() as folder:
            work=Path(folder)
            with patch.object(client_build,'WORKSPACE',work),patch.object(client_build,'BUILD',work/'build/client'),patch.object(client_build,'project',side_effect=AssertionError('Unexpected Flutter invocation')),patch.object(sys,'argv',['build.py','extension']):client_build.main()
            self.assertTrue((work/'packages/s3key-firefox-2.1.0.zip').is_file());self.assertFalse((work/'.mozilla').exists())
    def test_gui_launcher_uses_client_workspace_without_firmware_environment(self):
        with self.temporary() as folder:
            root=Path(folder);launcher=root/'s3key';launcher.write_bytes((ROOT/'s3key').read_bytes());work=root/'client/workspace';runner=work/'build/client/linux/s3key-client';runner.parent.mkdir(parents=True);(work/'env/tmp').mkdir(parents=True);runner.write_text('#!/bin/sh\nprintf "%s\\n" "$TMPDIR" "$1"\n');runner.chmod(0o755);env=dict(os.environ);env.pop('S3KEY_WORKSPACE',None)
            result=subprocess.check_output(['sh',str(launcher),'gui','argument'],env=env,text=True).splitlines();self.assertEqual(result,[str(work/'env/tmp'),'argument']);self.assertFalse((root/'workspace').exists())
