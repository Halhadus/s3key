#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import runpy
from pathlib import Path
if __name__=='__main__':runpy.run_path(str(Path(__file__).resolve().parents[1]/'client/tools/build.py'),run_name='__main__')
