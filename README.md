# PicoMiner — Duino-Coin miner for Raspberry Pi Pico 2 W

Self-contained [Duino-Coin](https://duinocoin.com) miner firmware for the
Raspberry Pi Pico 2 W (RP2350). No computer needed after flashing: the device
provisions itself over WiFi like a smart-home gadget and mines on both CPU
cores with an optimized single-block SHA1 (one compression per hash).

## Flashing

1. Build (or use an existing `build/PicoMiner.ino.uf2`):
   ```bash
   ./build.sh
   ```
2. Hold the **BOOTSEL** button on the Pico while plugging in the USB cable.
3. A drive named `RP2350` appears — copy `build/PicoMiner.ino.uf2` onto it.
4. The Pico reboots into the firmware automatically.

## First-time setup

1. On your phone or laptop, join the open WiFi network **`picominer`**.
2. A captive-portal setup page opens automatically (if not, browse to
   `http://192.168.1.1`).
3. Pick your home WiFi from the list, enter its password, tap
   **Save & connect**. The device reboots and joins your home network.
   - The onboard LED blinks slowly while in setup mode.
   - If the password was wrong, the `picominer` network reappears — just
     connect and try again.

## Mining

1. From any device on your home network, open **`http://picominer.local`**
   (or the IP shown in your router's client list / on the USB serial console
   at 115200 baud).
2. In **Settings**, enter your Duino-Coin **username** (and mining key if your
   account uses one) and press **Save settings**. Mining starts immediately —
   the LED goes solid while mining.
3. Watch your earnings at [wallet.duinocoin.com](https://wallet.duinocoin.com).

The dashboard shows hashrate (combined and per core), accepted/rejected
shares, difficulty, pool, uptime, WiFi signal, and chip temperature, refreshed
every 2 seconds.

### Difficulty tier

The miner opens **two pool connections** (one per CPU core), each requesting
jobs at the tier set in Settings (default **ESP32**). If you see many rejected
shares or the server complains about your hashrate being too high for the
tier, try a higher tier (`LOW`, `MID`); if jobs take very long, try a lower
one (`ESP32S`, `ESP8266H`). The server's Kolka system also auto-adjusts
difficulty within a tier.

### CPU frequency (overclock)

Settings also has a **CPU frequency** selector: 150 (stock) / 200 / 250
(default) / 300 / 330 MHz. Hashrate scales roughly linearly with the clock.
Selecting a new frequency saves it and reboots the device automatically —
the clock is applied at boot, before WiFi comes up. Above 250 MHz the core
voltage is raised (1.20 V at 300, 1.25 V at 330) and the QSPI flash divider
is increased to keep the flash within spec. Keep an eye on the chip
temperature tile if the device sits in an enclosure.

## Maintenance

- **Reset WiFi** (dashboard → Maintenance) forgets your WiFi and returns the
  device to the `picominer` setup network.
- **Reboot** restarts the device; settings are kept in flash (LittleFS).
- If WiFi drops for more than 2 minutes the device reboots and reconnects on
  its own.

## Technical notes

- Toolchain: `arduino-cli` + [arduino-pico](https://github.com/earlephilhower/arduino-pico)
  core, FQBN `rp2040:rp2040:rpipico2w`, 250 MHz overclock, `-O3`.
- Core 0 runs WiFi, both pool connections and the web server, and hashes its
  own job in bounded chunks; core 1 is a dedicated hash worker fed over the
  inter-core FIFO.
- A DUCO-S1 message (40-char block hash + decimal nonce) always fits one
  SHA1 block, so each candidate costs at most one compression
  (`PicoMiner/DSHA1.h`) — verified against a reference SHA1 on host.
- Midstate caching: the first 40 message bytes are constant per job, so SHA1
  rounds 0–9 are computed once per job and every candidate hash runs only
  rounds 10–79. The nonce counter maintains its digits directly in
  SHA1-padded word layout, so the hot path builds the message tail with three
  byte-swaps instead of a 64-byte block rewrite.
- The round constants are pinned to registers with an empty `asm` barrier;
  without it GCC rematerializes each 32-bit constant from up to three
  immediates per round. The compression loop runs from RAM
  (`__not_in_flash_func`) and compiles to ~1000 Thumb-2 instructions per
  hash, within ~10% of a hand-scheduled assembly bound (SHA1's 21 live
  values vs. 13 usable registers make the remaining stack traffic
  unavoidable).
- Config lives in LittleFS (`/config.txt`); tune constants in
  `PicoMiner/Settings.h`.
