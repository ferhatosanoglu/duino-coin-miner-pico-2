#pragma once
#include <Arduino.h>
#include "DSHA1.h"
#include "Settings.h"

// Two hash engines, one per core:
//   - Core1Engine: all networking lives on core 0, so core 1 is a pure hash
//     worker. Jobs/results are exchanged through a shared struct guarded by
//     the inter-core hardware FIFO (one outstanding message per direction).
//   - Core0Engine: hashes in bounded chunks inside loop() so the web server
//     and sockets stay responsive.

struct HashResult {
  bool     found;
  uint32_t nonce;
  uint32_t elapsedUs;
};

// ---------------------------------------------------------------------------
// Core 1 worker
// ---------------------------------------------------------------------------
#define FIFO_CMD_START  0xD0C00001u
#define FIFO_CMD_ABORT  0xD0C00002u
#define FIFO_CMD_DONE   0xD0C00003u

struct SharedJob {
  char     prefix[41];
  char     targetHex[41];
  uint32_t maxNonce;   // inclusive upper bound
};

extern volatile SharedJob  g_core1Job;
extern volatile HashResult g_core1Result;

class Core1Engine {
public:
  bool busy = false;

  void start(const char *prefix, const char *targetHex, uint32_t maxNonce) {
    uint32_t stale;
    while (rp2040.fifo.pop_nb(&stale)) {}  // discard leftovers from aborts
    memcpy((void *)g_core1Job.prefix, prefix, 41);
    memcpy((void *)g_core1Job.targetHex, targetHex, 41);
    g_core1Job.maxNonce = maxNonce;
    __dmb();
    rp2040.fifo.push(FIFO_CMD_START);
    busy = true;
  }

  // Returns true once the worker reports back; result copied to out.
  bool poll(HashResult &out) {
    if (!busy) return false;
    uint32_t msg;
    if (!rp2040.fifo.pop_nb(&msg)) return false;
    if (msg != FIFO_CMD_DONE) return false;  // ignore unexpected words
    __dmb();
    out.found = g_core1Result.found;
    out.nonce = g_core1Result.nonce;
    out.elapsedUs = g_core1Result.elapsedUs;
    busy = false;
    return true;
  }

  void abort() {
    if (!busy) return;
    rp2040.fifo.push(FIFO_CMD_ABORT);
    // Drain the DONE the worker sends after aborting
    uint32_t msg;
    uint32_t t0 = millis();
    while (millis() - t0 < 2000) {
      if (rp2040.fifo.pop_nb(&msg) && msg == FIFO_CMD_DONE) break;
      delayMicroseconds(50);
    }
    busy = false;
  }
};

// Body of loop1() — blocks waiting for jobs, hashes, reports back.
inline void core1WorkerLoop() {
  uint32_t cmd = rp2040.fifo.pop();  // blocking wait for a job
  if (cmd != FIFO_CMD_START) {
    if (cmd == FIFO_CMD_ABORT) rp2040.fifo.push(FIFO_CMD_DONE);
    return;
  }
  __dmb();
  static DucoHasher hasher;
  static DecCounter counter;
  char prefix[41], targetHex[41];
  memcpy(prefix, (const void *)g_core1Job.prefix, 41);
  memcpy(targetHex, (const void *)g_core1Job.targetHex, 41);
  uint32_t maxNonce = g_core1Job.maxNonce;

  hasher.begin(prefix, targetHex);
  counter.reset();

  uint32_t t0 = micros();
  bool found = false, aborted = false;
  uint32_t nonce = 0;
  for (nonce = 0; nonce <= maxNonce; nonce++) {
    if (hasher.tryNonce(counter.w, counter.len)) { found = true; break; }
    counter.inc();
    if ((nonce & (CORE1_ABORT_CHECK - 1)) == (CORE1_ABORT_CHECK - 1)) {
      uint32_t msg;
      if (rp2040.fifo.pop_nb(&msg) && msg == FIFO_CMD_ABORT) { aborted = true; break; }
    }
  }
  uint32_t elapsed = micros() - t0;

  g_core1Result.found = found && !aborted;
  g_core1Result.nonce = nonce;
  g_core1Result.elapsedUs = elapsed ? elapsed : 1;
  __dmb();
  rp2040.fifo.push(FIFO_CMD_DONE);
}

// ---------------------------------------------------------------------------
// Core 0 chunked engine
// ---------------------------------------------------------------------------
class Core0Engine {
public:
  bool busy = false;

  void start(const char *prefix, const char *targetHex, uint32_t maxNonce_) {
    hasher.begin(prefix, targetHex);
    counter.reset();
    nonce = 0;
    maxNonce = maxNonce_;
    startUs = micros();
    busy = true;
  }

  // Hash one chunk. Returns true when the job is finished (found or exhausted).
  bool poll(HashResult &out) {
    if (!busy) return false;
    uint32_t n = CORE0_HASH_CHUNK;
    while (n-- && nonce <= maxNonce) {
      if (hasher.tryNonce(counter.w, counter.len)) {
        out.found = true;
        out.nonce = nonce;
        out.elapsedUs = micros() - startUs;
        if (!out.elapsedUs) out.elapsedUs = 1;
        busy = false;
        return true;
      }
      counter.inc();
      nonce++;
    }
    if (nonce > maxNonce) {  // exhausted without a match (bad job)
      out.found = false;
      out.nonce = nonce;
      out.elapsedUs = micros() - startUs;
      if (!out.elapsedUs) out.elapsedUs = 1;
      busy = false;
      return true;
    }
    return false;
  }

  void abort() { busy = false; }

private:
  DucoHasher hasher;
  DecCounter counter;
  uint32_t nonce = 0, maxNonce = 0, startUs = 0;
};
