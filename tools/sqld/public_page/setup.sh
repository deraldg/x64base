#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: sets up, or updates, the public SQL page on its own small server
# project: project.x64base.gui
# lane: AIF-215
# owner: member.derald
# status: experimental
# entry: sudo ./setup.sh <the page's name, such as try.example.org> [<the home page's name, such as example.org>]
# invoked_by: manual, on the server, in the folder bundle.sh's file unpacks to
#
# Only for a computer that does nothing else, with Ubuntu 24.04. Run it again with a
# newer bundle to update: the login stays, the programs, page and tables are replaced.
set -euo pipefail
name="${1:-}"
home="${2:-}"   # its www. name comes with it; both must point at this computer
[[ "$name" =~ ^([a-z0-9]([a-z0-9-]*[a-z0-9])?\.)+[a-z]{2,}$ ]] || { echo "usage: sudo ./setup.sh try.example.org   (small letters, no https://)" >&2; exit 2; }
[[ -z "$home" || ( "$home" =~ ^([a-z0-9]([a-z0-9-]*[a-z0-9])?\.)+[a-z]{2,}$ && "$home" != "$name" ) ]] || { echo "The home page needs a name of its own, such as example.org: not $home" >&2; exit 2; }
[[ $EUID -eq 0 ]] || { echo "Run it as root: sudo ./setup.sh $name" >&2; exit 1; }
cd "$(dirname "$0")"
. /etc/os-release
[[ "${VERSION_ID:-}" == 24.04 ]] || { echo "The programs are built for Ubuntu 24.04; this is ${PRETTY_NAME:-another system}" >&2; exit 1; }
[[ ! -d /etc/caddy || ! -s /etc/caddy/Caddyfile || -d /etc/x64base ]] || { echo "This computer already serves a web site with Caddy. Use one that does nothing else." >&2; exit 1; }
mkdir -p /etc/x64base

# A new server has no package lists yet, and may be installing its own updates: wait for it.
apt=(env DEBIAN_FRONTEND=noninteractive apt-get -q -o DPkg::Lock::Timeout=300)
"${apt[@]}" update
"${apt[@]}" install -y caddy liblmdb0 libsodium23 logrotate ufw unattended-upgrades

# Two users that nobody can log in as. The page cannot read the SQL server's files, and
# neither can change a program, a table or its own settings.
for u in x64sqld x64page; do id "$u" >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin "$u"; done

# The one place both may write: the visitors' practice copies.
getent group x64practice >/dev/null || groupadd --system x64practice
for u in x64sqld x64page; do usermod -aG x64practice "$u"; done

systemctl stop x64base-warm x64base-page x64base-sqld 2>/dev/null || true
rm -rf /opt/x64base.new
mkdir -p /opt/x64base.new
cp -r bin page show home COMMIT /opt/x64base.new/
sed -i "s/try\.example\.org/$name/g" /opt/x64base.new/home/index.html
chown -R root:root /opt/x64base.new
chmod -R u=rwX,go=rX /opt/x64base.new   # Caddy reads show/ and home/ itself
rm -rf /opt/x64base.old
[[ ! -d /opt/x64base ]] || mv /opt/x64base /opt/x64base.old
mv /opt/x64base.new /opt/x64base

install -d -m 750 -o root -g x64sqld /etc/x64base /var/lib/x64base-sqld
install -d -m 750 -o root -g x64page /etc/x64base-page
if [[ ! -d /var/lib/x64base-sqld/metadata/identity ]]; then
  rm -f /etc/x64base-page/token
  ( umask 077; /opt/x64base/bin/sqld_new_login /var/lib/x64base-sqld member.ai.webpage /etc/x64base-page/token )
fi
if [[ ! -s /etc/x64base-page/token.edit ]]; then
  rm -f /etc/x64base-page/token.edit
  ( umask 077; /opt/x64base/bin/sqld_new_login --add-writer /var/lib/x64base-sqld member.ai.webeditor /etc/x64base-page/token.edit )
