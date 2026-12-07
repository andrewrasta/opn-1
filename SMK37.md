# OPN-1 on the M-Vave SMK-37

This branch adds a build target (`BOARD=smk37`) for the M-Vave 37-key synth keyboards built on the JieLi AC7911B:

| Keyboard | Package | Identity |
| --- | --- | --- |
| **M-Vave SMK-37 Pro** | `opn-1-smk37.fwsc` | `SMK-37 Pro_950` |
| **M-Vave SMK-37 Elite** / **Donner Starrykey 37 Play** | `opn-1-smk37-elite.fwsc` | `SMK-37 Elite_950` |
| **M-Vave MKE-P37** | `opn-1-smk37-mke.fwsc` | `MKE-P37_950` |

All four keyboards share the same board, pinout, and 1 MiB NOR flash layout. The default build (`./build.sh`) remains the M-Vave FM-1 and is byte-for-byte unchanged.

---

## Controls

### Keys & Velocity

- **All 37 keys** (`C3`..`C6` at `OCTAVE 0`) play the active part or setup with per-key velocity from the two-contact keybed and the unit's factory velocity calibration in `USRTRIM` (`0xC1000`, with defaults if absent).
- Keys `5..31` (`F3`..`G5`) are the FM-1's 27 keys; keys `0..4` (`C3`..`E3`) and `32..36` (`G#5`..`C6`) extend the keyboard down and up on the same part.

### 16 Velocity Pads & RGB Feedback

- In **Note mode** (`SOUND`, `OPERATOR`, `ENVELOPES`, `LFO`, `FX`, `ARP`, `GLOBAL`), the 16 pads play the 16 white keys `F3`..`G5` (`F3 G3 A3 B3 C4 D4 E4 F4 G4 A4 B4 C5 D5 E5 F5 G5`) with velocity (bottom row left-to-right, then top row left-to-right).
- In **Grid mode** (`DRUMS`, `SETUP`, `SEQ`), pads `1..16` follow reading order (`0..15`, top-left to bottom-right).
- **RGB pad LEDs** reflect the active page:
  - White flash on note hit
  - Operator group colours (`OP 1..4` in groups of four pads, active operator bright) on `OPERATOR` and `ENVELOPES`
  - Active drum slots on `DRUMS`
  - Live channel activity on the `SEQ` monitor
  - Root/fifth highlights on FM and PSG play pages

### 4 Faders (`F1`..`F4`) & `FADER BANK`

`FADER BANK` cycles through four operator banks (`A`..`D`) with soft takeover (after switching banks, a fader takes effect only once moved):

| Bank | Header message | Faders `F1`..`F4` |
| --- | --- | --- |
| **A** | `FADERS A: OP LEVEL` | Operator `1..4` Level (`TL`, `127 - fader`) |
| **B** | `FADERS B: OP ATTACK` | Operator `1..4` Attack (`AR`, `0..31`) |
| **C** | `FADERS C: OP DECAY` | Operator `1..4` Decay 1 (`D1R`, `0..31`) |
| **D** | `FADERS D: OP RELEASE` | Operator `1..4` Release (`RR`, `0..15`) |

Moving fader `F1`..`F4` also selects Operator `1..4` on the screen.

### Pitch & Mod Wheels

