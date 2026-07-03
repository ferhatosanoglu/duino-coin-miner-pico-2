#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "Settings.h"
#include "ConfigStore.h"
#include "HashWorker.h"

// ---------------------------------------------------------------------------
// Pool discovery (shared by both connections)
// ---------------------------------------------------------------------------
struct PoolInfo {
  String   host;
  uint16_t port = 0;
  String   name;
  bool     valid = false;
  uint32_t lastAttempt = 0;
};

extern PoolInfo g_pool;

// Extract a JSON string/number field without a JSON library.
inline String jsonField(const String &body, const char *key) {
  String pat = String("\"") + key + "\"";
  int k = body.indexOf(pat);
  if (k < 0) return "";
  int colon = body.indexOf(':', k + pat.length());
  if (colon < 0) return "";
  int i = colon + 1;
  while (i < (int)body.length() && (body[i] == ' ')) i++;
  if (i >= (int)body.length()) return "";
  if (body[i] == '"') {
    int end = body.indexOf('"', i + 1);
    return (end < 0) ? "" : body.substring(i + 1, end);
  }
  int end = i;
  while (end < (int)body.length() && (isDigit(body[end]) || body[end] == '.')) end++;
  return body.substring(i, end);
}

inline bool fetchPool() {
  uint32_t now = millis();
  if (g_pool.lastAttempt && now - g_pool.lastAttempt < RECONNECT_DELAY_MS) return false;
  g_pool.lastAttempt = now ? now : 1;

  Serial.println("[pool] fetching " DUCO_POOL_URL);
  WiFiClientSecure tls;
  tls.setInsecure();
  HTTPClient http;
  http.setTimeout(NET_TIMEOUT_MS);
  if (!http.begin(tls, DUCO_POOL_URL)) return false;
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[pool] HTTP %d\n", code);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();

  String ip = jsonField(body, "ip");
  String port = jsonField(body, "port");
  String name = jsonField(body, "name");
  if (ip.length() == 0 || port.toInt() <= 0) {
    Serial.println("[pool] bad response: " + body);
    return false;
  }
  g_pool.host = ip;
  g_pool.port = (uint16_t)port.toInt();
  g_pool.name = name;
  g_pool.valid = true;
  Serial.printf("[pool] using %s (%s:%u)\n", name.c_str(), ip.c_str(), g_pool.port);
  return true;
}

// ---------------------------------------------------------------------------
// One mining connection driving one hash engine (non-blocking state machine)
// ---------------------------------------------------------------------------
template <typename Engine>
class MinerClient {
public:
  // Live stats for the dashboard
  uint32_t sharesAccepted = 0;
  uint32_t sharesRejected = 0;
  uint32_t blocksFound = 0;
  float    hashrate = 0;       // H/s of the last solved job
  uint32_t difficulty = 0;
  String   lastResult = "-";
  bool     connected = false;

  MinerClient(const char *tag, Engine *engine) : tag(tag), engine(engine) {}

  void configure(const MinerConfig *c, const String &ducoId, const String &walletId) {
    cfg = c;
    chipId = ducoId;
    wallet = walletId;
  }

