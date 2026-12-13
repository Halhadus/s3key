# SPDX-License-Identifier: GPL-3.0-or-later
import os,subprocess,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec,rsa
from config import WORKSPACE,workspace_init
import key_store,keys,signing,update
PASSWORD=b'test-private-key-passphrase'
class KeyStoreTests(unittest.TestCase):
    def temporary(self):return tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp')
    def test_encrypted_private_key_roundtrip_and_public_identity(self):
        with self.temporary() as directory:
            path=Path(directory)/'owner.pem';key=ec.generate_private_key(ec.SECP256R1());key_store.create_private(path,key,PASSWORD)
            self.assertTrue(path.read_bytes().startswith(b'-----BEGIN ENCRYPTED PRIVATE KEY-----\n'));self.assertEqual(path.stat().st_mode&0o777,0o600)
            with patch('key_store.getpass.getpass',return_value=PASSWORD.decode()):loaded=key_store.load_private(path)
            self.assertEqual(key.public_key().public_numbers(),loaded.public_key().public_numbers())
            with self.assertRaises(FileExistsError):key_store.create_private(path,key,PASSWORD)
    def test_plaintext_wrong_passphrase_and_public_permissions_are_rejected(self):
        with self.temporary() as directory:
            path=Path(directory)/'key.pem';key=ec.generate_private_key(ec.SECP256R1());path.write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()));path.chmod(0o600)
            with patch('key_store.getpass.getpass') as prompt:
                with self.assertRaisesRegex(ValueError,'Encrypted PKCS'):key_store.load_private(path)
                prompt.assert_not_called()
            path.unlink();key_store.create_private(path,key,PASSWORD)
            with patch('key_store.getpass.getpass',return_value='wrong passphrase'):
                with self.assertRaises(ValueError):key_store.load_private(path)
            path.chmod(0o644)
            with self.assertRaisesRegex(ValueError,'0600'):key_store.load_private(path)
    def test_generation_confirms_passphrase_and_preserves_existing_keys(self):
        with self.temporary() as directory:
            root=Path(directory);(root/'keys').mkdir()
            with patch.object(keys,'WORKSPACE',root),patch.object(keys,'workspace_init'),patch('key_store.getpass.getpass',side_effect=[PASSWORD.decode()]*2):keys.main()
            before={p.name:p.read_bytes() for p in (root/'keys').iterdir()};self.assertEqual(len(before),3)
            with patch.object(keys,'WORKSPACE',root),patch.object(keys,'workspace_init'),patch('key_store.getpass.getpass',return_value=PASSWORD.decode()):keys.main()
            self.assertEqual(before,{p.name:p.read_bytes() for p in (root/'keys').iterdir()})
    def test_new_passphrase_must_be_long_and_confirmed(self):
        for values in (['short'],[PASSWORD.decode(),'different passphrase']):
            with patch('key_store.getpass.getpass',side_effect=values),self.assertRaises(ValueError):key_store.new_passphrase()
    def test_update_bundle_uses_encrypted_owner_key(self):
        with self.temporary() as directory:
            root=Path(directory);key=ec.generate_private_key(ec.SECP256R1());private=root/'owner.pem';key_store.create_private(private,key,PASSWORD);image=root/'image.bin';data=bytearray(8192);data[:4]=bytes.fromhex('e902022f');data[12]=9;data[32:36]=bytes.fromhex('3254cdab');data[48:53]=b'1.0.1';data[80:85]=b's3key';image.write_bytes(data);output=root/'update.bin'
            with patch('sys.argv',['update.py',str(image),'--key',str(private),'--version','1.0.1','--output',str(output)]),patch('key_store.getpass.getpass',return_value=PASSWORD.decode()):update.main()
            self.assertEqual(update.validate(output.read_bytes(),key.public_key()),output.read_bytes())
    def test_update_descriptor_mismatch_is_rejected_before_passphrase(self):
        with self.temporary() as directory:
            root=Path(directory);private=root/'owner.pem';key_store.create_private(private,ec.generate_private_key(ec.SECP256R1()),PASSWORD);image=root/'image.bin';image.write_bytes(bytes(8192));output=root/'update.bin'
            data=bytearray(8192);data[:4]=bytes.fromhex('e902022f');data[12]=9;data[32:36]=bytes.fromhex('3254cdab');data[48:53]=b'1.0.1';data[80:85]=b's3key';image.write_bytes(data)
            with patch('sys.argv',['update.py',str(image),'--key',str(private),'--version','2.0.0','--output',str(output)]),patch('key_store.getpass.getpass') as prompt,self.assertRaisesRegex(ValueError,'descriptor'):update.main()
            prompt.assert_not_called();self.assertFalse(output.exists())
    def test_external_signing_receives_only_public_keys_and_signatures(self):
        from toolchain import host_tool
        try:tool=host_tool('espsecure.py')
        except RuntimeError as error:self.skipTest(str(error))
        with self.temporary() as directory:
            root=Path(directory);signers=[rsa.generate_private_key(public_exponent=65537,key_size=3072) for _ in range(2)];paths=[]
            for index,key in enumerate(signers):
                path=root/('signer-'+str(index)+'.pem');key_store.create_private(path,key,PASSWORD);paths.append(path)
            image=root/'image.bin';image.write_bytes(b'\xe9'+bytes(8191));run=subprocess.run
            def checked(args,**kwargs):
                self.assertNotIn('--keyfile',args);self.assertIn('--pub-key',args);self.assertIn('--signature',args)
                for name in args[1:]:
                    path=Path(name)
                    if path.is_file():self.assertNotIn(b'-----BEGIN PRIVATE KEY-----',path.read_bytes())
                return run(args,**kwargs)
            with patch('key_store.getpass.getpass',return_value=PASSWORD.decode()),patch.object(signing.subprocess,'run',side_effect=checked):signing.sign_images([image],paths,tool)
            signed=image.read_bytes()
            for key in signers:self.assertEqual(len(signing.verify_rsa_signature(signed,key)),64)
            with patch('key_store.getpass.getpass',return_value=PASSWORD.decode()),patch.object(signing.subprocess,'run') as call:signing.sign_images([image],paths,tool);call.assert_not_called()
            self.assertEqual(image.read_bytes(),signed)
if __name__=='__main__':workspace_init();unittest.main()
