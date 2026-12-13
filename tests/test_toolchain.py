# SPDX-License-Identifier: GPL-3.0-or-later
import json,os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from config import ROOT
import toolchain
class ToolchainTests(unittest.TestCase):
    def test_missing_python_environment_has_actionable_error(self):
        with tempfile.TemporaryDirectory() as temp,patch.dict(os.environ,{'S3KEY_PYTHON_ENV':temp}):
            with self.assertRaisesRegex(RuntimeError,'setup_workspace.py'):toolchain.python_environment()
    def test_tools_are_pinned_with_download_integrity(self):
        metadata=json.loads((ROOT/'tools/toolchain.json').read_text());self.assertEqual(set(metadata),{'xtensa-esp-elf','xtensa-esp-elf-gdb','esp-rom-elfs','qemu-xtensa'})
        for tool in metadata.values():
            self.assertTrue(tool['version'])
            for offer in tool['platforms'].values():self.assertEqual(len(offer['sha256']),64);self.assertGreater(offer['size'],0);self.assertTrue(offer['url'].startswith('https://'))
    def test_local_bootloader_sources_are_project_files(self):
        from target import BOOT_SOURCES
        data={'sources':BOOT_SOURCES}
        for source in data['sources']:self.assertTrue((ROOT/source).is_file());self.assertNotIn('freertos',source)
        self.assertNotIn('idf.py',(ROOT/'tools/build.py').read_text())
    def test_compile_cache_tracks_first_build_and_transitive_headers(self):
        import shutil,target
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);(root/'input.c').write_text('#include "value.h"\nint value(void) { return VALUE; }\n');(root/'value.h').write_text('#define VALUE 1\n');run=target.subprocess.run
            with patch.object(target,'ROOT',root),patch.object(target.subprocess,'run',wraps=run) as compile:
                units=[('input.c',['-std=c11'],[])];target.compile_units(Path(shutil.which('cc')),units,root/'objects');self.assertEqual(compile.call_count,1)
                target.compile_units(Path(shutil.which('cc')),units,root/'objects');self.assertEqual(compile.call_count,1)
                (root/'value.h').write_text('#define VALUE 2\n');target.compile_units(Path(shutil.which('cc')),units,root/'objects');self.assertEqual(compile.call_count,2)
                target.compile_units(Path(shutil.which('cc')),units,root/'objects');self.assertEqual(compile.call_count,2)
