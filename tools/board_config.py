# SPDX-License-Identifier: GPL-3.0-or-later
from config import ROOT,BUILD
import os
OPTIONS=('S3KEY_PRESENCE_GPIO','S3KEY_TOUCH_GPIO','S3KEY_TOUCH_THRESHOLD_PERCENT','S3KEY_SECOND_BUTTON_GPIO','S3KEY_RGB_GPIO','S3KEY_RGB_GRB')
def settings():
    import kconfiglib
    old=os.environ.get('srctree');os.environ['srctree']=str(ROOT)
    try:
        k=kconfiglib.Kconfig(str(ROOT/'source/config/board.kconfig'));path=BUILD/'firmware/sdkconfig'
        if path.is_file():k.load_config(str(path))
        return k
    finally:
        if old is None:os.environ.pop('srctree',None)
        else:os.environ['srctree']=old

def header():
    k=settings();folder=BUILD/'firmware/config';folder.mkdir(parents=True,exist_ok=True);values={name:int(k.syms[name].str_value) if k.syms[name].type!=3 else int(k.syms[name].str_value=='y') for name in OPTIONS};p,t,s,r=(values['S3KEY_'+name] for name in ('PRESENCE_GPIO','TOUCH_GPIO','SECOND_BUTTON_GPIO','RGB_GPIO'))
    pins=[pin for pin in (p,t,s,r) if pin>=0]
    if len(pins)!=len(set(pins)) or any(pin in (19,20,22,23,24,25,26,27,28,29,30,31,32) for pin in pins):raise ValueError('Presence and LED GPIOs must be distinct and available')
    base=(ROOT/'source/config/target_config.h').read_text().split('#define CONFIG_S3KEY_')[0];(folder/'target_config.h').write_text(base+''.join('#define CONFIG_'+name+' '+str(value)+'\n' for name,value in values.items()));k.write_config(str(BUILD/'firmware/sdkconfig'));return folder

def configure():
    from menuconfig import menuconfig
    k=settings();path=BUILD/"firmware/sdkconfig";os.environ["KCONFIG_CONFIG"]=str(path);menuconfig(k);header()
