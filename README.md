# ESP32 Secure MQTT Node — TLS, Home Assistant discovery and an Ubuntu broker

![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)
![ESP32](https://img.shields.io/badge/board-ESP32%20DevKit%20V1-E7352C)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.4-blue)
![MQTT](https://img.shields.io/badge/MQTT%203.1.1-over%20TLS-660066)
![Home Assistant](https://img.shields.io/badge/Home%20Assistant-auto%20discovery-41BDF5)
![Tests](https://img.shields.io/badge/host%20tests-468%20checks-brightgreen)
[![CI](https://github.com/varunramraj007-create/esp32-secure-mqtt-node/actions/workflows/ci.yml/badge.svg)](https://github.com/varunramraj007-create/esp32-secure-mqtt-node/actions/workflows/ci.yml)

**sub3: level 3 of an ESP-IDF learning series.** You need an ESP32 DevKit, a USB
cable, and **a second computer running Ubuntu** (an old laptop is perfect) on the
same network. **No wiring at all:** the node uses the board's own LED and BOOT button.

The ESP32 becomes a **smart-home node**. It talks to an **MQTT broker** that you
run yourself on the Ubuntu machine, over an **encrypted, authenticated (TLS)**
connection:

| You do | Happens |
|---|---|
| `espctl led on` on the Ubuntu machine | the board's LED turns on, within milliseconds |
| `espctl brightness 40` / `espctl effect breathe` | dims it / makes it "breathe" |
| press the **BOOT** button | the LED toggles, and a `press` event goes to the broker |
| pull the USB cable | within about 45 s the broker marks the node **offline** |
| open **Home Assistant** (optional) | the node is already there: a light, 3 sensors, 2 buttons, a button event |

Everything needed on the Ubuntu side comes from **one script**. It installs
Mosquitto, creates your own certificate authority and certificates, makes
logins, limits each board to its own topics, and prints exactly what to type
into the board's setup page.

> **Status:** builds without warnings on ESP-IDF 5.4.4. All 468 host-test checks
> pass, and the script's certificate commands were tested with OpenSSL (correct
> IP accepted, wrong IP rejected). Not yet tried end-to-end on a real board and
> broker. Please open an issue if something in the steps below does not match.

---

## Contents

1. [Features](#1-features)
2. [Context: why this project?](#2-context-why-this-project)
3. [Hardware and connections](#3-hardware-and-connections)
4. [What to flash](#4-what-to-flash)
5. [How it works](#5-how-it-works)
6. [Project layout](#6-project-layout)
7. [Build, flash and run](#7-build-flash-and-run)
8. [MQTT topic reference](#8-mqtt-topic-reference)
9. [Things worth noticing in the code](#9-things-worth-noticing-in-the-code)
10. [Tests and CI](#10-tests-and-ci)
11. [Limits](#11-limits)
12. [Troubleshooting](#12-troubleshooting)
13. [Experiments](#13-experiments)
14. [Contributing and license](#14-contributing-and-license)

---

## 1. Features

- **MQTT over TLS only.** The firmware refuses `mqtt://`; there is no plain-text path.
- **Your own certificate authority.** The board trusts exactly one CA (pasted
  into the setup page). It checks the broker's certificate chain, the IP or
  hostname, and the **validity dates**.
- **Real clock before TLS.** The node sets its clock over SNTP first, because
  dates cannot be checked in 1970.
- **Connection state machine** (Wi-Fi → clock → broker → online) written as
  pure C and unit-tested on the PC. Every failure path is covered.
- **Exponential back-off with jitter** when the broker is down: 1 s, 2 s, 4 s …
  up to 60 s. It never hammers the broker, and it never gives up.
- **Last will:** if the board dies, the broker announces `offline` on its behalf.
- **Retained state:** anything that subscribes later (an app, Home Assistant)
  immediately gets the LED's current state.
- **Home Assistant MQTT discovery.** Seven entities appear by themselves under one device card.
- **Strict command parsing:** only exact words (`ON`, `OFF`, `TOGGLE`,
  `solid`, …) or numbers in range are accepted. Everything else is logged and ignored.
- **Per-device permissions on the broker:** a board can only publish to and
  read **its own** topics.
- **Setup page on the board's own hotspot:** Wi-Fi scan, broker address, login, CA, name.
- **BOOT button:** a short press toggles the LED. Hold 5 s to erase the settings,
  remove the device from Home Assistant, and go back to setup mode.
- **`espctl`**, a small command-line tool on the Ubuntu machine:
  `list`, `watch`, `status`, `led`, `brightness`, `effect`, `identify`, `restart`.

## 2. Context: why this project?

| Level | Project | New ideas |
|---|---|---|
| sub1 | Wi-Fi control panel | Wi-Fi station / hotspot, web server, NVS, OTA updates with rollback |
| sub2 | BLE touch media remote | Bluetooth LE, HID over GATT, pairing, capacitive touch, gestures |
| **sub3** | **Secure MQTT node** | **publish/subscribe, TLS and certificates, SNTP, a connection state machine, back-off, last will, retained messages, Home Assistant discovery, running a Linux service** |

sub1 had the board **serve** a web page; your browser came to it. Real smart-home
devices work the other way round. Each device keeps **one outgoing connection**
to a central **broker**, and everyone (phones, Home Assistant, scripts) talks to
the broker. This works through NAT, scales to hundreds of devices, and means a
device needs no open ports at all.

The hard part is not MQTT itself (esp-mqtt does that). It is everything around
it: proving to the board that the broker is really your broker, surviving
Wi-Fi drops and broker restarts, and making sure a rogue message cannot do
anything unexpected. That is what this level is about.

## 3. Hardware and connections

### 3.1 Parts

| Part | Notes |
|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32, 4 MB flash) | any ESP32 board with an LED on GPIO2 works |
| USB cable | data-capable, not charge-only |
| A computer running **Ubuntu** (22.04 / 24.04) | the **broker**: an old laptop, a mini PC, a Raspberry Pi with Ubuntu Server. It only needs a terminal |
| A Wi-Fi router | the ESP32 and the Ubuntu machine on the same network |
| *(optional)* Home Assistant | anywhere on the network |

### 3.2 Connections

Nothing to wire. The node uses what is on the board:

| Board part | GPIO | Used for |
|---|---|---|
| blue LED | 2 | the "light" (PWM: brightness and effects) |
| BOOT button | 0 | short press = toggle the LED · hold 5 s = erase settings |

The network picture:

```
   ESP32 node                    Wi-Fi router                Ubuntu machine ("broker")
 ┌──────────────┐   Wi-Fi    ┌──────────────┐   Wi-Fi/LAN  ┌────────────────────────────┐
 │ LED  GPIO2   │◄──────────►│              │◄────────────►│ mosquitto  :8883 (TLS only) │
 │ BOOT GPIO0   │            └──────────────┘              │ espctl                      │
 └──────┬───────┘                    ▲                     └────────────────────────────┘
        │ one outgoing TLS           │                                  ▲
        │ connection to :8883        │                                  │ MQTT (TLS)
        └────────────────────────────┘                     ┌────────────┴───────────┐
                                                           │ Home Assistant (opt.)  │
                                                           └────────────────────────┘
```

> Give the Ubuntu machine a **fixed IP** (a DHCP reservation in your router). The
> broker's certificate is issued for its IP. If the IP changes, run
> `sudo ./setup_broker.sh --renew-server`; the boards keep working because the CA
> stays the same, but you must update the broker address on each board.

## 4. What to flash

### 4.1 The three files

After `idf.py build` (or from the CI artifact), `build/` contains:

| File | Address | What it is |
|---|---|---|
| `bootloader/bootloader.bin` | `0x1000` | second-stage bootloader |
| `partition_table/partition-table.bin` | `0x8000` | the partition table below |
| `mqtt_node.bin` | `0x10000` | this firmware |

`idf.py flash` writes all three for you. With esptool alone:

```bash
esptool.py --chip esp32 -p COM5 -b 460800 write_flash \
  0x1000 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/mqtt_node.bin
```

### 4.2 Flash map (4 MB)

ESP-IDF's built-in "single factory app, large" table:

| Name | Offset | Size | Holds |
|---|---|---|---|
| nvs | `0x9000` | 24 KB | settings: Wi-Fi, broker, login, CA certificate, name |
| phy_init | `0xF000` | 4 KB | radio calibration |
| factory | `0x10000` | 1.5 MB | the firmware |

> Settings live in NVS, so re-flashing the firmware keeps them. To start over,
> hold BOOT for 5 s, or run `idf.py erase-flash`.

## 5. How it works

### 5.1 From `espctl led on` to the LED

```
 espctl led on
   │  mosquitto_pub -t espnode/espnode-a1b2c3/led/set -m ON      (TLS, user "admin")
   ▼
 mosquitto  ── ACL: admin may write espnode/# ──►  forwards to the subscriber
   │
   ▼  (the board's TLS connection)
 esp-mqtt task ─ MQTT_EVENT_DATA ─► mqtt_link.c
   │   topic_match_command(): is this EXACTLY one of my 4 command topics?
   │   command_parse():       is the payload EXACTLY "ON"/"OFF"/"TOGGLE"?
   ▼   (anything else: logged and dropped)
 queue ──► node task ─ light_apply(old state, command) -> new state
   │                    led_control_set()  -> PWM
   ▼                    publish led/state "ON" (retained)
 Home Assistant / espctl watch see the new state
```

### 5.2 The connection state machine ([`node_fsm.c`](components/node_core/src/node_fsm.c))

```
                no settings
  (start) ─────────────────────────────► SETUP   (hotspot + setup page)
     │ settings complete
     ▼
  WIFI_WAIT ──Wi-Fi up──► TIME_WAIT ──clock set──► MQTT_WAIT ──connected──► ONLINE
     ▲                    (only once per boot)       ▲    │                   │
     │                                               │    │ failed /          │ lost
     └──── Wi-Fi lost (from any state)               │    │ 45 s timeout      │
                                                     │    ▼                   ▼
                                                     └── BACKOFF ◄────────────┘
                                                      (≤1 s, ≤2 s, ≤4 s … ≤60 s; each wait is a
                                                       random 50–100 % of that ceiling)
```

Other tasks only **report** events (Wi-Fi up/down, clock set, MQTT up/down,
button, command) into a queue. The **node task** feeds them to the state
machine and performs the actions of the state it enters ([`node.c`](main/node.c)).
Only one task touches the light state and publishes, so there is nothing to lock.

Once a second the node task also **reconciles**: it compares the state machine
with what Wi-Fi and MQTT really are (`wifi_link_is_up()`,
`mqtt_link_is_connected()`) and feeds any difference. So even a report that
was lost (queue full) or arrived late cannot leave the node stuck.

### 5.3 Security, layer by layer

| Threat | What stops it |
|---|---|
| someone on the Wi-Fi reads the traffic | TLS 1.2 encryption (port 8883 only, no plain port) |
| a fake broker (another PC claims to be it) | the board trusts **only your CA**; the certificate must name the broker's exact IP/hostname |
| an old or stolen certificate | the board checks the validity dates (`CONFIG_MBEDTLS_HAVE_TIME_DATE`, clock from SNTP) |
| strangers connecting to the broker | no anonymous logins; random 128-bit passwords |
| one board messing with the others | ACL: a board may only touch `espnode/<its client id>/#` and its own discovery topics (but see [Limits](#11-limits): all boards share one password) |
| malformed / malicious commands | exact-match topic and payload parsing, unit-tested |
| a stray **retained** command (e.g. `restart`) replayed on every connect: a boot loop | retained messages on command topics are ignored |
| a broken setup form | every field validated on the board ([`net_validate.c`](components/node_core/src/net_validate.c)) before anything is saved |

### 5.4 Start-up ([`main/main.c`](main/main.c))

1. Load settings from NVS. Device id = `espnode-` + the last 3 MAC bytes.
2. Start the LED task and the Wi-Fi driver.
3. Settings incomplete → **setup mode**: hotspot `ESP32-Node-XXXX`, setup page at
   `http://192.168.4.1`, and the LED blinks.
4. Otherwise start the node task: Wi-Fi → SNTP → MQTT. On connect it subscribes
   to its 4 command topics, then publishes `online`, 7 discovery configs, the LED
   state and the first telemetry.

## 6. Project layout

```
sub3/
├── CMakeLists.txt, sdkconfig.defaults, version.txt
├── components/node_core/        pure C, no ESP-IDF calls (unit-tested on the PC)
│   ├── include/ + src/
│   │   ├── topics            topic names, device id, command-topic matching
│   │   ├── command, light    strict payload parsing; LED state (immutable updates)
│   │   ├── node_fsm, backoff connection state machine; reconnect delays
│   │   ├── discovery         Home Assistant discovery JSON
│   │   ├── payloads          telemetry JSON, button events, LED state payloads
│   │   ├── net_validate      broker URI, hostname, MQTT login, CA PEM checks
│   │   ├── text_match        case-insensitive match on non-NUL-terminated bytes
│   │   └── form, json_util, validate, button_fsm, led_curve   (from sub1)
├── main/
│   ├── main.c                start-up: setup mode or node
│   ├── node.c                the node task (state machine actions, commands, button)
│   ├── mqtt_link.c           esp-mqtt: TLS, login, last will, incoming commands
│   ├── wifi_link.c           station / setup hotspot / scan
│   ├── time_sync.c           SNTP
│   ├── setup_portal.c        the setup page's HTTP API
│   ├── settings.c            NVS
│   ├── led_control.c, button.c, system_util.c
│   ├── app_config.h          every pin, name and timing
│   └── www/setup.html
├── linux/
│   ├── setup_broker.sh       Ubuntu: mosquitto + CA + certificates + logins + ACL
│   └── espctl                Ubuntu: command-line control
├── tests/                    host unit tests (make -C tests)
└── .github/                  CI, issue and PR templates
```

## 7. Build, flash and run

### 7.1 Tools

- **ESP-IDF v5.4.x** on the computer you build on ([install guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32/get-started/)).
- **Ubuntu machine** for the broker: just `sudo` rights and internet access for `apt`.
- For the unit tests: `gcc` and `make` (Ubuntu, or WSL on Windows).

### 7.2 Run the unit tests (no board)

```bash
make -C tests
```

You should see 10 test programs and `ALL HOST TESTS PASSED` (468 checks).

### 7.3 Set up the broker (on the Ubuntu machine)

Copy the `linux/` folder to the Ubuntu machine (USB stick, `scp`, or `git clone`), then:

```bash
cd linux
chmod +x setup_broker.sh espctl
sudo ./setup_broker.sh
```

It finishes with a box like this. **Keep it open** for step 7.6:

```
 Broker ready. Enter these on the ESP32 setup page
   Broker address : mqtts://192.168.1.50:8883
   MQTT user      : esp32
   MQTT password  : 3f9c…(32 hex digits)
   CA certificate : copy everything below, including the BEGIN/END lines
-----BEGIN CERTIFICATE-----
MIIB…
-----END CERTIFICATE-----
```

Options: `--ip 192.168.1.50` if it picked the wrong network card, `--host dell`
for the name in the certificate, `--show` to print the box again later, and
`--renew-server` to force a new server certificate. Running the script again is
safe: the CA and passwords are kept, and the server certificate is renewed
automatically if the IP or hostname no longer match it.

Where things end up:

| Path | What |
|---|---|
| `/etc/mosquitto/conf.d/espnode.conf` | listener 8883, TLS, no anonymous logins |
| `/etc/mosquitto/espnode/ca.key` | **your CA's private key** (root only). Back it up and never share it |
| `/etc/mosquitto/espnode/ca.crt` | the CA certificate (public: goes into each board) |
| `/etc/mosquitto/espnode/server.{key,crt}` | the broker's own key and certificate |
| `/etc/mosquitto/espnode/{passwd,acl}` | hashed logins, topic permissions |
| `/etc/mosquitto/espnode/credentials` | the generated passwords (root only, for `--show`) |
| `~/.config/espctl/` | espctl's login (not on the command line, so not visible in `ps`) |
| `/usr/local/bin/espctl` | the command-line tool |

### 7.4 Build (on your PC)

```bash
idf.py build
```

### 7.5 Flash over USB

```bash
idf.py -p COM5 flash monitor        # Linux: -p /dev/ttyUSB0   (Ctrl+] quits the monitor)
```

The first boot has no settings, so the monitor shows:

```
W (612) main: not configured yet
W (842) wifi: SETUP MODE: join Wi-Fi 'ESP32-Node-1A2B', then open http://192.168.4.1
```

### 7.6 Fill in the setup page

1. On a phone or laptop, join the Wi-Fi **`ESP32-Node-XXXX`**, then open **http://192.168.4.1**.
2. **Wi-Fi:** tap *Scan*, pick your network, and type its password.
3. **MQTT broker:** copy the broker address, user, password and the **whole**
   CA certificate from the box printed in step 7.3.
4. **Name:** for example `desk-lamp`. Home Assistant shows this name.
5. **Save and restart.** The board joins your Wi-Fi and the monitor shows:

```
I (3210) wifi: connected, IP 192.168.1.77
I (3215) node: wifi-wait --wifi-up--> time-wait
I (4102) time: clock set: 2026-12-11 09:14:03 UTC
I (4103) node: time-wait --time-synced--> mqtt-wait
I (4890) mqtt: connected to the broker (TLS)
I (4891) node: mqtt-wait --mqtt-up--> online
I (4930) node: online as espnode-a1b2c3 (Home Assistant: device 'desk-lamp')
```

### 7.7 Control it from the Ubuntu machine

```bash
espctl list                  # espnode-a1b2c3   online
espctl led on
espctl brightness 60
espctl effect breathe
espctl identify              # fast blink for 5 s
espctl status                # retained state: led/state ON, led/brightness 60, ...
espctl watch                 # live: commands, state changes, button presses, telemetry
espctl -d espnode-a1b2c3 led off    # pick a node when you have several
```

Without `-d`, each command first asks the broker which nodes are online, which
takes about 2 s. Set a default to skip that:
`export ESPCTL_DEVICE=espnode-a1b2c3` (in `~/.bashrc`). If the broker is down or
refuses the login, `espctl` prints the broker's error message.

Press **BOOT** while `espctl watch` runs: you see `espnode/…/button {"event_type":"press"}`
and the LED state change. Unplug the board: within about 45 s (1.5 × the 30 s
keep-alive) the broker publishes `espnode/…/status offline`.

### 7.8 Home Assistant (optional)

1. *Settings → Devices & services → Add integration → MQTT*.
2. Broker: the Ubuntu machine's IP, port **8883**, user **admin** and the admin
   password from `sudo ./setup_broker.sh --show`.
3. Advanced options: enable **broker certificate validation**, choose a
   **custom** CA, and upload `ca.crt`.
4. The node appears as a device (the button *event* entity needs Home Assistant 2024.2 or newer) with: **LED** (on/off, brightness, effects
   solid/blink/breathe), **Wi-Fi signal**, **Uptime**, **Free memory**, a
   **BOOT button** event, and **Restart** and **Identify** buttons.

### 7.9 Start over

Hold **BOOT for 5 seconds**. The node removes itself from Home Assistant (empty
retained discovery messages), erases its settings and restarts into setup mode.

### 7.10 What the board tells you

| You see | Means |
|---|---|
| LED blinking (0.5 s) right after boot | setup mode: no complete settings |
| `broker unreachable (failure 3): retrying in 3517 ms` | broker down / wrong address: back-off running |
| `network/TLS error: esp-tls 0x8017 …` | certificate problem: see [Troubleshooting](#12-troubleshooting) |
| `broker refused the login (code 5)` | wrong MQTT user/password |
| `ignored message on …` | a command that was not exactly valid (by design) |
| `asking pool.ntp.org for the time ...` and nothing after | no internet for SNTP: see Troubleshooting |

## 8. MQTT topic reference

Every topic starts with `espnode/<id>/`, where `<id>` is `espnode-` + 6 hex digits
(shown on the setup page and in `espctl list`).

**Published by the node**

| Topic | Payload | Retained | When |
|---|---|---|---|
| `status` | `online` / `offline` | yes | on connect / by the broker as **last will** / before a restart |
| `led/state` | `ON` / `OFF` | yes | on connect and after every change |
| `led/brightness` | `1`…`255` | yes | 〃 (the remembered value, also while off) |
| `led/effect` | `solid` / `blink` / `breathe` | yes | 〃 |
| `button` | `{"event_type":"press"}` / `{"event_type":"long_press"}` | no | BOOT pressed / held 5 s |
| `telemetry` | `{"rssi":-55,"uptime":12,"heap":123456,"heap_min":100000,"ip":"192.168.1.77"}` | no | on connect, then every 30 s |

**Commands the node accepts** (case-insensitive words, nothing else)

| Topic | Payload | Effect |
|---|---|---|
| `led/set` | `ON` / `OFF` / `TOGGLE` | switch the LED |
| `led/brightness/set` | `0`…`255` | set brightness and switch on (`0` = off, brightness remembered) |
| `led/effect/set` | `solid` / `blink` / `breathe` | set the effect and switch on |
| `system/set` | `restart` / `identify` | restart (publishes `offline` first) / blink fast for 5 s |

**Home Assistant discovery** (retained, `homeassistant/<component>/<id>/<object>/config`):
`light/…/led`, `sensor/…/rssi`, `sensor/…/uptime`, `sensor/…/heap`,
`event/…/button`, `button/…/restart`, `button/…/identify`.

## 9. Things worth noticing in the code

- **The decisions are pure functions.** `node_fsm_handle()`, `backoff_delay_ms()`,
  `command_parse()`, `light_apply()` and `discovery_payload()` touch no hardware,
  so 468 checks run on a PC in a second. The ESP-IDF code only reports events
  and carries out actions.
- **Immutable state updates.** `light_apply(state, command)` returns a *new*
  state and never changes the old one. The tests check this.
- **Jitter is injected.** `backoff_delay_ms(attempt, random)` takes the random
  number as an argument (`esp_random()` on the board, fixed values in tests), so
  a "random" function is fully testable.
- **esp-mqtt delivers topics without a terminating NUL.** `topic_match_command()`
  and `text_equals_ci()` take `(pointer, length)` and are tested with trailing garbage.
- **Reconnects are ours, not the library's.** `disable_auto_reconnect = true`,
  and the state machine calls `esp_mqtt_client_reconnect()` after the back-off.
  The client is **started once and never stopped**. `esp_mqtt_client_stop()`
  blocks, and it races with the client task's start-up ("not started" right after
  `start`). Dropping a connection uses `esp_mqtt_client_disconnect()`, which only
  sets a flag.
- **The PEM length includes the NUL.** mbedTLS parses PEM only when
  `certificate_len = strlen(pem) + 1`.
- **NVS strings stop at 4000 bytes**, so the CA certificate is stored as a *blob*.
- **The setup handler wipes passwords** from the heap (`volatile` writes)
  before freeing the buffers.
- **Shell scripts keep secrets off command lines.** `espctl` points mosquitto's
  clients at a private config folder (`XDG_CONFIG_HOME`), so the admin password
  never appears in `ps`.

## 10. Tests and CI

```
make -C tests
```

| Test | Covers | Checks |
|---|---|---|
| `test_net_validate` | broker URI (ports, schemes, lengths), hostname, MQTT login, CA PEM (size limit, order, control bytes), the URL-encoded setup form decoding back to the exact PEM | 72 |
| `test_topics` | device id from MAC, every topic, wildcard-proof ids, exact command matching on non-terminated input | 32 |
| `test_command` | every valid/invalid payload, `light_apply` (immutability, brightness 0 = off, clamping), LED output | 78 |
| `test_fsm` | happy path, setup mode, broker failures, Wi-Fi loss from every state, ignored events, back-off bounds | 53 |
| `test_discovery` | all 7 discovery topics/payloads (balanced JSON, required keys), escaping, size limits, telemetry | 90 |
| `test_form`, `test_json`, `test_validate`, `test_button`, `test_led` | building blocks reused from sub1 | 143 |

CI ([`.github/workflows/ci.yml`](.github/workflows/ci.yml)) runs the tests,
checks the shell scripts' syntax, builds the firmware with ESP-IDF v5.4.4, and
uploads the three `.bin` files as an artifact.

## 11. Limits

- **The setup hotspot is open** (as in sub1). Anyone in range during setup could
  read what you type (including the MQTT password), or submit the form first
  and point the board at *their* broker and CA. Setup mode only exists while the
  board is unconfigured, so set it up somewhere quiet. It takes a minute, and
  `espctl list` shows you that it reached *your* broker.
- **All boards share one MQTT login** (`esp32`). The ACL limits each **client
  id** to its own topics, but whoever has that password could pick another
  board's id. Per-board logins or client certificates (mutual TLS) would fix
  this; see [Experiments](#13-experiments).
- **SNTP needs internet** (`pool.ntp.org`). Without it the node waits in
  `time-wait` forever, on purpose: it will not skip the certificate date check.
- **The LED starts OFF after a power cut.** The retained state on the broker is not read back.
- **No OTA updates** in this level (sub1 covers OTA).
- **MQTT 3.1.1, QoS 0/1.** No QoS 2, no persistent sessions.

## 12. Troubleshooting

| Problem | Fix |
|---|---|
| `esp-tls 0x8017` / `TLS stack -0x2700` (certificate verify failed) | wrong CA pasted, or the broker address does not match the certificate. Use the **IP printed by the script**; after an IP change run `--renew-server` |
| stuck in `time-wait` | the router blocks NTP or there is no internet; check `pool.ntp.org` is reachable |
| `broker refused the login (code 5)` | user must be `esp32` with the password from `sudo ./setup_broker.sh --show` |
| connects, then immediately disconnects | ACL: the client id must be `espnode-xxxxxx` (it is, unless you changed the code); check `journalctl -u mosquitto -n 30` |
| `espctl: no node is online` | `espctl list`; the board may still be in back-off. Watch the serial monitor |
| `mosquitto did not start` | `journalctl -u mosquitto -n 30`; often a typo after hand-editing `espnode.conf` |
| ufw is off but still no connection | another firewall (cloud VM security group, router client isolation) |
| Home Assistant shows "unavailable" | the board is offline (last will), or HA is not subscribed to `espnode/#`: check the MQTT integration |

## 13. Experiments

1. **Mutual TLS:** give each board its own client certificate
   (`credentials.authentication.certificate/key`) and set `require_certificate true` on the broker.
2. **Per-board logins:** extend `setup_broker.sh` with `add-device <id>`.
3. **Restore the LED after a power cut:** subscribe to your own `led/state`
   once at connect and apply the retained value.
4. **A real sensor:** add a DHT22 or BME280 and publish it with a new discovery config.
5. **MQTT 5:** `protocol_ver = MQTT_PROTOCOL_V_5` with message expiry and user properties.
6. **Watch the TLS handshake** with `openssl s_client -connect <ip>:8883 -CAfile ca.crt`
   and Wireshark: only the handshake is readable.

## 14. Contributing and license

See [CONTRIBUTING.md](CONTRIBUTING.md). Released under the [MIT License](LICENSE).
