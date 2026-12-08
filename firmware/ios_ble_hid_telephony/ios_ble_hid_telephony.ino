// Copyright (C) 2026 chenshaorong0118
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of the iHIDCore family — Open-source HID capabilities for Apple devices.
// Commercial licensing available separately — see README.md and LICENSE.
//
// Standalone ESP32-S3 BLE HID Telephony (0x0B) + Consumer Control (0x0C) + Keyboard (0x07)
// Interactive probe & reference controller for testing iOS system control and call-control usages.
//
// Report Map:
//   Report ID 1 (2 B): Consumer Control (0x0C, 16-bit Array 0x0000..0x03FF)
//   Report ID 2 (1 B): Telephony Headset (0x0B, 8 explicit call-control bits)
//   Report ID 3 (8 B): Standard Keyboard (0x07, for Cmd+... system shortcut baseline)

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "nimble/nimble/host/include/host/ble_hs.h"
#include <esp_mac.h>
#include "USB.h"
#include "tusb.h"

static uint8_t telephonyReportMap[] = {
  // Report ID 1: Consumer Control (Usage Page 0x0C, 16-bit Array 0x0000..0x03FF)
  0x05, 0x0C,        // Usage Page (Consumer)
  0x09, 0x01,        // Usage (Consumer Control)
  0xA1, 0x01,        // Collection (Application)
  0x85, 0x01,        //   Report ID (1)
  0x15, 0x00,        //   Logical Minimum (0)
  0x26, 0xFF, 0x03,  //   Logical Maximum (0x03FF)
  0x19, 0x00,        //   Usage Minimum (0x0000)
  0x2A, 0xFF, 0x03,  //   Usage Maximum (0x03FF)
  0x75, 0x10,        //   Report Size (16)
  0x95, 0x01,        //   Report Count (1)
  0x81, 0x00,        //   Input (Data, Array, Abs)
  0xC0,              // End Collection

  // Report ID 2: Telephony Headset (Usage Page 0x0B, 8 explicit 1-bit controls)
  0x05, 0x0B,        // Usage Page (Telephony)
  0x09, 0x05,        // Usage (Headset)
  0xA1, 0x01,        // Collection (Application)
  0x85, 0x02,        //   Report ID (2)
  0x05, 0x0B,        //   Usage Page (Telephony)
  0x09, 0x20,        //   Bit 0: Hook Switch (Answer / End)
  0x09, 0x21,        //   Bit 1: Flash (Hold / Swap)
  0x09, 0x23,        //   Bit 2: Hold
  0x09, 0x24,        //   Bit 3: Redial
  0x09, 0x26,        //   Bit 4: Drop (Decline / Hang up)
  0x09, 0x2F,        //   Bit 5: Phone Mute
  0x09, 0x50,        //   Bit 6: Speed Dial
  0x09, 0x07,        //   Bit 7: Programmable Button
  0x15, 0x00,        //   Logical Minimum (0)
  0x25, 0x01,        //   Logical Maximum (1)
  0x75, 0x01,        //   Report Size (1)
  0x95, 0x08,        //   Report Count (8)
  0x81, 0x02,        //   Input (Data, Var, Abs)
  0xC0,              // End Collection

  // Report ID 3: Standard Keyboard (Usage Page 0x07) for system shortcut comparison
  TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(3)),
};

static NimBLEServer *bleServer = nullptr;
static NimBLEHIDDevice *bleHid = nullptr;
static NimBLECharacteristic *inConsumer = nullptr;
static NimBLECharacteristic *inTelephony = nullptr;
static NimBLECharacteristic *inKbd = nullptr;

static volatile int bleConnHandle = -1;
static volatile bool bleEncrypted = false;
static volatile uint16_t subMask[3] = {};

