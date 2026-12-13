# SPDX-License-Identifier: GPL-3.0-or-later
import csv,hashlib,struct
from config import ROOT
from layout import verify_source,verify_binary
TYPES={'app':0,'data':1};SUBTYPES={'ota':0,'ota_0':16,'ota_1':17}
def number(value):return int(value,0)
def generate():
    verify_source();data=bytearray()
    for row in csv.reader((ROOT/'partitions.csv').read_text().splitlines()):
        if not row or row[0].startswith('#'):continue
        name,kind,subtype,address,size,flags=(s.strip() for s in row);label=name.encode('ascii')
        if len(label)>15:raise ValueError('Partition label exceeds 15 bytes')
        data+=struct.pack('<HBBII16sI',0x50aa,TYPES[kind],SUBTYPES[subtype] if subtype in SUBTYPES else number(subtype),number(address),number(size),label,1 if flags=='encrypted' else 0)
    data+=b'\xeb\xeb'+b'\xff'*14+hashlib.md5(data,usedforsecurity=False).digest();data+=b'\xff'*(0xc00-len(data));verify_binary(data);return bytes(data)