fi
chown -R root:x64sqld /var/lib/x64base-sqld
chmod -R u=rwX,g=rX,o= /var/lib/x64base-sqld
install -d -m 700 -o x64sqld -g x64sqld /var/lib/x64base-sqld/tmp   # marks of queries being stopped
# Reading a table makes a lock file beside it, so the server may make files here. The
# tables are root's, and in a folder with the sticky bit (1770) only root replaces them.
rm -rf /var/lib/x64base-sqld/tables
install -d -m 1770 -o root -g x64sqld /var/lib/x64base-sqld/tables
( cd tables && find . -mindepth 1 -type d ) | while IFS= read -r d; do install -d -m 1770 -o root -g x64sqld "/var/lib/x64base-sqld/tables/$d"; done
( cd tables && find . -type f ) | while IFS= read -r f; do install -m 640 -o root -g x64sqld "tables/$f" "/var/lib/x64base-sqld/tables/$f"; done
chown root:x64page /etc/x64base-page/token /etc/x64base-page/token.edit
chmod 640 /etc/x64base-page/token /etc/x64base-page/token.edit

# For each app that has them, original/ and the copies sqld.json names (gui/web/lib/practice.js).
# The page copies original/ with its modes: a file there is root's, so nobody changes it, and
# the page's own copy of it can be written by the group, which the SQL server is in.
rm -rf /var/lib/x64base-practice
install -d -m 750 -o root -g x64practice /var/lib/x64base-practice
for from in practice/*/; do
  app="$(basename "$from")"; to="/var/lib/x64base-practice/$app"
  install -d -m 755 -o root -g root "$to"
  cp -r "$from" "$to/original"
  chown -R root:root "$to/original"
  chmod -R u=rwX,g=rwX,o=rX "$to/original"
  for n in $(sed -n "s|.*\"$to/\([0-9]*\)/live/dbf\".*|\1|p" sqld.json); do
    install -d -m 770 -o x64page -g x64practice "$to/$n"
    cp -a "$to/original" "$to/$n/live"
    chown -R x64page:x64practice "$to/$n/live"
  done
done

install -m 640 -g x64sqld sqld.json /etc/x64base/sqld.json
install -m 640 -g x64page apps.json /etc/x64base-page/apps.json
{ echo "UIDEF_WEB_PUBLIC=https://$name"; [[ -z "$home" ]] || echo "UIDEF_WEB_HOME=https://$home"; } > /etc/x64base-page/env
sed "s/try\.example\.org/$name/" Caddyfile > /etc/caddy/Caddyfile
if [[ -n "$home" ]]; then
  sed -i "s#redir /home /\$#redir /home https://$home/#" /etc/caddy/Caddyfile
  sed "s/example\.org/$home/" Caddyfile.home >> /etc/caddy/Caddyfile
fi
install -m 644 x64base-sqld.service x64base-page.service x64base-warm.service /etc/systemd/system/
install -m 644 logrotate /etc/logrotate.d/x64base-sqld
systemctl daemon-reload
systemctl enable x64base-sqld x64base-page x64base-warm caddy
systemctl restart x64base-sqld x64base-page
systemctl reload-or-restart caddy
systemctl restart --no-block x64base-warm   # opens every screen once, about two minutes, while the page already answers

# Only SSH and the web page can be reached from outside. SSH first, on the port it really
# uses, so that turning the firewall on cannot lock its owner out.
ssh_ports="$(sshd -T 2>/dev/null | awk '$1 == "port" { print $2 }' || true)"   # a computer without SSH has no sshd
for p in ${ssh_ports:-22} 80 443; do ufw allow "$p/tcp"; done
ufw --force enable
echo "Set up from commit $(cat COMMIT). Open https://$name/sql once the name points at this computer."
[[ -z "$home" ]] || echo "The home page is https://$home"
