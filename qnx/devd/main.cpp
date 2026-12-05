// SPDX-License-Identifier: Apache-2.0
// sg-devd: a QNX resource manager that exposes StormGuard as files.
//
//   /dev/stormguard/state         mode, reason, hazard, explanation      (read)
//   /dev/stormguard/envelope      assumed friction, caps, why            (read)
//   /dev/stormguard/channels      every sensor channel with its health   (read)
//   /dev/stormguard/timing        control-loop timing, microseconds      (read)
//   /dev/stormguard/processes     sg-supervisor's process table          (read)
//   /dev/stormguard/events        event stream: a read blocks until the  (read)
//                                 next event, so `cat` follows it live
//   /dev/stormguard/demand_rpm    operator speed demand                  (write)
//   /dev/stormguard/reset_timing  clear the timing statistics            (write)
//
// With --read-only the two write files are not attached at all: the
// resource manager is then a pure diagnostics view (state, timing,
// processes, events) and cannot change anything the car does.
//
// Any shell tool is a client (`cat`, `grep`, `echo 60 > demand_rpm`), with
// POSIX permissions on each file. sg-devd holds no control state: every read
// asks sg-controld over QNX message passing (the same allowlisted interface
// sg-telemetryd uses), and runs in its own unprivileged process at normal
// priority, so a stuck reader or a bug here cannot affect the control loop.
//
// Threads: the resource-manager dispatch thread, and an event poller that
// answers blocked `events` readers (MsgReply to their saved rcvid). A mutex
// protects the client table and the connection to sg-controld.
//
// The text itself (runtime/devtext.cpp) is unit-tested on the host.

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
// iofunc.h first: it sets RESMGR_OCB_T to the iofunc OCB, which resmgr.h
// (via dispatch.h) would otherwise fix as void.
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <unistd.h>

#include "../common/privilege.hpp"
#include "../common/sg_ipc.hpp"
#include "devtext.hpp"

using namespace sg;

namespace {

enum class FileId { State, Envelope, Channels, Timing, Processes, Events, Demand, ResetTiming };

struct DevFile {
  const char* name;
  FileId id;
  mode_t mode;
  iofunc_attr_t attr;
};

DevFile g_files[] = {
    {"state", FileId::State, 0444, {}},
    {"envelope", FileId::Envelope, 0444, {}},
    {"channels", FileId::Channels, 0444, {}},
    {"timing", FileId::Timing, 0444, {}},
    {"processes", FileId::Processes, 0444, {}},
    {"events", FileId::Events, 0444, {}},
    {"demand_rpm", FileId::Demand, 0220, {}},
    {"reset_timing", FileId::ResetTiming, 0220, {}},
};

/// Per-open state, keyed by the OCB the resmgr library allocated.
struct Client {
  std::string text;          ///< snapshot of the file taken at the first read
  bool have_text = false;
  std::uint64_t next_seq = 0;  ///< events: next event to deliver
  bool seq_init = false;
  rcvid_t waiting = 0;         ///< events: blocked reader to answer, 0 if none
  std::size_t want = 0;        ///< its requested byte count
};

std::mutex g_mtx;
std::map<const void*, Client> g_clients;
int g_coid = -1;          ///< to sg-controld
int g_sup_coid = -1;      ///< to sg-supervisor
float g_max_rpm = 110.0f;
volatile std::sig_atomic_t g_stop = 0;

DevFile* file_of(const iofunc_ocb_t* ocb) {
  for (auto& f : g_files)
    if (ocb->attr == &f.attr) return &f;
  return nullptr;
}

// ---- talking to sg-controld (caller holds g_mtx) ----------------------------

// Every request to another process is bounded: a stopped or hung peer must
// not hold g_mtx, and with it every /dev/stormguard reader, until the
// supervisor notices. A NULL notify makes the kernel unblock us with
// ETIMEDOUT when the send or the reply takes longer than this.
constexpr std::uint64_t kPeerTimeoutNs = 100'000'000;  // 100 ms = 5 control cycles

long send_bounded(int coid, const void* smsg, std::size_t sbytes, void* rmsg, std::size_t rbytes) {
  const std::uint64_t timeout = kPeerTimeoutNs;
  TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, nullptr, &timeout, nullptr);
  return MsgSend(coid, smsg, sbytes, rmsg, rbytes);
}

