# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,importlib.util,json,os,subprocess,sys,tarfile,tempfile,unittest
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
    def fixture(self,folder):
        root=Path(folder)/'repo';package=Path(folder)/'package';(root/'firmware').mkdir(parents=True);(root/'tools').mkdir();(package/'files/tools').mkdir(parents=True);(root/'firmware/key.h').write_bytes(b'old');(root/'tools/config.py').write_bytes(b'old');(package/'files/tools/config.py').write_bytes(b'new');(root/'tmp0idf_1').write_bytes(b'legacy');manifest={'format':1,'files':[{'path':'tools/config.py','before':hashlib.sha256(b'old').hexdigest(),'after':hashlib.sha256(b'new').hexdigest(),'mode':0o644}],'legacy':[{'path':'tmp0idf_1','sha256':hashlib.sha256(b'legacy').hexdigest()}]};(package/'manifest.json').write_text(json.dumps(manifest));return root,package
    def test_source_apply_accepts_prior_legacy_deletion_and_is_idempotent(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'tmp0idf_1').unlink();self.assertEqual(apply(root,package,True)[:2],(1,0));changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,0));self.assertEqual((backup/'tools/config.py').read_bytes(),b'old');self.assertEqual((root/'tools/config.py').read_bytes(),b'new');self.assertEqual(apply(root,package),(0,0,None))
    def test_source_conflict_is_detected_before_any_change(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'tools/config.py').write_bytes(b'user edit')
            with self.assertRaises(ValueError):apply(root,package)
            self.assertEqual((root/'tools/config.py').read_bytes(),b'user edit');self.assertTrue((root/'tmp0idf_1').exists())
    def test_only_identified_legacy_files_are_removed_and_backed_up(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);(root/'tmp-user.txt').write_bytes(b'user file');changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,1));self.assertEqual((backup/'tmp0idf_1').read_bytes(),b'legacy');self.assertTrue((root/'tmp-user.txt').exists())
    def test_obsolete_source_removal_is_hash_checked_and_backed_up(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);obsolete=root/'old.defaults';obsolete.write_bytes(b'old policy');manifest=json.loads((package/'manifest.json').read_text());manifest['remove']=[{'path':'old.defaults','sha256':hashlib.sha256(b'old policy').hexdigest()}];(package/'manifest.json').write_text(json.dumps(manifest));changed,removed,backup=apply(root,package);self.assertEqual((changed,removed),(1,2));self.assertFalse(obsolete.exists());self.assertEqual((backup/'old.defaults').read_bytes(),b'old policy');self.assertEqual(apply(root,package),(0,0,None))
    def test_duplicate_removal_or_modified_obsolete_source_blocks_all_changes(self):
        for duplicate in (False,True):
            with self.temporary() as folder:
                root,package=self.fixture(folder);manifest=json.loads((package/'manifest.json').read_text());manifest['remove']=[{'path':'tmp0idf_1','sha256':hashlib.sha256(b'legacy').hexdigest()}] if duplicate else [{'path':'tools/config.py','sha256':hashlib.sha256(b'bad').hexdigest()}];(package/'manifest.json').write_text(json.dumps(manifest))
                with self.assertRaises(ValueError):apply(root,package)
                self.assertEqual((root/'tools/config.py').read_bytes(),b'old');self.assertTrue((root/'tmp0idf_1').exists())
    def test_known_alternate_baseline_hashes_are_accepted(self):
        with self.temporary() as folder:
            root,package=self.fixture(folder);manifest=json.loads((package/'manifest.json').read_text());manifest['files'][0]['before']=[hashlib.sha256(b'alternate').hexdigest(),hashlib.sha256(b'old').hexdigest()];(package/'manifest.json').write_text(json.dumps(manifest));self.assertEqual(apply(root,package)[:2],(1,1))
    def test_custom_workspace_cannot_enter_packaged_or_tracked_source_paths(self):
        code="import sys;sys.path.insert(0,sys.argv[1]);\ntry: import config\nexcept ValueError as error: assert 'workspace/' in str(error)\nelse: raise AssertionError('Unsafe workspace accepted')"
        for path in (ROOT,ROOT/'docs/private-workspace',ROOT/'tools/private-workspace'):
            subprocess.run([sys.executable,'-c',code,str(ROOT/'tools')],env=dict(os.environ,S3KEY_WORKSPACE=str(path)),check=True)
            if path!=ROOT:self.assertFalse(path.exists())
