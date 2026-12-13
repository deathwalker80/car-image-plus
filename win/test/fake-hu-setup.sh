#!/bin/sh
# Car Image Plus - a fake NBT EVO for the end-to-end test of the Windows program's core (win/test): sshd on 127.0.0.1:2222
# with root login by password, "on -f NODE CMD..." that runs CMD here, /net/hu-omap -> / and /net/hu-jacinto, a mount
# that accepts "mount -o remount rw /net/hu-omap/fs/sda0" (the rest goes to the real one). The F60 tree at the real
# paths is laid out by plugin/test/plugin_host.sh (run it first). Throw-away container only: it changes root's password.
set -e
PASS="$1"
echo "root:$PASS" | chpasswd
mkdir -p /run/sshd /net/hu-jacinto
[ -e /net/hu-omap ] || ln -s / /net/hu-omap
cat > /usr/local/bin/on <<'X'
#!/bin/sh
# QNX "on -f NODE cmd...": here every node is this machine
[ "$1" = "-f" ] && shift 2
exec "$@"
X
chmod 755 /usr/local/bin/on
cat > /usr/local/sbin/mount <<'X'
#!/bin/sh
if [ "$*" = "-o remount rw /net/hu-omap/fs/sda0" ]; then echo "fake remount rw /fs/sda0"; exit 0; fi
exec /usr/bin/mount "$@"
X
chmod 755 /usr/local/sbin/mount
cat > /tmp/sshd_cip.conf <<'X'
Port 2222
ListenAddress 127.0.0.1
PermitRootLogin yes
PasswordAuthentication yes
KbdInteractiveAuthentication yes
UsePAM yes
HostKey /etc/ssh/ssh_host_ed25519_key
HostKey /etc/ssh/ssh_host_rsa_key
PidFile /tmp/sshd_cip.pid
Subsystem sftp /usr/lib/openssh/sftp-server
X
ssh-keygen -A >/dev/null
[ -f /tmp/sshd_cip.pid ] && kill "$(cat /tmp/sshd_cip.pid)" 2>/dev/null || true
/usr/sbin/sshd -f /tmp/sshd_cip.conf
echo "fake head unit on 127.0.0.1:2222"