bool ensure_controld() {
  if (g_coid >= 0) return true;
  g_coid = name_open(ipc::kServiceName, 0);
  return g_coid >= 0;
}

void drop_controld() {
  if (g_coid >= 0) name_close(g_coid);
  g_coid = -1;
}

bool get_snapshot(ipc::GetSnapshotReply& rep) {
  const ipc::Header req{static_cast<std::uint16_t>(ipc::MsgType::GetSnapshot), 0};
  // Two tries: after sg-controld restarts, the first send fails on the old
  // connection; reconnect by name and ask the new process.
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (!ensure_controld()) return false;
    if (send_bounded(g_coid, &req, sizeof req, &rep, sizeof rep) != -1) return rep.status == 0;
    if (errno == ETIMEDOUT) return false;  // alive but not answering: keep the connection
    drop_controld();
  }
  return false;
}

bool send_command(const std::string& json, std::string& err) {
  if (!ensure_controld()) {
    err = "sg-controld not running";
    return false;
  }
  static ipc::CommandRequest req;
  std::memset(&req, 0, sizeof req);
  req.hdr.type = static_cast<std::uint16_t>(ipc::MsgType::Command);
  std::snprintf(req.json, sizeof req.json, "%s", json.c_str());
  ipc::CommandReply rep{};
  long r = send_bounded(g_coid, &req, sizeof req, &rep, sizeof rep);
  if (r == -1 && (errno == EBADF || errno == ESRCH)) {
    // Stale connection to an sg-controld that has since restarted: the
    // command was not delivered, so reconnect and send it once more.
    drop_controld();
    if (ensure_controld()) r = send_bounded(g_coid, &req, sizeof req, &rep, sizeof rep);
  }
  if (r == -1) {
    // A timed-out command may or may not have been applied; it is reported
    // as failed and never resent.
    err = errno == ETIMEDOUT ? "sg-controld not answering" : std::strerror(errno);
    if (errno != ETIMEDOUT) drop_controld();
    return false;
  }
  if (rep.status != 0) {
    err = rep.error;
    return false;
  }
  return true;
}

std::string processes_text() {
  if (g_sup_coid < 0) g_sup_coid = name_open(ipc::kSupervisorName, 0);
  if (g_sup_coid < 0) return "supervisor=none\n";
  const ipc::Header req{static_cast<std::uint16_t>(ipc::MsgType::GetSupervisorStatus), 0};
  static ipc::SupervisorStatusReply rep;
  if (send_bounded(g_sup_coid, &req, sizeof req, &rep, sizeof rep) == -1 || rep.status != 0) {
    name_close(g_sup_coid);
    g_sup_coid = -1;
    return "supervisor=none\n";
  }
  std::string o = "supervisor=running\n";
  char line[256];
  std::snprintf(line, sizeof line, "run_as_uid=%d\n", static_cast<int>(rep.run_as_uid));
  o += line;
  for (int i = 0; i < rep.count && i < ipc::kMaxProcs; ++i) {
    const ipc::ProcStatus& p = rep.procs[i];
    const double up = p.pid > 0 ? static_cast<double>(rep.now_ms - p.up_since_ms) / 1000.0 : 0.0;
    char beat[32] = "none";
    if (p.last_beat_ms >= 0)
      std::snprintf(beat, sizeof beat, "%lldms", static_cast<long long>(rep.now_ms - p.last_beat_ms));
    char rec[24] = "none";
    if (p.last_recovery_ms >= 0) std::snprintf(rec, sizeof rec, "%d", static_cast<int>(p.last_recovery_ms));
    std::snprintf(line, sizeof line,
                  "%s pid=%d up_s=%.1f restarts=%u hangs=%u heartbeat_age=%s recovery_ms=%s critical=%d last_exit=%s\n",
                  p.name, static_cast<int>(p.pid), up, p.restarts, p.hangs, beat, rec, p.critical,
                  p.last_exit[0] ? p.last_exit : "none");
    o += line;
  }
  return o;
}

