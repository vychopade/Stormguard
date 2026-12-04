// HOST-ONLY TYPE-CHECK STUB (see neutrino.h).
#pragma once
#include <sys/neutrino.h>
typedef struct _name_attach { void* dpp; int chid; int mntid; int zero[2]; } name_attach_t;
extern "C" {
name_attach_t* name_attach(struct _dispatch* dpp, const char* path, unsigned flags);
int name_detach(name_attach_t* attach, unsigned flags);
int name_open(const char* name, int flags);
int name_close(int coid);
}
