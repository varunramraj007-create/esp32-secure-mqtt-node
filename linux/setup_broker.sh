#!/usr/bin/env bash
# setup_broker.sh - turn an Ubuntu machine into a secure MQTT broker for sub3.
#
#   sudo ./setup_broker.sh                 first run: install + certificates + logins
#   sudo ./setup_broker.sh --ip 192.168.1.50 --host dell
#   sudo ./setup_broker.sh --renew-server  new server certificate (same CA: boards keep working)
#   sudo ./setup_broker.sh --show          print the board settings again
#
# What it does (safe to run again; existing CA and passwords are kept):
#   1. installs mosquitto + mosquitto-clients + openssl
#   2. creates YOUR OWN certificate authority (CA) and a server certificate for
#      this machine's IP and hostname - the ESP32 trusts only that CA
#   3. creates two logins: "esp32" for boards, "admin" for you / Home Assistant
#   4. limits each board to its own topics (ACL)
#   5. opens port 8883 (MQTT over TLS) - there is NO unencrypted port
#   6. configures `espctl` for the user who ran sudo
set -euo pipefail
umask 077               # new files private by default; public ones are chmod-ed explicitly

DIR=/etc/mosquitto/espnode
CONF=/etc/mosquitto/conf.d/espnode.conf
PORT=8883
CA_DAYS=3650           # 10 years
SERVER_DAYS=825        # ~2 years (renew with --renew-server)
DEVICE_USER=esp32
ADMIN_USER=admin

IP=""
HOST="$(hostname -s)"
RENEW=0
SHOW_ONLY=0

die()  { echo "setup_broker: $*" >&2; exit 1; }
step() { printf '\n==> %s\n' "$*"; }

usage() {
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'
    exit "${1:-0}"
}

parse_args() {
    while [[ $# -gt 0 ]]; do
        case "$1" in
            --ip)           [[ $# -ge 2 ]] || die "--ip needs an address"; IP="$2"; shift 2 ;;
            --host)         [[ $# -ge 2 ]] || die "--host needs a name"; HOST="$2"; shift 2 ;;
            --renew-server) RENEW=1; shift ;;
            --show)         SHOW_ONLY=1; shift ;;
            -h|--help)      usage 0 ;;
            *)              echo "unknown option: $1" >&2; usage 1 ;;
        esac
    done
    [[ -n "$IP" ]] || IP="$(hostname -I 2>/dev/null | awk '{print $1}')"
    valid_ipv4 "$IP" || die "could not find this machine's IPv4 address (got '$IP'); use --ip"
    [[ "$HOST" =~ ^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$ ]] || die "bad --host name: $HOST"
}

