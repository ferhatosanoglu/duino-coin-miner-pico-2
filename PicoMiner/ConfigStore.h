#pragma once
#include <LittleFS.h>
#include "Settings.h"

// Simple key=value config persisted on LittleFS. One value per line, no
// escaping needed for WiFi/Duino credentials (newlines are not valid there).
struct MinerConfig {
  String ssid;
  String pass;
  String username;
  String miningKey;
  String rigName;
  String tier;
  int    cpuMhz = DEFAULT_CPU_MHZ;

  bool hasWifi() const { return ssid.length() > 0; }
  bool hasUsername() const { return username.length() > 0; }
};

static const char *CONFIG_PATH = "/config.txt";

class ConfigStore {
public:
  MinerConfig cfg;

  bool begin() {
    if (!LittleFS.begin()) {
      Serial.println("[cfg] LittleFS mount failed, formatting");
      LittleFS.format();
      if (!LittleFS.begin()) return false;
    }
    load();
    return true;
  }

  void load() {
    cfg = MinerConfig();
    cfg.tier = DUCO_DEFAULT_TIER;
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) return;
    while (f.available()) {
      String line = f.readStringUntil('\n');
      line.trim();
      int eq = line.indexOf('=');
      if (eq <= 0) continue;
      String key = line.substring(0, eq);
      String val = line.substring(eq + 1);
      if      (key == "ssid")       cfg.ssid = val;
      else if (key == "pass")       cfg.pass = val;
      else if (key == "username")   cfg.username = val;
      else if (key == "mining_key") cfg.miningKey = val;
      else if (key == "rig_name")   cfg.rigName = val;
      else if (key == "tier")       cfg.tier = val;
      else if (key == "cpu_mhz")    cfg.cpuMhz = val.toInt();
    }
    f.close();
    if (cfg.tier.length() == 0) cfg.tier = DUCO_DEFAULT_TIER;
  }

  bool save() {
    File f = LittleFS.open(CONFIG_PATH, "w");
    if (!f) {
      Serial.println("[cfg] save failed");
      return false;
    }
    f.printf("ssid=%s\n", cfg.ssid.c_str());
    f.printf("pass=%s\n", cfg.pass.c_str());
    f.printf("username=%s\n", cfg.username.c_str());
    f.printf("mining_key=%s\n", cfg.miningKey.c_str());
    f.printf("rig_name=%s\n", cfg.rigName.c_str());
    f.printf("tier=%s\n", cfg.tier.c_str());
    f.printf("cpu_mhz=%d\n", cfg.cpuMhz);
    f.close();
    return true;
  }

  void resetWifi() {
    cfg.ssid = "";
    cfg.pass = "";
    save();
  }
};
