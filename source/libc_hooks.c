/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include <reent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
static struct _reent state=_REENT_INIT(state);
struct _reent *__getreent(void) { return &state; }
void *_malloc_r(struct _reent *r,size_t size) { void *p=s3_alloc(size);if(!p) r->_errno=ENOMEM;return p; }
void *_calloc_r(struct _reent *r,size_t n,size_t size) { void *p=s3_calloc(n,size);if(!p) r->_errno=ENOMEM;return p; }
void *_realloc_r(struct _reent *r,void *old,size_t size) { void *p=s3_realloc(old,size);if(!p && size) r->_errno=ENOMEM;return p; }
void _free_r(struct _reent *r,void *p) { (void)r;s3_free(p); }
int _write(int fd,const void *p,size_t n) { (void)fd;(void)p;(void)n;errno=EBADF;return -1; }
int _read(int fd,void *p,size_t n) { (void)fd;(void)p;(void)n;errno=EBADF;return -1; }
int _close(int fd) { (void)fd;errno=EBADF;return -1; }
int _fstat(int fd,struct stat *st) { (void)fd;(void)st;errno=EBADF;return -1; }
off_t _lseek(int fd,off_t offset,int whence) { (void)fd;(void)offset;(void)whence;errno=EBADF;return -1; }
void *_sbrk(ptrdiff_t size) { (void)size;errno=ENOMEM;return (void *)-1; }
int _getpid(void) { return 1; }
int _kill(int pid,int signal) { (void)pid;(void)signal;errno=ESRCH;return -1; }
void _exit(int status) { (void)status;s3_reset(); }
void __assert_func(const char *file,int line,const char *function,const char *assertion) { (void)file;(void)line;(void)function;(void)assertion;s3_panic(); }
