/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartcard.h"
#include "crypto_adapters.h"
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <openssl/hmac.h>
#include <openssl/bn.h>
int s3_ds_sign(const S3DsKey *key,S3HmacKey id,const void *message,void *signature) {
    if(!key || id!=S3_HMAC1 || key->rsa_length<31 || key->rsa_length>127 || (key->rsa_length+1)%32) return 0;uint8_t root[32],ones[32],aes[32],plain[1584],iv[16],digest[32],material[1560];for(unsigned i=0;i<32;i++) root[i]=i;memset(ones,255,32);unsigned size=32;HMAC(EVP_sha256(),root,32,ones,32,aes,&size);EVP_CIPHER_CTX *cipher=EVP_CIPHER_CTX_new();int length=0,tail=0;memcpy(iv,key->iv,16);int decrypted=cipher && EVP_DecryptInit_ex(cipher,EVP_aes_256_cbc(),0,aes,iv) && EVP_CIPHER_CTX_set_padding(cipher,0) && EVP_DecryptUpdate(cipher,plain,&length,key->c,sizeof(plain)) && EVP_DecryptFinal_ex(cipher,plain+length,&tail) && length+tail==(int)sizeof(plain);EVP_CIPHER_CTX_free(cipher);if(!decrypted) { wipe(plain,sizeof(plain));wipe(aes,32);return 0; }memcpy(material,plain,1536);memcpy(material+1536,plain+1568,8);memcpy(material+1544,key->iv,16);SHA256(material,sizeof(material),digest);unsigned words=key->rsa_length+1,n=words*4;int ok=equal(digest,plain+1536,32) && le32(plain+1572)==key->rsa_length;for(unsigned i=1576;i<1584;i++) ok=ok && plain[i]==8;BN_CTX *ctx=BN_CTX_new();BIGNUM *d=BN_lebin2bn(plain,512,0),*modulus=BN_lebin2bn(plain+512,512,0),*x=BN_lebin2bn(message,n,0),*z=BN_new();ok=ok && ctx && d && modulus && x && z && BN_num_bits(modulus)==(int)(n*8) && BN_cmp(x,modulus)<0;if(ok) ok=BN_mod_exp(z,x,d,modulus,ctx) && BN_bn2lebinpad(z,signature,n)==(int)n;if(!ok) wipe(signature,n);BN_clear_free(d);BN_clear_free(modulus);BN_clear_free(x);BN_clear_free(z);BN_CTX_free(ctx);wipe(root,32);wipe(aes,32);wipe(plain,sizeof(plain));wipe(material,sizeof(material));return ok;
}
