// HOST-ONLY TYPE-CHECK STUB. Not the real QNX header.
// Declares just enough of <sys/neutrino.h> for `scripts/check_qnx_syntax.sh`
// to catch typos and type errors in qnx/ code on a Linux machine without the
// QNX SDP. Signatures follow the QNX 8.0 C library reference. It proves
// nothing about runtime behaviour; only a qcc build on target does.
#pragma once
#include <signal.h>
#include <stdint.h>
#include <sys/types.h>
#include <termios.h>
#ifndef EOK
#define EOK 0
#endif
#ifndef IHFLOW
#define IHFLOW 0
#define OHFLOW 0
#endif
#define _NTO_CHF_PRIVATE 0x0001
#define _NTO_SIDE_CHANNEL 0x40000000
#define _PULSE_CODE_DISCONNECT (-33)
#define _IO_CONNECT 0x100
struct _pulse {
  uint16_t type;
  uint16_t subtype;
  int8_t code;
  uint8_t zero[3];
  union { int sival_int; void* sival_ptr; } value;
  int32_t scoid;
};
typedef int64_t rcvid_t;
struct _msg_info;
extern "C" {
int ChannelCreate(unsigned flags);
int ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags);
int ConnectDetach(int coid);
int MsgReceivePulse(int chid, void* pulse, size_t bytes, struct _msg_info* info);
rcvid_t MsgReceive(int chid, void* msg, size_t bytes, struct _msg_info* info);
int MsgReply(rcvid_t rcvid, long status, const void* msg, size_t bytes);
int MsgError(rcvid_t rcvid, int error);
long MsgSend(int coid, const void* smsg, size_t sbytes, void* rmsg, size_t rbytes);
int MsgSendPulse(int coid, int priority, int code, int value);
#define _NTO_TIMEOUT_SEND (1 << 6)
#define _NTO_TIMEOUT_REPLY (1 << 7)
int TimerTimeout(clockid_t id, int flags, const struct sigevent* notify, const uint64_t* ntime, uint64_t* otime);
}
#define SIGEV_PULSE_INIT(e, c, p, cd, v) ((void)(e), (void)(c), (void)(p), (void)(cd), (void)(v))
