#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,plistlib
from pathlib import Path
from config import USB_VID,USB_PID,WORKSPACE

def configure(data):
    document=plistlib.loads(data);names=('ifdVendorID','ifdProductID','ifdFriendlyName');rows=[document.get(name) for name in names]
    if not all(isinstance(row,list) for row in rows) or len({len(row) for row in rows})!=1:raise ValueError('CCID plist has inconsistent device arrays')
    for vendor,product in zip(rows[0],rows[1]):
        if int(vendor,0)==USB_VID and int(product,0)==USB_PID:return data
    for name,value in zip(names,(f'0x{USB_VID:04X}',f'0x{USB_PID:04X}','S3Key')):document[name].append(value)
    return plistlib.dumps(document,sort_keys=False)
def main():
    parser=argparse.ArgumentParser(description='Prepare a libccid device entry without modifying the installed driver.');parser.add_argument('--plist',type=Path,required=True);parser.add_argument('--output',type=Path,default=WORKSPACE/'packages/Info.plist');args=parser.parse_args()
    if args.plist.resolve()==args.output.resolve():raise ValueError('Use a separate output file')
    data=configure(args.plist.read_bytes());args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_bytes(data);print(args.output)
if __name__=='__main__':main()
