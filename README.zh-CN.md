# ios-ble-hid-telephony

[English](README.md) | [简体中文](README.zh-CN.md)

> **隶属于 `iHIDCore` 技术体系** — *Open-source HID capabilities for Apple devices.*

**基于 ESP32-S3 的免越狱 iOS BLE HID `Telephony (0x0B)` + `Consumer Control (0x0C)` + `Keyboard (0x07)` 交互式探测与系统控制参考固件 —— 已在 iPhone 17 Pro（iOS 27）真机逐项实测，给出无水分的系统按键兼容矩阵，帮开发者避开桌面/iPadOS 与 iPhone 行为差异的常见坑。**

> 已在免越狱 **iPhone 17 Pro（iOS 27）** + **ESP32-S3-PICO-1**（`NimBLE-Arduino 2.5.1`，`esp32:esp32 3.3.12`）真机实测，无需 MFi，无需开启任何辅助功能。

---

## 真机实测兼容矩阵（iPhone 17 Pro，iOS 27，BLE HID）

配对后，iOS 原生同时枚举并订阅全部 3 路 HID Input 报告：**`subs=[Consumer:1, Telephony:1, Keyboard:1]`**。

### 1. Consumer Control（`Usage Page 0x0C`）

| Usage ID | 规范名称 | iPhone 17 Pro (iOS 27) 实测 | 说明 |
| :---: | :--- | :---: | :--- |
| **`0x0040`** | **Menu** | **✅ 有效** | 在普通 App 内 ~100 ms 直返主屏幕（若 Spotlight 搜索层打开需先退出搜索） |
| **`0x006F`** | **Display Brightness Increment** | **✅ 有效** | 直接硬件调高屏幕亮度 |
| **`0x0070`** | **Display Brightness Decrement** | **✅ 有效** | 直接硬件调低屏幕亮度 |
| **`0x0221`** | **AC Search** | **✅ 有效** | 直接拉起系统 Spotlight 全局搜索 |
| `0x0223` | AC Home | ❌ 无反应 | iOS 回主屏请用 `0x0040`（`Menu`），不要用 `0x0223` |
| `0x0030` | Power | ❌ 无反应 | iOS 27 下不会锁屏 |
| `0x019E` | AL Terminal Lock / Screensaver | ❌ 无反应 | iOS 27 下不会锁屏 |

### 2. 标准键盘系统快捷键（`Usage Page 0x07`，未开全键盘控制）

| 组合键 | 预期功能 | iPhone 17 Pro (iOS 27) 实测 | 说明 |
| :--- | :--- | :---: | :--- |
| `Cmd+H` | 回主屏 | ❌ 无反应 | 与 iPadOS 不同，默认 iPhone 不响应 `Cmd+H`（请用 Consumer `0x0040`） |
| `Cmd+Shift+3` | 系统截屏 | ❌ 无反应 | 默认 iPhone 未开全键盘控制时不触发 |
| `Cmd+Tab` | 多任务切换器 | ❌ 无反应 | 默认 iPhone 未开全键盘控制时不触发 |

### 3. Telephony 话务控制（`Usage Page 0x0B`，`Usage 0x05 Headset`）

| Bit | Usage ID | 规范名称 | BLE 订阅与传输 | 通话控制说明 |
| :---: | :---: | :--- | :---: | :--- |
| 0 | `0x20` | Hook Switch | 已订阅 (`T:1`)，`rc=0` | 接听 / 挂断接入 CallKit 的通话 |
| 1 | `0x21` | Flash | 已订阅 (`T:1`)，`rc=0` | 通话保持 / 切换 |
| 2 | `0x23` | Hold | 已订阅 (`T:1`)，`rc=0` | 保持通话 |
| 3 | `0x24` | Redial | 已订阅 (`T:1`)，`rc=0` | 重拨 |
| 4 | `0x26` | Drop | 已订阅 (`T:1`)，`rc=0` | 挂断 / 拒接（非 CallKit VoIP 应用并不可靠） |
| 5 | `0x2F` | Phone Mute | 已订阅 (`T:1`)，`rc=0` | 通话静音 |
| 6 | `0x50` | Speed Dial | 已订阅 (`T:1`)，`rc=0` | 保留探测位 |
| 7 | `0x07` | Programmable Button | 已订阅 (`T:1`)，`rc=0` | 保留探测位 |

