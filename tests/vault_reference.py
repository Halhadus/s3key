# SPDX-License-Identifier: GPL-3.0-or-later
import base64,hashlib,hmac,json,secrets,struct,time,uuid
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey,X25519PublicKey
from cryptography.hazmat.primitives import serialization
from card import parse
ROUNDS=600000
MAGIC=b'S3Key Vault\x01'
def b64(value):return base64.b64encode(value).decode('ascii')
def unb64(value):return base64.b64decode(value,validate=True)
def stretch(password,salt):
    if not isinstance(password,str) or len(password)<12 or len(password.encode())>1024:raise ValueError('Use a master password of at least 12 characters and at most 1024 bytes')
    root=hashlib.pbkdf2_hmac('sha256',password.encode(),salt,ROUNDS,32)
    return hmac.digest(root,b'S3Key vault auth','sha256'),hmac.digest(root,b'S3Key vault wrap','sha256')
def make_config(password):
    salt=secrets.token_bytes(16);auth,_=stretch(password,salt)
    return salt+struct.pack('<I',ROUNDS)+auth,salt
class Vault:
    def __init__(self,session):self.session=session;self.key=None;self.seq=1;self.info=parse_info(session.selected)
    def exchange(self):
        private=X25519PrivateKey.generate();peer=private.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw);shared=private.exchange(X25519PublicKey.from_public_bytes(self.info['public']));context=self.info['challenge']+self.info['public']+peer+struct.pack('>I',self.session.cid)
        return peer,hmac.digest(hmac.digest(context,shared,'sha256'),b'S3Key vault transport\x01','sha256')
    def configure(self,config):
        peer,key=self.exchange();self.info=parse_info(self.session.command(0x10,data=peer+seal_transport(key,b'setup',config)))
    def authenticate(self,credential,password=False):
        peer,key=self.exchange();proof=credential if password else hmac.digest(credential,b'resume'+key,'sha256');reply=self.session.command(0x11 if password else 0x12,data=peer+seal_transport(key,b'unlock' if password else b'resume',proof))
        if password:
            if len(reply)!=92:raise ValueError('Invalid vault authentication response')
            result=open_transport(hmac.digest(key,b'keys','sha256'),b'keys',reply)
        else:
            if not hmac.compare_digest(reply,hmac.digest(credential,b'resumed'+key,'sha256')):raise ValueError('Invalid vault authentication response')
            result=b''
        self.key=hmac.digest(key,b'session','sha256') if password else hmac.digest(credential,b'session'+key,'sha256');self.seq=1;return result
    def change_config(self,data):return open_transport(hmac.digest(self.key,b'token','sha256'),b'token',self.command(0x23,data=data))
    def command(self,ins,slot=0,data=b''):
        if self.key is None:raise ValueError('Unlock the vault first')
        if ins==0x23:data=seal_transport(hmac.digest(self.key,b'change','sha256'),b'change',data)
        counter=struct.pack('<I',self.seq);message=bytes([ins,slot])+counter+data;tag=hmac.digest(self.key,message,'sha256');reply=self.session.command(ins,slot,data=counter+data+tag);self.seq+=1
        if len(reply)<34 or not hmac.compare_digest(reply[-32:],hmac.digest(self.key,b'R'+counter+reply[:-32],'sha256')):raise ValueError('Invalid vault response')
        status=int.from_bytes(reply[:2],'big')
        if status!=0x9000:raise ValueError({0x6a84:'Vault storage is full',0x6a88:'Entry not found',0x6985:'Confirmation was not completed'}.get(status,f'Vault status {status:04x}'))
        return reply[2:-32]
def seal_transport(key,aad,data):
    nonce=secrets.token_bytes(12);return nonce+AESGCM(key).encrypt(nonce,data,aad)
def open_transport(key,aad,data):return AESGCM(key).decrypt(data[:12],data[12:],aad)
def parse_info(data):
    if len(data)!=126:raise ValueError('Invalid vault information')
    return dict(configured=bool(data[0]),retries=data[1],slots=int.from_bytes(data[2:4],'big'),record_max=int.from_bytes(data[4:6],'big'),free_bytes=int.from_bytes(data[6:10],'little'),bitmap=data[10:42],salt=data[42:58],rounds=int.from_bytes(data[58:62],'little'),public=data[62:94],challenge=data[94:126])
