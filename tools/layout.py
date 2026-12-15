# SPDX-License-Identifier: GPL-3.0-or-later
import csv,hashlib,re,struct
from pathlib import Path
from config import ROOT
PARTITIONS=(('otadata',1,0,0x10000,0x2000,0),('ota_0',0,0x10,0x20000,0x80000,0),('ota_1',0,0x11,0xa0000,0x80000,0),('credentials',1,0x40,0x120000,0x168000,1),('vault',1,0x42,0x288000,0x138000,1),('objects',1,0x41,0x3c0000,0x40000,1))
MACROS={'FLASH_BYTES':0x400000,'PARTITION_TABLE_BASE':0xf000,'OTA_DATA_BASE':0x10000,'APP_BASE':0x20000,'APP_SIZE':0x80000,'APP_SECOND_BASE':0xa0000,'STORE_BASE':0x120000,'STORE_SECTORS':344,'STORE_END':0x288000,'STORE_SIZE':4096,'BLOB_BANK_SIZE':32768,'BLOB_BASE':0x278000,'VAULT_BASE':0x288000,'VAULT_SIZE':0x138000,'OBJECT_BASE':0x3c0000,'OBJECT_SIZE':0x40000}
def verify_source(table=None,header=None):
    text=Path(header or ROOT/'source/layout.h').read_text();values={name:int(value,0) for name,value in re.findall(r'^#define (\w+) (0x[0-9a-fA-F]+|[0-9]+)u$',text,re.M)}
    if values!=MACROS:raise RuntimeError('Firmware Flash layout differs from the fixed partition map')
    rows=[]
    with Path(table or ROOT/'partitions.csv').open() as stream:
        for row in csv.reader(line for line in stream if line.strip() and not line.lstrip().startswith('#')):
            if len(row)!=6:raise RuntimeError('Invalid partition-table row')
            name,kind,subtype,offset,size,flags=(item.strip() for item in row);kind={'app':0,'data':1}.get(kind,kind);subtype={'ota':0,'ota_0':0x10,'ota_1':0x11}.get(subtype,subtype)
            if flags not in ('','encrypted'):raise RuntimeError('Unsupported partition flags')
            rows.append((name,int(kind,0) if isinstance(kind,str) else kind,int(subtype,0) if isinstance(subtype,str) else subtype,int(offset,0),int(size,0),int(flags=='encrypted')))
    if tuple(rows)!=PARTITIONS:raise RuntimeError('Partition table differs from the fixed partition map')
def verify_binary(data):
    expected=b''.join(struct.pack('<HBBII16sI',0x50aa,kind,subtype,offset,size,name.encode(),flags) for name,kind,subtype,offset,size,flags in PARTITIONS);end=len(expected);checksum=b'\xeb\xeb'+b'\xff'*14+hashlib.md5(expected).digest()
    if not end+32<=len(data)<=4096 or len(data)%32 or data[:end]!=expected or data[end:end+32]!=checksum or any(value!=255 for value in data[end+32:]):raise RuntimeError('Compiled partition table differs from the fixed partition map')
