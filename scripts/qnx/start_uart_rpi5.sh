#!/bin/sh
# Start the Raspberry Pi 5 UART0 (GPIO14 = pin 8 TX, GPIO15 = pin 10 RX) as
# /dev/ser1 on the QNX 8.0 quick start image. Run as root. Does nothing if
# /dev/ser1 already exists.
#
# Verified on a 4 GB Pi 5, QSTI 20260902, 2026-12-06: the pins read back as
# TXD0/RXD0 and /dev/ser1 appears; the QSTI's login console stays on the
# debug connector (/dev/ser10). The driver line is the one QNX's Pi 5 BSP
# docs give for UART0 on GPIO14/15; RP1 interrupt 25 is UART0 (the QSTI's
# own post_startup.sh enables 43,45 for UART2/UART4 the same way).
set -u
[ -e /dev/ser1 ] && { echo "/dev/ser1 already exists"; exit 0; }
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
msix-rp1 --mode=config 25 || exit 1
gpio-rp1 set 14,15 a4 || exit 1
devc-serpl011-rpi5 -b115200 -c50000000 -e -F -u1 0x1f00030000,185 < /dev/null > /dev/null 2>&1 &
waitfor /dev/ser1 5 || { echo "/dev/ser1 did not appear"; exit 1; }
echo "/dev/ser1 started (UART0, pins 8/10)"
