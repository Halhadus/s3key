#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,subprocess
from config import ROOT,WORKSPACE,workspace_init
from toolchain import install

def main():
    p=argparse.ArgumentParser();p.add_argument('--offline',action='store_true');a=p.parse_args();workspace_init();venv=WORKSPACE/'env/python';python=venv/'bin/python'
    if not python.exists():subprocess.run([sys.executable,'-m','venv',str(venv)],check=True)
    subprocess.run([str(python),'-m','pip','install','-r',str(ROOT/'requirements.txt')],check=True)
    if a.offline:return
    install()
if __name__=='__main__':main()