class VaultState:
    def __init__(self,transport):self.transport=transport;self.lock()
    def lock(self):self.auth=self.dek=self.salt=self.revision=None;self.deadline=0;self.entries={}
    def unlocked(self):
        if self.dek is not None and time.monotonic()>=self.deadline:self.lock()
        return self.dek is not None
    def unlock(self,password,create=False):
        self.lock()
        with self.transport.vault() as session:
            channel=Vault(session)
            if create:
                if channel.info['configured']:raise ValueError('Vault is already configured')
                config,salt=make_config(password);channel.configure(config)
            elif not channel.info['configured']:raise ValueError('Create a vault first')
            if channel.info['rounds']!=ROUNDS:raise ValueError('Invalid vault KDF parameters')
            salt=channel.info['salt'];auth,_=stretch(password,salt);keys=channel.authenticate(auth,password=True);dek,auth=keys[:32],keys[32:]
            revision=channel.command(0x26);entries={}
            for slot in range(channel.info['slots']):
                if channel.info['bitmap'][slot//8]&(1<<(slot%8)):
                    data=channel.command(0x25,slot);key=hmac.digest(dek,b'S3Key vault metadata','sha256');row=json.loads(AESGCM(key).decrypt(data[:12],data[12:],b'S3Key vault metadata'+struct.pack('<I',slot)));validate_entry(row);entries[slot]=row
            self.dek=dek;self.auth=auth;self.salt=salt;self.revision=revision;self.entries=entries;self.deadline=time.monotonic()+300
        return self.summary()
    def require(self):
        if not self.unlocked():raise ValueError('Unlock the vault first')
        self.deadline=time.monotonic()+300
    def channel(self,session):
        self.require();channel=Vault(session)
        if channel.info['salt']!=self.salt:self.lock();raise ValueError('The connected vault changed; unlock it again')
        channel.authenticate(self.auth)
        if channel.command(0x26)!=self.revision:self.lock();raise ValueError('Vault records changed; unlock the vault again')
        return channel
    def summary(self):
        if not self.unlocked():return {'unlocked':False}
        return {'unlocked':True,'entries':[dict(slot=slot,**{k:v for k,v in row.items() if k!='password'}) for slot,row in self.entries.items()]}
    def save(self,row,slot=None):
        self.require();row=dict(row);row.setdefault('id',str(uuid.uuid4()));validate_entry(row)
        if slot is None:slot=next((n for n in range(256) if n not in self.entries),None)
        if type(slot) is not int or not 0<=slot<256:raise ValueError('Vault has no free entry slots')
        if any(n!=slot and value['id']==row['id'] for n,value in self.entries.items()):raise ValueError('Duplicate entry identifier')
        if row['type']=='login' and row.get('folder') and not any(r['type']=='folder' and r['id']==row['folder'] for r in self.entries.values()):raise ValueError('Folder not found')
        meta={k:v for k,v in row.items() if k not in ('password','notes')};aad=struct.pack('<I',slot)
        def seal(section,plain,extra=b''):
            nonce=secrets.token_bytes(12);key=hmac.digest(self.dek,b'S3Key vault '+section,'sha256');return nonce+AESGCM(key).encrypt(nonce,plain,b'S3Key vault '+section+aad+extra)
        encrypted_meta=seal(b'metadata',json.dumps(meta,separators=(',',':')).encode())
        if slot in self.entries and 'password' not in row and 'notes' not in row:
            with self.transport.vault() as session:old=self.channel(session).command(0x20,slot)
            encrypted_secret=old[2+int.from_bytes(old[:2],'big'):]
        else:
            old=self.reveal(slot) if slot in self.entries else {}
            secret={k:row.get(k,old.get(k,'')) for k in ('password','notes')};encrypted_secret=seal(b'secret',json.dumps(secret,separators=(',',':')).encode(),row['id'].encode())
        data=len(encrypted_meta).to_bytes(2,'big')+encrypted_meta+encrypted_secret
        if len(data)>2048:raise ValueError('Entry exceeds the device record size')
        with self.transport.vault() as session:
            channel=self.channel(session);channel.command(0x21,slot,data);self.revision=channel.command(0x26)
        self.entries[slot]=meta;return self.summary()
    def delete(self,slot):
        self.require()
        if type(slot) is not int or slot not in self.entries:raise ValueError('Entry not found')
        row=self.entries[slot]
        if row['type']=='folder' and any(r.get('folder')==row['id'] for r in self.entries.values()):raise ValueError('Move entries out of this folder before deleting it')
        with self.transport.vault() as session:
            channel=self.channel(session);channel.command(0x22,slot);self.revision=channel.command(0x26)
        del self.entries[slot];return self.summary()
    def reveal(self,slot):
        self.require();row=dict(self.entries[int(slot)])
        with self.transport.vault() as session:data=self.channel(session).command(0x20,slot)
        size=int.from_bytes(data[:2],'big');secret=data[2+size:];key=hmac.digest(self.dek,b'S3Key vault secret','sha256');row.update(json.loads(AESGCM(key).decrypt(secret[:12],secret[12:],b'S3Key vault secret'+struct.pack('<I',slot)+row['id'].encode())));return row
    def change_password(self,password):
        self.require();config,salt=make_config(password)
        with self.transport.vault() as session:
            channel=self.channel(session);auth=channel.change_config(config+self.dek);self.revision=channel.command(0x26)
        self.auth,self.salt=auth,salt;return self.summary()
    def export(self,password,oath_password=''):
        self.require();rows=[{k:v for k,v in row.items() if k!='passkeys'} for row in (self.reveal(slot) for slot in self.entries)]
        with self.transport.card('oath') as s:
            s.oath_unlock(oath_password);accounts=[v for page in range(2) for t,v in parse(s.command(6,data=bytes([page]))) if t==0x71]
        references={oath_reference(v) for v in accounts if v[2]&0xf0==0x20}
        if any(r.get('oath') and r['oath'] not in references for r in rows):raise ValueError('Missing linked TOTP account')
        plain=json.dumps({'entries':rows,'oath':[b64(v) for v in accounts]},separators=(',',':')).encode();salt=secrets.token_bytes(16);_,key=stretch(password,salt);nonce=secrets.token_bytes(12);return MAGIC+salt+nonce+AESGCM(key).encrypt(nonce,plain,MAGIC+salt)
    def import_data(self,data,password,oath_password=''):
        self.require()
        if not isinstance(data,bytes) or not data.startswith(MAGIC) or not len(MAGIC)+44<=len(data)<=1024*1024:raise ValueError('Invalid vault backup')
        at=len(MAGIC);salt=data[at:at+16];nonce=data[at+16:at+28];_,key=stretch(password,salt);archive=json.loads(AESGCM(key).decrypt(nonce,data[at+28:],MAGIC+salt))
        if not isinstance(archive,dict) or set(archive)!={'entries','oath'} or not isinstance(archive['entries'],list) or not isinstance(archive['oath'],list):raise ValueError('Invalid vault backup')
        rows=archive['entries'];accounts=[unb64(v) for v in archive['oath']];references={oath_reference(v) for v in accounts};totp={oath_reference(v) for v in accounts if v[2]&0xf0==0x20}
        if len(accounts)>64 or len(references)!=len(accounts):raise ValueError('Invalid OATH accounts')
        if len(rows)>256-len(self.entries):raise ValueError('Not enough free entry slots')
        ids={};folders=set();validated=[]
        for row in rows:
            validate_entry(row)
            if 'passkeys' in row or row.get('oath') and row['oath'] not in totp:raise ValueError('Invalid backup reference')
            if row['id'] in ids:raise ValueError('Duplicate backup entry')
            ids[row['id']]=str(uuid.uuid4())
            if row['type']=='folder':folders.add(row['id'])
        for original in rows:
            row=dict(original);old=row['id'];row['id']=ids[old]
            if row.get('folder'):
                if row['folder'] not in folders:raise ValueError('Backup references a missing folder')
                row['folder']=ids[row['folder']]
            if len(json.dumps({k:v for k,v in row.items() if k not in ('password','notes')},ensure_ascii=False,separators=(',',':')).encode())+len(json.dumps({'password':row.get('password',''),'notes':row.get('notes','')},ensure_ascii=False,separators=(',',':')).encode())+58>2048:raise ValueError('Backup entry exceeds the device record size')
            validated.append(row)
        if accounts:
            with self.transport.card('oath') as s:
                s.oath_unlock(oath_password);existing=[b64(v[1:]) for t,v in parse(s.command(0xa1))]
                if len(existing)+len(accounts)>64 or references.intersection(existing):raise ValueError('OATH backup account conflict or insufficient capacity')
                for v in accounts:s.command(7,data=v)
        validated.sort(key=lambda r:r['type']!='folder');slots=[n for n in range(256) if n not in self.entries]
        for slot,row in zip(slots,validated):self.save(row,slot)
        return self.summary()
def oath_reference(v):
    if len(v)<23 or not 1<=v[0]<=64 or not 1<=v[1]<=128 or len(v)!=21+v[0]+v[1] or v[2]&0xf0 not in (0x10,0x20) or v[2]&15 not in (1,2,3) or not 6<=v[3]<=8 or v[4]&~3:raise ValueError('Invalid OATH backup record')
    name=v[21:21+v[0]];name.decode('utf8');return b64(name)
def validate_entry(row):
    if not isinstance(row,dict) or set(row)-{'id','type','name','username','password','uris','notes','folder','passkeys','oath'}:raise ValueError('Invalid vault entry')
    if row.get('type') not in ('folder','login'):raise ValueError('Invalid entry type')
    uuid.UUID(row.get('id',''))
    for key,limit in [('name',128),('username',256),('password',512),('notes',256),('folder',36)]:
        value=row.get(key,'')
        if not isinstance(value,str) or len(value.encode())>limit:raise ValueError('Invalid '+key)
    if not row.get('name'):raise ValueError('An entry name is required')
    if row.get('passkeys') and (not isinstance(row['passkeys'],list) or len(row['passkeys'])>8 or any(not isinstance(i,str) or len(i)!=64 or any(c not in '0123456789abcdef' for c in i) for i in row['passkeys'])):raise ValueError('Invalid passkey references')
    if row.get('oath') and (not isinstance(row['oath'],str) or len(unb64(row['oath']))>64):raise ValueError('Invalid OATH reference')
    if row['type']=='folder' and any(row.get(k) for k in ('username','password','uris','folder','passkeys','oath')):raise ValueError('Folders cannot contain login fields')
