# SPDX-License-Identifier: GPL-3.0-or-later
import os,re,subprocess
from pathlib import Path
from config import WORKSPACE,workspace_environment
IDF_COMMIT='880a203ae603d08a94d06aa01e0d6761958e5e9e'
def sdk_path():return Path(os.environ.get('IDF_PATH',WORKSPACE/'deps/esp-idf')).expanduser().resolve()
def tools_path():return Path(os.environ.get('IDF_TOOLS_PATH',WORKSPACE/'deps/idf-tools')).expanduser().resolve()
def python_environment():
    selected=os.environ.get('IDF_PYTHON_ENV_PATH')
    if selected:
        folder=Path(selected).expanduser().resolve()
        if not (folder/'bin/python').is_file():raise RuntimeError('IDF_PYTHON_ENV_PATH has no working bin/python: '+str(folder)+'. Correct that variable or run python3 tools/setup_workspace.py.')
        return folder
    candidates=[]
    for folder in (tools_path()/'python_env').glob('idf5.5_py*_env'):
        match=re.fullmatch(r'idf5\.5_py(\d+)\.(\d+)_env',folder.name)
        if match and (folder/'bin/python').is_file():candidates.append((tuple(map(int,match.groups())),folder))
    if not candidates:raise RuntimeError('ESP-IDF 5.5 Python environment is missing under '+str(tools_path()/'python_env')+'. Run python3 tools/setup_workspace.py without --offline; --offline installs host-test dependencies only.')
    return max(candidates)[1]
def sdk_tool(name):
    path=python_environment()/'bin'/name
    if not path.is_file():raise RuntimeError('Missing ESP-IDF tool '+str(path)+'. Run python3 tools/setup_workspace.py.')
    return str(path)
def environment():
    sdk=sdk_path()
    if not (sdk/'tools/idf.py').is_file():raise RuntimeError('ESP-IDF checkout is missing at '+str(sdk)+'. Run python3 tools/setup_workspace.py without --offline.')
    revision=subprocess.check_output(['git','-C',str(sdk),'rev-parse','HEAD'],text=True).strip()
    if revision!=IDF_COMMIT:raise RuntimeError('Unexpected ESP-IDF revision at '+str(sdk)+'; expected '+IDF_COMMIT)
    folder=python_environment();env=dict(workspace_environment(),IDF_PATH=str(sdk),IDF_TOOLS_PATH=str(tools_path()),IDF_PYTHON_ENV_PATH=str(folder))
    exported=subprocess.check_output([str(folder/'bin/python'),str(sdk/'tools/idf_tools.py'),'export','--format','key-value'],env=env,cwd=WORKSPACE/'env',text=True)
    for line in exported.splitlines():
        if '=' not in line:raise RuntimeError('Unexpected ESP-IDF environment output: '+line)
        name,value=line.split('=',1)
        value=re.sub(r'\$\{([A-Za-z_][A-Za-z0-9_]*)\}|\$([A-Za-z_][A-Za-z0-9_]*)',lambda match:env.get(match[1] or match[2],match[0]),value)
        env[name]=value
    return env