class SubCb : public NimBLECharacteristicCallbacks {
  int idx_;
public:
  explicit SubCb(int idx) : idx_(idx) {}
  void onSubscribe(NimBLECharacteristic *, NimBLEConnInfo &info, uint16_t subVal) override {
    subMask[idx_] = subVal;
    Serial.printf("[BLE] Input ID %d subscribe=%u (handle=%d)\n", idx_ + 1, subVal, info.getConnHandle());
  }
};
static SubCb subCbs[3] = {SubCb(0), SubCb(1), SubCb(2)};

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    Serial.printf("[BLE] connected handle=%d enc=%d\n", bleConnHandle, bleEncrypted);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    Serial.printf("[BLE] auth complete handle=%d enc=%d bonded=%d\n",
                  bleConnHandle, bleEncrypted, info.isBonded());
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int reason) override {
    Serial.printf("[BLE] disconnected reason=%d\n", reason);
    bleConnHandle = -1;
    bleEncrypted = false;
    for (int i = 0; i < 3; i++) subMask[i] = 0;
    NimBLEDevice::startAdvertising();
  }
};
static ServerCb serverCb;

static bool bleNotify(NimBLECharacteristic *chr, const void *data, size_t len) {
  if (bleConnHandle < 0 || !chr) {
    Serial.println("[BLE] Not connected");
    return false;
  }
  os_mbuf *mb = ble_hs_mbuf_from_flat(data, len);
  if (!mb) return false;
  int rc = ble_gatts_notify_custom(bleConnHandle, chr->getHandle(), mb);
  Serial.printf("[BLE] notify rc=%d\n", rc);
  return rc == 0;
}

static void tapConsumer(uint16_t usage, int holdMs = 50) {
  uint8_t down[2] = {(uint8_t)(usage & 0xFF), (uint8_t)(usage >> 8)};
  uint8_t up[2] = {0, 0};
  Serial.printf("[0x0C Consumer] usage=0x%04X\n", usage);
  bleNotify(inConsumer, down, 2);
  delay(holdMs);
  bleNotify(inConsumer, up, 2);
}

static void tapTelephonyBit(uint8_t bit, const char *name, int holdMs = 60) {
  uint8_t down = (uint8_t)(1u << bit), up = 0;
  Serial.printf("[0x0B Telephony] bit=%u (%s)\n", bit, name);
  bleNotify(inTelephony, &down, 1);
  delay(holdMs);
  bleNotify(inTelephony, &up, 1);
}

static void tapKbd(uint8_t mod, uint8_t kc, const char *name, int holdMs = 50) {
  uint8_t down[8] = {mod, 0, kc, 0, 0, 0, 0, 0}, up[8] = {};
  Serial.printf("[0x07 Keyboard] mod=0x%02X kc=0x%02X (%s)\n", mod, kc, name);
  bleNotify(inKbd, down, 8);
  delay(holdMs);
  bleNotify(inKbd, up, 8);
}

static void setupBle() {
  NimBLEDevice::init("iHIDCore-Telephony");
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(9);
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, Just Works, LE Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  uint8_t mac[6], addr[6];
  esp_read_mac(mac, ESP_MAC_BT);
  for (int i = 0; i < 6; i++) addr[i] = mac[5 - i] ^ 0x0B;
  addr[5] |= 0xC0;
  NimBLEDevice::setOwnAddr(addr);
  NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);

  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(&serverCb);

  bleHid = new NimBLEHIDDevice(bleServer);
  bleHid->setReportMap(telephonyReportMap, sizeof(telephonyReportMap));
  bleHid->setManufacturer("iHIDCore");
  // Test-only PnP ID (pid.codes 0x1209:0x0001, reserved for private/in-house testing).
  bleHid->setPnp(0x02, 0x1209, 0x0001, 0x0100);
  bleHid->setHidInfo(0, 3);

  uint8_t z[8] = {};
  inConsumer = bleHid->getInputReport(1);
  inConsumer->setValue(z, 2);
  inConsumer->setCallbacks(&subCbs[0]);

  inTelephony = bleHid->getInputReport(2);
  inTelephony->setValue(z, 1);
  inTelephony->setCallbacks(&subCbs[1]);

  inKbd = bleHid->getInputReport(3);
  inKbd->setValue(z, 8);
  inKbd->setCallbacks(&subCbs[2]);
  bleHid->getOutputReport(3)->setValue(uint8_t(0));

  bleHid->setBatteryLevel(100);
  bleHid->startServices();

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData, scanData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.setAppearance(0x03C1);  // Keyboard / Consumer HID
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x1812)));
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x180F)));
  scanData.setName("iHIDCore-Telephony");
  adv->setAdvertisementData(advData);
  adv->setScanResponseData(scanData);
  adv->start();
  Serial.printf("[BLE] Advertising as iHIDCore-Telephony (map=%u bytes)\n", (unsigned)sizeof(telephonyReportMap));
}

