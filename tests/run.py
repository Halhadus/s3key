#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse,ctypes,os,subprocess,sys,unittest
sys.dont_write_bytecode=True
os.environ['UBSAN_OPTIONS']='halt_on_error=1:print_stacktrace=1'
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
def address_sanitizer():
    if os.environ.get('S3KEY_ASAN_ACTIVE')!='1':
        library=subprocess.check_output(['cc','-print-file-name=libasan.so'],text=True).strip()
        if not Path(library).is_file():raise SystemExit('Compiler AddressSanitizer runtime is missing')
        env=dict(os.environ,S3KEY_ASAN_ACTIVE='1',ASAN_OPTIONS='detect_leaks=0:halt_on_error=1',LD_PRELOAD=library+(':'+os.environ['LD_PRELOAD'] if os.environ.get('LD_PRELOAD') else ''));os.execve(sys.executable,[sys.executable,*sys.argv],env)
    import build_host,build_service
    host,service=build_host.build,build_service.build;build_host.build=lambda:host(sanitize=True);build_service.build=lambda:service(sanitize=True)
    original=subprocess.run
    def run(args,*positional,**kwargs):
        if isinstance(args,list) and args and args[0]=='cc':
            env=dict(kwargs.get('env',os.environ));env.pop('LD_PRELOAD',None);kwargs['env']=env
            if '-shared' in args and not any(flag.startswith('-fsanitize=address') for flag in args):args=[*args,'-fsanitize=address,undefined']
        return original(args,*positional,**kwargs)
    subprocess.run=run
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--asan',action='store_true',help='enable AddressSanitizer for native C libraries');args=parser.parse_args()
    if args.asan:address_sanitizer()
    import test_protocols,test_extensions,support
    from build_host import build
    lib=ctypes.CDLL(str(build()));support.LIB=lib;test_protocols.APP=lib;test_extensions.APP=lib
    tests=unittest.defaultTestLoader.discover(str(ROOT/'tests'),pattern='test_*.py');result=unittest.TextTestRunner(verbosity=2).run(tests);sys.exit(not result.wasSuccessful())
