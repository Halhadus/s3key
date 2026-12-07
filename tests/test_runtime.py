#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,random,subprocess,unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from config import BUILD
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from build_host import ROOT,build
class RuntimeTests(unittest.TestCase):
    def test_stack_scrub_preserves_freertos_canary_and_live_stack(self):
        lib=ctypes.CDLL(str(build()));lib.stack_clear_range.argtypes=[ctypes.c_void_p,ctypes.c_size_t]
        for used in (0,1,255,256,287,288,289,512,2048,4096):
            memory=ctypes.create_string_buffer(b'A'*4096,4096);address=ctypes.addressof(memory);lib.stack_clear_range(memory,address+used);end=max(32,used-256);expected=b'A'*32+bytes(end-32)+b'A'*(4096-end);self.assertEqual(memory.raw,expected)
    def test_runtime_rp_metadata_bounds_are_checked_before_copying(self):
        import test_protocols as v
        lib=ctypes.CDLL(str(build()));v.init(lib);v.registration(rk=True);data=v.flash(lib,0x2a0000,0x110000)
        at=next(i for i in range(0,len(data)-32,16) if data[i:i+4]==b'HDR3' and 1024<=data[i+6]+((data[i+7]>>3)<<8)<2048);n=data[at+4]+(data[at+5]<<8);payload=data[at+32:at+32+n];address=0x2a0000+at+32
        for field,value in ((0,0),(0,254),(1,65),(0,1)):
            lib.host_load(address,payload,n);self.assertEqual(lib.storage_load(),1);changed=bytearray(payload);changed[field]=value;lib.host_load(address,bytes(changed),n);out=ctypes.create_string_buffer(b'G'*2048,2048);self.assertEqual(lib.credential_read(0,out),0);self.assertEqual(out.raw,b'G'*2048)
        lib.host_load(address,payload,n);self.assertEqual(lib.storage_load(),1);out=ctypes.create_string_buffer(2048);self.assertEqual(lib.credential_read(0,out),1)
    def test_sha_backend_failure_latches_fault_and_clears_output(self):
        lib=ctypes.CDLL(str(build()));fault=ctypes.c_int.in_dll(lib,'crypto_fault')
        for stage in (1,2,3):
            lib.host_init();ctx=ctypes.create_string_buffer(512);out=ctypes.create_string_buffer(b'G'*32,32);lib.host_sha_failure(stage)
            ok=lib.tc_sha256_init(ctx)
            if ok:ok=lib.tc_sha256_update(ctx,b'message',7)
            if ok:ok=lib.tc_sha256_final(out,ctx)
            self.assertEqual(ok,0);self.assertEqual(fault.value,1);self.assertEqual(lib.tc_sha256_final(out,ctx),0);self.assertEqual(out.raw,bytes(32));lib.host_sha_failure(0)
            self.assertEqual(lib.storage_commit(),0)
        lib.host_init()
    def test_master_sealing_uses_hmac_root_and_rejects_modified_tag(self):
        import hmac
        from cryptography.hazmat.primitives.ciphers.aead import AESCCM
        lib=ctypes.CDLL(str(build()));nonce=bytes(range(16));plain=bytes(range(32));cipher=ctypes.create_string_buffer(32);tag=ctypes.create_string_buffer(16);back=ctypes.create_string_buffer(32);self.assertEqual(lib.device_secret_seal(1,nonce,plain,cipher,tag),1);key=hmac.digest(b'G'*32,b'S3Key-storage-root-v1','sha256');self.assertEqual(cipher.raw+tag.raw,AESCCM(key).encrypt(nonce[:12],plain,b'S3Key-store-v2'));self.assertEqual(lib.device_secret_seal(0,nonce,cipher,back,tag),1);self.assertEqual(back.raw,plain);bad=bytes([tag.raw[0]^1])+tag.raw[1:];self.assertEqual(lib.device_secret_seal(0,nonce,cipher,back,bad),0);self.assertEqual(back.raw,bytes(32))
    def test_sha512_streaming_against_hashlib(self):
        lib=ctypes.CDLL(str(build()));lib.crypto_sha512_update.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t];rng=random.Random(902)
        for size in (*range(260),511,512,513,1025,4097,65537):
            data=rng.randbytes(size)
            for stride in (1,127,128,173,4096):
                ctx=ctypes.create_string_buffer(256);out=ctypes.create_string_buffer(64);lib.crypto_sha512_init(ctx)
                for at in range(0,size,stride):chunk=data[at:at+stride];lib.crypto_sha512_update(ctx,chunk,len(chunk))
                lib.crypto_sha512_final(ctx,out);self.assertEqual(out.raw,hashlib.sha512(data).digest())
    def test_constant_time_aes_backend_against_openssl(self):
        lib=ctypes.CDLL(str(build()));rng=random.Random(901);ctx=ctypes.create_string_buffer(1024);lib.mbedtls_aes_crypt_cbc.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_size_t,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p]
        for bits in (128,192,256):
            for size in (0,16,32,48,128,512):
                key=rng.randbytes(bits//8);iv=rng.randbytes(16);plain=rng.randbytes(size);e=Cipher(algorithms.AES(key),modes.CBC(iv)).encryptor();encrypted=e.update(plain)+e.finalize()
                for mode,data,expected in ((1,plain,encrypted),(0,encrypted,plain)):
                    lib.mbedtls_aes_init(ctx);self.assertEqual(getattr(lib,'mbedtls_aes_setkey_enc' if mode else 'mbedtls_aes_setkey_dec')(ctx,key,bits),0)
                    for inplace in (False,True):
                        src=ctypes.create_string_buffer(data or b'\0');out=src if inplace else ctypes.create_string_buffer(max(1,size));v=ctypes.create_string_buffer(iv,16);self.assertEqual(lib.mbedtls_aes_crypt_cbc(ctx,mode,size,v,src,out),0);self.assertEqual(out.raw[:size],expected);self.assertEqual(v.raw,(encrypted[-16:] if size else iv))
                    lib.mbedtls_aes_free(ctx);self.assertEqual(ctx.raw[:256],bytes(256))
if __name__=='__main__':unittest.main(verbosity=2)
