# SPDX-License-Identifier: GPL-3.0-or-later
import csv,re
from config import ROOT
def verify_efuse_table():
    fields={};name=None
    for row in csv.reader((ROOT/'source/efuse.csv').read_text().splitlines()):
        if len(row)<4 or row[0].lstrip().startswith('#'):continue
        label,block,start,size=(value.strip() for value in row[:4])
        if label:name=label.replace('.','_');fields[name]=[]
        if not name or not re.fullmatch(r'EFUSE_BLK\d+',block):raise ValueError('Invalid eFuse field record')
        fields[name].append((int(block[9:]),int(start),int(size)))
    source=(ROOT/'source/bootloader/esp_efuse_table.c').read_text();descriptors={}
    for name,body in re.findall(r'static const esp_efuse_desc_t (\w+)\[\] = \{(.*?)\n\};',source,re.S):
        descriptors[name]=[tuple(map(int,row)) for row in re.findall(r'\{EFUSE_BLK(\d+),\s*(\d+),\s*(\d+)\}',body)]
    if descriptors!=fields:raise ValueError('eFuse descriptors differ from source/efuse.csv')
    declarations=set(re.findall(r'extern const esp_efuse_desc_t\* ESP_EFUSE_(\w+)\[\];',(ROOT/'source/include/esp_efuse_table.h').read_text()))
    pointers={}
    for name,body in re.findall(r'const esp_efuse_desc_t\* ESP_EFUSE_(\w+)\[\] = \{(.*?)\n\};',source,re.S):pointers[name]=re.findall(r'&(\w+)\[(\d+)\]',body)
    if declarations!=set(fields) or set(pointers)!=set(fields):raise ValueError('eFuse declarations differ from field descriptors')
    for name,values in pointers.items():
        if values!=[(name,str(i)) for i in range(len(fields[name]))]:raise ValueError('Incorrect eFuse field binding: '+name)
