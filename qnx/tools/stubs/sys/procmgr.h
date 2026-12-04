// HOST-ONLY TYPE-CHECK STUB (see neutrino.h). Values are placeholders; only
// the names and the signature matter for the type-check.
#pragma once
#include <sys/types.h>
#define PROCMGR_ADN_ROOT 0x80000000u
#define PROCMGR_ADN_NONROOT 0x40000000u
#define PROCMGR_AOP_DENY 0x00010000u
#define PROCMGR_AOP_ALLOW 0x00020000u
#define PROCMGR_AOP_LOCK 0x00040000u
#define PROCMGR_AID_EOL 0u
#define PROCMGR_AID_SPAWN 1u
#define PROCMGR_AID_WAIT 2u
#define PROCMGR_AID_SIGNAL 3u
#define PROCMGR_AID_PUBLIC_CHANNEL 4u
#define PROCMGR_AID_PATHSPACE 5u
#define PROCMGR_AID_PRIORITY 6u
#define PROCMGR_AID_TRACE 7u
#define PROCMGR_AID_CONNECTION 8u
#define PROCMGR_AID_SETUID 9u
#define PROCMGR_AID_SETGID 10u
extern "C" int procmgr_ability(pid_t pid, unsigned ability, ...);
