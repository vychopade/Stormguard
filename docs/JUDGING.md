# Judging criteria matrix

QNX Global Hackathon, Automotive & Mobility category. The four criteria are
equally weighted. The status column is honest as of 2026-12-03.

| Criterion | What judges look for | What StormGuard shows | Evidence | Status |
|---|---|---|---|---|
| **Technological implementation** | Working system on QNX; quality; real-time | Two-processor safety architecture; deterministic 50 Hz loop on QNX timer pulses; message-passing IPC; MCU watchdog; exact record/replay; 49 unit tests + 5 scenarios + 5 replay checks, sanitizer-clean; CI | `docs/QNX.md`, `tests/`, `.github/workflows/ci.yml` | Core and sim done. **QNX build and on-device run pending** |
| **Design** | Usability, look, clarity | Engineering console with explained decisions, factor breakdown, honest empty and disconnected states; physical lamps on the bench | `docs/DESIGN_SYSTEM.md`, `docs/img/` | Done in simulation; to recheck with hardware data |
| **Potential impact** | Real problem, credible path | Winter road icing; driver-assist speed limiting before 0 °C is reached; low-cost sensing; transparent limits | `docs/HAZARD_MODEL.md`, `README.md` | Written |
| **Innovation & AI creativity** | Novel approach | Freeze-point prediction from the surface trend, combined with moisture evidence; redundancy-aware fusion with a confidence that drives a Degraded mode; advisory forecast fused without trusting it | `docs/HAZARD_MODEL.md` | Done |
| **Bonus: best use of QNX technologies** | Meaningful QNX use | Pulses + absolute timers, FIFO priorities, priority inheritance, `name_attach` IPC with client-priority servers, process isolation demo, `TraceEvent`, scheduling benchmark matrix | `docs/QNX.md`, `scripts/bench/` | Code written; **measurements pending** |

## Submission requirements

| Requirement | Plan | Status |
|---|---|---|
| Video < 3 min on YouTube, running on the device | `demo/script.md` (2:50) | Pending hardware |
| Public repo with an OSI licence | Apache-2.0 in `LICENSE` | Local repo; **publishing waits for owner approval** |
| Build instructions with QNX version, target, toolchain | `README.md`, `docs/QNX.md` | Written |
| New work after Nov 2, 2026 | All commits are from 2026-12-03 onward | Yes |