  void tick() {
    if (!cfg || !cfg->hasUsername()) { disconnect(); return; }

    switch (state) {
      case ST_COOLDOWN:
        if (millis() - stateSince < RECONNECT_DELAY_MS) return;
        state = ST_DISCONNECTED;
        // fallthrough
      case ST_DISCONNECTED: {
        if (!g_pool.valid && !fetchPool()) return;
        Serial.printf("[%s] connecting to %s:%u\n", tag, g_pool.host.c_str(), g_pool.port);
        sock.stop();
        if (!sock.connect(g_pool.host.c_str(), g_pool.port)) {
          Serial.printf("[%s] connect failed\n", tag);
          fail(true);
          return;
        }
        sock.setNoDelay(true);
        connected = true;
        rxLen = 0;
        setState(ST_WAIT_VERSION);
        return;
      }

      case ST_WAIT_VERSION: {
        // The greeting may not be newline-terminated; accept whatever
        // arrived after a short settle time.
        String line;
        if (readLine(line)) {
          Serial.printf("[%s] server version: %s\n", tag, line.c_str());
          setState(ST_SEND_JOB);
        } else if (rxLen > 0 && millis() - stateSince > 2000) {
          rxBuf[rxLen] = 0;
          Serial.printf("[%s] server version: %s\n", tag, rxBuf);
          rxLen = 0;
          setState(ST_SEND_JOB);
        }
        return;
      }

      case ST_SEND_JOB: {
        String req = "JOB," + cfg->username + "," + cfg->tier;
        if (cfg->miningKey.length()) req += "," + cfg->miningKey;
        req += "\n";
        sock.print(req);
        setState(ST_WAIT_JOB);
        return;
      }

      case ST_WAIT_JOB: {
        String line;
        if (!readLine(line)) return;
        int c1 = line.indexOf(',');
        int c2 = line.indexOf(',', c1 + 1);
        if (c1 != 40 || c2 != 81 || line.length() <= 82) {
          Serial.printf("[%s] bad job: %s\n", tag, line.c_str());
          fail(false);
          return;
        }
        line.substring(0, 40).toCharArray(jobPrefix, sizeof(jobPrefix));
        line.substring(41, 81).toCharArray(jobTarget, sizeof(jobTarget));
        difficulty = (uint32_t)line.substring(82).toInt();
        engine->start(jobPrefix, jobTarget, difficulty * 100 + 1);
        setState(ST_HASHING);
        return;
      }

      case ST_HASHING: {
        HashResult res;
        if (!engine->poll(res)) {
          if (millis() - stateSince > JOB_TIMEOUT_MS) {
            Serial.printf("[%s] job timeout\n", tag);
            engine->abort();
            fail(false);
          }
          return;
        }
        if (!res.found) {
          // Nonce space exhausted — ask for a fresh job
          Serial.printf("[%s] job exhausted, requesting new one\n", tag);
          setState(ST_SEND_JOB);
          return;
        }
        hashrate = (float)res.nonce * 1e6f / (float)res.elapsedUs;
        char line[192];
        snprintf(line, sizeof(line), "%lu,%.2f,%s %s,%s,DUCOID%s,%s\n",
                 (unsigned long)res.nonce, hashrate,
                 MINER_BANNER, MINER_VERSION,
                 rigName().c_str(), chipId.c_str(), wallet.c_str());
        sock.print(line);
        setState(ST_WAIT_RESULT);
        return;
      }

      case ST_WAIT_RESULT: {
        String line;
        if (!readLine(line)) return;
        if (line.startsWith("GOOD")) {
          sharesAccepted++;
          lastResult = "GOOD";
        } else if (line.startsWith("BLOCK")) {
          sharesAccepted++;
          blocksFound++;
          lastResult = "BLOCK!";
        } else {
          sharesRejected++;
          lastResult = line.length() ? line : "BAD";
          Serial.printf("[%s] share rejected: %s\n", tag, line.c_str());
        }
        setState(ST_SEND_JOB);
        return;
      }
    }
  }

  void disconnect() {
    if (engine->busy) engine->abort();
    if (connected) {
      sock.stop();
      connected = false;
    }
    state = ST_DISCONNECTED;
  }

  bool mining() const { return state == ST_HASHING || state == ST_WAIT_RESULT || state == ST_SEND_JOB || state == ST_WAIT_JOB; }

private:
  enum State { ST_DISCONNECTED, ST_WAIT_VERSION, ST_SEND_JOB, ST_WAIT_JOB, ST_HASHING, ST_WAIT_RESULT, ST_COOLDOWN };

  const char *tag;
  Engine *engine;
  const MinerConfig *cfg = nullptr;
  String chipId, wallet;

  WiFiClient sock;
  State state = ST_DISCONNECTED;
  uint32_t stateSince = 0;
  char rxBuf[128];
  size_t rxLen = 0;
  char jobPrefix[41], jobTarget[41];

  String rigName() const {
    if (cfg->rigName.length()) return cfg->rigName;
    return String("PicoMiner-") + tag;
  }

  void setState(State s) {
    state = s;
    stateSince = millis();
  }

  void fail(bool poolSuspect) {
    if (engine->busy) engine->abort();
    sock.stop();
    connected = false;
    if (poolSuspect) {
      failCount++;
      if (failCount >= 3) {
        g_pool.valid = false;  // force a getPool refresh
        failCount = 0;
      }
    }
    setState(ST_COOLDOWN);
  }
  uint8_t failCount = 0;

  // Non-blocking line reader. Returns true when a full line is available.
  bool readLine(String &out) {
    if (!sock.connected() && !sock.available()) {
      Serial.printf("[%s] connection lost\n", tag);
      fail(true);
      return false;
    }
    while (sock.available()) {
      char c = (char)sock.read();
      if (c == '\n') {
        rxBuf[rxLen] = 0;
        out = String(rxBuf);
        out.trim();
        rxLen = 0;
        if (out.length()) return true;
        continue;  // ignore blank lines
      }
      if (rxLen < sizeof(rxBuf) - 1) rxBuf[rxLen++] = c;
    }
    if (millis() - stateSince > NET_TIMEOUT_MS) {
      Serial.printf("[%s] timeout waiting for server\n", tag);
      fail(true);
    }
    return false;
  }
};
