// PicoMiner — Duino-Coin miner for Raspberry Pi Pico 2 W
//
// First boot: opens the WiFi network "picominer" with a captive portal on
// 192.168.1.1 to collect home WiFi credentials. After that it joins the home
// network, serves a dashboard (http://picominer.local) and mines DUCO on both
// RP2350 cores over two pool connections.

#include <WiFi.h>
#include <LEAmDNS.h>
#include <pico/unique_id.h>
#include <pico/stdlib.h>
#include <hardware/vreg.h>
#include <hardware/structs/qmi.h>

#include "Settings.h"
#include "ConfigStore.h"
#include "DSHA1.h"
#include "HashWorker.h"
#include "MinerClient.h"
#include "WebPortal.h"
#include "WebDashboard.h"

// Shared state defined here (declared extern in the headers)
PoolInfo g_pool;
volatile SharedJob  g_core1Job;
volatile HashResult g_core1Result;

ConfigStore store;
Core1Engine engineA;   // hashes on core 1
Core0Engine engineB;   // hashes on core 0, chunked
MinerClient<Core1Engine> minerA("c1", &engineA);
MinerClient<Core0Engine> minerB("c0", &engineB);

WebPortal    *portal = nullptr;
WebDashboard *dash = nullptr;

enum RunMode { MODE_PORTAL, MODE_MINER };
RunMode mode = MODE_PORTAL;

uint32_t wifiLostSince = 0;
bool ledOn = false;

// Runs from RAM: the QSPI timing register must not change while code is
// still streaming in from flash.
static void __no_inline_not_in_flash_func(setFlashClkDiv)(uint32_t div) {
  qmi_hw->m[0].timing = (qmi_hw->m[0].timing & ~QMI_M0_TIMING_CLKDIV_BITS) |
                        (div << QMI_M0_TIMING_CLKDIV_LSB);
}

// Apply the configured CPU clock (called once, before WiFi comes up — the
// CYW43 PIO SPI divider is derived from clk_sys at init time, so changing
// the clock later would break WiFi).
void applyCpuClock(uint32_t mhz) {
  if (mhz < 100 || mhz > 340) mhz = DEFAULT_CPU_MHZ;
  if (mhz == rp2040.f_cpu() / 1000000) return;

  // Overclocks above 250 MHz need more core voltage (default is 1.10 V)
  if (mhz > 300)      vreg_set_voltage(VREG_VOLTAGE_1_25);
  else if (mhz > 250) vreg_set_voltage(VREG_VOLTAGE_1_20);
  delay(2);  // let the regulator settle

  // Keep the QSPI flash clock within its ~133 MHz spec
  uint32_t div = (mhz + 132) / 133;
  if (div < 2) div = 2;
  noInterrupts();
  setFlashClkDiv(div);
  interrupts();

  if (!set_sys_clock_khz(mhz * 1000, false))
    Serial.printf("[cpu] no PLL config for %lu MHz, keeping %lu MHz\n",
                  (unsigned long)mhz, (unsigned long)(rp2040.f_cpu() / 1000000));
}

String chipIdHex() {
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  char buf[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
  for (int i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; i++)
    sprintf(buf + 2 * i, "%02x", id.id[i]);
  return String(buf);
}

void applyMinerConfig() {
  static String ducoId = chipIdHex();
  static String walletId = String(rp2040.hwrand32() % 100000000UL);
  // Force both connections to re-handshake with the current credentials
  minerA.disconnect();
  minerB.disconnect();
  minerA.configure(&store.cfg, ducoId, walletId);
  minerB.configure(&store.cfg, ducoId, walletId);
}

bool connectHomeWifi() {
  Serial.printf("[wifi] connecting to \"%s\"", store.cfg.ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.begin(store.cfg.ssid.c_str(), store.cfg.pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > STA_CONNECT_TIMEOUT_MS) {
      Serial.println(" timeout");
      return false;
    }
    delay(250);
    Serial.print(".");
  }
  Serial.printf(" ok, ip=%s rssi=%d\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.println();
  Serial.println("PicoMiner " MINER_VERSION " (" MINER_BANNER ")");

  store.begin();
  applyCpuClock(store.cfg.cpuMhz);
  Serial.printf("cpu: %lu MHz, chip id: %s\n",
                (unsigned long)(rp2040.f_cpu() / 1000000), chipIdHex().c_str());

  if (store.cfg.hasWifi() && connectHomeWifi()) {
    mode = MODE_MINER;
    if (MDNS.begin(MDNS_HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      Serial.println("[wifi] mDNS: http://" MDNS_HOSTNAME ".local");
    }
    applyMinerConfig();
    dash = new WebDashboard(store, minerA, minerB);
    dash->onSettingsChanged = applyMinerConfig;
    dash->begin();
    Serial.print("[web] dashboard at http://");
    Serial.println(WiFi.localIP());
    if (!store.cfg.hasUsername())
      Serial.println("[duco] no username set - open the dashboard to start mining");
  } else {
    mode = MODE_PORTAL;
    portal = new WebPortal(store);
    portal->begin();
  }
}

void loopMiner() {
  dash->tick();
  MDNS.update();

  // WiFi watchdog: reboot if the connection stays lost
  if (WiFi.status() != WL_CONNECTED) {
    if (!wifiLostSince) {
      wifiLostSince = millis();
      Serial.println("[wifi] connection lost");
      minerA.disconnect();
      minerB.disconnect();
    } else if (millis() - wifiLostSince > STA_LOST_REBOOT_MS) {
      Serial.println("[wifi] still down, rebooting");
      rp2040.reboot();
    }
    return;
  }
  if (wifiLostSince) {
    Serial.println("[wifi] reconnected");
    wifiLostSince = 0;
  }

  minerA.tick();
  minerB.tick();

  bool mining = minerA.mining() || minerB.mining();
  if (mining != ledOn) {
    ledOn = mining;
    digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
  }
}

void loopPortal() {
  portal->tick();
  // Slow blink while waiting for setup
  bool on = (millis() / 500) & 1;
  if (on != ledOn) {
    ledOn = on;
    digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
  }
}

void loop() {
  if (mode == MODE_MINER) loopMiner();
  else loopPortal();
}

// ---------------- core 1: pure hash worker ----------------
void setup1() {
  // nothing to init; DucoHasher state lives in core1WorkerLoop
}

void loop1() {
  core1WorkerLoop();
}
