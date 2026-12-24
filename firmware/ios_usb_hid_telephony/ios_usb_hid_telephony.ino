// SPDX-License-Identifier: GPL-3.0-or-later
// ESP32-S3 USB-OTG to target, 115200 UART0 to controller. No BLE stack.
#include <Arduino.h>
#include <USB.h>
#include <USBHID.h>
#include <tusb.h>
#include "protocol.h"

#if ARDUINO_USB_MODE || ARDUINO_USB_CDC_ON_BOOT
#error "Use USB-OTG (TinyUSB) with CDC On Boot disabled."
#endif

static const uint8_t reportMap[] = {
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

static USBHID hid;

class WiredDevice : public USBHIDDevice {
 public:
  uint16_t _onGetDescriptor(uint8_t *buffer) override {
    memcpy(buffer, reportMap, sizeof(reportMap));
    return sizeof(reportMap);
  }

} device;

static bool configured, online;
static uint32_t sent, failed;
static uint8_t releaseId, releaseSize;
static char line[256];
static size_t used;
static bool discard;

static bool mounted() {
  return configured && tud_mounted() && !tud_suspended();
}

static bool transmit(uint8_t id, const uint8_t *data, uint8_t size) {
  if (mounted() && hid.ready() && hid.SendReport(id, data, size, 60)) {
    ++sent;
    return true;
  }
  ++failed;
  return false;
}

static bool releasePending() {
  static const uint8_t zero[8] = {};
  if (releaseId && !transmit(releaseId, zero, releaseSize)) return false;
  releaseId = 0;
  return true;
}

// Never replay a press. Block further input until any uncertain press is released.
static bool emitReport(uint8_t id, const uint8_t *data, uint8_t size, unsigned hold) {
  if (releaseId || !size || size > 8) return false;
  if (!hold) return transmit(id, data, size);
  releaseId = id;
  releaseSize = size;
  bool ok = transmit(id, data, size);
  if (ok) delay(hold);
  bool up = releasePending();
  delay(10);
  return ok && up;
}

void setup() {
  Serial0.begin(115200);

  if (!USBHID::addDevice(&device, sizeof(reportMap))) {
    Serial0.println("ERR descriptor");
    return;
  }
  hid.begin();
  USB.productName("iHIDCore USB Telephony");
  configured = USB.begin();
  if (!configured) Serial0.println("ERR USB");
}

static void dispatch() {
  if (!strcmp(line, "s")) {
    Serial0.printf("usb=%d pending=%u sent=%lu fail=%lu\n", mounted(), releaseId,
                   (unsigned long)sent, (unsigned long)failed);

  } else if (!mounted()) Serial0.println("ERR offline");
  else if (releaseId) Serial0.println("ERR release pending");
  else Serial0.println(command(line, emitReport));
}

void loop() {
  bool ready = mounted();
  if (ready != online) {
    online = ready;
    used = 0;
    discard = false;
    for (int n = Serial0.available(); n > 0; --n) Serial0.read();
    Serial0.println(online ? "USB mounted" : "USB unavailable");
  }
  if (online && releaseId && hid.ready()) {
    if (releasePending()) Serial0.println("OK released");
    else delay(10);
  }

  for (int i=0; i<128 && Serial0.available(); ++i) {
    int c = Serial0.read();
    if (c == '\r' || c == '\n') {
      if (discard) Serial0.println("ERR line");
      else if (used) {
        line[used] = 0;
        dispatch();
      }
      used = 0;
      discard = false;
      break;
    }
    if (c < 32 || c == 127 || used >= sizeof(line)-1) discard = true;
    else if (!discard) line[used++] = char(c);
  }
  delay(1);
}
