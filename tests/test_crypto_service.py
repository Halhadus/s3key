# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,hmac,os,unittest
from cryptography.hazmat.primitives import hashes,serialization,cmac
from cryptography.hazmat.primitives.asymmetric import ec,rsa,padding,utils,x25519
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.decrepit.ciphers.algorithms import TripleDES
from cryptography.hazmat.decrepit.ciphers import modes as legacy_modes
from build_service import build
class CryptoServiceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib=ctypes.CDLL(str(build()));cls.lib.model_rsa_new.restype=ctypes.c_void_p
        P=ctypes.c_void_p;S=ctypes.c_size_t;U=ctypes.c_uint;I=ctypes.c_int
        signatures={'s3_p384_seed':[P,P],'s3_rsa_raw':[P,I,P,P],'s3_ed25519_verify':[P,P,S,P],'s3_digest':[I,P,S,P],'s3_hmac':[I,P,S,P,S,P],'s3_hkdf':[I,P,S,P,S,P,S,P,S],'s3_pbkdf2':[I,P,S,P,S,U,P,S],'s3_aes':[U,I,P,U,P,P,S,P],'s3_cmac':[P,U,P,S,P],'s3_gcm':[I,P,U,P,S,P,S,P,S,P,P],'s3_des3':[I,P,P,P,S,P],'s3_ec_generate':[U,P,P],'s3_ec_public':[U,P,P],'s3_ec_sign':[U,P,P,S,P],'s3_ec_verify':[U,P,P,S,P],'s3_ecdh':[U,P,P,P],'s3_x25519':[P,P,P],'arkg_seed':[P,P,P],'arkg_public':[P,P,P,U,P,P],'arkg_private':[P,P,P,U,P],'s3_rsa_encode_sha256':[U,I,P,P]}
        for name,args in signatures.items():getattr(cls.lib,name).argtypes=args
        for name in ('model_rsa_free','model_rsa_export','s3_rsa_signature','s3_rsa_check','s3_rsa_encipher','s3_rsa_decipher'):getattr(cls.lib,name).argtypes=[ctypes.c_void_p]+({'model_rsa_free':[],'model_rsa_export':[ctypes.c_void_p]}.get(name,[ctypes.c_int,ctypes.c_int]+([ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p] if name in ('s3_rsa_signature','s3_rsa_check') else [ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p] if name=='s3_rsa_decipher' else [ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p])))
    def test_all_weierstrass_curves_keygen_sign_verify_ecdh(self):
        for curve,kind,z in ((1,ec.SECP256R1,32),(2,ec.SECP256K1,32),(3,ec.SECP384R1,48),(4,ec.SECP521R1,66),(5,ec.BrainpoolP256R1,32),(6,ec.BrainpoolP384R1,48),(7,ec.BrainpoolP512R1,64)):
            with self.subTest(curve=curve):
                d=ctypes.create_string_buffer(z);q=ctypes.create_string_buffer(2*z);sig=ctypes.create_string_buffer(2*z);secret=ctypes.create_string_buffer(z);digest=hashlib.sha512(b'crypto-service').digest();self.assertEqual(self.lib.s3_ec_generate(curve,d,q),1);key=ec.derive_private_key(int.from_bytes(d.raw,'big'),kind());public=key.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:];self.assertEqual(q.raw,public);self.assertEqual(self.lib.s3_ec_sign(curve,d,digest,64,sig),1);key.public_key().verify(utils.encode_dss_signature(int.from_bytes(sig.raw[:z],'big'),int.from_bytes(sig.raw[z:],'big')),digest,ec.ECDSA(utils.Prehashed(hashes.SHA512())));self.assertEqual(self.lib.s3_ec_verify(curve,q,digest,64,sig),1);peer=ec.generate_private_key(kind());peer_raw=peer.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:];self.assertEqual(self.lib.s3_ecdh(curve,d,peer_raw,secret),1);self.assertEqual(secret.raw,key.exchange(ec.ECDH(),peer.public_key()));self.assertEqual(self.lib.s3_ecdh(curve,d,bytes(2*z),secret),0);self.assertEqual(secret.raw,bytes(z))
    def test_hash_hmac_hkdf_pbkdf2(self):
        for typ,name,kind in ((5,'sha1',hashes.SHA1),(8,'sha224',hashes.SHA224),(9,'sha256',hashes.SHA256),(10,'sha384',hashes.SHA384),(11,'sha512',hashes.SHA512)):
            with self.subTest(hash=name):
                z=hashlib.new(name).digest_size;out=ctypes.create_string_buffer(80);self.assertEqual(self.lib.s3_digest(typ,b'abc',3,out),1);self.assertEqual(out.raw[:z],hashlib.new(name,b'abc').digest());self.assertEqual(self.lib.s3_hmac(typ,b'key',3,b'abc',3,out),1);self.assertEqual(out.raw[:z],hmac.digest(b'key',b'abc',name));self.assertEqual(self.lib.s3_hkdf(typ,b'salt',4,b'input',5,b'info',4,out,80),1);self.assertEqual(out.raw,HKDF(kind(),80,b'salt',b'info').derive(b'input'));self.assertEqual(self.lib.s3_pbkdf2(typ,b'pin',3,b'salt',4,17,out,80),1);self.assertEqual(out.raw,hashlib.pbkdf2_hmac(name,b'pin',b'salt',17,80))
    def test_aes_all_key_sizes_and_modes_cmac_gcm(self):
        for bits in (128,192,256):
            key=bytes(range(bits//8));iv=bytes(range(16));plain=bytes(range(48));tag=ctypes.create_string_buffer(16)
            for mode,kind in ((1,modes.ECB()),(2,modes.CBC(iv)),(3,modes.CTR(iv)),(4,legacy_modes.CFB(iv)),(5,legacy_modes.CFB8(iv)),(6,legacy_modes.OFB(iv))):
                with self.subTest(bits=bits,mode=mode):
                    out=ctypes.create_string_buffer(len(plain));back=ctypes.create_string_buffer(len(plain));expected=Cipher(algorithms.AES(key),kind).encryptor().update(plain);self.assertEqual(self.lib.s3_aes(mode,1,key,bits,iv,plain,len(plain),out),1);self.assertEqual(out.raw,expected);self.assertEqual(self.lib.s3_aes(mode,0,key,bits,iv,out,len(plain),back),1);self.assertEqual(back.raw,plain)
            for n in range(49):
                mac=cmac.CMAC(algorithms.AES(key));mac.update(plain[:n]);self.assertEqual(self.lib.s3_cmac(key,bits,plain,n,tag),1);self.assertEqual(tag.raw,mac.finalize())
            if bits!=192:
                out=ctypes.create_string_buffer(48);nonce=bytes(range(12));self.assertEqual(self.lib.s3_gcm(1,key,bits,nonce,12,b'aad',3,plain,48,out,tag),1);self.assertEqual(out.raw+tag.raw,AESGCM(key).encrypt(nonce,plain,b'aad'));bad=bytes([tag.raw[0]^1])+tag.raw[1:];self.assertEqual(self.lib.s3_gcm(0,key,bits,nonce,12,b'aad',3,out,48,out,bad),0);self.assertEqual(out.raw,bytes(48))
    def test_cmac_rejects_invalid_parameters_without_overwriting_guard(self):
        for bits,n in ((0,32),(129,32),(128,65536)):
            target=ctypes.create_string_buffer(b'G'*48,48);out=ctypes.byref(target,16);self.assertEqual(self.lib.s3_cmac(bytes(32),bits,bytes(32),n,out),0);self.assertEqual(target.raw,b'G'*16+bytes(16)+b'G'*16)
    def test_3des_and_x25519(self):
        key=bytes(range(24));iv=bytes(range(8));plain=bytes(range(32));out=ctypes.create_string_buffer(32);self.assertEqual(self.lib.s3_des3(1,key,iv,plain,32,out),1);self.assertEqual(out.raw,Cipher(TripleDES(key),modes.CBC(iv)).encryptor().update(plain));d=os.urandom(32);peer=x25519.X25519PrivateKey.generate();raw=peer.public_key().public_bytes_raw();self.assertEqual(self.lib.s3_x25519(d,raw,out),1);self.assertEqual(out.raw,x25519.X25519PrivateKey.from_private_bytes(d).exchange(peer.public_key()));self.assertEqual(self.lib.s3_x25519(d,bytes(32),out),0);self.assertEqual(out.raw,bytes(32))
    def test_rsa_2048_3072_4096_padding_and_fault_rejection(self):
        for bits in (1024,2048,3072,4096):
            with self.subTest(bits=bits):
                key=self.lib.model_rsa_new(bits);self.assertTrue(key)
                try:
                    values=ctypes.create_string_buffer(1032);self.assertEqual(self.lib.model_rsa_export(key,values),1);z=bits//8;peer=rsa.RSAPublicNumbers(int.from_bytes(values.raw[1024:1032],'big'),int.from_bytes(values.raw[:z],'big')).public_key();digest=hashlib.sha256(b'RSA service').digest();sig=ctypes.create_string_buffer(z);ciphertext=ctypes.create_string_buffer(z);plain=ctypes.create_string_buffer(64);length=ctypes.c_size_t()
                    raw_input=(42).to_bytes(z,'big');self.assertEqual(self.lib.s3_rsa_raw(key,1,raw_input,sig),1);self.assertEqual(pow(int.from_bytes(sig.raw,'big'),peer.public_numbers().e,peer.public_numbers().n),42)
                    for pss in (0,1):
                        self.assertEqual(self.lib.s3_rsa_signature(key,pss,9,digest,32,sig),1);peer.verify(sig.raw,digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32) if pss else padding.PKCS1v15(),utils.Prehashed(hashes.SHA256()));self.assertEqual(self.lib.s3_rsa_check(key,pss,9,digest,32,sig),1)
                    for oaep in (0,1):
                        pad=padding.OAEP(mgf=padding.MGF1(hashes.SHA256()),algorithm=hashes.SHA256(),label=b'label') if oaep else padding.PKCS1v15();enc=peer.encrypt(b'future OpenPGP',pad);self.assertEqual(self.lib.s3_rsa_decipher(key,oaep,9,b'label',5,enc,plain,64,ctypes.byref(length)),1);self.assertEqual(plain.raw[:length.value],b'future OpenPGP');self.assertEqual(self.lib.s3_rsa_encipher(key,oaep,9,b'label',5,b'future OpenPGP',14,ciphertext),1)
                    self.assertEqual(self.lib.s3_rsa_decipher(key,1,9,b'wrong',5,enc,plain,64,ctypes.byref(length)),0);self.assertEqual(length.value,0);self.assertEqual(plain.raw,bytes(64))
                finally:self.lib.model_rsa_free(key)
    def test_arkg_independent_client_and_tamper(self):
        from fido2.cose import ARKG_P256_PLACEHOLDER,ES256
        d=ctypes.create_string_buffer(64);seed=ctypes.create_string_buffer(128);self.assertEqual(self.lib.arkg_seed(bytes(range(64)),d,seed),1);self.assertEqual(d.raw[:32].hex(),'d959500a78ccf850ce46c80a8c5043c9a2e33844232b3829df37d05b3069f455');q=seed.raw;pk=ARKG_P256_PLACEHOLDER({1:-65537,3:-65700,-1:{1:2,3:-25,-1:1,-2:q[:32],-3:q[32:64]},-2:{1:2,3:-25,-1:1,-2:q[64:96],-3:q[96:]},-3:-9});ctx=b'ARKG-P256.test vectors';entropy=bytes(range(64,96));peer,args=pk.derive_public_key(entropy,ctx);scalar=ctypes.create_string_buffer(32);public=ctypes.create_string_buffer(64);handle=ctypes.create_string_buffer(81);self.assertEqual(self.lib.arkg_public(seed,entropy,ctx,len(ctx),public,handle),1);self.assertEqual(handle.raw,args[-1]);self.assertEqual(public.raw,peer[-2]+peer[-3]);self.assertEqual(self.lib.arkg_private(d,args[-1],ctx,len(ctx),scalar),1);self.assertEqual(self.lib.s3_ec_public(1,scalar,public),1);self.assertEqual(public.raw,peer[-2]+peer[-3]);bad=bytes([handle.raw[0]^1])+handle.raw[1:];self.assertEqual(self.lib.arkg_private(d,bad,ctx,len(ctx),scalar),0);self.assertEqual(scalar.raw,bytes(32))
    def test_modular_multiply(self):
        self.lib.s3_modmul.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p]
        for n in (4,32,48,66,128,256,384,512):
            modulus=(1<<(n*8-1))-19;a=modulus+7;b=modulus-13;out=ctypes.create_string_buffer(n);self.assertEqual(self.lib.s3_modmul(a.to_bytes(n,'big'),b.to_bytes(n,'big'),modulus.to_bytes(n,'big'),n,out),1);self.assertEqual(int.from_bytes(out.raw,'big'),a*b%modulus)
    def test_ds_parameter_encoding_and_rsa_emsa(self):
        import struct
        from ds import parameters
        key=rsa.generate_private_key(public_exponent=65537,key_size=2048);root=bytes(range(32));iv=bytes(range(16));blob=parameters(key,root,iv);self.assertEqual(len(blob),1604);self.assertEqual(blob[:20],struct.pack('<I',63)+iv);aes=hmac.digest(root,b'\xff'*32,'sha256');clear=Cipher(algorithms.AES(aes),modes.CBC(iv)).decryptor().update(blob[20:]);values=key.private_numbers();self.assertEqual(int.from_bytes(clear[:512],'little'),values.d);self.assertEqual(int.from_bytes(clear[512:1024],'little'),values.public_numbers.n);self.assertEqual(clear[1536:1568],hashlib.sha256(clear[:1536]+clear[1568:1576]+iv).digest());digest=hashlib.sha256(b'DS padding').digest()
        for pss in (0,1):
            encoded=ctypes.create_string_buffer(256);self.assertEqual(self.lib.s3_rsa_encode_sha256(2048,pss,digest,encoded),1);value=pow(int.from_bytes(encoded.raw,'big'),values.d,values.public_numbers.n).to_bytes(256,'big');key.public_key().verify(value,digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32) if pss else padding.PKCS1v15(),utils.Prehashed(hashes.SHA256()))

    def test_p384_seed_archive_mapping_and_ed25519_verify(self):
        import archive
        from cryptography.hazmat.primitives.asymmetric import ed25519
        seed=bytes(range(32));scalar=ctypes.create_string_buffer(48);self.assertEqual(self.lib.s3_p384_seed(seed,scalar),1);self.assertEqual(int.from_bytes(scalar.raw,'big'),archive.p384_key(seed).private_numbers().private_value);key=ed25519.Ed25519PrivateKey.from_private_bytes(seed);message=b'Ed25519 service';sig=key.sign(message);self.assertEqual(self.lib.s3_ed25519_verify(key.public_key().public_bytes_raw(),message,len(message),sig),1);bad=bytes([sig[0]^1])+sig[1:];self.assertEqual(self.lib.s3_ed25519_verify(key.public_key().public_bytes_raw(),message,len(message),bad),0)

    def test_arkg_empty_and_maximum_context_against_independent_client(self):
        from fido2.cose import ARKG_P256_PLACEHOLDER
        d=ctypes.create_string_buffer(64);seed=ctypes.create_string_buffer(128);self.assertEqual(self.lib.arkg_seed(bytes(range(64)),d,seed),1);q=seed.raw;peer=ARKG_P256_PLACEHOLDER({1:-65537,3:-65700,-1:{1:2,3:-25,-1:1,-2:q[:32],-3:q[32:64]},-2:{1:2,3:-25,-1:1,-2:q[64:96],-3:q[96:]},-3:-9});entropy=bytes(range(32));out=ctypes.create_string_buffer(64);ticket=ctypes.create_string_buffer(81);scalar=ctypes.create_string_buffer(32)
        for ctx in (b'',b'x',bytes(range(64))):
            public,args=peer.derive_public_key(entropy,ctx);self.assertEqual(self.lib.arkg_public(seed,entropy,ctx,len(ctx),out,ticket),1);self.assertEqual(out.raw,public[-2]+public[-3]);self.assertEqual(ticket.raw,args[-1]);self.assertEqual(self.lib.arkg_private(d,ticket,ctx,len(ctx),scalar),1);self.assertEqual(self.lib.s3_ec_public(1,scalar,out),1);self.assertEqual(out.raw,public[-2]+public[-3])
        self.assertEqual(self.lib.arkg_public(seed,entropy,bytes(65),65,out,ticket),0);self.assertEqual(out.raw,bytes(64));self.assertEqual(self.lib.arkg_private(d,ticket,bytes(65),65,scalar),0);self.assertEqual(scalar.raw,bytes(32))
