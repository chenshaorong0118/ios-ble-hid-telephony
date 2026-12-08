# ios-ble-hid-telephony

[English](README.md) | [简体中文](README.zh-CN.md)

> **Part of `iHIDCore`** — *Open-source HID capabilities for Apple devices.*

**Interactive ESP32-S3 BLE HID probe & reference firmware for Apple iOS `Telephony (0x0B)` + `Consumer Control (0x0C)` + `Keyboard (0x07)` system controls — verified on an unjailbroken iPhone 17 Pro (iOS 27) with a real-device compatibility matrix separating what actually works on iPhone from iPadOS/desktop myths.**

> Real-device verified on unjailbroken **iPhone 17 Pro (iOS 27)** with **ESP32-S3-PICO-1** (`NimBLE-Arduino 2.5.1`, `esp32:esp32 3.3.12`), zero MFi, zero Accessibility toggles required.

---

## Real-Device Compatibility Matrix (iPhone 17 Pro, iOS 27, BLE HID)

All three HID Input collections are natively enumerated and subscribed by iOS on pairing: **`subs=[Consumer:1, Telephony:1, Keyboard:1]`**.

### 1. Consumer Control (`Usage Page 0x0C`)

| Usage ID | HID Usage Name | Observed on iPhone 17 Pro (iOS 27) | Notes |
| :---: | :--- | :---: | :--- |
| **`0x0040`** | **Menu** | **Works** | Returns to Home Screen (~100 ms) from normal apps (dismiss Spotlight overlay first if open) |
| **`0x006F`** | **Display Brightness Increment** | **Works** | Increases screen brightness immediately |
| **`0x0070`** | **Display Brightness Decrement** | **Works** | Decreases screen brightness immediately |
| **`0x0221`** | **AC Search** | **Works** | Opens system Spotlight Search immediately |
| `0x0223` | AC Home | No effect | Use `0x0040` (`Menu`) instead of `0x0223` on iOS |
| `0x0030` | Power | No effect | Does not lock screen on iOS 27 |
| `0x019E` | AL Terminal Lock / Screensaver | No effect | Does not lock screen on iOS 27 |

### 2. Standard Keyboard System Shortcuts (`Usage Page 0x07`, Full Keyboard Access OFF)

| Shortcut | Intended Action | Observed on iPhone 17 Pro (iOS 27) | Notes |
| :--- | :--- | :---: | :--- |
| `Cmd+H` | Home Screen | No effect | Unlike iPadOS, default iPhone ignores `Cmd+H` (use Consumer `0x0040`) |
| `Cmd+Shift+3` | Screenshot | No effect | Not triggered on default iPhone without Full Keyboard Access |
| `Cmd+Tab` | App Switcher | No effect | Not triggered on default iPhone without Full Keyboard Access |

### 3. Telephony Headset (`Usage Page 0x0B`, `Usage 0x05`)

| Bit | Usage ID | HID Usage Name | BLE Subscription / Transport | Call-Control Caveats |
| :---: | :---: | :--- | :---: | :--- |
| 0 | `0x20` | Hook Switch | Subscribed (`T:1`), `rc=0` | Answer / End active CallKit-integrated calls |
| 1 | `0x21` | Flash | Subscribed (`T:1`), `rc=0` | Hold / Swap |
| 2 | `0x23` | Hold | Subscribed (`T:1`), `rc=0` | Hold active call |
| 3 | `0x24` | Redial | Subscribed (`T:1`), `rc=0` | Redial |
| 4 | `0x26` | Drop | Subscribed (`T:1`), `rc=0` | Hang up / Decline (unreliable on non-CallKit VoIP apps) |
| 5 | `0x2F` | Phone Mute | Subscribed (`T:1`), `rc=0` | Mute microphone during call |
| 6 | `0x50` | Speed Dial | Subscribed (`T:1`), `rc=0` | Raw bit exposed for probing |
| 7 | `0x07` | Programmable Button | Subscribed (`T:1`), `rc=0` | Raw bit exposed for probing |

