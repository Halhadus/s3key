#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,os,subprocess,sys
from config import ROOT,WORKSPACE,workspace_init,workspace_environment
from sdk import IDF_COMMIT,sdk_path,tools_path
def main():
    p=argparse.ArgumentParser();p.add_argument('--offline',action='store_true');a=p.parse_args();workspace_init();venv=WORKSPACE/'env/python';python=venv/'bin/python'
    if not python.exists():subprocess.run([sys.executable,'-m','venv',str(venv)],check=True)
    subprocess.run([str(python),'-m','pip','install','-r',str(ROOT/'requirements.txt')],check=True)
    if a.offline:return
    sdk=sdk_path();env=dict(workspace_environment(),IDF_TOOLS_PATH=str(tools_path()),IDF_PATH=str(sdk))
    if not sdk.exists():subprocess.run(['git','clone','--branch','v5.5.6','--depth','1','https://github.com/espressif/esp-idf.git',str(sdk)],check=True)
    if subprocess.check_output(['git','-C',str(sdk),'rev-parse','HEAD'],text=True).strip()!=IDF_COMMIT:raise SystemExit('Unexpected ESP-IDF revision; use the pinned commit')
    subprocess.run(['git','-C',str(sdk),'submodule','update','--init','--recursive','--depth','1'],check=True)
    subprocess.run([str(sdk/'install.sh'),'esp32s3'],env=env,cwd=WORKSPACE/'env',check=True)
if __name__=='__main__':main()
