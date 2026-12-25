#ifndef TEST_SOFTWARE_SERIAL_H
#define TEST_SOFTWARE_SERIAL_H

#include <stddef.h>
#include <stdint.h>

constexpr int D5 = 14;
constexpr int D6 = 12;
uint32_t millis();
void delay(unsigned long);

class SoftwareSerial
{
public:
  SoftwareSerial(int, int) {}
  void begin(unsigned long) {}
  void listen() {}
  int available() { return 0; }
  int read() { return -1; }
  size_t write(uint8_t) { return 1; }
};

#endif
