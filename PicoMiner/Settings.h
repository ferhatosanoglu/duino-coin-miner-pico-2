#pragma once

// ---------- Device / branding ----------
#define MINER_BANNER   "Pico 2 W Miner"
#define MINER_VERSION  "1.0"

// ---------- Access point (first-run setup) ----------
#define AP_SSID        "picominer"
#define AP_IP          IPAddress(192, 168, 1, 1)
#define AP_NETMASK     IPAddress(255, 255, 255, 0)

// ---------- mDNS hostname (http://picominer.local) ----------
#define MDNS_HOSTNAME  "picominer"

// ---------- WiFi station behaviour ----------
#define STA_CONNECT_TIMEOUT_MS   20000UL   // give up and fall back to AP mode
#define STA_LOST_REBOOT_MS      120000UL   // reboot if WiFi stays lost this long

// ---------- Duino-Coin ----------
#define DUCO_POOL_URL   "https://server.duinocoin.com/getPool"
// Difficulty tier requested per connection. Changeable from the web UI.
// Valid values include: AVR, ESP8266, ESP8266H, ESP32S, ESP32, LOW, MID
#define DUCO_DEFAULT_TIER "ESP32"

#define NET_TIMEOUT_MS      15000UL  // generic socket read timeout
#define JOB_TIMEOUT_MS      60000UL  // max time allowed to solve one job
#define RECONNECT_DELAY_MS   5000UL  // cooldown after a socket error
#define POOL_REFETCH_MS    600000UL  // re-ask getPool after this many ms of failures

// ---------- CPU clock ----------
// Default CPU frequency in MHz, changeable from the web UI. Valid values:
// 150 (stock), 200, 250, 300, 330. Above 250 the core voltage is raised and
// the QSPI flash divider is increased to stay within flash spec.
#define DEFAULT_CPU_MHZ 250

// ---------- Hashing ----------
// Nonces hashed per loop() pass on core 0 (keeps web UI responsive)
#define CORE0_HASH_CHUNK  2500
// How often core 1 polls for an abort command, in nonces
#define CORE1_ABORT_CHECK 8192