- **Pitch wheel**: smooth pitch bend (`-8192..+8191`, using the part's or global bend range; default ±2 semitones) with automatic rest-centre tracking.
- **Mod wheel**: adds vibrato depth (`0..127`).

### 8 Endless Encoders (`K1`..`K8`)

| Knob | Function |
| --- | --- |
| **K1** | Master volume |
| **K2** | `SELECT` (step through `FM 1..6`, `PSG 1..3`, `NOISE`, `DRUMS`, or operators on `OPERATOR`/`ENVELOPES`) |
| **K3** | `ALGORITHM` (`1..8` on FM parts) |
| **K4** | `PRESETS` (step through populated slots in the 128-patch library) |
| **K5..K8** | Page parameters `K5..K8` (shown in the four boxes at the bottom of the screen) |

### Panel Buttons

| SMK-37 Button | OPN-1 Function |
| --- | --- |
| `PATCH` | `HOME` (`SOUND` page) |
| `PARA` | `EDIT` (`OPERATOR` page; press again for next operator) |
| `CHORD` | `ENV` (`ENVELOPES` page; press again for next operator) |
| `NOTE REPEAT` | `LFO` page |
| `FX` | `FX` (Vibrato / Detune) page |
| `ARP` | `ARP` page and toggle |
| `SCALE` | `SEL` (next operator on `OPERATOR`/`ENVELOPES`, else next part) |
| `GLOBE` | `GLO` (`GLOBAL` page; press again for `SETUP`) |
| `BT` | `SAVE` (save patch and setup to flash) |
| `SEQ` | `SEQ` live channel monitor |
| `PLAY` | Stop streamed song |
| `REC` | Grab current chip registers into the FM parts |
| `OCT-` / `OCT+` | Octave down / up (`-3..+3`) |
| `<` / `>` | Previous / next page |
| `FADER BANK` | Cycle fader bank `A` → `B` → `C` → `D` |
| `KNOB BANK` | **Tap:** `HOME` (`SOUND` page) · **Hold (0.3 s):** `PANEL CHECK` diagnostic screen |

---

## Building

See [BUILDING.md](BUILDING.md) for toolchain and SDK setup.

```sh
# Build all three SMK-37 packages (pro, elite, mke):
./build.sh smk37 all

# Or build a single model (pro, elite, or mke):
./build.sh smk37 pro
```

Output packages in `build/`:
- `build/opn-1-smk37.fwsc` (`SMK-37 Pro_950`)
- `build/opn-1-smk37-elite.fwsc` (`SMK-37 Elite_950`)
- `build/opn-1-smk37-mke.fwsc` (`MKE-P37_950`)

---

## Installing

Connect the keyboard over USB, close any DAW or browser tab using Web MIDI, and run:

```sh
python3 tools/fm1_install.py build/opn-1-smk37.fwsc
```

(Use `opn-1-smk37-elite.fwsc` or `opn-1-smk37-mke.fwsc` if you prefer that model identity; `fm1_install.py` recognises `SMK-37 Pro`, `SMK-37 Elite`, `MKE-P37`, and `STARRYKEY-37 PLAY` as the same hardware family while refusing FM-1 packages on an SMK-37 and vice versa.)

To check the connected device without writing:

```sh
python3 tools/fm1_install.py --info
```

**USB Rescue:** Hold **OCT-** while switching the keyboard on to start straight into the USB SysEx updater without starting the audio engine.

---

## Returning to Official M-Vave Firmware

Open M-Vave's **M-UPGRADE** utility (or `python3 tools/fm1_install.py --force <stock.fwsc>`) with the official `.fwsc` package for your keyboard model (`SMK-37_Pro_016.fwsc`, `SMK-37_Elite_016.fwsc`, etc.) and run the upgrade as normal.

---

## Flash Layout & Safety

Every flash erase and write in both the application (`firmware/hal/fm1_flash.h`) and the RAM update loader (`firmware/loader/loader.c`) is checked against the SMK-37 allow-list (`firmware/hal/fm1_flash_map.h`, `firmware/src/smk_store.h`):

- **`0x000000..0x003FFF` (16 KiB bootloader head):** read-only; verified before any update and never erased.
- **`0x004000..0x09CFFF` (`PRCT` application area, 612 KiB):** written only by the update loader during firmware installation; the region table at `0x4000` preserves the stock `VM`, `PRCT`, `BTIF`, `USRTRIM`, `USRFLASH`, and `USR` entries.
- **`0x09D000..0x0BFFFF` (`VM` store & OTA staging window, 140 KiB):**
  - `0x09D000` (4 KiB): OPN-1 settings (`settings_load` / `settings_save`)
  - `0x09E000..0x0ADFFF` (64 KiB): OPN-1 patch library, PSG shapes, and drum kit store
  - `0x0AF000` (4 KiB): `SMK37DATA\0OPN1\0\0` owner tag (clears stale data when switching between different custom firmwares)
  - `0x0BB000..0x0BFFFF` (20 KiB): OTA loader staging
- **`0x0C0000..0x0C1FFF` (`BTIF` & `USRTRIM` factory key/pad/wheel calibration):** **protected**, read-only.
- **`0x0C2000..0x0EAFFF` (`USRFLASH` stock key/knob/MIDI preset mapping):** **protected**, never written by OPN-1.
- **`0x0F4000..0x0FFFFF` (`USR` serial number & `key_mac` BLE MAC address):** **protected**, read-only.
