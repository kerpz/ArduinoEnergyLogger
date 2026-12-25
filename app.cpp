// wifi
#include <ESP8266WiFi.h>

#include "app.h"
#include <math.h>

// https://www.tinkercad.com/things/dJn6LkhyR5E-interface-test

uint16_t run_time = 0;

// timing
int timezone = 8;
uint32_t epoch = 0;
uint8_t second = 0;
uint8_t minute = 0;
uint8_t hour = 0;
uint8_t day = 0;
uint8_t month = 0;
uint16_t year = 0;

float ct_energy; // watt-minutes for the last reporting interval
float pv_energy;
float dc_energy;
float inv_out_energy;

void appSetup()
{
  ntpSetup();
  // srne @ D7 D8
  // snat @ D5 D6
  // if (dht11_enable)
  //  dht11Loop();

  // if (beep_enable)
  //  beepSetup();
  if (analog_enable)
    analogSetup();
  if (display_enable)
    displaySetup();
  // if (ads1115_enable)
  //  ads1115Setup();
  if (srne_enable)
    srneSetup();
  if (snat_enable)
    snatSetup();
}

void appLoop()
{
  static uint32_t msTick = millis() - 1000;
  static uint32_t sampledAt = 0;
  static uint32_t windowStartedAt = 0;
  static bool hasSample = false;
  static double totalCt = 0.0;
  static double totalPv = 0.0;
  static double totalDc = 0.0;
  static double totalInv = 0.0;

  if (display_enable)
    displayLoop();

  if (millis() - msTick >= 1000) // 1000ms refresh rate
  {
    msTick = millis();
    const float previousCt = analog_enable && ct_enable ? ct_power : 0.0f;
    const float previousPv = srne_enable && srne_data_valid ? pv_power : 0.0f;
    const float previousDc = srne_enable && srne_data_valid ? dc_power : 0.0f;
    const float previousInv = snat_enable && snat_data_valid ? inv_out_power : 0.0f;
    ntpLoop();

    if (analog_enable && ct_enable)
      analogLoop();
    else
      ct_current = ct_power = 0.0f;
    delay(1);
    if (srne_enable)
      srneLoop();
    else
      srne_data_valid = false;
    delay(1);
    if (snat_enable)
      snatLoop();
    else
      snat_data_valid = false;
    delay(1);

    const uint32_t now = millis();
    if (hasSample)
    {
      const uint32_t elapsed = now - sampledAt;
      if (isfinite(previousCt) && previousCt >= 0.0f)
        totalCt += previousCt * static_cast<double>(elapsed);
      if (srne_data_valid && isfinite(previousPv) && previousPv >= 0.0f)
        totalPv += previousPv * static_cast<double>(elapsed);
      if (srne_data_valid && isfinite(previousDc) && previousDc >= 0.0f)
        totalDc += previousDc * static_cast<double>(elapsed);
      if (snat_data_valid && isfinite(previousInv) && previousInv >= 0.0f)
        totalInv += previousInv * static_cast<double>(elapsed);
    }
    else
    {
      hasSample = true;
      windowStartedAt = now;
    }
    sampledAt = now;
    second = static_cast<uint8_t>((now - windowStartedAt) / 1000);

    if (now - windowStartedAt >= 60000)
    {
      ct_energy = totalCt / 60000.0;
      pv_energy = totalPv / 60000.0;
      dc_energy = totalDc / 60000.0;
      inv_out_energy = totalInv / 60000.0;

      if (post_enable)
      {
        String csv = "&csv=";
        // ct / consumption
        csv += "" + String(ct_voltage, 2); // voltage
        csv += ",0.00";                    // current
        csv += "," + String(ct_energy, 2); // energy W/m
        csv += ",ac";                      // type
        csv += ",0.00";                    // temperature
        csv += ",0.00";                    // charge

        // srne / harvest
        csv += "," + String(pv_voltage, 2); // voltage
        csv += ",0.00";                     // current
        csv += "," + String(pv_energy, 2);  // energy W/m
        csv += ",dc";                       // type
        csv += ",0.00";                     // temperature
        csv += ",0.00";                     // charge

        // srne / battery
        csv += "," + String(battery_voltage, 2);     // voltage
        csv += ",0.00";                              // current
        csv += ",0.00";                              // energy W/m
        csv += ",dc";                                // type
        csv += "," + String(battery_temperature, 2); // temperature
        csv += "," + String(battery_charge, 2);      // charge

        // srne / controller
        csv += ",0.00";                           // voltage
        csv += ",0.00";                           // current
        csv += ",0.00";                           // energy W/m
        csv += ",dc";                             // type
        csv += "," + String(mppt_temperature, 2); // temperature
        csv += ",0.00";                           // charge

        // srne / dc consumption
        csv += "," + String(dc_voltage, 2); // voltage
        csv += ",0.00";                     // current
        csv += "," + String(dc_energy, 2);  // energy W/m
        csv += ",dc";                       // type
        csv += ",0.00";                     // temperature
        csv += ",0.00";                     // charge

        // snat / input
        csv += "," + String(inv_in_voltage, 2);   // input voltage
        csv += ",0.00";                           // input current
        csv += ",0.00";                           // input energy W/m
        csv += ",ac";                             // type
        csv += ",0.00";                           // input temperature
        csv += "," + String(inv_in_frequency, 2); // input frequency

        // snat / output
        csv += "," + String(inv_out_voltage, 2); // output voltage
        csv += ",0.00";                          // output current
        csv += "," + String(inv_out_energy, 2);  // output energy, watt-minutes
        csv += ",ac";                            // type
        csv += "," + String(inv_temperature, 2); // output temperature
        csv += ",0.00";                          // output frequency

        csv += "," + String(inv_cell_voltage, 2);     // cell voltage
        csv += "," + String(inv_in_fault_voltage, 2); // in fault voltage
        csv += "," + String(inv_flags);               // flags

        postData(csv);
      }

      second = 0;
      windowStartedAt = now;
      totalCt = totalPv = totalDc = totalInv = 0.0;
    }
  }
}
