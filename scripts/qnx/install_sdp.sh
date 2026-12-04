#!/usr/bin/env bash
# Unattended install of the QNX Software Center (QSC) and QNX SDP 8.0 on an
# x86_64 Ubuntu 22.04/20.04 host (the hosts QNX lists for SDP 8.0), following
# QNX's "headless installation" documentation for Linux.
#
# Prerequisites (done once, by the owner, in a browser):
#   1. myQNX account, and a free non-commercial SDP 8.0 licence from
#      https://www.qnx.com/getqnx, accepted and deployed in the account.
#   2. The QSC "Linux Hosts" installer URL, copied from qnx.com
#      (Developers > QNX Software Center). QNX gives no CLI way to find it.
#
# Usage:
#   export MYQNX_USER=... MYQNX_PASSWORD=... QSC_INSTALLER_URL=... [QNX_LICENSE_KEY=...]
#   scripts/qnx/install_sdp.sh            # installs to ~/qnxinstall and ~/qnx800
#
# Running the installer accepts the QNX licence terms (agree-to-license-terms):
# read them first. Credentials go to qnxsoftwarecenter_clt through an options
# file (mode 600, deleted on exit), because the CLI logs passwords given on
# the command line in cleartext.
set -euo pipefail
: "${MYQNX_USER:?set MYQNX_USER}" "${MYQNX_PASSWORD:?set MYQNX_PASSWORD}" "${QSC_INSTALLER_URL:?set QSC_INSTALLER_URL}"
QSC_DIR="${QSC_DIR:-$HOME/qnxinstall}"
SDP_DIR="${SDP_DIR:-$HOME/qnx800}"
SDP_PACKAGE="${SDP_PACKAGE:-com.qnx.qnx800}"   # SDP 8.0 package ID as named on QNX's QSTI install page

work="$(mktemp -d)"; chmod 700 "$work"
trap 'rm -rf "$work"' EXIT
mkdir -p "$HOME/.qnx"

echo "== logging in to myQNX"
curl -sS --fail --cookie-jar "$work/cookies" \
  --form-string "userlogin=$MYQNX_USER" --form-string "password=$MYQNX_PASSWORD" \
  -X POST https://www.qnx.com/account/login.html -o "$work/login.html"

echo "== downloading the QSC installer"
curl -sS --fail -L --cookie "$work/cookies" "$QSC_INSTALLER_URL" -o "$work/qnx-setup-lin.run"
echo "   sha256: $(sha256sum "$work/qnx-setup-lin.run" | cut -d' ' -f1)  <- compare with the value on qnx.com"
chmod a+x "$work/qnx-setup-lin.run"

echo "== installing QSC to $QSC_DIR (accepts the licence terms)"
"$work/qnx-setup-lin.run" force-override disable-auto-start agree-to-license-terms "$QSC_DIR"
clt="$(find "$QSC_DIR" -maxdepth 3 -name qnxsoftwarecenter_clt -type f | head -n1)"
[[ -x "$clt" ]] || { echo "error: qnxsoftwarecenter_clt not found under $QSC_DIR" >&2; exit 1; }

opts="$work/creds.opts"; umask 077
printf -- '-myqnx.user\n%s\n-myqnx.password\n%s\n' "$MYQNX_USER" "$MYQNX_PASSWORD" > "$opts"

echo "== licence"
if [[ -n "${QNX_LICENSE_KEY:-}" ]]; then
  "$clt" @"$opts" -syncLicenseKeys -addLicenseKey "$QNX_LICENSE_KEY" -listLicenseKeys
else
  "$clt" @"$opts" -syncLicenseKeys -activateAll -listLicenseKeys
fi

echo "== mirroring package metadata"
"$clt" @"$opts" -mirror

echo "== installing $SDP_PACKAGE to $SDP_DIR"
"$clt" @"$opts" -cleanInstall -destination "$SDP_DIR" -installBaseline "$SDP_PACKAGE"
"$clt" @"$opts" -destination "$SDP_DIR" -updateAll

echo
echo "done. Next:"
echo "  source $SDP_DIR/qnxsdp-env.sh && scripts/build_qnx.sh"
echo "Keep ~/.qnx/license/: QNX says losing it means losing use of the products."
