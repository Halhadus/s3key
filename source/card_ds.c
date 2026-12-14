/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartcard.h"
#include "crypto_service.h"
#include "crypto_adapters.h"
_Static_assert(sizeof(S3DsKey)==1604,"DS parameter layout");
int card_ds_private(const CardKey *key,const uint8_t *input,uint8_t *output) {
    unsigned n=key->bits/8;if(key->kind!=CARD_KEY_RSA_DS || n<128 || n>512 || key->secret_len!=sizeof(S3DsKey) || key->public_len!=n+4) return 0;S3DsKey parameters;uint8_t message[512],signature[512],check[512];memcpy(&parameters,key->secret,sizeof(parameters));mbedtls_rsa_context rsa;mbedtls_rsa_init(&rsa);int ok=parameters.rsa_length==n/4-1 && s3_rsa_import(&rsa,key->public_key,n,key->public_key+n,4,0,0,0,0,0,0);if(ok) ok=memcmp(input,key->public_key,n)<0;if(ok) { for(unsigned i=0;i<n;i++) message[i]=input[n-1-i];ok=s3_ds_sign(&parameters,S3_HMAC1,message,signature); }if(ok) { for(unsigned i=0;i<n;i++) output[i]=signature[n-1-i];ok=s3_rsa_raw(&rsa,0,output,check) && equal(check,input,n); }if(!ok) wipe(output,n);mbedtls_rsa_free(&rsa);wipe(&parameters,sizeof(parameters));wipe(message,sizeof(message));wipe(signature,sizeof(signature));wipe(check,sizeof(check));return ok;
}
int card_key_import_ds(CardKey *key,const void *data,unsigned size) {
    const uint8_t *object,*modulus,*exponent;unsigned on,mn,en;memset(key,0,sizeof(*key));if(!card_find(data,size,0x90,&object,&on) || on!=sizeof(S3DsKey) || !card_find(data,size,0x91,&modulus,&mn) || (mn!=128 && mn!=256 && mn!=384 && mn!=512) || !(modulus[0]&128) || !card_find(data,size,0x92,&exponent,&en) || !en || en>4) return 0;key->kind=CARD_KEY_RSA_DS;key->bits=mn*8;key->secret_len=on;key->public_len=mn+4;key->origin=2;memcpy(key->secret,object,on);memcpy(key->public_key,modulus,mn);memcpy(key->public_key+mn+4-en,exponent,en);uint8_t input[512]={0},output[512];int ok=random_bytes(input+1,mn-1) && card_ds_private(key,input,output);wipe(input,sizeof(input));wipe(output,sizeof(output));if(!ok) wipe(key,sizeof(*key));return ok;
}
