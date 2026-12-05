// SPDX-License-Identifier: Apache-2.0
// Native QNX message-passing interface of sg-controld.
//
// sg-controld registers the name "stormguard/control" (name_attach). Clients
// (sg-telemetryd, sg-ctl, benchmark tools) connect with name_open() and use
// MsgSend(). Messages are plain structs: both ends are built from this header.
//
// Why message passing here: the server thread that answers these requests in
// sg-controld runs at the *client's* priority (QNX priority inheritance on
// MsgReceive), so a low-priority telemetry client can never make the control
// process do work at control priority, and a high-priority client is not
// blocked behind telemetry. See docs/QNX.md.
#pragma once

#include <cstdint>

#include "stormguard/control_core.hpp"

namespace sg::ipc {

constexpr const char* kServiceName = "stormguard/control";

/// Pulse codes on sg-controld's private control channel.
enum PulseCode : std::int8_t {
  kPulseTimer = 1,   ///< periodic control release (timer_create SIGEV_PULSE)
  kPulseStop = 2,
};

// ---- sg-supervisor ---------------------------------------------------------
// sg-supervisor registers "stormguard/supervisor". sg-controld (started with
// --heartbeat) sends it one pulse per completed control cycle from the control
// thread itself, so a heartbeat proves the 50 Hz loop runs, not just that the
// process exists. sg-devd asks it for the process table.
constexpr const char* kSupervisorName = "stormguard/supervisor";
/// Heartbeats are sent at this priority, well below every control thread, so
/// the supervisor never runs at control priority because of them.
constexpr int kHeartbeatPrio = 10;
enum SupervisorPulse : std::int8_t {
  kPulseHeartbeat = 3,  ///< value = low 31 bits of the control cycle count
  kPulseTick = 4,       ///< supervisor's own 20 ms housekeeping timer
};

constexpr int kMaxProcs = 4;
struct ProcStatus {
  char name[24];
  std::int32_t pid;           ///< 0 while not running
  std::uint32_t restarts;
  std::uint32_t hangs;        ///< restarts caused by a missed heartbeat
  std::int64_t up_since_ms;   ///< supervisor clock, ms
  std::int64_t last_beat_ms;  ///< -1: this process sends no heartbeat
  char last_exit[48];         ///< "exit 1", "signal 11 (SIGSEGV)", "hung: no heartbeat 250 ms"
  std::uint8_t critical;      ///< the control process
  std::uint8_t pad[3];
  std::int32_t last_recovery_ms;  ///< failure detected -> service back (first control cycle for sg-controld,
                                  ///< respawn for the others); -1 until a recovery has happened
};
struct SupervisorStatusReply {
  std::int32_t status;
  std::int32_t count;
  std::int64_t now_ms;
  std::int32_t run_as_uid;  ///< -1: services keep the supervisor's uid
  std::int32_t pad;
  ProcStatus procs[kMaxProcs];
};

enum class MsgType : std::uint16_t {
  GetSnapshot = 0x5301,
  GetEvents = 0x5302,
  Command = 0x5303,
  GetCycleLog = 0x5304,
  Ping = 0x5305,                 ///< empty request, empty reply: pure message-passing round trip (sg-ipcbench)
  GetSupervisorStatus = 0x5310,  ///< to sg-supervisor
};

struct Header {
  std::uint16_t type;     ///< MsgType; first field, as required by QNX conventions
  std::uint16_t subtype;  ///< reserved, 0
};

struct GetSnapshotReply {
  std::int32_t status;
  Snapshot snapshot;
};

struct GetEventsRequest {
  Header hdr;
  std::uint64_t from_seq;
};
constexpr int kMaxEventsPerReply = 16;
struct GetEventsReply {
  std::int32_t status;
  std::uint32_t count;
  std::uint64_t first_seq;
  std::uint64_t next_seq;
  Event events[kMaxEventsPerReply];
};

/// Operator/gateway command: a flat JSON line (same schema as the simulator).
struct CommandRequest {
  Header hdr;
  char json[512];
};
struct CommandReply {
  std::int32_t status;  ///< 0 ok, otherwise errno-style code
  char error[96];
};

/// Per-cycle timing samples recorded by the control thread (for benchmarks).
struct CycleRecord {
  std::int64_t release_ns;
  std::int32_t wake_latency_ns;
  std::int32_t exec_ns;
  std::int32_t tx_ns;
  std::uint8_t mode;
  std::uint8_t deadline_miss;
  std::uint16_t pad;
};

}  // namespace sg::ipc

#include <type_traits>
// Messages are copied byte-for-byte between processes: no pointers allowed.
// Trivially copyable is necessary but not sufficient (a `const char*` passes
// this check and still dangles in the receiver), so labels inside Snapshot
// use sg::ShortName; tests/test_system.cpp checks a Snapshot survives a
// byte copy with its labels intact.
static_assert(std::is_trivially_copyable_v<sg::Snapshot>, "Snapshot must be trivially copyable");
static_assert(std::is_trivially_copyable_v<sg::Event>, "Event must be trivially copyable");
