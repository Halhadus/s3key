/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "runtime.h"
#include "mmio.h"
#include "soc/system_struct.h"
#include "soc/system_reg.h"
#include "soc/hwcrypto_reg.h"
#include "mbedtls/bignum.h"
int s3_mpi_exp_sw(mbedtls_mpi *,const mbedtls_mpi *,const mbedtls_mpi *,const mbedtls_mpi *,mbedtls_mpi *);
int s3_mpi_mul_sw(mbedtls_mpi *,const mbedtls_mpi *,const mbedtls_mpi *);
static unsigned busy;
static int wait_register(uintptr_t address) { return s3_accelerator_wait(address,1,1,5000000); }
static int begin(void) { if(busy || crypto_fault) return 0;busy=1;SYSTEM.perip_clk_en1.crypto_rsa_clk_en=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=0;SYSTEM.perip_rst_en1.crypto_ds_rst=0;REG_CLR_BIT(SYSTEM_RSA_PD_CTRL_REG,SYSTEM_RSA_MEM_PD);int ok=wait_register(RSA_QUERY_CLEAN_REG);s3_write(RSA_INTERRUPT_REG,0);s3_write(RSA_CONSTANT_TIME_REG,1);s3_write(RSA_SEARCH_OPEN_REG,0);return ok; }
static void end(int ok) { for(unsigned i=0;i<512;i++) s3_write(RSA_MEM_M_BLOCK_BASE+4*i,0);s3_write(RSA_M_DASH_REG,0);SYSTEM.perip_rst_en1.crypto_rsa_rst=1;REG_SET_BIT(SYSTEM_RSA_PD_CTRL_REG,SYSTEM_RSA_MEM_PD);SYSTEM.perip_clk_en1.crypto_rsa_clk_en=0;busy=0;if(!ok) crypto_fault=1;s3_accelerator_progress(); }
static int write_mpi(uintptr_t address,const mbedtls_mpi *value,unsigned words) { uint32_t data[128];int r=mbedtls_mpi_write_binary_le(value,(uint8_t *)data,words*4);if(!r) for(unsigned i=0;i<words;i++) s3_write(address+4*i,data[i]);wipe(data,sizeof(data));return r; }
static int read_mpi(mbedtls_mpi *value,unsigned words,int sign) { uint32_t data[128];for(unsigned i=0;i<words;i++) data[i]=s3_read(RSA_MEM_Z_BLOCK_BASE+4*i);int r=mbedtls_mpi_read_binary_le(value,(const uint8_t *)data,words*4);if(!r && mbedtls_mpi_cmp_int(value,0)) value->s=sign;wipe(data,sizeof(data));return r; }
int s3_mpi_modmul(mbedtls_mpi *z,const mbedtls_mpi *x,const mbedtls_mpi *y,const mbedtls_mpi *m) {
    unsigned n=(mbedtls_mpi_bitlen(m)+31)/32;if(!n || n>128 || mbedtls_mpi_cmp_int(m,1)<=0 || !mbedtls_mpi_get_bit(m,0) || busy || crypto_fault) return MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;mbedtls_mpi a,b,rr;mbedtls_mpi_init(&a);mbedtls_mpi_init(&b);mbedtls_mpi_init(&rr);int r=mbedtls_mpi_mod_mpi(&a,x,m);if(!r) r=mbedtls_mpi_mod_mpi(&b,y,m);if(!r) r=mbedtls_mpi_lset(&rr,1);if(!r) r=mbedtls_mpi_shift_l(&rr,n*64);if(!r) r=mbedtls_mpi_mod_mpi(&rr,&rr,m);if(r) goto done;
    uint32_t low=0;for(unsigned i=0;i<32;i++) low|=(uint32_t)mbedtls_mpi_get_bit(m,i)<<i;uint32_t inverse=1;for(unsigned i=0;i<5;i++) inverse*=2-low*inverse;int ok=begin();if(ok) r=write_mpi(RSA_MEM_X_BLOCK_BASE,&a,n);if(ok && !r) r=write_mpi(RSA_MEM_Y_BLOCK_BASE,&b,n);if(ok && !r) r=write_mpi(RSA_MEM_M_BLOCK_BASE,m,n);if(ok && !r) r=write_mpi(RSA_MEM_Z_BLOCK_BASE,&rr,n);if(ok && !r) { s3_write(RSA_M_DASH_REG,0-inverse);s3_write(RSA_LENGTH_REG,n-1);s3_write(RSA_CLEAR_INTERRUPT_REG,1);s3_write(RSA_MODMULT_START_REG,1);ok=wait_register(RSA_QUERY_INTERRUPT_REG);if(ok) r=read_mpi(z,n,1); }end(ok);if(!ok && !r) r=MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;
done: mbedtls_mpi_free(&a);mbedtls_mpi_free(&b);mbedtls_mpi_free(&rr);return r;
}
int mbedtls_mpi_mul_mpi(mbedtls_mpi *z,const mbedtls_mpi *x,const mbedtls_mpi *y) {
    size_t nx=(mbedtls_mpi_bitlen(x)+31)/32,ny=(mbedtls_mpi_bitlen(y)+31)/32;unsigned n=nx>ny?nx:ny;if(!n || n>64) { int r=s3_mpi_mul_sw(z,x,y);s3_accelerator_progress();return r; }int sign=x->s*y->s;if(busy || crypto_fault) return MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;int ok=begin(),r=0;if(ok) r=write_mpi(RSA_MEM_X_BLOCK_BASE,x,n);if(ok && !r) r=write_mpi(RSA_MEM_Z_BLOCK_BASE+n*4,y,n);if(ok && !r) { s3_write(RSA_LENGTH_REG,n*2-1);s3_write(RSA_CLEAR_INTERRUPT_REG,1);s3_write(RSA_MULT_START_REG,1);ok=wait_register(RSA_QUERY_INTERRUPT_REG);if(ok) r=read_mpi(z,n*2,sign); }end(ok);return r?r:ok?0:MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;
}
int mbedtls_mpi_exp_mod(mbedtls_mpi *z,const mbedtls_mpi *x,const mbedtls_mpi *e,const mbedtls_mpi *m,mbedtls_mpi *cached) {
    size_t n=(mbedtls_mpi_bitlen(m)+31)/32,ne=(mbedtls_mpi_bitlen(e)+31)/32;if(ne>n) n=ne;if(!n || n>128 || mbedtls_mpi_cmp_int(m,1)<=0 || !mbedtls_mpi_get_bit(m,0) || mbedtls_mpi_cmp_int(e,0)<=0) { int r=s3_mpi_exp_sw(z,x,e,m,cached);s3_accelerator_progress();return r; }if(busy || crypto_fault) return MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;
    mbedtls_mpi reduced,rr;mbedtls_mpi_init(&reduced);mbedtls_mpi_init(&rr);int r=mbedtls_mpi_mod_mpi(&reduced,x,m);if(!r) r=mbedtls_mpi_lset(&rr,1);if(!r) r=mbedtls_mpi_shift_l(&rr,n*64);if(!r) r=mbedtls_mpi_mod_mpi(&rr,&rr,m);if(r) goto done;
    uint32_t low=0;for(unsigned i=0;i<32;i++) low|=(uint32_t)mbedtls_mpi_get_bit(m,i)<<i;uint32_t inverse=1;for(unsigned i=0;i<5;i++) inverse*=2-low*inverse;int ok=begin();if(ok) r=write_mpi(RSA_MEM_X_BLOCK_BASE,&reduced,n);if(ok && !r) r=write_mpi(RSA_MEM_Y_BLOCK_BASE,e,n);if(ok && !r) r=write_mpi(RSA_MEM_M_BLOCK_BASE,m,n);if(ok && !r) r=write_mpi(RSA_MEM_Z_BLOCK_BASE,&rr,n);if(ok && !r) { s3_write(RSA_M_DASH_REG,0-inverse);s3_write(RSA_LENGTH_REG,n-1);s3_write(RSA_CLEAR_INTERRUPT_REG,1);s3_write(RSA_MODEXP_START_REG,1);ok=wait_register(RSA_QUERY_INTERRUPT_REG);if(ok) r=read_mpi(z,n,1); }end(ok);if(!ok && !r) r=MBEDTLS_ERR_MPI_NOT_ACCEPTABLE;
done:
    mbedtls_mpi_free(&reduced);mbedtls_mpi_free(&rr);return r;
}

void s3_mpi_cleanup(void) { if(busy) return;busy=1;SYSTEM.perip_clk_en1.crypto_rsa_clk_en=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=0;SYSTEM.perip_rst_en1.crypto_ds_rst=0;REG_CLR_BIT(SYSTEM_RSA_PD_CTRL_REG,SYSTEM_RSA_MEM_PD);int ok=wait_register(RSA_QUERY_CLEAN_REG);end(ok); }