/// Renders a readable file (caller holds g_mtx). Empty with errno-like code on failure.
int render(FileId id, std::string& out) {
  if (id == FileId::Processes) {
    out = processes_text();
    return EOK;
  }
  static ipc::GetSnapshotReply rep;
  if (!get_snapshot(rep)) return EIO;  // controller not running: say so, never stale data
  switch (id) {
    case FileId::State: out = devtext::state(rep.snapshot); break;
    case FileId::Envelope: out = devtext::envelope(rep.snapshot); break;
    case FileId::Channels: out = devtext::channels(rep.snapshot); break;
    case FileId::Timing: out = devtext::timing(rep.snapshot); break;
    default: return EINVAL;
  }
  return EOK;
}

/// Pending event lines for a client, at most `max` bytes, whole lines only
/// (except a single line longer than `max`, which is cut). Caller holds g_mtx.
std::string take_events(Client& c, std::size_t max) {
  std::string out;
  if (!ensure_controld()) return out;
  static ipc::GetEventsRequest req;
  static ipc::GetEventsReply rep;
  std::memset(&req, 0, sizeof req);
  req.hdr.type = static_cast<std::uint16_t>(ipc::MsgType::GetEvents);
  if (!c.seq_init) {
    // A new reader first sees up to the last 8 events, then follows live.
    static ipc::GetSnapshotReply snap;
    if (!get_snapshot(snap)) return out;
    const std::uint64_t next = snap.snapshot.event_next;
    c.next_seq = next > 8 ? next - 8 : 0;
    c.seq_init = true;
  }
  req.from_seq = c.next_seq;
  if (send_bounded(g_coid, &req, sizeof req, &rep, sizeof rep) == -1) {
    if (errno != ETIMEDOUT) drop_controld();
    return out;
  }
  std::uint64_t seq = rep.first_seq;
  for (std::uint32_t k = 0; k < rep.count; ++k, ++seq) {
    const std::string l = devtext::event_line(rep.events[k], seq);
    if (!out.empty() && out.size() + l.size() > max) break;
    out += l.size() > max ? l.substr(0, max) : l;
    c.next_seq = seq + 1;
    if (out.size() >= max) break;
  }
  if (rep.count == 0) c.next_seq = rep.next_seq;  // events older than the ring were dropped
  return out;
}

// ---- resource-manager handlers ---------------------------------------------

