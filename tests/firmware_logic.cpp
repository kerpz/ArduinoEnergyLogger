// Compile with C++17: every assertion is evaluated by the compiler.
#include <array>
#include "../modbus_rtu.h"
#include "../snat.cpp"

constexpr uint8_t crcVector[] = {'1','2','3','4','5','6','7','8','9'};
static_assert(modbusCrc16(crcVector, sizeof(crcVector)) == 0x4b37,
              "Modbus CRC must match the published check vector");

constexpr std::array<uint8_t, 27> frame(uint8_t address = 1, uint8_t function = 3,
                                        uint8_t byteCount = 22)
{
  std::array<uint8_t, 27> bytes{};
  bytes[0] = address; bytes[1] = function; bytes[2] = byteCount;
  bytes[3] = 0x12; bytes[4] = 0x34;
  const uint16_t crc = modbusCrc16(bytes.data(), 25);
  bytes[25] = crc & 0xff; bytes[26] = crc >> 8;
  return bytes;
}
constexpr auto valid = frame();
constexpr auto wrongAddress = frame(2);
constexpr auto wrongFunction = frame(1, 4);
constexpr auto wrongByteCount = frame(1, 3, 20);
constexpr auto exceptionFrame = frame(1, 0x83);
constexpr auto corrupt()
{
  auto bytes = frame();
  bytes[4] ^= 1;
  return bytes;
}
constexpr auto badCrc = corrupt();
static_assert(validModbusResponse(valid.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(wrongAddress.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(wrongFunction.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(wrongByteCount.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(exceptionFrame.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(badCrc.data(), 27, 1, 3, 11));
static_assert(!validModbusResponse(valid.data(), 26, 1, 3, 11));
static_assert(!validModbusResponse(valid.data(), 28, 1, 3, 11));
static_assert(!validModbusResponse(nullptr, 27, 1, 3, 11));

constexpr char snatFrame[] = "(230.0 000.0 230.0 050 50.0 27.0 30.0 00000000\r";
static_assert(sizeof(snatFrame) == 48);

constexpr bool validSnat()
{
  SnatReading reading{};
  return parseSnatResponse(snatFrame, 47, reading) && reading.input == 230.0f &&
         reading.output == 230.0f && reading.power == 500.0f &&
         reading.frequency == 50.0f && reading.flags[8] == '\0';
}

constexpr bool rejectedSnat()
{
  SnatReading reading{};
  reading.input = 123.0f;
  if (parseSnatResponse(nullptr, 47, reading) ||
      parseSnatResponse(snatFrame, 46, reading) ||
      parseSnatResponse(snatFrame, 48, reading)) return false;
  std::array<char, 47> bytes{};
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = snatFrame[i];
  for (size_t i = 1; i <= 37; ++i) bytes[i] = ' ';
  if (parseSnatResponse(bytes.data(), 47, reading)) return false;
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = snatFrame[i];
  bytes[40] = '2';
  if (parseSnatResponse(bytes.data(), 47, reading)) return false;
  bytes[40] = '0'; bytes[2] = '.';
  if (parseSnatResponse(bytes.data(), 47, reading)) return false;
  return reading.input == 123.0f;
}

constexpr bool boundedSnat()
{
  std::array<char, 47> bytes{}; // deliberately no C-string terminator
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = snatFrame[i];
  SnatReading reading{};
  return parseSnatResponse(bytes.data(), bytes.size(), reading);
}

static_assert(validSnat(), "SNAT fields and load conversion must decode correctly");
static_assert(rejectedSnat(), "Malformed SNAT frames must be rejected atomically");
static_assert(boundedSnat(), "SNAT parsing must stay within the supplied wire frame");
