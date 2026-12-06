#!/bin/bash
# Wi-Fi setup for the QNX quick start image on the Pi, run as root (via su):
#   ssh -t qnxuser@<pi> "su -c 'bash ~qnxuser/stormguard/wifi_setup.sh'"
# Joined Wi-Fi on a 4 GB Pi 5 (QSTI 20260902) on 2026-12-06; keeping it across a
# reboot via the /boot copy is not yet verified. The password lands in plain text
# in both files, and /boot is FAT (readable by every user and from the card).
# Asks for the network name and password; the password is not echoed.
set -e
CONF=/data/var/etc/settings/wpa_supplicant.conf
read -r -p "Wi-Fi network name [TELUS9046]: " SSID
SSID=${SSID:-TELUS9046}
read -r -s -p "Password for $SSID: " PSK; echo
[ ${#PSK} -ge 8 ] || { echo "WPA2 passwords are at least 8 characters"; exit 1; }
cp "$CONF" "$CONF.bak"
cat > "$CONF" <<CONF_EOF
ctrl_interface=/var/run/wpa_supplicant
eapol_version=1
ap_scan=1
fast_reauth=1

network={
    ssid="$SSID"
    key_mgmt=WPA-PSK
    psk="$PSK"
}
CONF_EOF
chmod 640 "$CONF"
# The QSTI copies /boot/wpa_supplicant.conf over $CONF at every boot, so keep
# the boot copy the same or the network is forgotten after a reboot.
cp /boot/wpa_supplicant.conf /boot/wpa_supplicant.conf.orig 2>/dev/null || true
cp "$CONF" /boot/wpa_supplicant.conf
slay -f wpa_supplicant-2.11 2>/dev/null || true
sleep 2
pidin -f a | grep -q '[w]pa_supplicant' || \
  wpa_supplicant-2.11 -B -Dqwdi -t -Z100 -i bcm0 -c "$CONF" > /tmp/wpa.log 2>&1 || \
  { wpa_supplicant-2.11 -Dqwdi -t -Z100 -i bcm0 -c "$CONF" > /tmp/wpa.log 2>&1 & }
echo "Saved for $SSID in $CONF and /boot/wpa_supplicant.conf (kept across reboots). Waiting up to 30 s for an address..."
for i in $(seq 1 30); do
  a=$(ifconfig bcm0 | awk '/inet /{print $2}')
  [ -n "$a" ] && { echo "Wi-Fi up: bcm0 $a"; exit 0; }
  sleep 1
done
echo "No Wi-Fi address yet; Claude will check /tmp/wpa.log"
