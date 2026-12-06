# QNX 8.0 deployment on the Raspberry Pi 5

From an empty microSD card to StormGuard running under QNX on the car.
Design background: [`docs/QNX.md`](../QNX.md). Written 2026-12-04, **before
the Pi has booted QNX**: the steps follow QNX's Quick Start Target Image
(QSTI) guide (read 2026-12-04) and the repository's scripts, which have run
in an x86_64 QNX VM. Where something has not been tried on the Pi it is
marked **🔍 not yet tried on the Pi**.

**Where each command runs** is shown in the heading of every code block:

| Label | Means |
|---|---|
| **[Windows PowerShell]** | PowerShell on your Windows PC |
| **[Windows cmd]** | the classic Command Prompt (`cmd.exe`) |
| **[Git Bash]** | Git Bash on Windows (from Git for Windows), in `C:\Users\Varun\qnx\stormguard` = `/c/Users/Varun/qnx/stormguard` |
| **[Pi, qnxuser]** | SSH session on the Pi, normal user (prompt `qnxuser@qnxpi:~$`) |
| **[Pi, root]** | the same session after `su` (prompt ends in `#`) |

QNX is **not Linux**. Commands that differ: process list is `pidin` (not
`ps aux`), stop a process with `slay <name>` (not `pkill`), system log is
`slog2info` (not `dmesg`/`journalctl`), there is no `systemctl`, no `apt`,
no `sudo` (use `su`). Only commands shown in this guide or in QNX's docs
are used below.

---

## 1. What you need

| Item | Where | Status |
|---|---|---|
| myQNX account + free non-commercial licence | <https://www.qnx.com/getqnx> | done (SDP 8.0 is installed on your PC) |
| QNX Software Center (QSC) for Windows | qnx.com | done |
| QNX SDP 8.0 (`com.qnx.qnx800`) | QSC | installed at `C:\Users\Varun\qnx800` |
| **Pi 5 quick-start image** package `com.qnx.qnx800.quickstart.rpi5` | QSC → install package | **to do** |
| Raspberry Pi Imager for Windows | raspberrypi.com/software | to do |
| Git for Windows (Git Bash) | git-scm.com | done (used for the Dec 4 builds) |
| CMake ≥ 3.20 and Ninja on PATH | cmake.org, ninja-build.org | done (Dec 4 build) |
| Python 3 + `python -m pip install pyserial` | python.org | for the hardware tools |
| Node.js 22 | nodejs.org | for the console |
| microSD card (in the Pi kit, 🔍 check), card reader if the PC has no slot | Pi kit | on arrival |
| Wi-Fi network with a WPA2 **password** (home router or phone hotspot) | — | eduroam / university Wi-Fi with a username will **not** work with this simple config |

## 2. Get the Pi 5 image (Windows, once)

