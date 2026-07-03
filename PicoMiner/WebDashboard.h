#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include "Settings.h"
#include "ConfigStore.h"
#include "MinerClient.h"
#include "pages.h"

// Station-mode dashboard: stats JSON + settings endpoints.
class WebDashboard {
public:
  WebDashboard(ConfigStore &store,
               MinerClient<Core1Engine> &m0,
               MinerClient<Core0Engine> &m1)
    : store(store), m0(m0), m1(m1), server(80) {}

  // Called by the sketch when settings change so miners resync credentials.
  std::function<void()> onSettingsChanged;

  void begin() {
    server.on("/", HTTP_GET, [this]() { server.send_P(200, "text/html", PAGE_DASH); });
    server.on("/api/stats", HTTP_GET, [this]() { sendStats(); });
    server.on("/api/settings", HTTP_POST, [this]() { handleSettings(); });
    server.on("/api/resetwifi", HTTP_POST, [this]() {
      server.send(200, "text/plain", "OK");
      store.resetWifi();
      scheduleReboot();
    });
    server.on("/api/reboot", HTTP_POST, [this]() {
      server.send(200, "text/plain", "OK");
      scheduleReboot();
    });
    server.onNotFound([this]() { server.send(404, "text/plain", "not found"); });
    server.begin();
  }

  void tick() {
    server.handleClient();
    if (rebootAt && (int32_t)(millis() - rebootAt) > 0) rp2040.reboot();
  }

private:
  ConfigStore &store;
  MinerClient<Core1Engine> &m0;
  MinerClient<Core0Engine> &m1;
  WebServer server;
  uint32_t rebootAt = 0;

  void scheduleReboot() { rebootAt = millis() + 1500; }

  static String jsonEscape(String s) {
    s.replace("\\", "\\\\");
    s.replace("\"", "\\\"");
    return s;
  }

  void sendStats() {
    const MinerConfig &c = store.cfg;
    bool mining = m0.mining() || m1.mining();
    float h0 = m0.hashrate, h1 = m1.hashrate;
    String rig = c.rigName.length() ? c.rigName : "PicoMiner";

    String j = "{";
    j += "\"mining\":" + String(mining ? "true" : "false");
    j += ",\"hasUser\":" + String(c.hasUsername() ? "true" : "false");
    j += ",\"username\":\"" + jsonEscape(c.username) + "\"";
    j += ",\"rig\":\"" + jsonEscape(rig) + "\"";
    j += ",\"tier\":\"" + jsonEscape(c.tier) + "\"";
    j += ",\"mhz\":" + String(rp2040.f_cpu() / 1000000);
    j += ",\"cpumhz\":" + String(c.cpuMhz);
    j += ",\"hashrate\":" + String(h0 + h1, 0);
    j += ",\"h0\":" + String(h0, 0);
    j += ",\"h1\":" + String(h1, 0);
    j += ",\"accepted\":" + String(m0.sharesAccepted + m1.sharesAccepted);
    j += ",\"rejected\":" + String(m0.sharesRejected + m1.sharesRejected);
    j += ",\"blocks\":" + String(m0.blocksFound + m1.blocksFound);
    j += ",\"diff\":" + String(max(m0.difficulty, m1.difficulty));
    j += ",\"pool\":\"" + jsonEscape(g_pool.valid ? g_pool.name : "") + "\"";
    j += ",\"last\":\"" + jsonEscape(m0.lastResult + " / " + m1.lastResult) + "\"";
    j += ",\"uptime\":" + String(millis() / 1000);
    j += ",\"rssi\":" + String(WiFi.RSSI());
    j += ",\"temp\":" + String(analogReadTemp(), 1);
    j += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
    j += "}";
    server.send(200, "application/json", j);
  }

  void handleSettings() {
    String u = server.arg("username");
    String k = server.arg("mining_key");
    String r = server.arg("rig_name");
    String t = server.arg("tier");
    u.trim(); r.trim(); t.trim();

    store.cfg.username = u;
    store.cfg.miningKey = k;
    store.cfg.rigName = r;
    if (t.length()) store.cfg.tier = t;

    // CPU clock change requires a reboot: WiFi timing is derived from
    // clk_sys at init, so the new frequency is applied on the next boot.
    bool cpuChanged = false;
    int mhz = server.arg("cpu_mhz").toInt();
    if ((mhz == 150 || mhz == 200 || mhz == 250 || mhz == 300 || mhz == 330) &&
        mhz != store.cfg.cpuMhz) {
      store.cfg.cpuMhz = mhz;
      cpuChanged = true;
    }

    store.save();
    Serial.printf("[web] settings saved: user=%s tier=%s rig=%s cpu=%dMHz\n",
                  u.c_str(), store.cfg.tier.c_str(), r.c_str(), store.cfg.cpuMhz);
    if (onSettingsChanged) onSettingsChanged();
    if (cpuChanged) {
      server.send(200, "text/plain", "REBOOT");
      scheduleReboot();
    } else {
      server.send(200, "text/plain", "OK");
    }
  }
};
