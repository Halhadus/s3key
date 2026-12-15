# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,importlib.util,json,os,subprocess,sys,tarfile,tempfile,unittest
from unittest.mock import patch
from pathlib import Path
from build_host import ROOT
from config import WORKSPACE,workspace_environment
from apply_source import apply
class SourceToolTests(unittest.TestCase):
    def temporary(self):return tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp')
    def test_environment_overrides_root_temp_and_generated_cache(self):
        env=workspace_environment();self.assertEqual(env['TMPDIR'],str(WORKSPACE/'env/tmp'));self.assertEqual(env['TMP'],env['TMPDIR']);self.assertEqual(env['TEMP'],env['TMPDIR']);self.assertEqual(env['PYTHONPYCACHEPREFIX'],str(WORKSPACE/'env/pycache'))
    def test_package_excludes_root_junk_and_keeps_cli(self):
        with self.temporary() as folder:
            out=Path(folder)/'source.tar.gz';subprocess.run([sys.executable,str(ROOT/'tools/package.py'),'--output',str(out)],check=True)
            with tarfile.open(out) as archive:
                names=archive.getnames();self.assertIn('s3key/s3key',names);self.assertTrue(archive.getmember('s3key/s3key').mode&0o111);self.assertTrue(all(not any(part=='workspace' or part=='__pycache__' or part.startswith('esp_idf_activate_') or part.startswith('tmp') and 'idf_' in part for part in Path(name).parts) for name in names))
    def test_client_build_and_package_outputs_are_not_source_files(self):
        import package as source_package
        with self.temporary() as folder:
            root=Path(folder);client=root/'client';tracked=('PKGBUILD','.gitignore','debian/control','debian/rules','pubspec.yaml','pubspec.lock','lib/main.dart');generated=('workspace/keys/private','build/app.apk','.dart_tool/package_config.json','.flutter-plugins-dependencies','pkg/s3key-client/usr/bin/runner','src/generated','debian/.debhelper/state','debian/s3key-client/usr/bin/runner','debian/files','debian/s3key-client.substvars','debian/s3key-client.debhelper.log','s3key-client.pkg.tar.zst')
            for name in (*tracked,*generated):
                path=client/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(name)
            (client/'workspace/external').symlink_to('/not-a-source-directory',target_is_directory=True)
            with patch.object(source_package,'ROOT',root):self.assertEqual({p.relative_to(client).as_posix() for p in source_package.client_files()},set(tracked))
    def fixture(self,folder):
        root=Path(folder)/'repo';package=Path(folder)/'package';(root/'source').mkdir(parents=True);(root/'tools').mkdir();(package/'files/tools').mkdir(parents=True);(root/'source/authenticator.h').write_bytes(b'old');(root/'partitions.csv').write_bytes(b'layout');(root/'tools/config.py').write_bytes(b'old');(package/'files/tools/config.py').write_bytes(b'new');(root/'obsolete.c').write_bytes(b'obsolete');manifest={'files':[{'path':'tools/config.py','before':hashlib.sha256(b'old').hexdigest(),'after':hashlib.sha256(b'new').hexdigest(),'mode':0o644}],'remove':[{'path':'obsolete.c','sha256':hashlib.sha256(b'obsolete').hexdigest()}]};(package/'manifest.json').write_text(json.dumps(manifest));return root,package
    def test_source_apply_accepts_already_removed_files_and_is_idempotent(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'obsolete.c').unlink();self.assertEqual(apply(root,package,True)[:2],(1,0));changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,0));self.assertEqual((backup/'tools/config.py').read_bytes(),b'old');self.assertEqual((root/'tools/config.py').read_bytes(),b'new');self.assertEqual(apply(root,package),(0,0,None))
    def test_source_conflict_is_detected_before_any_change(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'tools/config.py').write_bytes(b'user edit')
            with self.assertRaises(ValueError):apply(root,package)
            self.assertEqual((root/'tools/config.py').read_bytes(),b'user edit');self.assertTrue((root/'obsolete.c').exists())
    def test_only_identified_obsolete_files_are_removed_and_backed_up(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'notes.txt').write_bytes(b'user file');changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,1));self.assertEqual((backup/'obsolete.c').read_bytes(),b'obsolete');self.assertTrue((root/'notes.txt').exists())
    def test_obsolete_source_removal_is_hash_checked_and_backed_up(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);obsolete=root/'old.defaults';obsolete.write_bytes(b'old policy');manifest=json.loads((package/'manifest.json').read_text());manifest['remove'].append({'path':'old.defaults','sha256':hashlib.sha256(b'old policy').hexdigest()});(package/'manifest.json').write_text(json.dumps(manifest));changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,2));self.assertFalse(obsolete.exists());self.assertEqual((backup/'old.defaults').read_bytes(),b'old policy');self.assertEqual(apply(root,package),(0,0,None))
    def test_duplicate_removal_or_modified_obsolete_source_blocks_all_changes(self):
        for duplicate in (False,True):
            with self.temporary() as folder:
                root,package=self.fixture(folder);manifest=json.loads((package/'manifest.json').read_text());manifest['remove'].append({'path':'obsolete.c','sha256':hashlib.sha256(b'obsolete').hexdigest()} if duplicate else {'path':'tools/config.py','sha256':hashlib.sha256(b'bad').hexdigest()});(package/'manifest.json').write_text(json.dumps(manifest))
                with self.assertRaises(ValueError):apply(root,package)
                self.assertEqual((root/'tools/config.py').read_bytes(),b'old');self.assertTrue((root/'obsolete.c').exists())
    def test_obsolete_tree_removal_keeps_neighboring_user_files(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);obsolete=root/'old/tree/source.c';obsolete.parent.mkdir(parents=True);obsolete.write_bytes(b'old source');user=root/'keep/notes.txt';user.parent.mkdir();user.write_bytes(b'user notes');manifest=json.loads((package/'manifest.json').read_text());manifest['remove'].append({'path':'old/tree/source.c','sha256':hashlib.sha256(b'old source').hexdigest()});(package/'manifest.json').write_text(json.dumps(manifest));apply(root,package);self.assertFalse((root/'old').exists());self.assertEqual(user.read_bytes(),b'user notes')
    def test_known_alternate_baseline_hashes_are_accepted(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);manifest=json.loads((package/'manifest.json').read_text());manifest['files'][0]['before']=[hashlib.sha256(b'alternate').hexdigest(),hashlib.sha256(b'old').hexdigest()];(package/'manifest.json').write_text(json.dumps(manifest));self.assertEqual(apply(root,package)[:2],(1,1))
    def test_custom_workspace_cannot_enter_packaged_or_tracked_source_paths(self):
        code="import sys;sys.path.insert(0,sys.argv[1]);\ntry: import config\nexcept ValueError as error: assert 'workspace/' in str(error)\nelse: raise AssertionError('Unsafe workspace accepted')"
        for path in (ROOT,ROOT/'docs/private-workspace',ROOT/'tools/private-workspace'):
            subprocess.run([sys.executable,'-c',code,str(ROOT/'tools')],env=dict(os.environ,S3KEY_WORKSPACE=str(path)),check=True)
            if path!=ROOT:self.assertFalse(path.exists())
    def test_apply_uses_selected_external_workspace_for_backup_and_staging(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);workspace=Path(folder)/'private-workspace'
            with patch.dict(os.environ,{'S3KEY_WORKSPACE':str(workspace)}):changed,removed,backup=apply(root,package)
            self.assertEqual((changed,removed),(1,1));self.assertTrue(backup.is_relative_to(workspace/'backups'));self.assertFalse((root/'workspace').exists());self.assertEqual((backup/'tools/config.py').read_bytes(),b'old')
    def test_apply_rejects_workspace_inside_source_before_replacement(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder)
            with patch.dict(os.environ,{'S3KEY_WORKSPACE':str(root/'tools/private')}),self.assertRaises(ValueError):apply(root,package)
            self.assertEqual((root/'tools/config.py').read_bytes(),b'old');self.assertFalse((root/'tools/private').exists())
