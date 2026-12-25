ArduinoEnergyLogger
===========

An arduino code that reads Current Transformer (CT sensor) data, SRNE Mppt controller data, and SNAT PSW inverter.
The data collected will be transmit to a HTTP server via POST with a CSV formatted data.
The device used in this project is Wemos D1 mini.

Please refer to the screenshots below.

Applications
--------
* Solar and Energy Datalogging
* Diagnostics
* Consumption Analysis


Supports
--------
* CT Sensor
* SRNE Mppt Controller
* SNAT PSW Inverter


Files
-----
* ArduinoEnergyLogger.ino - main file
* analog.h - support file for ct sensor reading (based on emon) [Edit cpp/h].
* display.h - support file for displaying data via OLED [Edit cpp/h].
* post.h - support file for posting data to a HTTP server IoT.
* srne.h - support file for extracting data from a srne mppt controller.
* snat.h - support file for extracting data from a snat psw inverter.
* webserver.h - support file for the device webserver, used for wifi and device configurations/informations [Edit cpp/h].
* utils.h - helpers.
* hardware - directory of hardware design eagle files
* screeshot - directory of images used for README


Wiring for CT sensor, SRNE, and SNAT
--------------------
    CT sensor                 Wemos D1 mini
    divider circuit --------- ADC0 (A0)
    (2 x 100k ohms and 10uF)
    
    SRNE                      Wemos D1 mini
    Rx ---------------------- D7
    Tx ---------------------- D8

    SRNE                      Wemos D1 mini
    Rx ---------------------- D5
    Tx ---------------------- D6


Screenshots (Grafana display)
---------------

![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/grafana-1.png "Page 1")
![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/grafana-2.png "Page 2")

Screenshots (Device Webserver)
---------------

![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/Screenshot_20210218-212110_Chrome.jpg "Main Page")
![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/Screenshot_20210218-212210_Chrome.jpg "Information 1")
![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/Screenshot_20210218-212221_Chrome.jpg "Information 2")
![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/Screenshot_20210218-212327_Chrome.jpg "Configuration 1")
![Alt text](https://github.com/kerpz/ArduinoEnergyLogger/blob/main/screenshots/Screenshot_20210218-212343_Chrome.jpg "Configuration 3")


NOTES
-----
* Working Prototype

Firmware v1.2
-------------
Use the station IP address to access the web interface. Failed station connections
retry in the background every 30 seconds while the AP remains available. The
initial startup attempt still waits up to 15 seconds. mDNS troubleshooting is
outside this update. Time synchronization uses the core's background SNTP service.

The web interface and firmware-upload page do not require a login. Requests from
the device's own web page work as before; browser POST requests from a different
origin are rejected.

Existing settings are loaded from the old EEPROM layout. Storage-write failures
are reported to the browser, and previous runtime settings are restored. The longer Wi-Fi keys
fit within the existing 1024-byte allocation. Reboot after
changing Wi-Fi or hardware enable settings. Hard-refresh the browser after a
firmware upgrade to load the new dashboard code.

HTTP and HTTPS telemetry endpoints are supported. HTTPS posting does not require
a server fingerprint and does not verify the server certificate.

Reported energy uses **watt-minutes (W min)**, not watts per minute. Each reporting
window spans at least 60 seconds and weights the last power sample by actual elapsed
time, including loop delays. Fractional watts are retained. This estimates energy
between samples by holding the previous reading. The CSV retains its 45-field order;
inverter output energy is now accumulated rather than an instantaneous power value.

SRNE data is accepted only when the address, function, byte count, response length,
and CRC match. SNAT frames use bounded numeric and binary-flag validation. Failed
reads increment the error counter and mark sensor data unavailable while retaining
the last displayed measurements. Energy excludes intervals adjacent to failed reads
and resumes after valid measurements return. OLED updates run after successful
initialization.

Collapsing configuration sections preserves unsaved values and selected files.
Cancelling a command leaves its button enabled; failed requests allow a manual
retry without automatically replaying the command.

Checks
------
Run dashboard regression tests with:

```text
node tests/dashboard_refresh.test.cjs
node tests/dashboard_ui.test.cjs
```

The C++ assertions cover Modbus CRC, response rejection, and the actual SNAT parser.
The test-only serial stub is selected with `-Itests`. Compile them with the ESP8266
compiler (or a host C++17 compiler):

```text
xtensa-lx106-elf-g++ -std=gnu++17 -Wall -Wextra -Werror -Itests -fsyntax-only tests/firmware_logic.cpp
```

Build the firmware with the installed ESP8266 board package and dependencies:

```text
arduino-cli compile --fqbn esp8266:esp8266:d1_mini_clone --warnings all .
```

After upload, verify web access, saved settings after reboot, calibration without
changing CT Enable, SRNE readings, OLED updates, and telemetry posting.
A failed firmware upload must not restart the device.

Related Wemos D1 mini ESP8266 Projects (Arduino)
-----
* [Satellite Tracker](https://github.com/kerpz/ArduinoSatelliteTracker)
* [Energy Logger](https://github.com/kerpz/ArduinoEnergyLogger)
* [Car Security](https://github.com/kerpz/ArduinoCarSecurity)

Related Wemos D1 mini ESP32 Projects (Samsung SmartThings)
-----
* Car Securty
