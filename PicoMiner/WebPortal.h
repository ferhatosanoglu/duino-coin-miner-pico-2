#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "Settings.h"
#include "ConfigStore.h"
#include "pages.h"

// First-run captive portal: open AP "picominer", every DNS name resolves to
// 192.168.1.1, OS connectivity probes get redirected so the setup page pops
// up automatically.
class WebPortal {
public:
  WebPortal(ConfigStore &store) : store(store), server(80) {}

  void begin() {
    // Scan while still in STA mode — results are cached and served to the page
    Serial.println("[portal] scanning networks...");
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    scanJson = "[";
    for (int i = 0; i < n && i < 20; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      if (scanJson.length() > 1) scanJson += ",";
      ssid.replace("\\", "\\\\");
      ssid.replace("\"", "\\\"");
      scanJson += "{\"ssid\":\"" + ssid + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
                  ",\"open\":" + String(WiFi.encryptionType(i) == ENC_TYPE_NONE ? "true" : "false") + "}";
    }
    scanJson += "]";
    WiFi.scanDelete();

    Serial.println("[portal] starting AP " AP_SSID);
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(AP_IP, AP_IP, AP_NETMASK);
    WiFi.softAP(AP_SSID);  // open network

    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", AP_IP);

    server.on("/", HTTP_GET, [this]() { sendSetupPage(); });
    server.on("/api/scan", HTTP_GET, [this]() {
      server.send(200, "application/json", scanJson);
    });
    server.on("/save", HTTP_POST, [this]() { handleSave(); });
    // Anything else (including OS captive-portal probes) → redirect to us
    server.onNotFound([this]() { redirect(); });
    server.begin();
    Serial.print("[portal] setup page at http://");
    Serial.println(WiFi.softAPIP());
  }

  void tick() {
    dns.processNextRequest();
    server.handleClient();
    if (rebootAt && (int32_t)(millis() - rebootAt) > 0) {
      Serial.println("[portal] rebooting into station mode");
      rp2040.reboot();
    }
  }

private:
  ConfigStore &store;
  WebServer server;
  DNSServer dns;
  String scanJson = "[]";
  uint32_t rebootAt = 0;

  void sendSetupPage() {
    server.send_P(200, "text/html", PAGE_SETUP);
  }

  void redirect() {
    server.sendHeader("Location", String("http://") + AP_IP.toString() + "/", true);
    server.send(302, "text/plain", "");
  }

  void handleSave() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    ssid.trim();
    if (ssid.length() == 0) {
      server.send(400, "text/plain", "SSID required");
      return;
    }
    store.cfg.ssid = ssid;
    store.cfg.pass = pass;
    store.save();
    Serial.printf("[portal] saved WiFi \"%s\", rebooting soon\n", ssid.c_str());
    server.send(200, "text/plain", "OK");
    rebootAt = millis() + 2500;
  }
};
