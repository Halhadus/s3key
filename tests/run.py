#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse,ctypes,os,subprocess,sys,unittest
sys.dont_write_bytecode=True
os.environ['UBSAN_OPTIONS']='halt_on_error=1:print_stacktrace=1'
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
def functional_tests():
    loader=unittest.defaultTestLoader;suite=unittest.TestSuite()
    for module in ('test_sdk','test_card_tools','test_gui_tools','test_hid_discovery','test_key_store','test_presence','test_power','test_led','test_usb_runtime','test_transport','test_client','test_extensions','test_source_tools','test_emulator_tools','test_storage_auth','test_card_storage','test_startup'):suite.addTests(loader.loadTestsFromName(module))
    import test_protocols,test_smartcard
    for name in loader.getTestCaseNames(test_protocols.CtapTests):
        if name not in ('test_malformed_bounded','test_torn_storage'):suite.addTest(test_protocols.CtapTests(name))
    excluded={'test_object_publication_power_cuts_preserve_old_or_new_value','test_malformed_apdus_and_tlv_do_not_overwrite_outputs','test_object_authenticated_record_corruption_fails_closed','test_atomic_application_reset_power_cuts_preserve_other_namespace','test_write_failure_drops_application_authorization','test_oath_calculate_all_full_hashes_cannot_overflow_response','test_oath_full_slot_range_and_overflow_rejection','test_multi_object_publication_power_cuts_are_atomic'}
    for name in loader.getTestCaseNames(test_smartcard.SmartCardTests):
        if name not in excluded:suite.addTest(test_smartcard.SmartCardTests(name))
    names=('test_crypto_service.CryptoServiceTests.test_all_weierstrass_curves_keygen_sign_verify_ecdh','test_crypto_service.CryptoServiceTests.test_hash_hmac_hkdf_pbkdf2','test_crypto_service.CryptoServiceTests.test_aes_all_key_sizes_and_modes_cmac_gcm','test_crypto_service.CryptoServiceTests.test_3des_and_x25519','test_crypto_service.CryptoServiceTests.test_ds_parameter_encoding_and_rsa_emsa','test_crypto_service.CryptoServiceTests.test_p384_seed_archive_mapping_and_ed25519_verify','test_s3key.S3KeyTests.test_release_descriptor_matches_cmake_and_numeric_version','test_updater.UpdaterTests.test_complete_update_and_delayed_reboot','test_ccid.CcidTests.test_activation_selection_extended_and_chained_fido','test_ccid.CcidTests.test_short_le_and_get_response')
    for name in names:suite.addTests(loader.loadTestsFromName(name))
    return suite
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
    parser=argparse.ArgumentParser();parser.add_argument('--asan',action='store_true',help='enable AddressSanitizer for native C libraries');parser.add_argument('--functional',action='store_true',help='run protocol, crypto-vector, storage-format and host-tool checks without fuzzing or power-cut sweeps');args=parser.parse_args()
    if args.asan:address_sanitizer()
    import test_protocols,test_extensions,support
    from build_host import build
    from config import BUILD
    (BUILD/'host').mkdir(exist_ok=True)
    lib=ctypes.CDLL(str(build()));support.LIB=lib;test_protocols.APP=lib;test_extensions.APP=lib
    tests=functional_tests() if args.functional else unittest.defaultTestLoader.discover(str(ROOT/'tests'),pattern='test_*.py');result=unittest.TextTestRunner(verbosity=2).run(tests);sys.exit(not result.wasSuccessful())
