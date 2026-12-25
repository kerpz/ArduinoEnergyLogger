#ifndef MODBUS_RTU_H
#define MODBUS_RTU_H

#include <stddef.h>
#include <stdint.h>

constexpr uint16_t modbusCrc16(const uint8_t *data, size_t length)
{
  uint16_t crc = 0xffff;
  for (size_t i = 0; i < length; ++i)
  {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc & 1) ? (crc >> 1) ^ 0xa001 : crc >> 1;
  }
  return crc;
}

constexpr bool validModbusResponse(const uint8_t *data, size_t length,
                                   uint8_t address, uint8_t function, uint16_t registers)
{
  if (!data || registers == 0 || registers > 125 ||
      length != static_cast<size_t>(registers) * 2 + 5)
    return false;
  if (data[0] != address || data[1] != function || data[2] != registers * 2)
    return false;
  const uint16_t receivedCrc = data[length - 2] | (static_cast<uint16_t>(data[length - 1]) << 8);
  return receivedCrc == modbusCrc16(data, length - 2);
}

#endif
