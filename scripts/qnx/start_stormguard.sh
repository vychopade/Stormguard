#!/bin/sh
# Start StormGuard on the QNX target with one command, under the
# supervisor, as an unprivileged user. Also suitable for running at boot
# (docs/QNX.md, "Start at boot").
#
#   cd ~/stormguard && sh start_stormguard.sh                 # car Pico on /dev/ser1
#   sh start_stormguard.sh --sim                              # simulated car on a pty (no Pico)
#   sh start_stormguard.sh --uart /dev/serusb1 --record       # other port; record runs/<time>.sglog
#   sh start_stormguard.sh --args my.args                     # per-car calibration options for sg-controld
#   sh start_stormguard.sh --stand                            # wheels off the ground: AUTO drives straight, no line needed
#
# Calibration: if ./car.args exists (or --args FILE is given), its words
# are passed to sg-controld, e.g. "--line-white 410,395,430 --wheel-mm 65.5"
# (docs/hardware/INTEGRATION_GUIDE.md section 1). --args none skips it.
#   sh start_stormguard.sh --stop
#
# Runs as root (the daemons drop to --run-as, default 1000:1000, after
# opening what they need). Logs to /tmp/stormguard.log.
set -u
cd "$(dirname "$0")" || exit 1
BIN=${SG_BIN:-./bin}
UART=/dev/ser1
RUNAS=1000:1000
SIM=0
SIMCAR=
RECORD=0
STAND=0
ARGS=car.args
LOG=/tmp/stormguard.log

while [ $# -gt 0 ]; do
  case "$1" in
    --sim) SIM=1 ;;
    --uart) UART=$2; shift ;;
    --run-as) RUNAS=$2; shift ;;
    --record) RECORD=1 ;;
    --stand) STAND=1 ;;
    --args) ARGS=$2; shift ;;
    --stop)
      # The supervisor stops its children on SIGTERM.
      for f in /tmp/sg-supervisor.pid /tmp/sg-simlink.pid; do
        [ -s $f ] && kill -TERM "$(cat $f)" 2>/dev/null; rm -f $f
      done
      echo "stopped"; exit 0 ;;
    *) echo "unknown option $1 (see the header of $0)"; exit 2 ;;
  esac
  shift
done

if [ "$(id -u)" != 0 ]; then
  echo "run as root: the daemons start as root and drop to uid ${RUNAS%%:*} themselves"; exit 1
fi
if pidin -f an | grep -q '[s]g-supervisor'; then
  echo "already running; cat /dev/stormguard/processes, or $0 --stop"; exit 1
fi
for b in sg-supervisor sg-controld sg-telemetryd sg-devd; do
  [ -x "$BIN/$b" ] || { echo "missing $BIN/$b (scripts/qnx/deploy_pi.sh copies it)"; exit 1; }
done

if [ $SIM = 1 ]; then
  rm -f /tmp/sg-link
  "$BIN/sg-simlink" --prio 50 --vehicle --link /tmp/sg-link --rwu-to 127.0.0.1:7601 > /tmp/simlink.log 2>&1 &
  echo $! > /tmp/sg-simlink.pid
  i=0; while [ ! -s /tmp/sg-link ] && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
  [ -s /tmp/sg-link ] || { echo "sg-simlink did not start:"; cat /tmp/simlink.log; exit 1; }
  UART=$(cat /tmp/sg-link)
  SIMCAR=--simcar   # telemetry reports source "simcar", never "hardware"
else
  # On a Pi 5 the GPIO14/15 UART driver is not started by the QSTI.
  [ "$UART" = /dev/ser1 ] && [ ! -e /dev/ser1 ] && [ -f start_uart_rpi5.sh ] && sh start_uart_rpi5.sh
  if [ ! -e "$UART" ]; then
    echo "$UART does not exist: start the UART driver first (docs/QNX.md, \"Bringing up the Pi 5 UART\"), or use --sim"
    exit 1
  fi
fi

set -- -d "$UART" --vehicle $SIMCAR
if [ "$ARGS" != none ] && [ -f "$ARGS" ]; then
  # Word splitting is intended: the file holds options separated by spaces or newlines.
  # shellcheck disable=SC2046
  set -- "$@" $(grep -v '^#' "$ARGS")
  echo "calibration options from $ARGS: $(grep -v '^#' "$ARGS" | tr '\n' ' ')"
elif [ "$ARGS" != car.args ] && [ "$ARGS" != none ]; then
  echo "$ARGS not found"; exit 1
fi
if [ $STAND = 1 ]; then
  set -- "$@" --stand
  echo "STAND TEST: AUTO drives straight without a line. Wheels off the ground only."
fi
if [ $RECORD = 1 ]; then
  mkdir -p runs && chown "$RUNAS" runs 2>/dev/null
  set -- "$@" --record "runs/$(date +%Y%m%d-%H%M%S).sglog"
fi
"$BIN/sg-supervisor" --run-as "$RUNAS" -- "$@" > "$LOG" 2>&1 &
echo $! > /tmp/sg-supervisor.pid

i=0; while [ ! -e /dev/stormguard/state ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
if [ ! -e /dev/stormguard/state ]; then
  echo "StormGuard did not come up; log:"; cat "$LOG"; exit 1
fi
sleep 1
cat /dev/stormguard/processes
echo
echo "StormGuard running on $UART$([ $SIM = 1 ] && echo ' (simulated car)'). Log: $LOG"
echo "Console: on the laptop, node dashboard/bridge/server.mjs --runtime <this-ip>:7600"
echo "Try: cat /dev/stormguard/state; cat /dev/stormguard/events; $0 --stop"
