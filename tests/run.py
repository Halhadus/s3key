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
    for module in ('test_heap','test_images','test_toolchain','test_recovery','test_boot_guard','test_efuse_bits','test_boot_partitions','test_boot_selection','test_boot_uart','test_card_tools','test_hid_discovery','test_key_store','test_presence','test_power','test_led','test_usb_runtime','test_usb_core','test_usb_controller','test_transport','test_client','test_extensions','test_source_tools','test_client_build','test_emulator_tools','test_layout','test_archive_format','test_storage_auth','test_flash_wear','test_card_storage','test_startup','test_vault','test_updater'):suite.addTests(loader.loadTestsFromName(module))
    suite.addTests(loader.loadTestsFromName('test_ccid_usb'));suite.addTests(loader.loadTestsFromName('test_registers.ClockRegisterTests'));suite.addTests(loader.loadTestsFromName('test_registers.PeripheralRegisterTests'))
    for name in ('test_maximum_import_capacity_survives_normalization_gc_and_reboot','test_native_export_import_preserves_keys_ids_and_extension_secrets','test_es384_native_archive_and_json_round_trip','test_empty_user_handle_round_trip_and_reboot','test_challenge_response_is_stable_and_separate_from_passkey_prf','test_large_blob_and_credentials_share_the_final_commit','test_imported_identifiers_algorithms_and_signature_binding'):suite.addTests(loader.loadTestsFromName('test_archive.ArchiveTests.'+name))
    suite.addTests(loader.loadTestsFromName('test_preview_sign'))
    for name in ('test_limits_and_optional_hardware_are_reported_truthfully','test_vendor_discovery_uses_full_unsigned_identifier','test_mandatory_ctap23_capability_dependencies','test_empty_user_handle_persists_and_can_be_updated','test_boolean_extension_flags_distinguish_absent_false_true_and_wrong_types','test_browser_make_credential_false_hmac_secret_and_ordered_algorithms'):suite.addTests(loader.loadTestsFromName('test_ctap23.CapabilityTests.'+name))
    for name in ('test_all_weierstrass_curves_keygen_sign_verify_ecdh','test_hash_hmac_hkdf_pbkdf2','test_aes_all_key_sizes_and_modes_cmac_gcm','test_3des_and_x25519','test_ds_parameter_encoding_and_rsa_emsa','test_modular_multiply','test_p384_seed_archive_mapping_and_ed25519_verify'):suite.addTests(loader.loadTestsFromName('test_registers.RegisterCryptoTests.'+name))
    for name in ('test_stack_scrub_preserves_guard_and_live_stack','test_master_sealing_uses_hmac_root_and_rejects_modified_tag','test_sha512_streaming_against_hashlib','test_constant_time_aes_backend_against_openssl'):suite.addTests(loader.loadTestsFromName('test_runtime.RuntimeTests.'+name))
    import test_protocols,test_smartcard
    for name in loader.getTestCaseNames(test_protocols.CtapTests):
        if name not in ('test_malformed_bounded','test_torn_storage'):suite.addTest(test_protocols.CtapTests(name))
    excluded={'test_object_publication_power_cuts_preserve_old_or_new_value','test_malformed_apdus_and_tlv_do_not_overwrite_outputs','test_object_authenticated_record_corruption_fails_closed','test_atomic_application_reset_power_cuts_preserve_other_namespace','test_write_failure_drops_application_authorization','test_oath_calculate_all_full_hashes_cannot_overflow_response','test_oath_full_slot_range_and_overflow_rejection','test_multi_object_publication_power_cuts_are_atomic'}
    for name in loader.getTestCaseNames(test_smartcard.SmartCardTests):
        if name not in excluded:suite.addTest(test_smartcard.SmartCardTests(name))
    names=('test_crypto_service.CryptoServiceTests.test_all_weierstrass_curves_keygen_sign_verify_ecdh','test_crypto_service.CryptoServiceTests.test_hash_hmac_hkdf_pbkdf2','test_crypto_service.CryptoServiceTests.test_aes_all_key_sizes_and_modes_cmac_gcm','test_crypto_service.CryptoServiceTests.test_3des_and_x25519','test_crypto_service.CryptoServiceTests.test_ds_parameter_encoding_and_rsa_emsa','test_crypto_service.CryptoServiceTests.test_modular_multiply','test_crypto_service.CryptoServiceTests.test_p384_seed_archive_mapping_and_ed25519_verify','test_s3key.S3KeyTests.test_release_descriptor_matches_cmake_and_numeric_version','test_ccid.CcidTests.test_activation_selection_extended_and_chained_fido','test_ccid.CcidTests.test_short_le_and_get_response','test_ccid.CcidTests.test_busy_time_extension_retries_before_the_next_period')
    for name in names:suite.addTests(loader.loadTestsFromName(name))
    return suite
def address_sanitizer():
    if os.environ.get('S3KEY_ASAN_ACTIVE')!='1':
        library=subprocess.check_output(['cc','-print-file-name=libasan.so'],text=True).strip()
        if not Path(library).is_file():raise SystemExit('Compiler AddressSanitizer runtime is missing')
        env=dict(os.environ,S3KEY_ASAN_ACTIVE='1',ASAN_OPTIONS='detect_leaks=0:halt_on_error=1',LD_PRELOAD=library+(':'+os.environ['LD_PRELOAD'] if os.environ.get('LD_PRELOAD') else ''));os.execve(sys.executable,[sys.executable,*sys.argv],env)
    import build_host,build_service,build_platform
    platform=build_platform.build;build_platform.build=lambda:platform(sanitize=True)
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
