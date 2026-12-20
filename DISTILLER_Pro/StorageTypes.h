#pragma once
#include <stdint.h>

// Keep these storage types visible before Arduino-generated function prototypes.
// EEPROM layout is unchanged from V27.2.
struct WifiStore { uint32_t magic; char ssid[33]; char password[64]; };

struct BatteryPrefsStore {
  uint32_t magic;
  float calibration;
  float lowVoltage;
  uint8_t chargingDetection;
  uint8_t reserved[3];
};

static_assert(sizeof(WifiStore)==104,"Wi-Fi storage layout changed");
static_assert(sizeof(BatteryPrefsStore)==16,"Battery storage layout changed");
