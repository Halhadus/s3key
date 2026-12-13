#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse,getpass,secrets,sys
from pathlib import Path
from unittest.mock import patch
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--emulate',action='store_true');args=parser.parse_args();password=secrets.token_urlsafe(32)
    import keys,build
    with patch.object(getpass,'getpass',return_value=password):
        with patch.object(sys,'argv',['keys.py']):keys.main()
        with patch.object(sys,'argv',['build.py']):build.main()
        if args.emulate:
            import emulate
            from emulation_suite import run
            emulate.setup();folder,rt=emulate.prepare();raise SystemExit(run(folder,rt))
if __name__=='__main__':main()
