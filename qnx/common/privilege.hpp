// SPDX-License-Identifier: Apache-2.0
// Least privilege for StormGuard's QNX processes.
//
// Each process starts as root only long enough to do the privileged parts of
// its setup (open the UART, attach /dev/stormguard, create channels), then
// calls drop_privileges(): it keeps exactly the procmgr abilities it names,
// denies and locks every other ability for both the root and non-root
// domains, and switches to an unprivileged uid/gid. Locked abilities cannot
// be re-enabled, and the non-root domain cannot setuid back to root.
//
// Abilities (QNX 8.0, `procmgr_ability()`; docs/QNX.md "Least privilege"):
//   PROCMGR_AID_PUBLIC_CHANNEL  name_attach / dispatch_create (not privileged)
//   PROCMGR_AID_PATHSPACE       resmgr_attach (privileged)
//   PROCMGR_AID_PRIORITY        priorities above the unprivileged limit (privileged)
//   PROCMGR_AID_SPAWN           posix_spawn (not privileged)
//   PROCMGR_AID_SIGNAL          signal processes with another uid (privileged)
#pragma once

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <grp.h>
#include <string>
#include <sys/procmgr.h>
#include <unistd.h>

namespace sg::priv {

struct RunAs {
  bool enabled = false;
  uid_t uid = 0;
  gid_t gid = 0;
};

/// Parses "UID" or "UID:GID" (numeric; QNX target images often have no
/// /etc/passwd entry for a service user). UID 0 is rejected.
inline bool parse_run_as(const char* s, RunAs& out) {
  char* end = nullptr;
  const unsigned long u = std::strtoul(s, &end, 10);
  if (end == s || u == 0) return false;
  unsigned long g = u;
  if (*end == ':') {
    const char* gs = end + 1;
    g = std::strtoul(gs, &end, 10);
    if (end == gs) return false;
  }
  if (*end != '\0') return false;
  out.enabled = true;
  out.uid = static_cast<uid_t>(u);
  out.gid = static_cast<gid_t>(g);
  return true;
}

/// Keeps `keep` (PROCMGR_AID_* values, n of them) and drops everything else.
/// With run_as enabled, also switches uid/gid. Returns false with `err` set if
/// any step fails; callers treat that as fatal (better not to run than to run
/// with unknown privileges).
inline bool drop_privileges(const RunAs& run_as, const unsigned* keep, std::size_t n, std::string& err) {
  constexpr unsigned kBoth = PROCMGR_ADN_ROOT | PROCMGR_ADN_NONROOT;
  for (std::size_t i = 0; i < n; ++i) {
    const int r = procmgr_ability(0, kBoth | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | keep[i], PROCMGR_AID_EOL);
    if (r != EOK) {
      err = std::string("procmgr_ability(keep): ") + std::strerror(r);
      return false;
    }
  }
  if (run_as.enabled) {
    // Needed once, as root, for the switch below; never in the non-root domain.
    const int r = procmgr_ability(
        0, PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_SETUID,
        PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_SETGID,
        PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_SETUID,
        PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_SETGID, PROCMGR_AID_EOL);
    if (r != EOK) {
      err = std::string("procmgr_ability(setuid): ") + std::strerror(r);
      return false;
    }
  }
  // Everything not listed above: denied and locked, for root and non-root.
  const int r = procmgr_ability(0, kBoth | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_EOL);
  if (r != EOK) {
    err = std::string("procmgr_ability(deny rest): ") + std::strerror(r);
    return false;
  }
  if (run_as.enabled) {
    if (setgroups(0, nullptr) != 0 || setgid(run_as.gid) != 0 || setuid(run_as.uid) != 0) {
      err = std::string("switching to uid/gid: ") + std::strerror(errno);
      return false;
    }
    if (getuid() != run_as.uid || geteuid() != run_as.uid || setuid(0) == 0) {
      err = "uid switch did not stick";
      return false;
    }
  }
  return true;
}

/// One log line describing the result, e.g. for docs and the video.
inline void log_privileges(const char* who, const RunAs& run_as, const char* kept) {
  if (run_as.enabled)
    std::fprintf(stderr, "%s: running as uid %u gid %u; abilities kept: %s; all others denied and locked\n", who,
                 static_cast<unsigned>(run_as.uid), static_cast<unsigned>(run_as.gid), kept);
  else
    std::fprintf(stderr, "%s: abilities kept: %s; all others denied and locked (uid unchanged)\n", who, kept);
}

}  // namespace sg::priv