1. Open **QNX Software Center**, sign in, choose your SDP 8.0 installation.
2. Find and install the package **`com.qnx.qnx800.quickstart.rpi5`**
   (QNX's guide names it; the Pi 4 one is `…quickstart.rpi4`).
3. The image file is called `qnx_sdp8.0_rpi5_quickstart_YYYYMMDD.img`
   (QNX's guide). QNX documents the Linux location as an `images` folder in
   the SDP install; on Windows, search `C:\Users\Varun` for
   `qnx_sdp8.0_rpi5_quickstart`. If it is a `.zip`, extract it.

🔍 QNX's guide does not mention the Pi 5 **1 GB** model specifically; it
says the QSTI supports "Raspberry Pi 4 and 5". The first boot (§4) is the
test.

## 3. Prepare the microSD card (Windows)

1. Insert the card. Start **Raspberry Pi Imager**.
2. **Device:** Raspberry Pi 5. **Operating system:** scroll down to
   **Use custom** and pick the `.img`. **Storage:** the SD card (check the
   size so you do not overwrite another drive).
3. When asked **"Use OS customisation?" choose NO** (QNX's guide), then
   confirm **YES** to write. This erases the card.
4. When it finishes, take the card out and put it back in. Windows shows a
   small FAT32 drive (the **boot partition**). If Windows offers to
   format another partition, click **Cancel**: that partition is QNX's.
5. On the boot partition, create **`wpa_supplicant.conf`** (QNX's guide).
   Use VS Code or Notepad++ and save with **LF line endings** and no `.txt`
   extension (in Notepad: "Save as type: All files"):

   ```
   network={
     ssid="YOUR_WIFI_NAME"
     key_mgmt=WPA-PSK
     psk="YOUR_WIFI_PASSWORD"
   }
   ```

   Use the network the **laptop** will be on for the demo. A phone hotspot
   is the most portable choice; some guest/university networks block
   laptop-to-device traffic ("client isolation").
6. Eject the card in Windows, then remove it.

## 4. First boot (Pi alone, nothing wired to its header)

1. Pi in its case, **lid off**, Active Cooler fitted (`BUILD_GUIDE.md` §6).
2. Card in. Power with the **kit's own USB-C power supply** for this first
   boot (it is a known-good supply). Wait about 1–2 minutes (estimate).
3. Find the Pi. **[Windows PowerShell]**
   ```powershell
   ping qnxpi.local
   ```
   `qnxpi` is the image's default host name (QNX's guide). If it does not
   answer, look for a new device in your router's or hotspot's client list.
4. Log in. **[Windows PowerShell]**
   ```powershell
   ssh -m hmac-sha2-256 qnxuser@qnxpi.local
   ```
   Password `qnxuser`. QNX's guide gives the `-m hmac-sha2-256` option for
   Windows' OpenSSH; Git Bash's ssh may not need it. To avoid typing it,
   add to `C:\Users\Varun\.ssh\config`:
   ```
   Host qnxpi.local
     User qnxuser
     MACs hmac-sha2-256
   ```
5. Change the two default passwords right away (the car will be on a
   shared network). **[Pi, qnxuser]**
   ```sh
   passwd            # qnxuser's password
   su                # default root password: root (QNX's guide)
   passwd            # now root's password
   exit
   ```
6. Record the system for the evidence log. **[Pi, qnxuser]**
   ```sh
   uname -a
   pidin info        # CPU and memory: confirms the 1 GB board runs QNX
   ifconfig bcm0     # Wi-Fi interface and address (QNX's guide)
   cat /dev/thermal  # temperature (QNX's guide)
   id                # your uid and gid: note them for --run-as (§9)
   ```
   Copy the output into `benchmarks/results/pi-bringup-<date>.txt` later.

✅ **Pass:** you are logged in, `uname -a` names QNX 8.0 and aarch64,
`pidin info` shows the memory. ❌ If the Pi does not boot, see
[`TROUBLESHOOTING.md`](TROUBLESHOOTING.md) §1. **Deadline from the project
plan: if the Pi does not run QNX by the end of Dec 8, the QNX VM is the
fallback platform** (`docs/QNX.md`, "Without a Pi").

## 5. UART check: is the Pi's serial console on pins 8/10? (🔍 must do once)

QNX's QSTI guide connects a USB-TTL serial **console** to header pins 8 and
10, and says that console logs in as **root without a password**. StormGuard
uses the **same pins** for the Pico link (`/dev/ser1`). If a shell is
listening there, the Pico's binary frames would be fed into it. Check
before connecting the Pico's UART wires. **[Pi, root]**

```sh
ls /dev/ser*
pidin ar | grep -i ser
```

`pidin ar` lists every process with its arguments. Read the output:

* A line with `devc-serpl011…` is the UART **driver**. That is fine and
  needed. Note its full arguments.
* Any **other** process that names `/dev/ser1` (for example a shell such as
  `ksh`, or `login`/`tinit`) is a console on that UART. **That must be
  removed before the Pico is connected.**

If you find a console process: do **not** edit system files by guesswork.
Save the outputs and send them to Claude in the project:

```sh
pidin ar > /tmp/pidin-ar.txt
ls -l /dev/ser* >> /tmp/pidin-ar.txt
```
**[Git Bash]** `scp -o MACs=hmac-sha2-256 qnxuser@qnxpi.local:/tmp/pidin-ar.txt .`

The fix is to stop that one startup line (in the image's startup scripts;
QNX's guide names `/usr/etc/post_startup.sh` for additions) and reboot;
the exact line depends on the image. Two fallbacks exist if it cannot be
removed: the Pi 5's other UARTs (driver options not verified on QNX), or
the USB CDC link (`devc-serusb`, `/dev/serusb1`), which needs a one-line
firmware change (`Serial1` → `Serial`, `docs/QNX.md`). Neither is needed
if the check is clean.

**If there is no `/dev/ser1`** at all, the driver for GPIO14/15 must be
started. `docs/QNX.md` ("Bringing up the Pi 5 UART") lists the commands
from our research notes. 🔍 They have **not** been run on a Pi; compare them
with the image's own startup script before using them.

✅ **Pass:** `/dev/ser1` exists and only the `devc-serpl011…` driver uses it.

**Result 2026-12-06 (4 GB Pi 5, QSTI 20260902):** no console on pins 8/10. The
image starts only `/dev/ser10` (debug connector, where `login` runs) and no
`/dev/ser1`; `scripts/qnx/start_uart_rpi5.sh` starts UART0 as `/dev/ser1`
(`start_stormguard.sh` runs it when needed). Root SSH on the QSTI is off
(`PermitRootLogin no` in `/etc/ssh/sshd_config.d/98-qnx_qsti.conf`); `/etc` is
writable (`/system` → `/usr`). `/bin/sh` is ksh: run `sh -n` on new scripts there.

**Wi-Fi and clock (2026-12-06):** the image copies `/boot/wpa_supplicant.conf`
over `/data/var/etc/settings/wpa_supplicant.conf` at boot, so a network set
only in the settings file is forgotten after a reboot (seen on this Pi).
`scripts/qnx/wifi_setup.sh` (as root) asks for the network and password and
writes both (Wi-Fi came back after a reboot, 2026-12-06). The Pi 5 has no clock battery and the image only syncs time when
the clock reads before 2001; a dhcpcd hook added on the Pi,
`/system/etc/dhcpcd/dhcpcd-hooks/30-stormguard-ntp`, runs `ntpdate` whenever
DHCP binds (checked after a reboot). The image also starts `vncserv` with the
default password `qnxuser`: change it (`vncserv -password=…` as root) or stop
it on shared networks.

## 6. Cross-compile StormGuard on Windows

The QNX build ran on this PC on 2026-12-04 (`PLAN.md` §5). Use the CMake
build: it produces everything `deploy_pi.sh` copies, including
`sg-simlink` (the simplified `build_direct.sh` does not build `sg-simlink`).

**[Windows cmd]**
```bat
call C:\Users\Varun\qnx800\qnxsdp-env.bat
cd C:\Users\Varun\qnx\stormguard
bash scripts/build_qnx.sh
```

`qnxsdp-env.bat` sets `QNX_HOST`/`QNX_TARGET` and puts `qcc` on PATH;
`bash` is Git's bash (it inherits those variables). Expected end of the
output:

```
built (aarch64le):
… build-qnx/qnx/sg-controld
… build-qnx/qnx/sg-telemetryd
… build-qnx/qnx/sg-load
… build-qnx/qnx/sg-devd
… build-qnx/qnx/sg-supervisor
on-target tests: build-qnx/tests/sg_tests
```

Zero warnings: the build uses `-Werror`, so any warning stops it. If CMake
complains about a generator, make sure `ninja` is on PATH
(`ninja --version`).

## 7. Transfer to the Pi and run the unit tests on QNX

**[Git Bash]**, in the repo:
```sh
SG_SSH_OPTS="-o MACs=hmac-sha2-256" scripts/qnx/deploy_pi.sh qnxpi.local
```

`deploy_pi.sh` creates `~/stormguard/{bin,runs,scenarios,results}` on the
Pi, copies the binaries, the scenarios and the shell scripts (taken from
git so they keep LF line endings), sets execute permission, runs
`bin/sg_tests` **on the Pi** and saves the output in
`benchmarks/results/qnx-tests-<date>.txt`. It asks for qnxuser's password
a few times (use an SSH key to avoid that: `ssh-keygen`, then append your
`.pub` to `~/.ssh/authorized_keys` on the Pi).

Expected last line of the test output (the count is whatever `sg_tests`
has today; 77 on 2026-12-04):

```
77 test cases, 0 failed
```

✅ **Pass:** 0 failed. This closes milestone M3 ("`sg_tests` passes on the
Pi under QNX"). Commit the saved transcript.

## 8. QNX feature test with the simulated car (no wiring needed)

Proves `/dev/stormguard`, the supervisor's crash/hang restart and least
privilege **on the Pi**, before any hardware is connected.
**[Pi, root]**
```sh
cd ~qnxuser/stormguard 2>/dev/null || cd /home/qnxuser/stormguard
sh qnx_features_test.sh 1000:1000 | tee results/features-$(date +%Y%m%d).txt
```

Use `uid:gid` from `id` (§4) instead of `1000:1000` if qnxuser's ids
differ. Every line must read `PASS`; the exit status is the number of
FAILs. Copy the file back with `collect_pi_results.sh` (§12).

## 9. Start and stop StormGuard on the car

Prerequisites: §5 passed, the car Pico flashed and wired, U1–U3 connected
(`WIRING_GUIDE.md` §1), the Pico's USB plugged into the Pi.

**Start (supervised, unprivileged).** **[Pi, root]**
```sh
cd /home/qnxuser/stormguard
sh start_stormguard.sh --record      # checks /dev/ser1, starts the supervisor, prints the process table
```

`start_stormguard.sh` (copied by `deploy_pi.sh`) starts `sg-supervisor`,
which starts `sg-controld --heartbeat`, `sg-telemetryd` (TCP 7600) and
`sg-devd` (`/dev/stormguard`), each opening what it needs as root and then
dropping to uid 1000. If `car.args` exists in the same folder, its
calibration options are passed to `sg-controld` (`INTEGRATION_GUIDE.md`
§1). `--record` writes `runs/<time>.sglog`, the raw link log used by the
calibration and benchmark tools. `--sim` runs against a simulated car;
`--stop` stops everything. Log: `/tmp/stormguard.log`.

The same by hand:
```sh
mkdir -p runs && chown qnxuser runs
bin/sg-supervisor --run-as 1000:1000 -- -d /dev/ser1 --vehicle $(grep -v '^#' car.args 2>/dev/null) \
    --record runs/$(date +%Y%m%d-%H%M%S).sglog > /tmp/stormguard.log 2>&1 &
sleep 3
cat /dev/stormguard/processes
```

**Stop.** **[Pi, root]**
```sh
sh start_stormguard.sh --stop     # or: slay sg-supervisor (SIGTERM stops its children)
pidin | grep sg-          # nothing left
```

**Without the supervisor** (debugging only; two shells). **[Pi, root]**
```sh
bin/sg-controld -d /dev/ser1 --vehicle --record runs/debug.sglog &
bin/sg-telemetryd --port 7600 &
```

## 10. Start the console on the laptop

**[Windows PowerShell]**, in the repo:
```powershell
cd C:\Users\Varun\qnx\stormguard\dashboard
npm ci            # once
npm run build     # once after each pull
node bridge/server.mjs --runtime qnxpi.local:7600 --lat 53.55 --lon -113.49
```

Open <http://localhost:8080>. The top bar must say **HARDWARE** (not
SIMULATION). `--lat/--lon` (Edmonton) enable the advisory forecast;
without internet it is simply missing.

**Roadside unit on Windows.** The bridge's own `--rwu` option opens the
serial port in a way that works on Linux and macOS **but not Windows**
(`dashboard/bridge/rwu.mjs`). On Windows run the forwarder in a second
PowerShell window instead:

```powershell
python -m pip install pyserial          # once
python scripts\hw\rwu_forward.py COM5 qnxpi.local:7601
```

Find `COM5` in Device Manager → Ports (COM & LPT) → "USB Serial Device"
(plug the RWU Pico in and watch which one appears). The car's console then
shows the roadside unit `alive`.

## 11. Verify IPC, scheduling and timing on the Pi

**[Pi, qnxuser]** (any user can read these):

```sh
cat /dev/stormguard/processes   # three children, restarts=0, heartbeat age small
cat /dev/stormguard/state       # mode, reason, surface class, speed cap
cat /dev/stormguard/timing      # measured=1, wake latency, deadline misses
pidin | grep sg-                # threads and their priorities
```

`/dev/stormguard/*` is served by `sg-devd`, which asks `sg-controld` over
QNX message passing (`MsgSend` to the name `sg-controld` attached with
`name_attach`) for every read, so a correct answer proves the IPC path.

**Thread priorities.** In `pidin`'s output the priority column shows a
number and a letter: `f` = FIFO, `r` = round robin, `o` = other. Expected
for `sg-controld` (`docs/QNX.md`):

| Thread | Expected |
|---|---|
| rx (UART receive) | `42f` |
| control (50 Hz) | `40f` |
| server, recorder, rwu listener | low, `o` or inherited from the client |

🔍 The exact `pidin` column layout has not been seen on the Pi; if the
priority column is not obvious, send the output.

**Kill/hang drills** (wheels on the stand): `COMPONENT_TESTING.md` T13 and
`INTEGRATION_GUIDE.md` §4.

## 12. Bring results back to the PC

**[Git Bash]**
```sh
SG_SSH_OPTS="-o MACs=hmac-sha2-256" scripts/hw/collect_pi_results.sh qnxpi.local
```
Copies `~/stormguard/results` and `~/stormguard/runs/*.sglog` into
`benchmarks/results/pi-<date-time>/`, writes `summary.{json,md,csv}` for
benchmark runs and a decoded `*.frames.csv` + `*.summary.txt` for every
recording. Nothing on the Pi is deleted.

## 13. Optional: start at boot

Only after everything works by hand. QNX's guide names
`/usr/etc/post_startup.sh` (run as root at the end of start-up) as the
place for additions. 🔍 Not tried. Add one line at the end, **after**
anything that starts the UART driver:

```sh
sh /home/qnxuser/stormguard/start_stormguard.sh > /tmp/stormguard-boot.log 2>&1 &
```

Keep a copy of the original file first (`cp post_startup.sh post_startup.sh.orig`).
For the demo, starting by hand is fine and easier to explain on video.
