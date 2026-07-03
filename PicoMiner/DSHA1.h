#pragma once
#include <Arduino.h>

// DUCO-S1 optimized SHA1.
//
// A DUCO-S1 message is lastblockhash (40 ASCII chars) + decimal nonce
// (<= 10 chars), i.e. at most 50 bytes — it always fits in a single
// 64-byte SHA1 block, including padding. So each candidate hash costs
// exactly one compression round over a block whose first 40 bytes never
// change during a job.
//
// Midstate optimization: SHA1 rounds 0..15 each consume one message word
// in order, and words 0..9 hold the constant 40-byte prefix. The state
// after round 9 is therefore identical for every nonce in a job, so it is
// computed once in begin() and every tryNonce() runs only rounds 10..79
// (70 of 80). The per-hash message setup also shrinks from a 64-byte block
// rewrite + 16 word loads to building three words from the nonce digits.

static inline uint32_t sha1_rol(uint32_t v, int b) {
  return (v << b) | (v >> (32 - b));
}

// The round constant is passed through a variable pinned to a register with
// an empty asm barrier (see S1_K). Without it GCC rematerializes the odd
// 32-bit constants inline, costing up to 3 extra instructions per round on
// Thumb-2.
#define S1_K(k, val) uint32_t k = (val); asm("" : "+r"(k));
#define S1_W(i) (w[(i) & 15] = sha1_rol(w[((i) + 13) & 15] ^ w[((i) + 8) & 15] ^ w[((i) + 2) & 15] ^ w[(i) & 15], 1))
#define S1_R0(v, u, x, y, z, i) z += ((u & (x ^ y)) ^ y) + w[i] + k0 + sha1_rol(v, 5); u = sha1_rol(u, 30);
#define S1_R1(v, u, x, y, z, i) z += ((u & (x ^ y)) ^ y) + S1_W(i) + k0 + sha1_rol(v, 5); u = sha1_rol(u, 30);
#define S1_R2(v, u, x, y, z, i) z += (u ^ x ^ y) + S1_W(i) + k1 + sha1_rol(v, 5); u = sha1_rol(u, 30);
#define S1_R3(v, u, x, y, z, i) z += (((u | x) & y) | (u & x)) + S1_W(i) + k2 + sha1_rol(v, 5); u = sha1_rol(u, 30);
#define S1_R4(v, u, x, y, z, i) z += (u ^ x ^ y) + S1_W(i) + k3 + sha1_rol(v, 5); u = sha1_rol(u, 30);

struct DucoHasher {
  uint32_t jw[10];     // message words 0..9 (constant job prefix), big-endian
  uint32_t mid[5];     // SHA1 state after rounds 0..9 (constant per job)
  uint32_t target[5];  // expected digest, big-endian words

  // prefix: 40 ASCII chars of the last block hash
  // targetHex: 40 hex chars of the expected digest
  void begin(const char *prefix, const char *targetHex) {
    for (int i = 0; i < 10; i++) {
      jw[i] = ((uint32_t)(uint8_t)prefix[i * 4] << 24) |
              ((uint32_t)(uint8_t)prefix[i * 4 + 1] << 16) |
              ((uint32_t)(uint8_t)prefix[i * 4 + 2] << 8) |
              (uint32_t)(uint8_t)prefix[i * 4 + 3];
    }
    for (int w = 0; w < 5; w++) {
      uint32_t v = 0;
      for (int i = 0; i < 8; i++) {
        char c = targetHex[w * 8 + i];
        uint32_t d = (c <= '9') ? (c - '0') : ((c | 0x20) - 'a' + 10);
        v = (v << 4) | d;
      }
      target[w] = v;
    }

    // Run the constant rounds 0..9 once
    const uint32_t *w = jw;
    uint32_t k0 = 0x5A827999;
    uint32_t a = 0x67452301, b = 0xEFCDAB89, c = 0x98BADCFE,
             d = 0x10325476, e = 0xC3D2E1F0;
    S1_R0(a,b,c,d,e, 0) S1_R0(e,a,b,c,d, 1) S1_R0(d,e,a,b,c, 2) S1_R0(c,d,e,a,b, 3)
    S1_R0(b,c,d,e,a, 4) S1_R0(a,b,c,d,e, 5) S1_R0(e,a,b,c,d, 6) S1_R0(d,e,a,b,c, 7)
    S1_R0(c,d,e,a,b, 8) S1_R0(b,c,d,e,a, 9)
    mid[0] = a; mid[1] = b; mid[2] = c; mid[3] = d; mid[4] = e;
  }

