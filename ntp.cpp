// ntp
#include <Arduino.h>
#include <time.h>

#include "ntp.h"

void ntpSetup()
{
  Serial.print("Starting NTP Client ... ");
  // The core SNTP service resolves and synchronizes in the background.
  configTime(0, 0, "pool.ntp.org");
  Serial.println("Done");
}

void ntpLoop()
{
  const time_t now = time(nullptr);
  epoch = now > 0 ? static_cast<uint32_t>(now) : 0;
}
