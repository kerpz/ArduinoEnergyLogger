#include <Arduino.h>
// eeprom
#include <EEPROM.h>

#include "eeprom.h"

// globals
char ap_ssid[33] = "ESSMonitor-AP";
char ap_key[65] = "12345678";
uint8_t sta_enable = 1;
char sta_ssid[33] = "KERPZ-AP2";
char sta_key[65] = "12345678";

uint8_t beep_enable = 0;
uint8_t analog_enable = 1;
uint8_t display_enable = 0;
uint8_t ads1115_enable = 0;

uint8_t post_enable = 0;
char api_url[] = "https://192.168.2.1:8001/cgi-bin/custom-full.cgi?a=iot"; // limit to 256
char api_key[] = "12345678";                                               // limit to 32
uint16_t http_timeout = 0;

// emon
uint8_t ct_enable = 1;
float ct_calibration = 30.0;
float ct_pf = 1.0;
float ct_voltage = 235.0;

uint8_t srne_enable = 1;
uint8_t snat_enable = 0;

namespace
{
  constexpr size_t storageSize = 1024;
  // Keep the original fields at 0..421 for loading existing devices.
  constexpr int apSsidAddress = 422;
  constexpr int apKeyAddress = apSsidAddress + sizeof(ap_ssid);
  constexpr int staSsidAddress = apKeyAddress + sizeof(ap_key);
  constexpr int staKeyAddress = staSsidAddress + sizeof(sta_ssid);
  constexpr int stringsVersionAddress = staKeyAddress + sizeof(sta_key);
  static_assert(stringsVersionAddress + 3 <= storageSize, "Config exceeds EEPROM storage");

  template <size_t N>
  void loadString(int address, char (&value)[N], size_t storedSize = N)
  {
    memset(value, 0, N);
    for (size_t i = 0; i < storedSize && i < N; ++i)
      value[i] = EEPROM.read(address + i);
    value[N - 1] = '\0';
  }
}

void loadConfig()
{
  EEPROM.begin(storageSize);

  char ok[3];
  EEPROM.get(419, ok);

  if (memcmp(ok, "OK", sizeof(ok)) == 0)
  {
    Serial.print("Loading Storage ... ");
    char stringsVersion[3];
    EEPROM.get(stringsVersionAddress, stringsVersion);
    if (memcmp(stringsVersion, "S2", sizeof(stringsVersion)) == 0)
    {
      loadString(apSsidAddress, ap_ssid);
      loadString(apKeyAddress, ap_key);
      loadString(staSsidAddress, sta_ssid);
      loadString(staKeyAddress, sta_key);
    }
    else
    {
      loadString(0, ap_ssid, 32);
      loadString(32, ap_key, 16);
      loadString(49, sta_ssid, 32);
      loadString(81, sta_key, 16);
    }
    EEPROM.get(48, sta_enable); // 1

    EEPROM.get(97, beep_enable);     // 1
    EEPROM.get(98, analog_enable);   // 1
    EEPROM.get(99, display_enable);  // 1
    EEPROM.get(100, ads1115_enable); // 1

    EEPROM.get(101, post_enable);  // 1
    loadString(102, api_url);      // 256
    loadString(358, api_key);      // 32
    EEPROM.get(390, http_timeout); // 2

    // Emon part
    EEPROM.get(392, ct_enable);      // 1
    EEPROM.get(393, ct_calibration); // 8 bytes
    EEPROM.get(401, ct_voltage);     // 8 bytes
    EEPROM.get(409, ct_pf);          // 8 bytes

    // SRNE part
    EEPROM.get(417, srne_enable); // 1

    // SNAT part
    EEPROM.get(418, snat_enable); // 1

    Serial.println("Done");
  }
  else
  {
    EEPROM.end();
    saveConfig();
    return;
  }

  EEPROM.end();
}

bool saveConfig()
{
  EEPROM.begin(storageSize);

  Serial.print("Saving Storage ... ");
  // Wifi part
  EEPROM.put(apSsidAddress, ap_ssid);
  EEPROM.put(apKeyAddress, ap_key);
  EEPROM.put(staSsidAddress, sta_ssid);
  EEPROM.put(staKeyAddress, sta_key);
  char stringsVersion[3] = "S2";
  EEPROM.put(stringsVersionAddress, stringsVersion);
  EEPROM.put(48, sta_enable); // 1

  EEPROM.put(97, beep_enable);     // 1
  EEPROM.put(98, analog_enable);   // 1
  EEPROM.put(99, display_enable);  // 1
  EEPROM.put(100, ads1115_enable); // 1

  EEPROM.put(101, post_enable);  // 1
  EEPROM.put(102, api_url);      // 256
  EEPROM.put(358, api_key);      // 32
  EEPROM.put(390, http_timeout); // 2

  // Emon part
  EEPROM.put(392, ct_enable);      // 1
  EEPROM.put(393, ct_calibration); // 8 bytes
  EEPROM.put(401, ct_voltage);     // 8 bytes
  EEPROM.put(409, ct_pf);          // 8 bytes

  // SRNE part
  EEPROM.put(417, srne_enable); // 1

  // SNAT part
  EEPROM.put(418, snat_enable); // 1

  char ok[3] = "OK";
  EEPROM.put(419, ok); // 2
  // end() commits once, returns its status, and releases the emulation buffer.
  const bool saved = EEPROM.end();
  Serial.println(saved ? "Done" : "Failed");
  return saved;
}