  // Hash prefix+digits and compare with target. Rounds 10..79 only.
  // tw: message bytes 40..51 (nonce digits + 0x80 pad + zeros) as three
  // little-endian words — exactly the layout DecCounter maintains.
  bool __not_in_flash_func(tryNonce)(const uint32_t tw[3], uint8_t len) {
    uint32_t w[16];
    memcpy(w, jw, sizeof(jw));
    w[10] = __builtin_bswap32(tw[0]);
    w[11] = __builtin_bswap32(tw[1]);
    w[12] = __builtin_bswap32(tw[2]);
    // Bytes 52..59 are always zero (message <= 50 bytes); 60..63 = bit length
    w[13] = 0;
    w[14] = 0;
    w[15] = (uint32_t)(40 + len) * 8;

    uint32_t a = mid[0], b = mid[1], c = mid[2], d = mid[3], e = mid[4];
    S1_K(k0, 0x5A827999)

    S1_R0(a,b,c,d,e,10) S1_R0(e,a,b,c,d,11)
    S1_R0(d,e,a,b,c,12) S1_R0(c,d,e,a,b,13) S1_R0(b,c,d,e,a,14) S1_R0(a,b,c,d,e,15)
    S1_R1(e,a,b,c,d,16) S1_R1(d,e,a,b,c,17) S1_R1(c,d,e,a,b,18) S1_R1(b,c,d,e,a,19)
    S1_K(k1, 0x6ED9EBA1)
    S1_R2(a,b,c,d,e,20) S1_R2(e,a,b,c,d,21) S1_R2(d,e,a,b,c,22) S1_R2(c,d,e,a,b,23)
    S1_R2(b,c,d,e,a,24) S1_R2(a,b,c,d,e,25) S1_R2(e,a,b,c,d,26) S1_R2(d,e,a,b,c,27)
    S1_R2(c,d,e,a,b,28) S1_R2(b,c,d,e,a,29) S1_R2(a,b,c,d,e,30) S1_R2(e,a,b,c,d,31)
    S1_R2(d,e,a,b,c,32) S1_R2(c,d,e,a,b,33) S1_R2(b,c,d,e,a,34) S1_R2(a,b,c,d,e,35)
    S1_R2(e,a,b,c,d,36) S1_R2(d,e,a,b,c,37) S1_R2(c,d,e,a,b,38) S1_R2(b,c,d,e,a,39)
    S1_K(k2, 0x8F1BBCDC)
    S1_R3(a,b,c,d,e,40) S1_R3(e,a,b,c,d,41) S1_R3(d,e,a,b,c,42) S1_R3(c,d,e,a,b,43)
    S1_R3(b,c,d,e,a,44) S1_R3(a,b,c,d,e,45) S1_R3(e,a,b,c,d,46) S1_R3(d,e,a,b,c,47)
    S1_R3(c,d,e,a,b,48) S1_R3(b,c,d,e,a,49) S1_R3(a,b,c,d,e,50) S1_R3(e,a,b,c,d,51)
    S1_R3(d,e,a,b,c,52) S1_R3(c,d,e,a,b,53) S1_R3(b,c,d,e,a,54) S1_R3(a,b,c,d,e,55)
    S1_R3(e,a,b,c,d,56) S1_R3(d,e,a,b,c,57) S1_R3(c,d,e,a,b,58) S1_R3(b,c,d,e,a,59)
    S1_K(k3, 0xCA62C1D6)
    S1_R4(a,b,c,d,e,60) S1_R4(e,a,b,c,d,61) S1_R4(d,e,a,b,c,62) S1_R4(c,d,e,a,b,63)
    S1_R4(b,c,d,e,a,64) S1_R4(a,b,c,d,e,65) S1_R4(e,a,b,c,d,66) S1_R4(d,e,a,b,c,67)
    S1_R4(c,d,e,a,b,68) S1_R4(b,c,d,e,a,69) S1_R4(a,b,c,d,e,70) S1_R4(e,a,b,c,d,71)
    S1_R4(d,e,a,b,c,72) S1_R4(c,d,e,a,b,73) S1_R4(b,c,d,e,a,74) S1_R4(a,b,c,d,e,75)
    S1_R4(e,a,b,c,d,76) S1_R4(d,e,a,b,c,77) S1_R4(c,d,e,a,b,78) S1_R4(b,c,d,e,a,79)

    if ((a + 0x67452301) != target[0]) return false;
    return (b + 0xEFCDAB89) == target[1] && (c + 0x98BADCFE) == target[2] &&
           (d + 0x10325476) == target[3] && (e + 0xC3D2E1F0) == target[4];
  }
};

#undef S1_W
#undef S1_R0
#undef S1_R1
#undef S1_R2
#undef S1_R3
#undef S1_R4

// Incrementing decimal counter matching str(nonce): 0, 1, 2, ...
// The digit buffer is kept in exactly the SHA1 message-tail layout tryNonce
// wants (digits, 0x80 padding byte, zeros, word-aligned), so the hot path
// hands the words straight to the hasher without copying.
struct DecCounter {
  union {
    char     d[12];
    uint32_t w[3];
  };
  uint8_t len;

  void reset() {
    memset(d, 0, sizeof(d));
    d[0] = '0';
    d[1] = (char)0x80;
    len = 1;
  }

  void inc() {
    int i = len - 1;
    while (i >= 0) {
      if (d[i] < '9') { d[i]++; return; }
      d[i] = '0';
      i--;
    }
    memmove(d + 1, d, len);  // 10^len: shift digits right, prepend '1'
    d[0] = '1';
    len++;
    d[len] = (char)0x80;     // pad byte follows the (now longer) digits
  }
};
