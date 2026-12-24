#!/bin/bash
# Build and install the TD-4210D driver, then add the "Brother_Labels" queue. Run with sudo, printer plugged in and on.
set -euo pipefail
if [ "$(id -u)" != 0 ] || [ -z "${SUDO_USER:-}" ]; then echo "Run: sudo ./install.sh"; exit 1; fi
cd "$(dirname "$0")"
xcode-select -p >/dev/null 2>&1 || { echo "Apple's command line tools are needed. Run: xcode-select --install"; exit 1; }
queue=Brother_Labels
# Build as the normal user, so build/ is not left owned by root.
sudo -u "$SUDO_USER" make
uri=$(lpinfo -v 2>/dev/null | awk '/usb:\/\/Brother\/TD-4210D/ && !u {u=$2} END {print u}')
[ -n "$uri" ] || { echo "Printer not found: plug it in, switch it on, run this again."; exit 1; }
install -d -o root -g wheel -m 755 /Library/Printers/TD4210D
install -o root -g wheel -m 755 build/rastertotd4 /Library/Printers/TD4210D/rastertotd4
lpadmin -p "$queue" -E -v "$uri" -P build/td4210d.ppd -D "Brother Labels" -o printer-is-shared=false
echo "Installed: $queue"