int io_read(resmgr_context_t* ctp, io_read_t* msg, RESMGR_OCB_T* ocb) {
  int status = iofunc_read_verify(ctp, msg, ocb, nullptr);
  if (status != EOK) return status;
  if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
  DevFile* f = file_of(ocb);
  if (!f) return EBADF;
  const std::size_t want = _IO_READ_GET_NBYTES(msg);

  std::lock_guard<std::mutex> lock(g_mtx);
  Client& c = g_clients[ocb];
  if (f->id == FileId::Events) {
    const std::string lines = take_events(c, want);
    if (lines.empty() && want > 0) {
      // Nothing new: block the reader; the poller replies when an event comes.
      c.waiting = ctp->rcvid;
      c.want = want;
      return _RESMGR_NOREPLY;
    }
    c.text = lines;  // keep the bytes alive until the library replies
    SETIOV(ctp->iov, c.text.data(), c.text.size());
    _IO_SET_READ_NBYTES(ctp, static_cast<long>(c.text.size()));
    ocb->attr->flags |= IOFUNC_ATTR_ATIME;
    return _RESMGR_NPARTS(1);
  }
  // Regular file: render once per open (consistent across partial reads),
  // serve from the offset, EOF at the end.
  if (!c.have_text || ocb->offset == 0) {
    const int r = render(f->id, c.text);
    if (r != EOK) return r;
    c.have_text = true;
  }
  const std::size_t off = static_cast<std::size_t>(ocb->offset);
  const std::size_t left = off < c.text.size() ? c.text.size() - off : 0;
  const std::size_t n = want < left ? want : left;
  if (n > 0) {
    SETIOV(ctp->iov, c.text.data() + off, n);
    ocb->offset += static_cast<off_t>(n);
  }
  _IO_SET_READ_NBYTES(ctp, static_cast<long>(n));
  if (msg->i.nbytes > 0) ocb->attr->flags |= IOFUNC_ATTR_ATIME;
  return _RESMGR_NPARTS(n > 0 ? 1 : 0);
}

int io_write(resmgr_context_t* ctp, io_write_t* msg, RESMGR_OCB_T* ocb) {
  int status = iofunc_write_verify(ctp, msg, ocb, nullptr);
  if (status != EOK) return status;
  if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
  DevFile* f = file_of(ocb);
  if (!f) return EBADF;
  const std::size_t n = _IO_WRITE_GET_NBYTES(msg);
  if (n > 64) return EMSGSIZE;  // a number or a newline; nothing longer is meaningful
  char buf[65] = {};
  if (n > 0 && resmgr_msgget(ctp, buf, n, sizeof(msg->i)) == -1) return errno;

  devtext::WriteResult w;
  if (f->id == FileId::Demand) w = devtext::parse_demand(buf, n, g_max_rpm);
  else if (f->id == FileId::ResetTiming) w = devtext::parse_reset_timing();
  else return EBADF;
  if (!w.ok) {
    std::fprintf(stderr, "sg-devd: rejected write to %s: %s\n", f->name, w.error.c_str());
    return EINVAL;
  }
  std::string err;
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    if (!send_command(w.command, err)) {
      std::fprintf(stderr, "sg-devd: %s: %s\n", f->name, err.c_str());
      return EIO;
    }
  }
  _IO_SET_WRITE_NBYTES(ctp, static_cast<long>(n));
  if (n > 0) ocb->attr->flags |= IOFUNC_ATTR_MTIME | IOFUNC_ATTR_CTIME;
  return _RESMGR_NPARTS(0);
}

/// A blocked `events` reader was interrupted (Ctrl-C, timeout): fail its read.
int io_unblock(resmgr_context_t* ctp, io_pulse_t* msg, RESMGR_OCB_T* ocb) {
  (void)msg;
  std::lock_guard<std::mutex> lock(g_mtx);
  auto it = g_clients.find(ocb);
  if (it != g_clients.end() && it->second.waiting == ctp->rcvid) {
    MsgError(it->second.waiting, EINTR);
    it->second.waiting = 0;
  }
  return _RESMGR_NOREPLY;
}

int io_close_ocb(resmgr_context_t* ctp, void* reserved, RESMGR_OCB_T* ocb) {
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    auto it = g_clients.find(ocb);
    if (it != g_clients.end()) {
      if (it->second.waiting) MsgError(it->second.waiting, EBADF);
      g_clients.erase(it);
    }
  }
  return iofunc_close_ocb_default(ctp, reserved, ocb);
}

/// Answers blocked `events` readers every 100 ms.
void event_poller() {
  while (!g_stop) {
    timespec ts{0, 100 * 1000 * 1000};
    nanosleep(&ts, nullptr);
    std::lock_guard<std::mutex> lock(g_mtx);
    for (auto& kv : g_clients) {
      Client& c = kv.second;
      if (!c.waiting) continue;
      const std::string lines = take_events(c, c.want);
      if (lines.empty()) continue;
      MsgReply(c.waiting, static_cast<long>(lines.size()), lines.data(), lines.size());
      c.waiting = 0;
    }
  }
}