valid_ipv4() {
    local IFS=. octet
    [[ "$1" =~ ^[0-9]{1,3}(\.[0-9]{1,3}){3}$ ]] || return 1
    for octet in $1; do (( 10#$octet <= 255 )) || return 1; done
}

install_packages() {
    step "Installing mosquitto, mosquitto-clients, openssl"
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq mosquitto mosquitto-clients openssl >/dev/null
}

make_ca() {
    if [[ -s "$DIR/ca.key" && -s "$DIR/ca.crt" ]]; then
        echo "keeping the existing CA (boards already trust it)"
        return
    fi
    step "Creating your certificate authority (CA)"
    openssl ecparam -name prime256v1 -genkey -noout -out "$DIR/ca.key"
    openssl req -x509 -new -key "$DIR/ca.key" -sha256 -days "$CA_DAYS" \
        -subj "/CN=espnode MQTT CA" \
        -addext "basicConstraints=critical,CA:TRUE,pathlen:0" \
        -addext "keyUsage=critical,keyCertSign,cRLSign" \
        -out "$DIR/ca.crt"
}

# true if the existing server certificate names this IP and hostname
cert_matches() {
    openssl x509 -in "$DIR/server.crt" -noout -checkip "$IP" 2>/dev/null | grep -q "does match" &&
    openssl x509 -in "$DIR/server.crt" -noout -checkhost "$HOST" 2>/dev/null | grep -q "does match"
}

make_server_cert() {
    if [[ -s "$DIR/server.crt" && $RENEW -eq 0 ]]; then
        if cert_matches; then
            echo "keeping the existing server certificate (use --renew-server to replace it)"
            return
        fi
        echo "WARNING: the server certificate is not for $IP / $HOST: making a new one."
        echo "         Boards keep trusting it (same CA), but update their broker address."
    fi
    step "Creating the server certificate for $IP / $HOST"
    local ext
    ext="$(mktemp)"
    printf '%s\n' \
        "basicConstraints=critical,CA:FALSE" \
        "keyUsage=critical,digitalSignature,keyAgreement" \
        "extendedKeyUsage=serverAuth" \
        "subjectAltName=IP:$IP,DNS:$HOST,DNS:$HOST.local,DNS:localhost,IP:127.0.0.1" > "$ext"
    openssl ecparam -name prime256v1 -genkey -noout -out "$DIR/server.key"
    openssl req -new -key "$DIR/server.key" -subj "/CN=$HOST" -out "$DIR/server.csr"
    openssl x509 -req -in "$DIR/server.csr" -CA "$DIR/ca.crt" -CAkey "$DIR/ca.key" \
        -CAcreateserial -days "$SERVER_DAYS" -sha256 -extfile "$ext" -out "$DIR/server.crt"
    rm -f "$ext" "$DIR/server.csr"
}

# Passwords are random, stored root-only in $DIR/credentials so --show can
# print them again (mosquitto itself only keeps hashes).
make_logins() {
    step "Creating logins"
    if [[ ! -s "$DIR/credentials" ]]; then
        local dev adm
        dev="$(openssl rand -hex 16)"
        adm="$(openssl rand -hex 16)"
        ( umask 077; printf 'DEVICE_PASS=%s\nADMIN_PASS=%s\n' "$dev" "$adm" > "$DIR/credentials" )
    fi
    load_credentials
    rm -f "$DIR/passwd"
    ( umask 077; touch "$DIR/passwd" )
    mosquitto_passwd -b "$DIR/passwd" "$DEVICE_USER" "$DEVICE_PASS"
    mosquitto_passwd -b "$DIR/passwd" "$ADMIN_USER" "$ADMIN_PASS"
}

load_credentials() {
    DEVICE_PASS="$(sed -n 's/^DEVICE_PASS=\([0-9a-f]*\)$/\1/p' "$DIR/credentials")"
    ADMIN_PASS="$(sed -n 's/^ADMIN_PASS=\([0-9a-f]*\)$/\1/p' "$DIR/credentials")"
    [[ -n "$DEVICE_PASS" && -n "$ADMIN_PASS" ]] || die "$DIR/credentials is damaged; delete it and run again"
}

write_acl() {
    step "Writing topic permissions (ACL)"
    cat > "$DIR/acl" <<'ACL'
# Boards connect with client id "espnode-xxxxxx" (%c). Each one may only touch
# its own topics, plus its own Home Assistant discovery messages.
pattern readwrite espnode/%c/#
pattern write homeassistant/+/%c/#

# People, espctl and Home Assistant
user admin
topic readwrite espnode/#
topic readwrite homeassistant/#
ACL
}

write_config() {
    step "Configuring mosquitto (TLS on port $PORT only, no anonymous logins)"
    cat > "$CONF" <<CFG
# Written by sub3 setup_broker.sh
per_listener_settings false
allow_anonymous false
password_file $DIR/passwd
acl_file $DIR/acl

listener $PORT
cafile $DIR/ca.crt
certfile $DIR/server.crt
keyfile $DIR/server.key
tls_version tlsv1.2
CFG
}

fix_permissions() {
    chown root:root "$DIR/ca.key" "$DIR/credentials"
    chmod 600 "$DIR/ca.key" "$DIR/credentials"
    chown root:mosquitto "$DIR/server.key" "$DIR/passwd" "$DIR/acl"
    chmod 640 "$DIR/server.key" "$DIR/passwd" "$DIR/acl"
    chmod 644 "$DIR/ca.crt" "$DIR/server.crt" "$CONF"
}

open_firewall() {
    if command -v ufw >/dev/null && ufw status 2>/dev/null | grep -q "Status: active"; then
        step "Opening port $PORT in ufw"
        ufw allow "$PORT/tcp" >/dev/null
    fi
}

restart_broker() {
    step "Starting mosquitto"
    systemctl enable mosquitto >/dev/null 2>&1
    systemctl restart mosquitto
    sleep 1
    systemctl is-active --quiet mosquitto || die "mosquitto did not start: journalctl -u mosquitto -n 30"
}

self_test() {
    step "Self-test: publishing over TLS as $ADMIN_USER"
    mosquitto_pub -h localhost -p "$PORT" --cafile "$DIR/ca.crt" \
        -u "$ADMIN_USER" -P "$ADMIN_PASS" -t espnode/selftest -m ok \
        || die "TLS self-test failed: journalctl -u mosquitto -n 30"
    echo "ok"
}

# espctl reads mosquitto client options from its own config folder, so the
# admin password never appears on a command line (visible in `ps`).
setup_espctl() {
    local user="${SUDO_USER:-root}" home cfg
    home="$(getent passwd "$user" | cut -d: -f6)"
    [[ -n "$home" ]] || return 0
    cfg="$home/.config/espctl"
    step "Configuring espctl for $user ($cfg)"
    local group
    group="$(id -gn "$user")"
    [[ -d "$home/.config" ]] || install -d -m 755 -o "$user" -g "$group" "$home/.config"
    install -d -m 700 -o "$user" -g "$group" "$cfg"
    install -m 644 -o "$user" -g "$group" "$DIR/ca.crt" "$cfg/ca.crt"
    local opts tool
    opts="$(printf '%s\n' "-h localhost" "-p $PORT" "--cafile $cfg/ca.crt" \
                          "-u $ADMIN_USER" "-P $ADMIN_PASS")"
    for tool in mosquitto_pub mosquitto_sub; do
        printf '%s\n' "$opts" > "$cfg/$tool"          # umask 077: owner-only
        chown "$user:$group" "$cfg/$tool"
    done
    local here
    here="$(cd "$(dirname "$0")" && pwd)"
    if [[ -f "$here/espctl" ]]; then
        install -m 755 "$here/espctl" /usr/local/bin/espctl
        echo "installed /usr/local/bin/espctl"
    fi
}

show_summary() {
    load_credentials
    cat <<SUMMARY

================================================================
 Broker ready. Enter these on the ESP32 setup page
 (join Wi-Fi "ESP32-Node-XXXX", open http://192.168.4.1):

   Broker address : mqtts://$IP:$PORT
   MQTT user      : $DEVICE_USER
   MQTT password  : $DEVICE_PASS
   CA certificate : copy everything below, including the BEGIN/END lines
----------------------------------------------------------------
$(cat "$DIR/ca.crt")
----------------------------------------------------------------
 For Home Assistant (MQTT integration) or other tools:
   host $IP, port $PORT, user $ADMIN_USER, password $ADMIN_PASS,
   CA file $DIR/ca.crt

 Try:   espctl list      espctl watch      espctl led on
================================================================
SUMMARY
}

main() {
    parse_args "$@"
    [[ $EUID -eq 0 ]] || die "run with sudo"
    if [[ $SHOW_ONLY -eq 1 ]]; then
        [[ -s "$DIR/credentials" ]] || die "nothing set up yet"
        show_summary
        return
    fi
    install_packages
    install -d -m 755 "$DIR"
    make_ca
    make_server_cert
    make_logins
    write_acl
    write_config
    fix_permissions
    open_firewall
    restart_broker
    self_test
    setup_espctl
    show_summary
}

main "$@"