> **Practical VoIP / CallKit Note**: While iOS natively subscribes to the BLE HID `0x0B` Telephony Headset report, end-to-end call hang-up behavior depends on whether the active call uses Apple's **CallKit** framework (for example, mainland China WeChat voice calls without CallKit do not reliably hang up via HID call-control usages, requiring touch-screen fallback via [`ios-ble-hid-multitouch`](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)).

---

## Descriptor Architecture (3 Reports, 125 Bytes)

- **Report ID 1 (`0x0C` Consumer Control, 2 B)**: 16-bit Array covering `0x0000..0x03FF`, allowing live testing of any Consumer usage over serial (`c <hex>`).
- **Report ID 2 (`0x0B` Telephony Headset, 1 B)**: 8 explicit 1-bit Variable call-control usages under `Usage Page (0x0B), Usage (0x05 Headset)`.
- **Report ID 3 (`0x07` Keyboard, 8 B)**: Standard 6-key rollover HID keyboard for side-by-side shortcut testing.

---

## Quick Start (ESP32-S3)

### Requirements
- ESP32-S3 board (tested on ESP32-S3-PICO-1, 8 MB Flash / 8 MB OPI PSRAM)
- `arduino-cli` with `esp32:esp32` (`3.3.12`) and `NimBLE-Arduino` (`2.5.1`)

### Build & Flash

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_telephony
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_telephony
```

### Serial Commands (`115200` baud)
1. Pair **`iHIDCore-Telephony`** in iPhone **Settings › Bluetooth**.
2. Open USB CDC serial and send:
   - `s` — Print BLE connection, encryption, and `subs=[C, T, K]` status
   - `c <hex>` — Send any 16-bit Consumer usage (e.g. `c 0040`, `c 006F`, `c 0070`, `c 0221`, `c 00B8`, `c 029D`)
   - `hook` / `flash` / `hold` / `redial` / `drop` / `mute` — Send Telephony (`0x0B`) controls
   - `t <0..7>` — Send raw Telephony bit
   - `k home|spot|shot|lock|switch|ctrlspc` — Send Keyboard (`0x07`) shortcut comparisons

---

## Known Limitations & Compliance
- **iPhone vs iPadOS differences**: Several `Cmd+...` keyboard shortcuts work on iPadOS by default but have no effect on iPhone unless Full Keyboard Access is enabled.
- **Hardware identifiers & certification**: Uses the `pid.codes` test-only PnP ID (`0x1209:0x0001`) strictly for local prototyping. Commercial hardware must obtain its own VID/PID and complete Bluetooth SIG Qualification and applicable regulatory certifications.

---

## iHIDCore Family

| Repository | Capability | HID Usage Page / Transport | Status |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | Telephony & Consumer system control matrix | `0x0B` Telephony + `0x0C` Consumer (BLE / USB-compatible) | Available |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | Direct UTF-16LE Unicode & Emoji input (~184 chars/s) | `0x10` Unicode (BLE / USB-compatible) | Available |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5-finger absolute multi-touch & 4-orientation mapping | `0x0D` Digitizer + `0x0C` Consumer (BLE / USB-compatible) | Available |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | Bidirectional Apple BCI UI scan feedback & index selection | `0x60` BCI (BLE / USB-compatible) | Available |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS notification/OTP/call client + HID `0x10` coexistence | BLE ANCS + `0x10` Unicode | Available |
| `ios-ble-hid-braille` | VoiceOver Braille display feedback *(research)* | `0x41` Braille | Planned |

---

## License & Commercial Use

This project is licensed under **[GNU AGPL-3.0-or-later](LICENSE)**, with **commercial licensing available separately**:

- **Open Source (`AGPL-3.0-or-later`)**: Free for personal study, local private modification, and AGPL-3.0-compatible open-source projects. Distributing modified firmware or operating a modified version over a network for users (AGPL Section 13) triggers corresponding source-code obligations under AGPL-3.0. Merely communicating with other applications over the standard HID protocol does not by itself make them AGPL derivative works.
- **Commercial Licensing**: If you wish to incorporate this firmware/code into closed-source hardware, proprietary firmware, or commercial products without AGPL-3.0 obligations, please contact the author (`@chenshaorong0118`) for a separate commercial license.
