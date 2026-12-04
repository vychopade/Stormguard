// HOST-ONLY TYPE-CHECK STUB (see neutrino.h). Just enough of <sys/iofunc.h>
// and <sys/resmgr.h> for qnx/devd; field names follow the QNX 8.0 docs.
#pragma once
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/dispatch.h>

#define _IO_XTYPE_MASK 0xff
#define _IO_XTYPE_NONE 0
#define IOFUNC_ATTR_ATIME 0x0001
#define IOFUNC_ATTR_MTIME 0x0002
#define IOFUNC_ATTR_CTIME 0x0004
#define _FTYPE_ANY 0
#define _RESMGR_CONNECT_NFUNCS 8
#define _RESMGR_IO_NFUNCS 32
#define _RESMGR_NOREPLY (-1)
#define _RESMGR_NPARTS(n) (-((n) + 1) - 1)
#define SETIOV(iov, a, n) ((iov)->iov_base = (void*)(a), (iov)->iov_len = (n))

typedef struct _iofunc_attr {
  uint32_t flags;
  uid_t uid;
  gid_t gid;
  mode_t mode;
  off_t nbytes;
} iofunc_attr_t;
typedef struct _iofunc_ocb {
  iofunc_attr_t* attr;
  int32_t ioflag;
  off_t offset;
} iofunc_ocb_t;
#define RESMGR_OCB_T iofunc_ocb_t

typedef struct _resmgr_context {
  rcvid_t rcvid;
  struct { size_t srcmsglen; } info;
  struct iovec iov[1];
  long status_nbytes;
} resmgr_context_t;
typedef struct { struct { uint16_t type; uint32_t xtype; size_t nbytes; } i; } io_read_t;
typedef struct { struct { uint16_t type; uint32_t xtype; size_t nbytes; } i; } io_write_t;
typedef struct _pulse io_pulse_t;
#define _IO_READ_GET_NBYTES(m) ((m)->i.nbytes)
#define _IO_WRITE_GET_NBYTES(m) ((m)->i.nbytes)
#define _IO_SET_READ_NBYTES(c, n) ((c)->status_nbytes = (n))
#define _IO_SET_WRITE_NBYTES(c, n) ((c)->status_nbytes = (n))

typedef struct { unsigned nparts_max; unsigned msg_max_size; } resmgr_attr_t;
typedef struct { unsigned nfuncs; void* open; } resmgr_connect_funcs_t;
typedef struct {
  unsigned nfuncs;
  int (*read)(resmgr_context_t*, io_read_t*, RESMGR_OCB_T*);
  int (*write)(resmgr_context_t*, io_write_t*, RESMGR_OCB_T*);
  int (*close_ocb)(resmgr_context_t*, void*, RESMGR_OCB_T*);
  int (*unblock)(resmgr_context_t*, io_pulse_t*, RESMGR_OCB_T*);
} resmgr_io_funcs_t;
typedef struct _dispatch dispatch_t;
typedef resmgr_context_t dispatch_context_t;

extern "C" {
int iofunc_read_verify(resmgr_context_t*, io_read_t*, iofunc_ocb_t*, int*);
int iofunc_write_verify(resmgr_context_t*, io_write_t*, iofunc_ocb_t*, int*);
int iofunc_close_ocb_default(resmgr_context_t*, void*, iofunc_ocb_t*);
void iofunc_func_init(unsigned, resmgr_connect_funcs_t*, unsigned, resmgr_io_funcs_t*);
void iofunc_attr_init(iofunc_attr_t*, mode_t, iofunc_attr_t*, void*);
ssize_t resmgr_msgget(resmgr_context_t* const, void*, size_t, size_t);
int resmgr_attach(dispatch_t*, resmgr_attr_t*, const char*, int, unsigned, const resmgr_connect_funcs_t*,
                  const resmgr_io_funcs_t*, iofunc_attr_t*);
dispatch_t* dispatch_create(void);
dispatch_context_t* dispatch_context_alloc(dispatch_t*);
dispatch_context_t* dispatch_block(dispatch_context_t*);
int dispatch_handler(dispatch_context_t*);
}
