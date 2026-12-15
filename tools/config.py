# SPDX-License-Identifier: GPL-3.0-or-later
import os,re,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
WORKSPACE=Path(os.environ.get('S3KEY_WORKSPACE',ROOT/'workspace')).expanduser().resolve()
if WORKSPACE.is_relative_to(ROOT) and not WORKSPACE.is_relative_to(ROOT/'workspace'):raise ValueError('A workspace inside the checkout must be under workspace/; select an external directory otherwise')
BUILD=WORKSPACE/'build'
RESIDENT_SLOTS=512
_usb=(ROOT/'source/usb_ids.h').read_text()
USB_VID,USB_PID=(int(re.search(r'^#define '+name+r' (0x[0-9a-fA-F]+)$',_usb,re.M)[1],16) for name in ('S3KEY_USB_VID','S3KEY_USB_PID'))
def workspace_init():
    for name in ('backups','build','deps','env','keys','packages','reports','state','env/tmp','env/pycache','env/pip-cache'): (WORKSPACE/name).mkdir(parents=True,exist_ok=True)

def workspace_environment():
    workspace_init();env=dict(os.environ)
    for key in ('TMPDIR','TMP','TEMP'):env[key]=str(WORKSPACE/'env/tmp')
    env['PIP_CACHE_DIR']=str(WORKSPACE/'env/pip-cache');env['PYTHONPYCACHEPREFIX']=str(WORKSPACE/'env/pycache');tempfile.tempdir=env['TMPDIR']
    return env

workspace_init()
for _name in ('TMPDIR','TMP','TEMP'):os.environ[_name]=str(WORKSPACE/'env/tmp')
os.environ['PIP_CACHE_DIR']=str(WORKSPACE/'env/pip-cache');os.environ['PYTHONPYCACHEPREFIX']=str(WORKSPACE/'env/pycache');tempfile.tempdir=str(WORKSPACE/'env/tmp');sys.pycache_prefix=str(WORKSPACE/'env/pycache');sys.dont_write_bytecode=False
