# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,json,os,platform,shutil,tarfile,tempfile,urllib.request,zipfile
from pathlib import Path
from config import ROOT,WORKSPACE,workspace_environment
MANIFEST=json.loads((ROOT/'tools/toolchain.json').read_text())
def tools_path():return Path(os.environ.get('S3KEY_TOOLS_PATH',WORKSPACE/'deps/toolchains')).expanduser().resolve()
def tool_path(name):return tools_path()/'tools'/name/MANIFEST[name]['version']
def python_environment():
    folder=Path(os.environ.get('S3KEY_PYTHON_ENV',WORKSPACE/'env/python')).expanduser().resolve()
    if not (folder/'bin/python').is_file():raise RuntimeError('Project Python environment is missing; run python3 tools/setup_workspace.py')
    return folder
def compiler():
    path=tool_path('xtensa-esp-elf')/'xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc'
    if not path.is_file():raise RuntimeError('Target compiler is missing; run python3 tools/setup_workspace.py')
    return path
def host_tool(name):
    path=python_environment()/'bin'/name
    if not path.is_file():raise RuntimeError('Missing tool '+name+'; run python3 tools/setup_workspace.py')
    return str(path)
def environment():
    env=workspace_environment();folders=[compiler().parent,python_environment()/'bin'];env['PATH']=os.pathsep.join(map(str,folders))+os.pathsep+env.get('PATH','');return env
def host():
    system=platform.system();machine=platform.machine().lower()
    if system=='Linux':return 'linux-amd64' if machine in ('x86_64','amd64') else 'linux-arm64' if machine in ('aarch64','arm64') else 'linux-armhf' if machine.startswith('arm') else ''
    if system=='Darwin':return 'macos-arm64' if machine=='arm64' else 'macos'
    return ''
def install(names=('xtensa-esp-elf',)):
    for name in names:
        metadata=MANIFEST[name];platforms=metadata['platforms'];offer=platforms.get(host(),platforms.get('any'));destination=tool_path(name)
        if not offer:raise RuntimeError('Unsupported toolchain platform: '+platform.system()+' '+platform.machine())
        marker=destination/'.archive-sha256'
        if marker.is_file() and marker.read_text()==offer['sha256']:continue
        if destination.exists():raise RuntimeError('Incomplete toolchain directory: '+str(destination))
        parent=destination.parent;parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='tool-',dir=WORKSPACE/'env/tmp') as temp:
            temp=Path(temp);archive=temp/'download';print('Downloading',name,metadata['version'],flush=True);urllib.request.urlretrieve(offer['url'],archive)
            with archive.open('rb') as stream:digest=hashlib.file_digest(stream,'sha256').hexdigest()
            if archive.stat().st_size!=offer['size'] or digest!=offer['sha256']:raise RuntimeError('Toolchain download checksum mismatch: '+name)
            extracted=temp/'files';extracted.mkdir()
            if offer['url'].endswith('.zip'):
                with zipfile.ZipFile(archive) as z:
                    for entry in z.infolist():
                        if not (extracted/entry.filename).resolve().is_relative_to(extracted):raise RuntimeError('Invalid archive member')
                    z.extractall(extracted)
            else:
                with tarfile.open(archive) as t:t.extractall(extracted,filter='data')
            shutil.move(str(extracted),str(destination));marker.write_text(offer['sha256'])
        print('Installed',name,metadata['version'])
