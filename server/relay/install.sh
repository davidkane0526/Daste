#!/bin/sh
# Install or update the Daste relay on a Linux server with systemd.
# Usage: sudo sh install.sh [port]        (default port 7443)
set -eu
PORT="${1:-7443}"
case "$PORT" in ''|*[!0-9]*) echo "Port must be a number" >&2; exit 1;; esac
if [ "$PORT" -lt 1 ] || [ "$PORT" -gt 65535 ]; then echo "Port must be 1-65535" >&2; exit 1; fi
if [ "$(id -u)" -ne 0 ]; then echo "Run with sudo" >&2; exit 1; fi
command -v python3 >/dev/null 2>&1 || { echo "python3 is required (apt install python3 / yum install python3)" >&2; exit 1; }
command -v systemctl >/dev/null 2>&1 || { echo "systemd is required" >&2; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"

id daste-relay >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin daste-relay 2>/dev/null \
  || useradd -r -M -s /sbin/nologin daste-relay
install -d -m 0755 /opt/daste-relay
install -m 0644 "$HERE/daste_relay.py" /opt/daste-relay/daste_relay.py
install -d -m 0750 -o root -g daste-relay /etc/daste-relay
if [ ! -s /etc/daste-relay/key ]; then
  python3 /opt/daste-relay/daste_relay.py --new-key > /etc/daste-relay/key
fi
chown root:daste-relay /etc/daste-relay/key
chmod 0640 /etc/daste-relay/key
sed "s/@PORT@/$PORT/" "$HERE/daste-relay.service" > /etc/systemd/system/daste-relay.service
systemctl daemon-reload
systemctl enable daste-relay >/dev/null 2>&1
systemctl restart daste-relay

if command -v ufw >/dev/null 2>&1 && ufw status 2>/dev/null | grep -q "Status: active"; then
  ufw allow "$PORT/tcp" >/dev/null && echo "ufw: opened $PORT/tcp"
elif command -v firewall-cmd >/dev/null 2>&1 && firewall-cmd --state >/dev/null 2>&1; then
  firewall-cmd --permanent --add-port="$PORT/tcp" >/dev/null && firewall-cmd --reload >/dev/null && echo "firewalld: opened $PORT/tcp"
fi

sleep 1
if systemctl is-active --quiet daste-relay; then
  echo
  echo "Daste relay is running on TCP port $PORT."
  echo "Access key (enter it in Daste on both computers; keep it private):"
  cat /etc/daste-relay/key
  echo
  echo "Also allow TCP $PORT in your cloud provider's security group."
else
  echo "The service did not start. See: journalctl -u daste-relay -n 50" >&2
  exit 1
fi