void on_signal(int) { g_stop = 1; }

void usage() {
  std::fprintf(stderr,
               "usage: sg-devd [--mount /dev/stormguard] [--run-as UID[:GID]] [--writer-gid GID]\n"
               "               [--max-rpm 110] [--read-only]\n"
               "  Attaches the files while root, then drops to UID with no abilities kept.\n"
               "  Control files are writable by the owner (UID) and --writer-gid only.\n");
}

}  // namespace

int main(int argc, char** argv) {
  // The supervised processes share one log; line-buffer stderr so each line
  // reaches it in one write instead of interleaving character by character.
  std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
  std::string mount = "/dev/stormguard";
  priv::RunAs run_as;
  long writer_gid = -1;
  bool read_only = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--mount" && more) mount = argv[++i];
    else if (a == "--run-as" && more) {
      if (!priv::parse_run_as(argv[++i], run_as)) { usage(); return 2; }
    } else if (a == "--writer-gid" && more) writer_gid = std::atol(argv[++i]);
    else if (a == "--max-rpm" && more) g_max_rpm = static_cast<float>(std::atof(argv[++i]));
    else if (a == "--read-only") read_only = true;
    else { usage(); return 2; }
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  dispatch_t* dpp = dispatch_create();
  if (!dpp) {
    std::perror("sg-devd: dispatch_create");
    return 1;
  }
  resmgr_attr_t rattr;
  std::memset(&rattr, 0, sizeof rattr);
  rattr.nparts_max = 1;
  rattr.msg_max_size = 2048;
  static resmgr_connect_funcs_t connect_funcs;
  static resmgr_io_funcs_t io_funcs;
  iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
  io_funcs.read = io_read;
  io_funcs.write = io_write;
  io_funcs.unblock = io_unblock;
  io_funcs.close_ocb = io_close_ocb;

  const uid_t owner = run_as.enabled ? run_as.uid : getuid();
  const gid_t group = writer_gid >= 0 ? static_cast<gid_t>(writer_gid) : (run_as.enabled ? run_as.gid : getgid());
  std::string served;
  for (auto& f : g_files) {
    if (read_only && (f.mode & 0222)) continue;  // diagnostics only: no control files
    served += served.empty() ? f.name : std::string(",") + f.name;
    iofunc_attr_init(&f.attr, S_IFREG | f.mode, nullptr, nullptr);
    f.attr.uid = owner;
    f.attr.gid = group;
    const std::string path = mount + "/" + f.name;
    if (resmgr_attach(dpp, &rattr, path.c_str(), _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &f.attr) == -1) {
      std::fprintf(stderr, "sg-devd: resmgr_attach %s: %s\n", path.c_str(), std::strerror(errno));
      return 1;
    }
  }

  // Everything privileged is done: the paths are attached and the channel
  // exists. Keep no abilities at all.
  std::string err;
  if (!priv::drop_privileges(run_as, nullptr, 0, err)) {
    std::fprintf(stderr, "sg-devd: %s\n", err.c_str());
    return 1;
  }
  priv::log_privileges("sg-devd", run_as, "none");
  std::fprintf(stderr, "sg-devd: serving %s/{%s}%s\n", mount.c_str(), served.c_str(), read_only ? " (read-only)" : "");

  std::thread poller(event_poller);
  dispatch_context_t* ctp = dispatch_context_alloc(dpp);
  while (!g_stop) {
    dispatch_context_t* got = dispatch_block(ctp);
    if (!got) {
      if (errno == EINTR) continue;
      std::perror("sg-devd: dispatch_block");
      break;
    }
    ctp = got;
    dispatch_handler(ctp);
  }
  g_stop = 1;
  poller.join();
  return 0;
}
