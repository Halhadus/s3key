#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,base64,ctypes,ctypes.util,getpass,hashlib,hmac,json,time
from pathlib import Path
AIDS={'openpgp':bytes.fromhex('d27600012401'),'piv':bytes.fromhex('a000000308000010000100'),'oath':bytes.fromhex('a0000005272101')}
def tlv(tag,value):
    n=len(value)
    if n>8192:raise ValueError('Object exceeds APDU capacity')
    return tag.to_bytes((tag.bit_length()+7)//8,'big')+(bytes([n]) if n<128 else bytes([0x81,n]) if n<256 else b'\x82'+n.to_bytes(2,'big'))+value
def parse(data):
    result=[]
    while data:
        if len(data)<2:raise ValueError('Truncated TLV')
        tag=data[0];at=1
        if tag&31==31:
            while True:
                if at>=len(data) or at>3:raise ValueError('Malformed TLV tag')
                b=data[at];at+=1;tag=tag<<8|b
                if not b&128:break
        if at>=len(data):raise ValueError('Missing TLV length')
        n=data[at];at+=1
        if n&128:
            k=n&127
            if not 1<=k<=2 or at+k>len(data):raise ValueError('Malformed TLV length')
            n=int.from_bytes(data[at:at+k],'big');at+=k
        if at+n>len(data):raise ValueError('Truncated TLV value')
        result.append((tag,data[at:at+n]));data=data[at+n:]
    return result
class CardError(RuntimeError):
    def __init__(self,status):self.status=status;super().__init__(f'Card status {status:04x}')
class Pcsc:
    def __init__(self,reader=None):
        path=ctypes.util.find_library('pcsclite')
        if not path:raise RuntimeError('libpcsclite is required; install and start PC/SC')
        self.lib=ctypes.CDLL(path);self.context=ctypes.c_long();self.handle=ctypes.c_long();self.protocol=ctypes.c_ulong();self.transaction=False
        ulong=ctypes.c_ulong;long=ctypes.c_long;pointer=ctypes.c_void_p
        for name,args in {'SCardEstablishContext':[ulong,pointer,pointer,ctypes.POINTER(long)],'SCardListReaders':[long,pointer,pointer,ctypes.POINTER(ulong)],'SCardConnect':[long,ctypes.c_char_p,ulong,ulong,ctypes.POINTER(long),ctypes.POINTER(ulong)],'SCardBeginTransaction':[long],'SCardEndTransaction':[long,ulong],'SCardDisconnect':[long,ulong],'SCardReleaseContext':[long],'SCardTransmit':[long,pointer,pointer,ulong,pointer,pointer,ctypes.POINTER(ulong)]}.items():
            f=getattr(self.lib,name);f.argtypes=args;f.restype=long
        self.check(self.lib.SCardEstablishContext(0,None,None,ctypes.byref(self.context)))
        try:
            names=self.readers();matches=[n for n in names if n==reader] if reader else [n for n in names if 'S3Key' in n]
            if len(matches)!=1:raise RuntimeError('Select one PC/SC reader with --reader: '+', '.join(names))
            self.check(self.lib.SCardConnect(self.context,matches[0].encode(),2,3,ctypes.byref(self.handle),ctypes.byref(self.protocol)));self.check(self.lib.SCardBeginTransaction(self.handle));self.transaction=True
        except BaseException:self.close();raise
    def check(self,status):
        if status:raise RuntimeError(f'PC/SC error 0x{status&0xffffffff:08x}')
    def readers(self):
        size=ctypes.c_ulong();self.check(self.lib.SCardListReaders(self.context,None,None,ctypes.byref(size)));out=ctypes.create_string_buffer(size.value);self.check(self.lib.SCardListReaders(self.context,None,out,ctypes.byref(size)));return [x.decode() for x in out.raw.split(b'\0') if x]
    def transmit(self,packet):
        class Request(ctypes.Structure):_fields_=[('protocol',ctypes.c_ulong),('length',ctypes.c_ulong)]
        request=Request(self.protocol.value,ctypes.sizeof(Request));out=ctypes.create_string_buffer(8300);size=ctypes.c_ulong(len(out));self.check(self.lib.SCardTransmit(self.handle,ctypes.byref(request),packet,len(packet),None,out,ctypes.byref(size)));return out.raw[:size.value]
    def close(self):
        error=None
        if self.handle.value:
            if self.transaction:
                status=self.lib.SCardEndTransaction(self.handle,0)
                if status:error=status
            status=self.lib.SCardDisconnect(self.handle,1)
            if status and error is None:error=status
            self.handle.value=0
        if self.context.value:
            status=self.lib.SCardReleaseContext(self.context)
            if status and error is None:error=status
            self.context.value=0
        if error is not None and sys.exc_info()[0] is None:self.check(error)
class Session:
    def __init__(self,connection,application):self.connection=connection;self.application=application;self.selected=self.command(0xa4,4,0,AIDS[application])
    def command(self,ins,p1=0,p2=0,data=b''):
        if len(data)>8192:raise ValueError('APDU data exceeds 8192 bytes')
        chunks=[data[i:i+240] for i in range(0,len(data),240)] or [b''];reply=b''
        for i,chunk in enumerate(chunks):
            packet=bytes([0x10 if i<len(chunks)-1 else 0,ins,p1,p2])+(bytes([len(chunk)])+chunk if chunk else b'')
            reply=self.connection.transmit(packet)
            if len(reply)<2:raise RuntimeError('Truncated APDU response')
            if i<len(chunks)-1 and reply!=b'\x90\0':raise CardError(int.from_bytes(reply[-2:],'big'))
        result=bytearray();rounds=0
        while True:
            if len(reply)<2:raise RuntimeError('Truncated APDU response')
            result+=reply[:-2];status=int.from_bytes(reply[-2:],'big')
            if len(result)>8192 or rounds>64:raise RuntimeError('APDU response exceeds capacity')
            if status>>8!=0x61:break
            rounds+=1;reply=self.connection.transmit(bytes([0,0xa5 if self.application=='oath' else 0xc0,0,0,status&255]))
        if status!=0x9000:raise CardError(status)
        return bytes(result)
    def oath_unlock(self,password):
        fields=dict(parse(self.selected))
        if 0x74 not in fields:return
        name={1:'sha1',2:'sha256',3:'sha512'}[fields[0x7b][0]];key=hashlib.pbkdf2_hmac('sha1',password.encode(),fields[0x71],1000,16);challenge=__import__('secrets').token_bytes(8);reply=self.command(0xa3,data=tlv(0x75,hmac.digest(key,fields[0x74],name))+tlv(0x74,challenge))
        if not hmac.compare_digest(dict(parse(reply))[0x75],hmac.digest(key,challenge,name)):raise RuntimeError('OATH authentication response mismatch')
    def piv_management(self,key,algorithm=None):
        from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
        from cryptography.hazmat.decrepit.ciphers.algorithms import TripleDES
        algorithm=algorithm or {16:8,24:3,32:12}[len(key)]
        if len(key)!={3:24,8:16,10:24,12:32}[algorithm]:raise ValueError("Management key length does not match the algorithm")
        cipher=Cipher(TripleDES(key) if algorithm==3 else algorithms.AES(key),modes.ECB());witness=dict(parse(dict(parse(self.command(0x87,algorithm,0x9b,tlv(0x7c,tlv(0x80,b'')))))[0x7c]))[0x80];plain=cipher.decryptor().update(witness);challenge=__import__('secrets').token_bytes(len(witness));reply=self.command(0x87,algorithm,0x9b,tlv(0x7c,tlv(0x80,plain)+tlv(0x81,challenge)))
        if not hmac.compare_digest(dict(parse(dict(parse(reply))[0x7c]))[0x82],cipher.encryptor().update(challenge)):raise RuntimeError('PIV authentication response mismatch')
def main(argv=None,ask=None,emit=print):
    ask=ask or getpass.getpass
    parser=argparse.ArgumentParser();parser.add_argument('application',choices=AIDS);parser.add_argument('--reader');sub=parser.add_subparsers(dest='command',required=True);sub.add_parser('info');raw=sub.add_parser('apdu');raw.add_argument('header');raw.add_argument('--input',type=Path);raw.add_argument('--output',type=Path)
    for action in ('list','reset','password'):sub.add_parser(action)
    for action in ('delete','calculate'):
        p=sub.add_parser(action);p.add_argument('name')
    add=sub.add_parser('add');add.add_argument('name');add.add_argument('--type',choices=['totp','hotp'],default='totp');add.add_argument('--algorithm',choices=['sha1','sha256','sha512'],default='sha1');add.add_argument('--digits',choices=[6,7,8],type=int,default=6);add.add_argument('--counter',type=int,default=0);add.add_argument('--touch',action='store_true')
    gen=sub.add_parser('generate');gen.add_argument('slot',type=lambda n:int(n,16));gen.add_argument('--algorithm',choices=['rsa1024','rsa2048','rsa3072','rsa4096','p256','p384','ed25519','x25519'],default='p256');gen.add_argument('--pin-policy',choices=['never','once','always'],default='once');gen.add_argument('--touch',action='store_true');gen.add_argument('--output',type=Path,required=True);gen.add_argument('--management-algorithm',choices=['3des','aes128','aes192','aes256'])
    ds=sub.add_parser('import-ds');ds.add_argument('slot',type=lambda n:int(n,16));ds.add_argument('input',type=Path);ds.add_argument('--pin-policy',choices=['never','once','always'],default='once');ds.add_argument('--touch',action='store_true');ds.add_argument('--management-algorithm',choices=['3des','aes128','aes192','aes256'])
    args=parser.parse_args(argv);connection=Pcsc(args.reader)
    try:
        session=Session(connection,args.application)
        if args.application=='oath' and 0x74 in dict(parse(session.selected)) and args.command!='reset':session.oath_unlock(ask('OATH password: '))
        if args.command=='apdu':
            header=bytes.fromhex(args.header)
            if len(header)!=4 or header[0]:raise ValueError('Use a four-byte CLA=00 APDU header')
            data=args.input.read_bytes() if args.input else b'';reply=session.command(*header[1:],data=data)
            if args.output:args.output.write_bytes(reply)
            else:emit(reply.hex())
        elif args.command=='import-ds':
            fields=parse(args.input.read_bytes());values=dict(fields)
            if len(values)!=len(fields) or set(values)!={0x90,0x91,0x92} or len(values[0x90])!=1604 or len(values[0x91]) not in (128,256,384,512) or not 1<=len(values[0x92])<=4:raise ValueError('Invalid DS identity')
            if args.application=='piv':
                key=bytes.fromhex(ask('Management key, hex (empty for factory default): ') or '0102030405060708'*3);session.piv_management(key,{'3des':3,'aes128':8,'aes192':10,'aes256':12}.get(args.management_algorithm));session.command(0xf3,0,args.slot,args.input.read_bytes()+tlv(0xaa,bytes([{'never':1,'once':2,'always':3}[args.pin_policy]]))+tlv(0xab,bytes([2 if args.touch else 1])))
            elif args.application=='openpgp':
                if args.slot not in (1,2,3,4) or len(values[0x91])==128:raise ValueError('OpenPGP DS requires slot 1–4 and RSA-2048/3072/4096')
                session.command(0x20,0,0x83,ask('Admin PIN: ').encode());session.command(0xf3,args.slot,0,args.input.read_bytes()+(tlv(0xab,b'\x01') if args.touch else b''))
            else:raise ValueError('DS identities are available for OpenPGP and PIV')
        elif args.application=='openpgp' and args.command=='info':
            emit(json.dumps({'aid':session.command(0xca,0,0x4f).hex(),'pin_status':session.command(0xca,0,0xc4).hex(),'fingerprints':session.command(0xca,0,0xc5).hex()},indent=2))
        elif args.application=='piv':
            if args.command=='info':emit(json.dumps({'version':list(session.command(0xfd)),'serial':int.from_bytes(session.command(0xf8),'big')},indent=2))
            elif args.command=='generate':
                key=bytes.fromhex(ask('Management key, hex (empty for factory default): ') or '0102030405060708'*3);session.piv_management(key,{'3des':3,'aes128':8,'aes192':10,'aes256':12}.get(args.management_algorithm));algorithm={'rsa1024':6,'rsa2048':7,'rsa3072':5,'rsa4096':0x16,'p256':0x11,'p384':0x14,'ed25519':0xe0,'x25519':0xe1}[args.algorithm];public=session.command(0x47,0,args.slot,tlv(0xac,tlv(0x80,bytes([algorithm]))+tlv(0xaa,bytes([{'never':1,'once':2,'always':3}[args.pin_policy]]))+tlv(0xab,bytes([2 if args.touch else 1]))));fields=dict(parse(dict(parse(public))[0x7f49]));from cryptography.hazmat.primitives.asymmetric import rsa,ec,ed25519,x25519
                from cryptography.hazmat.primitives import serialization
                if 0x81 in fields:key=rsa.RSAPublicNumbers(int.from_bytes(fields[0x82],'big'),int.from_bytes(fields[0x81],'big')).public_key()
                elif args.algorithm in ('p256','p384'):key=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1() if args.algorithm=='p256' else ec.SECP384R1(),fields[0x86])
                else:key=(ed25519.Ed25519PublicKey if args.algorithm=='ed25519' else x25519.X25519PublicKey).from_public_bytes(fields[0x86])
                args.output.write_bytes(key.public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo))
            else:parser.error('This command is unavailable for PIV')
        elif args.application=='oath':
            if args.command=='info':emit(json.dumps({'id':dict(parse(session.selected))[0x71].hex(),'version':list(dict(parse(session.selected))[0x79])},indent=2))
            elif args.command=='list':
                for tag,value in parse(session.command(0xa1)):emit(('HOTP' if value[0]&0xf0==0x10 else 'TOTP')+' '+value[1:].decode())
            elif args.command=='add':
                if not 0<=args.counter<=0xffffffff:raise ValueError('Counter must fit uint32')
                secret=ask('Base32 secret: ').replace(' ','').upper();secret=base64.b32decode(secret+'='*(-len(secret)%8));algorithm={'sha1':1,'sha256':2,'sha512':3}[args.algorithm];data=tlv(0x71,args.name.encode())+tlv(0x73,bytes([(0x10 if args.type=='hotp' else 0x20)|algorithm,args.digits])+secret)
                if args.touch:data+=b'\x78\x02'
                if args.type=='hotp':data+=tlv(0x7a,args.counter.to_bytes(4,'big'))
                session.command(1,data=data)
            elif args.command=='delete':session.command(2,data=tlv(0x71,args.name.encode()))
            elif args.command=='calculate':
                reply=dict(parse(session.command(0xa2,0,1,tlv(0x71,args.name.encode())+tlv(0x74,(int(time.time())//30).to_bytes(8,'big')))))[0x76];emit(str(int.from_bytes(reply[1:],'big')%10**reply[0]).zfill(reply[0]))
            elif args.command=='password':
                password=ask('New OATH password (empty removes it): ')
                if password!=ask('Repeat new password: '):raise ValueError('Passwords do not match')
                if password:
                    key=hashlib.pbkdf2_hmac('sha1',password.encode(),dict(parse(session.selected))[0x71],1000,16);challenge=__import__('secrets').token_bytes(8);session.command(3,data=tlv(0x73,b'\x01'+key)+tlv(0x74,challenge)+tlv(0x75,hmac.digest(key,challenge,'sha1')))
                else:session.command(3,data=b'\x73\0')
            elif args.command=='reset':session.command(4,0xde,0xad)
            else:parser.error('This command is unavailable for OATH')
        else:parser.error('This command is unavailable for OpenPGP')
    finally:connection.close()
if __name__=='__main__':main()
