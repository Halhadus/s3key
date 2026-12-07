# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,os,unittest
import cbor2
from cryptography import x509
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec,utils
from fido2.cose import CoseKey
from fido2.webauthn import AuthenticatorData
from build_host import build
import support as t
class PreviewSignTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):t.LIB=self.lib;self.lib.host_init();self.lib.host_presence(1)
    def register(self,alg=-7,flags=1):
        request={1:bytes(32),2:{'id':'sign.invalid'},3:{'id':os.urandom(8)},4:[{'alg':alg,'type':'public-key'}],6:{'previewSign':{3:[-65539],4:flags}}};r=t.decoded(t.ctap(1,request));ad=AuthenticatorData(r[2]);ad.credential_data.public_key.verify(r[2]+bytes(32),r[3]['sig']);obj=cbor2.loads(r[6]['previewSign'][7]);generated=AuthenticatorData(obj[2]);cert=x509.load_der_x509_certificate(obj[3]['x5c'][0]);cert.public_key().verify(obj[3]['sig'],obj[2]+bytes(32),ec.ECDSA(hashes.SHA256()));self.assertEqual(ad.extensions['previewSign'],{3:-65539});self.assertEqual(generated.extensions['previewSign'],{4:flags});return ad.credential_data,generated.credential_data
    def sign(self,cid,handle,args,digest,up=True,token=None):
        req={1:'sign.invalid',2:bytes(32),3:[{'type':'public-key','id':cid}],4:{'previewSign':{2:handle,6:digest,7:cbor2.dumps(args,canonical=True)}},5:{'up':up}}
        if token:
            import hmac
            req.update({6:hmac.digest(token,bytes(32),'sha256')[:16],7:1})
        return t.ctap(2,req)
    def test_arkg_raw_digest_signing_and_credential_binding(self):
        for alg in (-7,-8,-35):
            with self.subTest(algorithm=alg):
                credential,key=self.register(alg);pk=CoseKey.parse(key.public_key);derived,args=pk.derive_public_key(bytes(range(32)),b'purpose');digest=hashlib.sha256(b'document').digest();r=t.decoded(self.sign(credential.credential_id,key.credential_id,args,digest));ad=AuthenticatorData(r[2]);credential.public_key.verify(r[2]+bytes(32),r[3]);raw=ad.extensions['previewSign'][6];q=ec.EllipticCurvePublicNumbers(int.from_bytes(derived[-2],'big'),int.from_bytes(derived[-3],'big'),ec.SECP256R1()).public_key();q.verify(utils.encode_dss_signature(int.from_bytes(raw[:32],'big'),int.from_bytes(raw[32:],'big')),digest,ec.ECDSA(utils.Prehashed(hashes.SHA256())));other,_=self.register();self.assertEqual(self.sign(other.credential_id,key.credential_id,args,digest),b'\x22');bad=dict(args);bad[-1]=bytes([args[-1][0]^1])+args[-1][1:];self.assertEqual(self.sign(credential.credential_id,key.credential_id,bad,digest),b'\x22');self.assertEqual(self.sign(credential.credential_id,key.credential_id,args,digest,up=False),b'\x3b')
    def test_uv_policy_rejection_and_pin_authorization(self):
        credential,key=self.register(flags=5);_,args=CoseKey.parse(key.public_key).derive_public_key(os.urandom(32),b'uv');digest=bytes(32);self.assertEqual(self.sign(credential.credential_id,key.credential_id,args,digest),b'\x36');t.set_pin();token=t.pin_token();t.decoded(self.sign(credential.credential_id,key.credential_id,args,digest,token=token))
    def test_es384_nonresident_and_resident_keys_survive_restart(self):
        for resident in (False,True):
            r=t.decoded(t.ctap(1,{1:bytes(32),2:{'id':'p384.invalid'},3:{'id':bytes([resident])},4:[{'alg':-35,'type':'public-key'}],7:{'rk':resident}}));ad=AuthenticatorData(r[2]);key=ad.credential_data;key.public_key.verify(r[2]+bytes(32),r[3]['sig']);self.assertEqual(key.public_key[3],-35);self.lib.host_reboot();self.lib.host_presence(1);r=t.decoded(t.ctap(2,{1:'p384.invalid',2:bytes(32),3:[{'type':'public-key','id':key.credential_id}]}));key.public_key.verify(r[2]+bytes(32),r[3]);self.assertEqual(t.ctap(2,{1:'wrong.invalid',2:bytes(32),3:[{'type':'public-key','id':key.credential_id}]}),b'\x2e')