> **实战提示（CallKit 边界）**：尽管 iOS 27 原生订阅了 BLE HID `0x0B` 话务耳麦报告，实际挂断/接听效果强依赖于当前通话 App 是否接入 Apple **CallKit**（例如中国大陆版微信语音通话未走 CallKit，硬件通话键挂断不可靠，仍需配合 [`ios-ble-hid-multitouch`](https://github.com/chenshaorong0118/ios-ble-hid-multitouch) 触控兜底）。

---

## 描述符结构（3 个 Report，共 125 字节）

- **Report ID 1（`0x0C` Consumer Control，2 B）**：16-bit Array 覆盖 `0x0000..0x03FF`，可通过串口 `c <hex>` 实时探测任意 Consumer Usage。
- **Report ID 2（`0x0B` Telephony Headset，1 B）**：在 `Usage Page (0x0B), Usage (0x05 Headset)` 下显式定义 8 个 1-bit 话务控制键。
- **Report ID 3（`0x07` Keyboard，8 B）**：标准 6 键无冲键盘，用于系统快捷键对比测试。

---

## 快速复现（ESP32-S3）

### 环境要求
- ESP32-S3 开发板（实测：ESP32-S3-PICO-1，8 MB Flash / 8 MB OPI PSRAM）
- `arduino-cli` + `esp32:esp32`（`3.3.12`）+ `NimBLE-Arduino`（`2.5.1`）

### 编译与烧录

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_telephony
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_telephony
```

### 串口指令（`115200` 波特率）
1. 在 iPhone **设置 › 蓝牙** 中配对连接 **`iHIDCore-Telephony`**。
2. 打开 USB CDC 串口并按行发送：
   - `s` — 查看 BLE 连接、加密及三路订阅状态 `subs=[C, T, K]`
   - `c <hex>` — 发送任意 16 位 Consumer Usage（如 `c 0040`, `c 006F`, `c 0070`, `c 0221`, `c 00B8`, `c 029D`）
   - `hook` / `flash` / `hold` / `redial` / `drop` / `mute` — 发送 Telephony（`0x0B`）话务控制键
   - `t <0..7>` — 发送原始 Telephony 位
   - `k home|spot|shot|lock|switch|ctrlspc` — 发送键盘（`0x07`）系统快捷键对照

---

## 已知边界与合规说明
- **iPhone 与 iPadOS 差异**：多项 `Cmd+...` 键盘快捷键仅在 iPadOS 默认生效，iPhone 默认状态（未开全键盘控制）不响应。
- **硬件标识与认证**：示例固件使用 `pid.codes` 预留的本地测试专用 PnP ID（`0x1209:0x0001`），仅限研发测试。商业产品上市分发前须申请独立合法 VID/PID，并按法规完成 Bluetooth SIG Qualification 与无线电认证。

---

## iHIDCore 技术矩阵

| 仓库 | 核心能力 | HID Usage Page / 传输 | 状态 |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | 电话与 Consumer 系统快捷键实测矩阵 | `0x0B` Telephony + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | 原生 UTF-16LE Unicode & Emoji 输入（~184 字/秒） | `0x10` Unicode（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5 指绝对多点触控 + 4 方向横竖屏映射 | `0x0D` Digitizer + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | 苹果脑机接口双向 UI 扫描反馈与编号选控 | `0x60` BCI（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS 通知/验证码/来电客户端 + HID `0x10` 共存 | BLE ANCS + `0x10` Unicode | 已发布 |
| `ios-ble-hid-braille` | VoiceOver 盲文显示器输出解析 *(规划中)* | `0x41` Braille | 规划中 |

---

## 开源协议与商业授权

本项目基于 **[GNU AGPL-3.0-or-later](LICENSE)** 开源，并**单独提供商业授权**：

- **开源使用（`AGPL-3.0-or-later`）**：个人学习、私下修改自用以及兼容 AGPL-3.0 的开源项目可免费使用。若向他人分发修改后的固件，或依据 AGPL 第 13 条通过网络向用户提供修改版服务，须遵守相应的完整源码提供义务。仅通过标准 HID 协议与其他应用交互不会自动使外部程序成为 AGPL 衍生作品。
- **商业授权**：如需将本代码或固件集成至**闭源固件、商业硬件产品或专有 SDK/服务**中而不受 AGPL-3.0 开源义务约束，请联系作者（`@chenshaorong0118`）另行获取商业授权。
