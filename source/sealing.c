/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "device_roots.h"
int storage_auth_key(uint8_t out[32]) { static const char label[]="S3Key-journal-auth-v3";int ok=s3_root_hmac(S3_HMAC0,label,sizeof(label)-1,out);if(!ok) wipe(out,32);return ok; }
int device_secret_seal(int enc,const uint8_t nonce[16],const uint8_t input[32],uint8_t output[32],uint8_t tag[16]) {
    uint8_t key[32];int ok=s3_root_hmac(S3_HMAC0,"S3Key-storage-root-v1",21,key) && ccm_bytes(enc,key,nonce,12,"S3Key-store-v2",14,input,32,output,tag);wipe(key,32);if(!ok) wipe(output,32);return ok;
}

int application_secret_seal(int enc,const uint8_t nonce[16],const uint8_t input[32],uint8_t output[32],uint8_t tag[16]) { uint8_t key[32];int ok=s3_root_hmac(S3_HMAC0,"S3Key-application-root-v1",25,key) && ccm_bytes(enc,key,nonce,12,"S3Key-objects-v1",16,input,32,output,tag);wipe(key,32);if(!ok) wipe(output,32);return ok; }

int vault_secret_seal(int enc,const uint8_t nonce[16],const uint8_t input[32],uint8_t output[32],uint8_t tag[16]) { uint8_t key[32];int ok=s3_root_hmac(S3_HMAC0,"S3Key-vault-root",15,key) && ccm_bytes(enc,key,nonce,12,"S3Key-vault-bank",15,input,32,output,tag);wipe(key,32);if(!ok) wipe(output,32);return ok; }