static void printHelp() {
  Serial.println("=== iHIDCore: BLE HID Telephony (0x0B) + Consumer (0x0C) + Shortcuts (0x07) ===");
  Serial.println("  s           : status (conn, enc, subs[Consumer,Telephony,Kbd])");
  Serial.println("  c <hex>     : Consumer 0x0C usage (e.g. c 0040=Home, c 006F=Bri+, c 0070=Bri-, c 0030=Power,");
  Serial.println("                c 019E=Lock, c 0221=Search, c 0223=ACHome, c 0224=ACBack, c 00B8=Eject, c 029D=Globe)");
  Serial.println("  hook/flash/hold/redial/drop/mute : Telephony 0x0B bits 0..5");
  Serial.println("  t <0..7>    : Telephony 0x0B raw bit");
  Serial.println("  k home|spot|shot|lock|switch|ctrlspc : Keyboard 0x07 system shortcuts");
}

void setup() {
  Serial.begin(115200);
  USB.begin();
  delay(800);
  printHelp();
  setupBle();
}

static String lineBuf;

static void handleLine(String cmd) {
  cmd.trim();
  if (!cmd.length()) return;
  if (cmd == "s") {
    Serial.printf("[STATUS] conn=%d enc=%d subs=[C:%u,T:%u,K:%u]\n",
                  bleConnHandle, bleEncrypted, subMask[0], subMask[1], subMask[2]);
  } else if (cmd == "h" || cmd == "?") {
    printHelp();
  } else if (cmd.startsWith("c ")) {
    unsigned int u = 0;
    if (sscanf(cmd.c_str() + 2, "%x", &u) == 1 && u <= 0x03FF) tapConsumer((uint16_t)u);
  } else if (cmd == "hook")   { tapTelephonyBit(0, "HookSwitch 0x20"); }
  else if (cmd == "flash")    { tapTelephonyBit(1, "Flash 0x21"); }
  else if (cmd == "hold")     { tapTelephonyBit(2, "Hold 0x23"); }
  else if (cmd == "redial")   { tapTelephonyBit(3, "Redial 0x24"); }
  else if (cmd == "drop")     { tapTelephonyBit(4, "Drop 0x26"); }
  else if (cmd == "mute")     { tapTelephonyBit(5, "PhoneMute 0x2F"); }
  else if (cmd.startsWith("t ")) {
    int b = -1;
    if (sscanf(cmd.c_str() + 2, "%d", &b) == 1 && b >= 0 && b < 8) tapTelephonyBit((uint8_t)b, "raw");
  } else if (cmd == "k home")    { tapKbd(0x08, 0x0B, "Cmd+H"); }
  else if (cmd == "k spot")      { tapKbd(0x08, 0x2C, "Cmd+Space"); }
  else if (cmd == "k shot")      { tapKbd(0x0A, 0x20, "Cmd+Shift+3"); }
  else if (cmd == "k lock")      { tapKbd(0x09, 0x14, "Ctrl+Cmd+Q"); }
  else if (cmd == "k switch")    { tapKbd(0x08, 0x2B, "Cmd+Tab"); }
  else if (cmd == "k ctrlspc")   { tapKbd(0x01, 0x2C, "Ctrl+Space"); }
  else { Serial.printf("Unknown: %s\n", cmd.c_str()); }
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineBuf.length()) {
        handleLine(lineBuf);
        lineBuf = "";
      }
    } else if (lineBuf.length() < 128) {
      lineBuf += c;
    }
  }
  delay(5);
}
