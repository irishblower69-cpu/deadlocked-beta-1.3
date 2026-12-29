#!/usr/bin/env bash
# Sets up the public lobby on a NEW rented Ubuntu or Debian server. Run as root, in this folder:
#   ./setup.sh PUBLIC_ADDRESS REGION "LOBBY NAME"      e.g. ./setup.sh lobby.example.com US "Deadlocked USA"
# Never on a home PC: a lobby at home shows the home's address to everybody.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
[ "$(id -u)" = 0 ] || { echo "Run this as root (sudo)." >&2; exit 1; }
[ $# = 3 ] || { sed -n 2,4p "$0" >&2; exit 1; }
[[ "$1" =~ ^[A-Za-z0-9.:-]+$ ]] || { echo "Not an address: $1" >&2; exit 1; }
[[ "$2" =~ ^[A-Z]{2,5}$ ]] || { echo "Not a region code: $2" >&2; exit 1; }
[[ "$3" =~ ^[A-Za-z0-9\ ._-]{1,32}$ ]] || { echo "The name: up to 32 plain letters and numbers." >&2; exit 1; }

apt-get update
apt-get install -y docker.io docker-compose-v2 nftables ufw unattended-upgrades openssl

if [ ! -f .env ]; then
    umask 077
    password="$(openssl rand -hex 32)"
    sed -e "s|@PUBLIC_HOST@|$1|g" -e "s|@REGION@|$2|g" -e "s|@SERVER_NAME@|$3|g" \
        -e "s|@DATABASE_PASSWORD@|$password|g" server.env.template > .env
fi

# SSH first, on the port it really uses, so that the firewall cannot lock you out.
for port in $(sshd -T 2>/dev/null | awk '$1 == "port" { print $2 }' | sort -u); do
    ufw limit "$port/tcp"
    ssh=1
done
[ "${ssh:-}" = 1 ] || { echo "No SSH port found; the firewall was left alone." >&2; exit 1; }
ufw default deny incoming
ufw default allow outgoing
ufw allow 7177/tcp
ufw allow 7770/tcp
ufw allow 7770/udp
ufw --force enable

nft -c -f lobby.nft
install -m 0644 lobby.nft /etc/deadlocked-lobby.nft
cat > /etc/systemd/system/deadlocked-guard.service <<'U'
[Unit]
Description=Flood limits of the Deadlocked lobby
After=ufw.service nftables.service
[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/sbin/nft -f /etc/deadlocked-lobby.nft
[Install]
WantedBy=multi-user.target
U
cat > /etc/sysctl.d/90-deadlocked-lobby.conf <<'U'
net.ipv4.tcp_syncookies = 1
net.ipv4.tcp_max_syn_backlog = 8192
net.core.somaxconn = 4096
net.core.netdev_max_backlog = 8192
U
sysctl --system > /dev/null
systemctl daemon-reload
systemctl enable --now deadlocked-guard.service
dpkg-reconfigure -f noninteractive unattended-upgrades

docker compose -f compose.yml up -d --build
sleep 15
docker compose -f compose.yml ps
docker compose -f compose.yml logs lobby | grep -iE "listening|fingerprint|error" || true
echo "Players connect to $1, port 7177."
